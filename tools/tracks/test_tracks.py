"""Run with python3 -B tools/tracks/test_tracks.py. Set WIPEOUT_XL_DISC for game tests."""
from concurrent.futures import ThreadPoolExecutor
import os
from pathlib import Path
import runpy
import struct
import tempfile
import unittest
import wave
import zlib

import numpy as np
from PIL import Image

import build
import drive
import landmarks
from designs import _routes, _terminal, karman
from kit import Model, Motion, clearance, disc, mesh, write
from kit.files import opening_view, validate
from kit.layout import JUMP, PIT_LANE, TRACK_BASE
import review
import shoot
import starter


def screen(path):
    """A picture of the 960x600 window, at that size also from a display that draws two pixels to a point."""
    with Image.open(path) as image:
        return image.resize((960, 600), Image.NEAREST)


def changes(work, a, b, box):
    def pixels(t):
        return np.asarray(screen(Path(work) / f'{t:06d}.png').crop(box), dtype=int)
    return np.count_nonzero(np.max(abs(pixels(a) - pixels(b)), axis=2) > 25)


class TrackTests(unittest.TestCase):
    def test_gate_times(self):
        # Ignore the standing start. Round only the reported time, not the bonus.
        passes = [(0, 0, 1), (1, 900, 1), (0, 1500, 2), (1, 1801, 2),
                  (0, 2131, 3), (1, 2431, 3)]
        self.assertEqual(shoot.gate_times(passes), {0: (10.0, 16), 1: (11.0, 17)})
        self.assertEqual(shoot.gate_times(passes[:3]), {})

    def test_standalone_design(self):
        with tempfile.TemporaryDirectory() as work:
            source = Path(work) / 'cold_bay.py'
            build.starter(source)
            track = runpy.run_path(str(source))['make']()
            self.assertEqual((track.name, track.model_name), ('COLD BAY', 'cold_bay'))
            with self.assertRaises(SystemExit):
                build.starter(source)
            with self.assertRaises(SystemExit):
                build.starter(source.with_name('a-name-that-will-truncate.py'))
            out = source.with_suffix('.trk')
            write(out, track)
            self.assertEqual(out.read_bytes()[:4], b'XLT1')

    def test_coplanar_overlaps(self):
        track = starter.make()
        m = track.model('lamp')
        track.models = [m]
        quad = [(0,0,0), (100,0,0), (100,100,0), (0,100,0)]
        m.face(quad)
        m.face(quad[::-1])
        m.face(quad, glow=True)
        m.move((100,0,0)).face(quad)
        m.move((0,0,20)).face(quad)
        self.assertEqual(list(clearance.coplanar_overlaps(track)), [])
        m.move((50,0,0)).face(quad)
        self.assertEqual(len(list(clearance.coplanar_overlaps(track))), 2)

    def test_tube_caps(self):
        # The game culls a single-sided face with an inward normal.
        for inside in (False, True):
            for axis in np.eye(3):
                model = Model('pod')
                model.tube([-axis, axis], 1, sides=10, ends=True, inside=inside)
                self.assertEqual(len(model.polygons), 30)
                for face in model.polygons[10:]:
                    a, b, c = face.points
                    dot = np.dot(a, np.cross(b-a, c-a))
                    self.assertGreater(-dot if inside else dot, 0)
                    self.assertFalse(face.both)
        cone = Model('nose')
        cone.tube([(0, 0, 0), (0, 0, 1)], [1, 0], sides=8, ends=True)
        self.assertEqual(len(cone.polygons), 16)

    def test_karman_rim_seams(self):
        # Test the packed coordinates. Every edge, including the sockets
        # and the last-to-first joint, needs exactly one opposite edge.
        for radius, width, count, mount, lamps in [(5940, 1290, 16, 'steel', True),
                                                   (5330, 1290, 16, 'steel', False),
                                                   (16900, 2900, 32, None, False)]:
            model = Model('rim')
            karman.rim(model, radius, width, ['foil']*count, mount=mount, lamps=lamps)
            edges = set()
            volume = 0
            for face in model.polygons:
                points = np.rint(face.points).astype(int)
                a, b, c, d = points
                volume += np.dot(a, np.cross(b, c) + np.cross(c, d))
                for i, point in enumerate(points):
                    edge = tuple(points[i-1]), tuple(point)
                    self.assertNotEqual(*edge)
                    self.assertNotIn(edge, edges)
                    edges.add(edge)
            self.assertEqual(edges, {(b, a) for a, b in edges})
            self.assertGreater(volume, 0)

    def test_karman_solar_clearance(self):
        stage = karman.Stage(0)
        karman.solar_wing(stage)
        models = {m.name: m for m in stage.t.models}
        wings = [w for w in stage.t.motion.items if w['name'].startswith('wing')]
        self.assertEqual(len(wings), 12)

        def sweep(wing, direction):
            model = models[wing['name']]
            x, y, z = np.rint(np.vstack([p.points for p in model.polygons]) - model.pivot).T
            key = wing['keys'][0]
            for k in wing['keys']:
                self.assertEqual(k[1:6], key[1:6])  # only the roll varies
                self.assertLess(abs(k[6]), 1024)
            delta = direction - key[4]*np.pi/2048
            centre = key[1]*np.sin(direction) + key[3]*np.cos(direction)
            # Project onto the mean hinge axis. Through the whole fold
            # cos(roll) is in [0, 1] and the thickness can tip either way.
            base = centre + z*np.cos(delta)
            reach = x*np.sin(delta)
            thickness = abs(y*np.sin(delta))
            return ((base + np.minimum(0, reach) - thickness).min(),
                    (base + np.maximum(0, reach) + thickness).max())

        # Left and right alternate. Separate neighbours even if their
        # motors are out of phase, including the spars and end caps.
        for a, b in zip(wings, wings[2:]):
            direction = (a['keys'][0][4] + b['keys'][0][4])*np.pi/4096
            with self.subTest(pair=(a['name'], b['name'])):
                self.assertLess(sweep(a, direction)[1], sweep(b, direction)[0])

    def test_opening_view(self):
        track = starter.make()
        self.assertEqual(opening_view(track), 0)
        track.opening_view = (0, -90, 8300)
        self.assertEqual(opening_view(track), 1 | 192 << 16 | 83 << 24)
        for pose in [(-1, 0, 100), (len(track.road.sections), 0, 100), (0, 0, 25600)]:
            track.opening_view = pose
            with self.assertRaises(ValueError):
                opening_view(track)

    def test_limits(self):
        track = starter.make()
        for field, value in [('model_name', 'x'*16), ('name', 'x'*32), ('text', 'x'*48),
                             ('seconds', (20, 0, 20)), ('weather', 9), ('ship_class', -1)]:
            old = getattr(track, field)
            setattr(track, field, value)
            with self.subTest(field=field), self.assertRaises(ValueError):
                validate(track)
            setattr(track, field, old)
        for i in range(33):
            track.road.weapon(i/40, 'b')
        with self.assertRaisesRegex(ValueError, 'weapon pads'):
            validate(track)

    def test_motion(self):
        motion = Motion()
        with self.assertRaises(ValueError):
            motion.keys(starter.make().models[0], [(4, (0, 0, 0)), (4, (1, 1, 1))])
        with self.assertRaises(ValueError):
            motion.flash(None, 0, '01')
        with self.assertRaises(ValueError):
            motion.cycle(None, 3, 16, 4)

    def test_flipbook(self):
        track = starter.make()
        pictures = np.random.default_rng(42).random((3, 8, 16, 3))
        for invalid, ticks in [(pictures[:1], 2), (pictures, 0), (pictures[:, :, :-1], 2)]:
            with self.assertRaises(ValueError):
                track.flipbook('foam', invalid, ticks)
        foam = track.flipbook('foam', pictures, 2)
        track.model('spray').face([(0,0,0), (128,0,0), (128,64,0), (0,64,0)], foam)
        with tempfile.TemporaryDirectory() as work:
            write(Path(work) / 'spray.trk', track)
        data = track.motion.bytes(track.road)
        frames = track.motion.items[-1]['keys']
        self.assertEqual([len(frame) for frame in frames], [64]*3)
        self.assertEqual(len(set(frames)), 3)
        self.assertEqual(data[-224:-32], b''.join(frames))
        self.assertEqual(struct.unpack_from('<HH', data, len(data)-32), tuple(foam.place))

    def test_1995_landmarks(self):
        folder = Path(__file__).resolve().parents[2] / 'assets/landmarks'
        scenes = list(landmarks.models())
        self.assertEqual({m.name for m in scenes}, {p.stem for p in folder.glob('*.prm')})
        for m in scenes:
            data, [(name, vertices, faces, radius)] = mesh.write([m], [])
            self.assertEqual(data, (folder / (name + '.prm')).read_bytes())
            # The converter prepends an untextured F3/F4 mesh to a
            # road of up to 476 vertices and translates its indices.
            self.assertLessEqual(vertices + 476, 1000)
            self.assertLessEqual(radius, 1024)
            self.assertEqual(len(data), 144 + vertices*8 + faces*16)

    def test_fork_and_pit_seams(self):
        for road, width, height in [(_routes.theed(), 110, 720), (_routes.bespin(), 200, 500),
                                    (_routes.kobe(), 85, 590), (_routes.hekla(), 360, 650)]:
            self.assertIsNotNone(road.pits)
            self.assertFalse(review.strips(road))
            for lane in road.lanes:
                path = lane['sections']
                a, b = (road.index(lane[key]) for key in ('start', 'end'))
                for i, step, edge, arm in [(a, 1, path[0].back, path[0].front),
                                           (b+2, -1, path[-1].front, path[-1].back)]:
                    rows = [road.sections[i+k*step].back for k in range(3)]
                    np.testing.assert_equal([edge.left, edge.mid, edge.right], [r.left for r in rows])
                    # Both rail tops meet at a single tip. On the next row
                    # there must already be daylight between the two walls.
                    # Faces.vertex welds equal integer coordinates.
                    np.testing.assert_equal(np.rint(edge.wall(1, width, height)),
                                            np.rint(rows[2].wall(-1, width, height)))
                    main = road.sections[i+step*3].back
                    gap = main.wall(-1, width, height)-arm.wall(1, width, height)
                    self.assertGreater(gap @ main.out, 0)
                    if lane['red']:
                        # The shoulder must fit the full repair lane before the divider.
                        self.assertGreaterEqual((rows[0].mid-rows[0].left) @ rows[0].out, 3300)
                        self.assertGreaterEqual(np.linalg.norm(arm.left-arm.right), 3300)
                    else:
                        self.assertLess(np.linalg.norm(rows[0].left-rows[0].right), 2*3500)

    def test_parallel_trigger(self):
        track = starter.make()
        road = track.road
        motion = Motion()
        motion.keys(track.models[0], [(0, (0, 0, 0)), (3, (1, 1, 1))], trigger=4.5, both_routes=True, lap=2)
        alternate, flags, primary = struct.unpack_from('<iii', motion.bytes(road), 4 + 24)
        self.assertTrue(flags & 16)
        self.assertEqual(flags >> 8, 2)
        self.assertEqual(primary, road.numbers[road.index(4.5)])
        self.assertIn(alternate, next(iter(review.branches(road).values())))
        self.assertEqual(road.numbered(primary).place, road.numbered(alternate).place)
        motion.items[0]['trigger'] = 'grid'
        with self.assertRaisesRegex(ValueError, 'inside one fork'):
            motion.bytes(road)

    def test_repair_strip(self):
        road = starter.make().road
        road.repair_strip(.1, .25)
        name, path = next(iter(review.strips(road).items()))
        rows = [dict.fromkeys(drive.FIELDS, 0) for _ in range(2)]
        rows[0].update(lap=1, section=path[0])
        rows[1].update(lap=2, frame=1)
        lanes = review.branches(road)
        self.assertFalse(review.describe(road, lanes, name, rows)['passed'])
        rows[0]['attr'] = 0x20
        self.assertTrue(review.describe(road, lanes, name, rows)['passed'])

    def test_route_must_be_observed(self):
        road = starter.make().road
        lanes = review.branches(road)
        name, path = next(iter(lanes.items()))
        rows = [dict.fromkeys(drive.FIELDS, 0) for _ in range(4)]
        for i, row in enumerate(rows):
            row.update(lap=1 if i < 3 else 2, frame=i, section=road.numbers[road.start])
        rows[1]['section'] = path[0]
        self.assertFalse(review.describe(road, lanes, name, rows)['passed'])
        rows[1]['section'] = path[len(path)//2]
        self.assertTrue(review.describe(road, lanes, name, rows)['passed'])
        self.assertFalse(review.describe(road, lanes, 'main', rows)['passed'])
        rows[1]['attr'] = 0x400
        self.assertFalse(review.describe(road, lanes, name, rows)['passed'])
        self.assertFalse(review.describe(road, lanes, name, rows[:-1])['completed'])

    @unittest.skipUnless(os.environ.get('WIPEOUT_XL_DISC'), 'needs the built game and an NTSC disc')
    def test_free_camera_suspends_race(self):
        with tempfile.TemporaryDirectory() as work:
            source = Path(__file__).resolve().parents[2] / 'assets/tracks/karman.trk'
            script = Path(work) / 'keys'
            shoot.keys(script)
            with script.open('a') as out:
                out.write('4330 down F6\n4334 up F6\n4350 down W\n4390 up W\n'
                          '4400 down Right\n4410 up Right\n4416 down O\n4420 up O\n'
                          '4430 down End\n4434 up End\n4470 down Return\n4474 up Return\n')
            normal = drive.race(str(source), frames=4870)
            # An empty soundtrack isolates ship effects in the mixed output.
            music = Path(work) / 'music'
            music.mkdir()
            with wave.open(str(music / 'silence.wav'), 'wb') as silent:
                silent.setparams((2, 2, 44100, 0, 'NONE', ''))
                silent.writeframes(bytes(4 * 44100))
            mix = str(Path(work) / 'mix.wav')
            flight = drive.race(str(source), frames=5010, more={'WIPEOUT_KEYS': str(script),
                                'WIPEOUT_WAV': mix, 'WIPEOUT_MUSIC': str(music)})
            with wave.open(mix, 'rb') as audio:
                def audible(field):
                    audio.setpos(field * 44100 * 1001 // 60000)
                    return any(audio.readframes(22050))
                self.assertTrue(audible(4270))
                self.assertFalse(audible(4360))
                self.assertTrue(audible(4500))
            self.assertTrue(normal and normal[-1]['lap'] >= 1)
            self.assertEqual(len(normal), len(flight))
            for a, b in zip(normal, flight):
                self.assertEqual(a, b)

    @unittest.skipUnless(os.environ.get('WIPEOUT_XL_DISC'), 'needs the built game and an NTSC disc')
    def test_retail_viewer_and_results(self):
        # Talon's Reach, Vector. Enter from Racing Class, reopen while driving,
        # then visit the medal screen twice. Return must not also press Continue.
        with tempfile.TemporaryDirectory() as work:
            keys = Path(work) / 'keys'
            shown = shoot.keys(keys, row=0, bot_frames=12000)
            events = keys.read_text().splitlines()
            for field, key in [(shown + 50, 'F6'), (3910, 'Return'), (4410, 'F6'), (4510, 'F6'),
                               (11200, 'F6'), (11300, 'Return'), (11400, 'F6'), (11500, 'F6')]:
                events.extend([f'{field} down {key}', f'{field + 4} up {key}'])
            keys.write_text('\n'.join(sorted(events, key=lambda line: int(line.split()[0]))) + '\n')
            _, _, log = shoot.run(None, work, 11600, every=0, size='320x240', scale=1, row=0,
                                  autopilot='0', more={'WIPEOUT_KEYS': str(keys), 'WIPEOUT_TRACK_EVENTS': '1',
                                                       'WIPEOUT_BOT': drive.DRIVERS['good']})
            visits = [line for line in log.splitlines() if line.startswith('track-viewer ')]
            expected = []
            for state in ('race', 'race', 'results', 'results'):
                expected.extend([f"track-viewer open {state} TALON'S REACH", 'track-viewer close'])
            self.assertEqual(visits, expected)

    @unittest.skipUnless(os.environ.get('WIPEOUT_XL_DISC'), 'needs the built game and an NTSC disc')
    def test_concept_switch(self):
        # Debug console, Files: turned on with the class menu open, the Concept tracks are there at once.
        def key(field, name):
            return [f'{field} down {name}', f'{field+4} up {name}']

        for side, offered in ('.4925', True), ('.535', False):
            with tempfile.TemporaryDirectory() as work:
                keys = Path(work) / 'keys'
                shown = shoot.keys(keys, True, 0, 0)
                events = (keys.read_text().splitlines() + key(shown + 60, '`') + [f'{shown+100} click {side} .318'] +
                          key(shown + 120, '`'))
                for field in range(shown + 180, shown + 380, 40): # (to the last line of the class menu)
                    events += [f'{field} pad down dpdown', f'{field+4} pad up dpdown']
                keys.write_text('\n'.join(sorted(events, key=lambda line: int(line.split()[0]))) + '\n')
                _, _, log = shoot.run(None, work, shown + 450, every=0, size='960x600', wide=True, scale=1, row=0,
                                      more={'WIPEOUT_KEYS': str(keys), 'WIPEOUT_DEBUG_UI': 'files',
                                            'WIPEOUT_ORIGINAL': '', 'WIPEOUT_64': '', 'WIPEOUT_TRACK_DIR': ''})
                self.assertEqual('newtrk.prm' in log, offered)

    @unittest.skipUnless(os.environ.get('WIPEOUT_XL_DISC'), 'needs the built game and an NTSC disc')
    def test_viewer_console(self):
        # Debug console, Track Viewer: choose a track, one button, and it opens in the viewer. No F6 to get there.
        def key(field, name):
            return [f'{field} down {name}', f'{field+4} up {name}']

        def press(field, button):
            return [f'{field} pad down {button}', f'{field+4} pad up {button}']

        def launch(field, row):
            return key(field, '`') + [f'{field+40} click .35 .155', f'{field+80} click .3 {row}',
                                      f'{field+120} click .70 .155']

        def play(events, frames, **more):
            with tempfile.TemporaryDirectory() as work:
                keys = Path(work) / 'keys'
                keys.write_text('\n'.join(sorted(events, key=lambda line: int(line.split()[0]))) + '\n')
                _, _, log = shoot.run(None, work, frames, every=0, size='960x600', wide=True, scale=1,
                                      row=0, autopilot='0', more={'WIPEOUT_KEYS': str(keys),
                                      'WIPEOUT_DEBUG_UI': 'viewer', 'WIPEOUT_TRACK_EVENTS': '1', **more})
                return [line for line in log.splitlines() if line.startswith('track-viewer ')]

        with tempfile.TemporaryDirectory() as work:
            shoot.keys(Path(work) / 'keys', row=0)
            race = (Path(work) / 'keys').read_text().splitlines()
        title = ['100 pad attach ps5'] + launch(1300, .413)
        # XL's own unused track (the disc's track04): it opens, and the lap preview crosses its jump and comes round.
        unused = play(['100 pad attach ps5'] + launch(1300, .517) + key(1800, 'R'), 6200)
        self.assertEqual(unused[0], 'track-viewer open race UNNAMED TRACK')
        # From the menus to a Concept track, listed although they are off, from there to a retail one, and out through
        # the pause menu: the menus have the player's own track again, and its race does not open the viewer by itself.
        menus = (['100 pad attach ps5'] + press(1500, 'start') + launch(1700, .673) + launch(2300, .343) +
                 key(2900, 'Return') + press(3300, 'start') + press(3360, 'dpup') + press(3390, 'dpup') +
                 press(3440, 'a') + press(3500, 'dpleft') + press(3540, 'a') + press(4300, 'a') + key(4900, 'F6'))
        # Over the pause menu, which the race on screen comes back to; then away to another track.
        paused = (race + press(4300, 'start') + key(4400, '`') + ['4440 click .70 .155'] + key(4560, 'Return') +
                  launch(4640, .343))
        with ThreadPoolExecutor(3) as pool:
            title, menus, paused = [pool.submit(play, *run, **more) for run, more in (
                ((title, 1700), {}), ((menus, 5000), {}), ((paused, 5200), {}))]
        self.assertEqual(title.result(), ['track-viewer open race ODESSA KEYS'])
        self.assertEqual(menus.result(), [
            'track-viewer open race KOBE PIER 7', 'track-viewer close', 'track-viewer open race PHENITIA PARK',
            'track-viewer close', "track-viewer open race TALON'S REACH"])
        self.assertEqual(paused.result(), [
            "track-viewer open paused TALON'S REACH", 'track-viewer close', 'track-viewer open race PHENITIA PARK'])

    @unittest.skipUnless(os.environ.get('WIPEOUT_XL_DISC'), 'needs the built game and an NTSC disc')
    def test_paused_viewer(self):
        # Highlight Restart. Each exit should leave that choice untouched
        # until Up and Start explicitly select Continue.
        with tempfile.TemporaryDirectory() as work:
            keys = Path(work) / 'keys'
            shoot.keys(keys, row=0)
            events = keys.read_text().splitlines() + [
                '4340 pad down start', '4344 pad up start', '4400 pad down dpdown', '4404 pad up dpdown',
                '4680 click .95 .03', '4740 pad down dpup', '4744 pad up dpup',
                '4780 pad down start', '4784 pad up start']
            for field, key in [(4440, 'F6'), (4480, 'F6'), (4520, 'F6'), (4560, 'Return'),
                               (4600, 'F6'), (4620, 'Escape'), (4640, 'F6'), (4860, 'F6'), (4900, 'F6')]:
                events.extend([f'{field} down {key}', f'{field+4} up {key}'])
            keys.write_text('\n'.join(sorted(events, key=lambda line: int(line.split()[0]))) + '\n')
            _, _, log = shoot.run(None, work, 4960, every=0, size='960x600', wide=True, scale=1,
                                  row=0, autopilot='0', more={'WIPEOUT_KEYS': str(keys),
                                  'WIPEOUT_DEBUG_UI': '1', 'WIPEOUT_TRACK_EVENTS': '1'})
            visits = [line.split()[2] for line in log.splitlines() if line.startswith('track-viewer open ')]
            self.assertEqual(visits, ['paused'] * 4 + ['race'])
            self.assertEqual(log.count('track-viewer close'), 5)

    @unittest.skipUnless(os.environ.get('WIPEOUT_XL_DISC'), 'needs the built game and an NTSC disc')
    def test_retail_fan(self):
        # Talon's Reach, section 303. Inspect the blades, then isolate them.
        with tempfile.TemporaryDirectory() as work:
            keys = Path(work) / 'keys'
            shown = shoot.keys(keys, row=0)
            events = keys.read_text().splitlines() + [
                f'{shown+50} down F6', f'{shown+54} up F6', '3640 click .385 .32',
                '3700 down O', '3704 up O', '3780 down Space', '3784 up Space',
                '3820 down Home', '3824 up Home', '3850 down Right', '3854 up Right',
                '3880 down Escape', '3884 up Escape', '3930 down Return', '3934 up Return']
            keys.write_text('\n'.join(sorted(events, key=lambda line: int(line.split()[0]))) + '\n')
            _, _, log = shoot.run(None, work, 4000, first=3600, last=3870, every=10, size='960x600',
                                  wide=True, scale=1, row=0, more={'WIPEOUT_KEYS': str(keys),
                                  'WIPEOUT_DEBUG_UI': '1', 'WIPEOUT_TRACK_EVENTS': '1'})
            self.assertIn('track-selection fan  Spin around Z   +263.7 deg/s', log)
            self.assertIn('studio-open fan 41 0', log)
            self.assertIn('track-viewer close', log)

            # Exclude the controls and timeline. Check the rendered blades
            # themselves so a static or backface-culled mesh fails the test.
            self.assertGreater(changes(work, 3600, 3610, (344, 164, 394, 216)), 100)
            preview = (340, 90, 620, 370)
            self.assertGreater(changes(work, 3720, 3730, preview), 1000)
            self.assertEqual(changes(work, 3790, 3810, preview), 0)
            self.assertGreater(changes(work, 3830, 3860, preview), 1000)

    @unittest.skipUnless(os.environ.get('WIPEOUT_XL_DISC'), 'needs the built game and an NTSC disc')
    def test_retail_scenery(self):
        # The traffic camera above the left lane at Talon's Reach section 22.
        # Look down from above it, pick that instance, then play and step its bob.
        with tempfile.TemporaryDirectory() as work:
            keys = Path(work) / 'keys'
            shown = shoot.keys(keys, row=0)
            events = keys.read_text().splitlines() + [
                f'{shown+50} down F6', f'{shown+54} up F6', '3620 click .098 .918',
                '3640 down E', '3654 up E', '3660 down Down', '3668 up Down',
                '3740 click .430 .550', '3790 down O', '3794 up O',
                '3870 down Space', '3874 up Space', '3910 down Home', '3914 up Home',
                '3960 down Right', '3964 up Right',
                # Show this camera, then browse to a different instance with the same name.
                '4000 click .85 .035', '4040 down O', '4044 up O', '4080 click .26 .03',
                '4130 click .28 .458', '4190 click .85 .035',
                '4240 down Home', '4244 up Home', '4280 click .385 .16',
                '4320 down O', '4324 up O', '4440 down Return', '4444 up Return']
            keys.write_text('\n'.join(sorted(events, key=lambda line: int(line.split()[0]))) + '\n')
            _, _, log = shoot.run(None, work, 4500, first=3700, last=4420, every=10, size='960x600',
                                  wide=True, scale=1, row=0, more={'WIPEOUT_KEYS': str(keys),
                                  'WIPEOUT_DEBUG_UI': '1', 'WIPEOUT_TRACK_EVENTS': '1'})
            self.assertEqual(log.count('track-clip camera Hover and track'), 6)
            self.assertIn('track-clip smokef Fast smoke', log)
            self.assertIn('track-clip smokes1 Smoke', log)
            self.assertIn('track-selection camera  Hover and track', log)
            self.assertIn('studio-open camera 21 0', log)
            shown = [line.split() for line in log.splitlines() if line.startswith('track-show ')]
            self.assertEqual([(s[1], s[2], s[4]) for s in shown],
                             [('camera', '-40843', '49267'), ('camera', '-40000', '-47376')])
            self.assertIn('track-selection redb  Billboard', log)
            self.assertIn('studio-open redb 40 2', log)
            self.assertIn('track-viewer close', log)
            self.assertGreater(changes(work, 3710, 3730, (380, 293, 445, 357)), 300)
            preview = (350, 104, 608, 365)
            self.assertGreater(changes(work, 3800, 3820, preview), 1000)
            self.assertEqual(changes(work, 3880, 3900, preview), 0)
            self.assertGreater(changes(work, 3940, 3990, preview), 500)
            # This is a material-only clip, with a fixed mesh and camera.
            self.assertGreater(changes(work, 4340, 4380, preview), 1000)

    @unittest.skipUnless(os.environ.get('WIPEOUT_XL_DISC'), 'needs the built game and an NTSC disc')
    def test_animation_workspace(self):
        # Preview a dormant race event, freeze and step, then pick a live
        # model from the original camera. Neither clip should arm a trigger.
        with tempfile.TemporaryDirectory() as work:
            keys = Path(work) / 'keys'
            shoot.keys(keys)
            events = keys.read_text().splitlines() + [
                '2560 down F6', '2564 up F6', '3900 down O', '3904 up O',
                '3930 down Space', '3934 up Space', '3950 down Home', '3954 up Home',
                '3970 down Right', '3974 up Right', '3990 click .64 .80',
                '4010 down Escape', '4014 up Escape', '4030 click .52 .224',
                '4050 down O', '4054 up O', '4070 down End', '4074 up End',
                '4090 down Return', '4094 up Return']
            keys.write_text('\n'.join(sorted(events, key=lambda line: int(line.split()[0]))) + '\n')
            _, _, log = shoot.run(None, work, 4150, every=0, size='960x600', wide=True, scale=1,
                                  more={'WIPEOUT_KEYS': str(keys), 'WIPEOUT_DEBUG_UI': '1',
                                        'WIPEOUT_TRACK_EVENTS': '1'})
            clips = [line.split()[2:] for line in log.splitlines() if line.startswith('studio-open ')]
            self.assertEqual(clips, [['103', '3'], ['655', '0']])
            held = [float(line.split()[-1]) for line in log.splitlines() if line.startswith('studio-hold ')]
            self.assertTrue(held and 0 < held[0] < 103)
            self.assertGreaterEqual(held.count(held[0]), 5)
            self.assertIn(0, held)
            self.assertIn(1, held)
            self.assertTrue(any(55 <= frame <= 75 for frame in held))
            self.assertEqual(held[-1], 655)
            self.assertNotIn('track-event ', log)

    @unittest.skipUnless(os.environ.get('WIPEOUT_XL_DISC'), 'needs the built game and an NTSC disc')
    def test_tibanna_sky_caps(self):
        # Frame a near-level view. The shared bottom vertex is offscreen,
        # but the sky still fills the window, including after a pan and reset.
        with tempfile.TemporaryDirectory() as work:
            keys = Path(work) / 'keys'
            shown = shoot.keys(keys, row=5, track=4)
            events = keys.read_text().splitlines() + [
                f'{shown+50} down F6', f'{shown+54} up F6',
                '4080 down F', '4084 up F', '4120 click .25 .16',
                '4170 down O', '4174 up O', '4240 down W', '4290 up W',
                '4330 down F', '4334 up F']
            keys.write_text('\n'.join(sorted(events, key=lambda line: int(line.split()[0]))) + '\n')
            _, pics, log = shoot.run(None, work, 4380, first=4200, every=20, size='960x600',
                                    wide=True, scale=1, row=5, index=4, more={'WIPEOUT_KEYS': str(keys),
                                    'WIPEOUT_DEBUG_UI': '1', 'WIPEOUT_TRACK_EVENTS': '1'})
            self.assertIn('studio-open sky 0 0', log)
            self.assertGreater(changes(work, 4200, 4280, (0,70,960,530)), 10000)
            for picture in pics:
                with screen(picture) as image:
                    sky = np.asarray(image.crop((0,70,960,530)), dtype=int)
                    slate = np.max(abs(sky - [36,40,48]), axis=2) < 6
                    self.assertFalse(slate.any(), picture)

    @unittest.skipUnless(os.environ.get('WIPEOUT_XL_DISC'), 'needs the built game and an NTSC disc')
    def test_free_camera_pick(self):
        # The first of three overlapping rotating collars in Karman's opening view.
        with tempfile.TemporaryDirectory() as work:
            keys = Path(work) / 'keys'
            shoot.keys(keys)
            events = keys.read_text().splitlines() + [
                '2560 down F6', '2564 up F6', '3900 click .52 .224',
                '3960 click .5 .5', '4000 click .25 .2', '4020 down O', '4024 up O',
                '4040 down D', '4070 up D', '4080 down Return', '4084 up Return']
            keys.write_text('\n'.join(sorted(events, key=lambda line: int(line.split()[0]))) + '\n')
            _, _, log = shoot.run(None, work, 4100, every=0, size='960x600', wide=True, scale=1,
                                  more={'WIPEOUT_KEYS': str(keys), 'WIPEOUT_DEBUG_UI': '1',
                                        'WIPEOUT_FAR_VIEW': '0', 'WIPEOUT_FADE': '6000,8000',
                                        'WIPEOUT_TRACK_EVENTS': '1'})
            picks = [line for line in log.splitlines() if line.startswith('track-selection ')]
            self.assertEqual(len(picks), 3, picks)
            self.assertIn('Spin around Z   -16.5 deg/s', picks[0])
            self.assertIn('Road', picks[1])
            self.assertIn('sky', picks[2])
            self.assertIn('studio-open sky 0 0', log)

    @unittest.skipUnless(os.environ.get('WIPEOUT_XL_DISC'), 'needs the built game and an NTSC disc')
    def test_persistent_inspector(self):
        # Select the collar, hide the sky, dismiss the popup and use the
        # navigator. The isolated clip must still belong to the collar.
        with tempfile.TemporaryDirectory() as work:
            keys = Path(work) / 'keys'
            shoot.keys(keys)
            events = keys.read_text().splitlines() + [
                '2560 down F6', '2564 up F6', '3900 click .52 .224',
                '3920 click .564 .035', '3940 click .60 .179',
                '3960 down Escape', '3964 up Escape', '3980 click .8642 .2522',
                '4000 down O', '4004 up O', '4020 down Escape', '4024 up Escape',
                '4040 click .35 .83', '4060 click .8 .565', '4080 click .25 .2']
            keys.write_text('\n'.join(sorted(events, key=lambda line: int(line.split()[0]))) + '\n')
            _, _, log = shoot.run(None, work, 4110, every=0, size='960x600', wide=True, scale=1,
                                  more={'WIPEOUT_KEYS': str(keys), 'WIPEOUT_DEBUG_UI': '1',
                                        'WIPEOUT_TRACK_EVENTS': '1'})
            picks = [line for line in log.splitlines() if line.startswith('track-selection ')]
            # The map jumps to a weapon pad. The Opening view button then
            # returns to a patch of sky, which is still hidden and unpickable.
            self.assertEqual(len(picks), 2, picks)
            self.assertIn('Spin around Z', picks[0])
            self.assertIn('studio-open ' + picks[0].split()[1] + ' 655 0', log)
            self.assertIn('Weapon pad', picks[1])

    @unittest.skipUnless(os.environ.get('WIPEOUT_XL_DISC'), 'needs the built game and an NTSC disc')
    def test_track_run(self):
        with tempfile.TemporaryDirectory() as work:
            keys = Path(work) / 'keys'
            shown = shoot.keys(keys, row=5, track=0)
            events = keys.read_text().splitlines() + [
                f'{shown+50} down F6', f'{shown+54} up F6',
                '3920 down R', '3924 up R', '4010 click .925 .49', '4090 click .3145 .92',
                '4150 down Space', '4154 up Space', '4230 down Space', '4234 up Space',
                '4390 down P', '4394 up P', '4470 click .5 .49',
                '4560 down P', '4564 up P', '4610 down W', '4640 up W']
            keys.write_text('\n'.join(sorted(events, key=lambda line: int(line.split()[0]))) + '\n')
            _, _, log = shoot.run(None, work, 4700, first=3900, every=20, size='960x600',
                                  wide=True, scale=1, row=5, index=0, more={'WIPEOUT_KEYS': str(keys),
                                  'WIPEOUT_DEBUG_UI': '1', 'WIPEOUT_TRACK_EVENTS': '1'})
            run = [line.split() for line in log.splitlines() if line.startswith('track-run ')]
            self.assertEqual(run[0][1:4], ['1', '0', '0.0'])
            self.assertEqual(run[-1][2], '2')  # the fork, after the pit lane
            self.assertNotEqual(run[0][-1], run[-1][-1])
            self.assertTrue(any(float(b[3])-float(a[3]) > 100000 for a,b in zip(run,run[1:])))
            road = (10,300,420,510)
            self.assertGreater(changes(work, 3940, 3980, road), 10000)
            self.assertEqual(changes(work, 4160, 4220, road), 0)
            self.assertGreater(changes(work, 4240, 4280, road), 10000)
            self.assertIn('pixel-selection track face', log)
            self.assertGreater(changes(work, 4480, 4520, road), 10000)
            self.assertGreater(changes(work, 4480, 4520, (495,305,660,470)), 1000)
            # The camera is stationary after releasing W in free flight.
            self.assertEqual(changes(work, 4660, 4680, road), 0)

    @unittest.skipUnless(os.environ.get('WIPEOUT_XL_DISC'), 'needs the built game and an NTSC disc')
    def test_run_routes(self):
        # Karman Line: choose the pit lane on the map before the run, the other
        # way through the fork during it, then the main track with its button.
        with tempfile.TemporaryDirectory() as work:
            keys = Path(work) / 'keys'
            shown = shoot.keys(keys, row=5, track=0)
            events = keys.read_text().splitlines() + [
                f'{shown+50} down F6', f'{shown+54} up F6', '3900 click .8332 .2423',
                '3960 down R', '3964 up R', '4060 click .8798 .1417', '4160 click .77 .49']
            keys.write_text('\n'.join(sorted(events, key=lambda line: int(line.split()[0]))) + '\n')
            _, _, log = shoot.run(None, work, 4260, every=0, size='960x600', wide=True, scale=1, row=5, index=0,
                                  more={'WIPEOUT_KEYS': str(keys), 'WIPEOUT_DEBUG_UI': '1',
                                        'WIPEOUT_TRACK_EVENTS': '1'})
            run = [line.split() for line in log.splitlines() if line.startswith('track-run ')]
            routes = []
            for r in run:
                if not routes or routes[-1] != r[2]:
                    routes.append(r[2])
            self.assertEqual(routes, ['1', '3', '2'])
            self.assertEqual(len({r[4] for r in run}), 3)
            # Changing the way ahead leaves the camera where it was.
            steps = [float(b[3]) - float(a[3]) for a, b in zip(run, run[1:])]
            self.assertTrue(all(0 <= s < 1000 for s in steps), max(steps))

    @unittest.skipUnless(os.environ.get('WIPEOUT_XL_DISC'), 'needs the built game and an NTSC disc')
    def test_rescue_droid_and_map_marks(self):
        # Talon's Reach: open the rescue droid's patrol, find it on the track
        # and click it there. Then start a run, pause it and jump to the
        # checkpoint and the start line.
        with tempfile.TemporaryDirectory() as work:
            keys = Path(work) / 'keys'
            shown = shoot.keys(keys, row=0)
            events = keys.read_text().splitlines() + [
                f'{shown+50} down F6', f'{shown+54} up F6', '3640 down Space', '3644 up Space',
                '3660 down O', '3664 up O', '3700 click .217 .03', '3730 click .3 .105', '3740 wheel -100',
                '3790 click .25 .7267', '3850 click .86 .033', '3900 click .955 .63', '3940 click .38 .53',
                '3980 down R', '3984 up R', '4000 down Space', '4004 up Space',
                '4020 click .9125 .3', '4080 click .826 .2517']
            keys.write_text('\n'.join(sorted(events, key=lambda line: int(line.split()[0]))) + '\n')
            _, _, log = shoot.run(None, work, 4140, first=4000, every=40, size='960x600', wide=True, scale=1,
                                  row=0, more={'WIPEOUT_KEYS': str(keys), 'WIPEOUT_DEBUG_UI': '1',
                                               'WIPEOUT_TRACK_EVENTS': '1'})
            self.assertIn('studio-open Rescue droid 278 0', log)
            self.assertIn('track-show Rescue droid', log)
            self.assertIn('track-selection Rescue droid  Patrol', log)
            run = [line.split() for line in log.splitlines() if line.startswith('track-run ')]
            stops = []
            # Starting the run resumes the frozen scene.
            self.assertTrue(0 < float(run[5][3]) < 10000, run[:6])
            for a, r in zip(run, run[1:]):
                share = round(float(r[3]) / float(r[4]), 2)
                if a[3] == r[3] and (not stops or stops[-1] != share):
                    stops.append(share)
            self.assertEqual(len(stops), 3, stops)
            self.assertLess(stops[0], .03)
            self.assertEqual(stops[2], 0)
            self.assertTrue(.3 < stops[1] < .6, stops)
            with screen(Path(work) / '004120.png') as image:
                mark = np.asarray(image.crop((866, 172, 886, 188)).convert('RGB'), dtype=int)
                self.assertGreater(np.count_nonzero(mark[:, :, 1] > mark[:, :, 0] + 100), 10)

    @unittest.skipUnless(os.environ.get('WIPEOUT_XL_DISC'), 'needs the built game and an NTSC disc')
    def test_valparaiso_sprites(self):
        with tempfile.TemporaryDirectory() as work:
            keys = Path(work) / 'keys'
            shown = shoot.keys(keys, row=1, track=0)
            events = keys.read_text().splitlines() + [
                f'{shown+50} down F6', f'{shown+54} up F6',
                '4680 click .05 .03', '4750 down Escape', '4754 up Escape',
                '4900 down Space', '4904 up Space', '4940 click .655 .183',
                '4990 down O', '4994 up O', '5020 down P', '5024 up P',
                '5050 click .5 .42', '5110 down Escape', '5114 up Escape',
                '5140 down Escape', '5144 up Escape', '5170 down P', '5174 up P',
                '5200 click .321 .238', '5260 down P', '5264 up P',
                '5280 click .321 .238', '5310 down O', '5314 up O',
                '5360 middle down .5 .5', '5370 middle move .6 .5', '5380 middle up .6 .5',
                '5440 click .85 .03', '5520 down Space', '5524 up Space']
            keys.write_text('\n'.join(sorted(events, key=lambda line: int(line.split()[0]))) + '\n')
            _, _, log = shoot.run(None, work, 5600, first=4600, every=20, size='960x600',
                                  wide=True, scale=1, row=1, index=0, more={'WIPEOUT_KEYS': str(keys),
                                  'WIPEOUT_DEBUG_UI': '1', 'WIPEOUT_TRACK_EVENTS': '1'})
            self.assertIn('track-selection Bird 05  Wing cycle', log)
            self.assertIn('studio-open Bird 05 16 16', log)
            self.assertIn('pixel-selection far object Bird 05', log)
            self.assertIn('pixel-selection sprite grid110 #1', log)
            self.assertIn('track-selection grid110 #1', log)
            self.assertIn('track-show grid110', log)
            # The flock stays frozen while its isolated clip plays under the lens.
            self.assertGreater(changes(work, 4720, 4780, (15,45,245,210)), 3000)
            # Sample inside the selection brackets, which appear at field 4940.
            self.assertEqual(changes(work, 4920, 4980, (610,92,645,128)), 0)
            self.assertEqual(changes(work, 4920, 5160, (610,92,645,128)), 0)
            self.assertEqual(changes(work, 5480, 5500, (280,50,710,485)), 0)
            self.assertGreater(changes(work, 5500, 5580, (280,50,710,485)), 100)
            self.assertGreater(changes(work, 5080, 5100, (400,155,558,250)), 100)
            self.assertGreater(changes(work, 5340, 5420, (370,140,680,460)), 5000)
            with screen(Path(work) / '005500.png') as image:
                centre = np.asarray(image.crop((310, 180, 440, 410)), dtype=int)
                self.assertGreater(np.count_nonzero(centre[:,:,1] > centre[:,:,0] + 15), 2000)

    @unittest.skipUnless(os.environ.get('WIPEOUT_XL_DISC'), 'needs the built game and an NTSC disc')
    def test_dressed_courses(self):
        # Each dress names every face of the disc's road once, inside its own
        # section, with the two left walls ahead of the road.
        parts = disc.unused()
        road = disc.DiscRoad(parts, _terminal.START)
        self.assertEqual([i for i, s in enumerate(road.sections) if s.flags & JUMP], [_terminal.DROP, _terminal.LEAP])
        folder = Path(__file__).resolve().parent / 'unreleased'
        for name, course in zip(build.UNRELEASED, _terminal.COURSES):
            self.assertFalse((folder.parents[2] / 'assets/tracks' / (name + '.trk')).exists())
            data = (folder / (name + '.trk')).read_bytes()
            self.assertEqual(data[:4], b'XLD1')
            body = zlib.decompress(data[12:])
            sizes, at, held = struct.unpack_from('<15I', body), 60, []
            for size in sizes:
                held.append(body[at:at+size])
                at += (size + 3) & ~3
            self.assertEqual(held[0][:32].rstrip(b'\0').decode(), course[0])
            self.assertEqual(held[1], road.stamp)
            dress = list(struct.iter_unpack('<H5Bx', held[2]))
            self.assertEqual(sorted(d[0] for d in dress), list(range(len(parts['track.trf']) // 20)))
            self.assertEqual(len(held[3]), 2 * road.main)
            gates = [g for g, _ in struct.iter_unpack('<hi', held[12])][:3]
            self.assertEqual(gates, [_terminal.START, *_terminal.GATES])
            repairs = 0
            for i, sec in enumerate(road.sections):
                first, count = struct.unpack_from('>2h', parts['track.trs'], i*156 + 142)
                own = dress[first:first+count]
                self.assertTrue(all(first <= d[0] < first+count for d in own))
                self.assertEqual([k for k, d in enumerate(own) if d[2] & TRACK_BASE], [2, 3])
                self.assertEqual([d[0] for d in own[2:4]], [f.index for f in sec.road])
                repairs += bool(own[2][2] & PIT_LANE)
            self.assertGreater(repairs, 0)

    @unittest.skipUnless(os.environ.get('WIPEOUT_XL_DISC'), 'needs the built game and an NTSC disc')
    def test_dressed_crossings(self):
        # Both gaps are crossed in the air and the lap is completed without a rescue.
        source = Path(__file__).resolve().parent / 'unreleased/mojave.trk'
        events = []
        rows = drive.race(str(source), bot=drive.DRIVERS['good'], events=events)
        stats = drive.summary(rows)
        self.assertTrue(stats['laps'])
        self.assertEqual(stats['rescues'], [])
        self.assertEqual(stats['sections'], _terminal.COUNT)
        for lip in (_terminal.DROP, _terminal.LEAP):
            air = [r for r in rows if r['lap'] == 1 and r['section'] in (lip, lip+1) and r['attr'] & 0x10]
            self.assertGreater(len(air), 20)
        self.assertIn('Chase1', [e['model'] for e in events])

    @unittest.skipUnless(os.environ.get('WIPEOUT_XL_DISC'), 'needs the built game and an NTSC disc')
    def test_free_camera_pan(self):
        # Dragging the frozen view with the middle button moves the camera. A drag
        # begun over the inspector does nothing, and neither selects.
        with tempfile.TemporaryDirectory() as work:
            keys = Path(work) / 'keys'
            shown = shoot.keys(keys, row=0)
            events = keys.read_text().splitlines() + [
                f'{shown+50} down F6', f'{shown+54} up F6', '3600 down Space', '3604 up Space',
                '3640 middle down .4 .7', '3660 middle move .5 .6', '3680 middle up .5 .6',
                '3720 middle move .85 .5', '3740 middle down .85 .5', '3760 middle move .6 .6', '3780 middle up .6 .6']
            keys.write_text('\n'.join(sorted(events, key=lambda line: int(line.split()[0]))) + '\n')
            _, _, log = shoot.run(None, work, 3820, first=3620, every=20, size='960x600', wide=True, scale=1, row=0,
                                  more={'WIPEOUT_KEYS': str(keys), 'WIPEOUT_DEBUG_UI': '1', 'WIPEOUT_TRACK_EVENTS': '1'})
            pans = [line.split() for line in log.splitlines() if line.startswith('track-pan ')]
            self.assertEqual(len(pans), 1, pans)
            self.assertTrue(1000 <= float(pans[0][1]) <= 80000)
            self.assertNotIn('track-selection ', log)
            view = (0, 60, 680, 500)
            self.assertGreater(changes(work, 3620, 3700, view), 20000)
            self.assertEqual(changes(work, 3700, 3800, view), 0)

    @unittest.skipUnless(os.environ.get('WIPEOUT_XL_DISC'), 'needs the built game and an NTSC disc')
    def test_installed_course(self):
        with tempfile.TemporaryDirectory() as work:
            root = Path(work)
            track = starter.make()
            source = root / '01 course.TRK'
            write(source, track)
            (root / '00 damaged.trk').write_bytes(source.read_bytes()[:200])
            (root / '02 duplicate.trk').write_bytes(source.read_bytes())
            (root / 'ignored.py').write_text("raise AssertionError('never run Python when scanning')")
            env = {'WIPEOUT_TRACK_DIR': work, 'WIPEOUT_TRACK_FILE': ''}
            # With no opt-in, skip the directory and the entire guest model list.
            _, _, log = shoot.run(None, work, 0, menu=True, row=0,
                                  more={**env, 'WIPEOUT_ORIGINAL': '', 'WIPEOUT_64': ''})
            self.assertNotIn('origtrk.prm', log)
            self.assertNotIn('newtrk.prm', log)
            for name in ('00 damaged.trk', '01 course.TRK', '02 duplicate.trk'):
                self.assertNotIn(name, log)
            _, _, log = shoot.run(None, work, 0, menu=True, index=5, more=env)
            self.assertIn('newtrk.prm', log)
            self.assertIn('00 damaged.trk: invalid XLT1', log)
            self.assertIn('01 course.TRK: loaded BREAKWATER', log)
            self.assertIn('02 duplicate.trk: duplicate model id breakwater', log)
            rows = drive.race(None, index=5, bot=drive.DRIVERS['good'], more=env)
            self.assertTrue(drive.summary(rows)['laps'])
            # Verify the sixth selection against its geometry, including the
            # grid behind section zero. A fallback to a bundled race fails.
            self.assertEqual(max(r['section'] for r in rows) + 1, len(track.road.sections))
            _, _, log = shoot.run(str(source), work, 0, menu=True,
                                  more={'WIPEOUT_TRACK_DIR': work, 'WIPEOUT_CONCEPT_TRACKS': '0'})
            self.assertIn('01 course.TRK: loaded BREAKWATER', log)
            self.assertNotIn('02 duplicate.trk', log)


if __name__ == '__main__':
    unittest.main()
