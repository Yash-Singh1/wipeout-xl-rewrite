"""Run with python3 -B tools/tracks/test_tracks.py. Set WIPEOUT_XL_DISC for game tests."""
import os
from pathlib import Path
import runpy
import struct
import tempfile
import unittest
import wave

import numpy as np

import build
import drive
from designs import karman
from kit import Model, Motion, clearance, write
from kit.files import opening_view, validate
import review
import shoot
import starter


class TrackTests(unittest.TestCase):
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
                '3920 click .594 .035', '3940 click .63 .159',
                '3960 down Escape', '3964 up Escape', '3980 click .87 .26',
                '4000 down O', '4004 up O', '4020 down Escape', '4024 up Escape',
                '4040 click .5 .72', '4060 click .8 .52', '4080 click .25 .2']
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
            _, _, log = shoot.run(None, work, 0, menu=True, index=5, more=env)
            self.assertIn('00 damaged.trk: invalid XLT1', log)
            self.assertIn('01 course.TRK: loaded BREAKWATER', log)
            self.assertIn('02 duplicate.trk: duplicate model id breakwater', log)
            rows = drive.race(None, index=5, bot=drive.DRIVERS['good'], more=env)
            self.assertTrue(drive.summary(rows)['laps'])
            # Verify the sixth selection against its geometry, including the
            # grid behind section zero. A fallback to a bundled race fails.
            self.assertEqual(max(r['section'] for r in rows) + 1, len(track.road.sections))
            _, _, log = shoot.run(str(source), work, 0, menu=True, more={'WIPEOUT_TRACK_DIR': work})
            self.assertIn('01 course.TRK: loaded BREAKWATER', log)
            self.assertNotIn('02 duplicate.trk', log)


if __name__ == '__main__':
    unittest.main()
