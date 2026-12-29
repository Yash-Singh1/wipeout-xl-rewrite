"""Test a built track in the game and translate its control log back to design coordinates."""
import json
from concurrent.futures import ThreadPoolExecutor

import drive
from kit.layout import PIT_LANE

# One repeatable test driver across courses and branches. A shorter look-ahead
# keeps the pilot from cutting through the divider at a narrow pit entrance.
DRIVER = '1.15,4,0,450,900'


def branches(road):
    numbers = {id(sec): n for n, sec in zip(road.numbers, road.sections)}
    lanes = {}
    for lane in road.lanes:
        path = [numbers[id(s)] for s in lane['sections']]
        name = ('pit' if lane['red'] else 'fork') + '-' + str(path[0])
        lanes[name] = path
    return lanes


def strips(road):
    """Contiguous runs of left-hand recharge faces on the main road."""
    runs = []
    for n, sec in zip(road.numbers, road.sections[:road.main]):
        if sec.marks[0] & PIT_LANE:
            if not runs or n != runs[-1][-1] + 1:
                runs.append([])
            runs[-1].append(n)
    return {'strip-%d' % run[0]: run for run in runs}


def describe(road, lanes, requested, rows):
    # Use one complete lap. A later success must not hide a missed turn on lap one.
    end = next((i for i, r in enumerate(rows) if r['lap'] >= 2), len(rows))
    lap = [r for r in rows[:end] if r['lap'] == 1]
    if not lap:
        return dict(requested=requested, passed=False, error='No timed lap started')
    stats = drive.summary(rows[:end + 1])
    sections = dict(zip(road.numbers, road.sections))

    def location(n):
        return dict(section=n, place=round(sections[n].place, 3))

    visited = {r['section'] for r in lap}
    taken = [name for name, path in lanes.items() if path[len(path) // 2] in visited]
    # Includes a painted shoulder on the main road. LSIDE in the ship attributes
    # picks which half of the base the pilot crossed.
    strip = strips(road).get(requested)
    repair = sum(bool(sections[r['section']].marks[0 if r['attr'] & 0x20 else 1] & PIT_LANE) for r in lap
                 if strip is None or r['section'] in strip)
    drops = [dict(**location(b['section']), lost=a['speed'] - b['speed'])
             for a, b in zip(lap, lap[1:]) if a['speed'] - b['speed'] > 45 and not b['attr'] & 0x400]
    worst = sorted(drops, key=lambda d: -d['lost'])[:5]
    completed = bool(stats['laps'])
    expected = [requested] if requested in lanes else []
    needs_repair = strip is not None or requested.startswith('pit-')
    return dict(requested=requested, observed_branches=taken, completed=completed,
                passed=completed and taken == expected and not stats['rescues'] and (not needs_repair or repair > 0),
                seconds=round(stats['laps'][0], 2) if completed else None,
                minimum_clock=round(stats['clock'], 2), repair_frames=repair,
                rescues=[location(n) for n in stats['rescues']], drops=len(drops), largest_drops=worst)


def run(track, path, frames):
    lanes = branches(track.road)
    shoulders = strips(track.road)

    def test(name):
        target = lanes[name][0] if name in lanes else -1
        bot = DRIVER.split(',')
        bot[2] = '1' if name in lanes else '0'
        sheet = path.with_name(path.stem + '-' + name + '.jpg')
        strip = shoulders.get(name)
        aim = '%d,%d' % (strip[0], strip[-1]) if strip else ''
        events = []
        rows = drive.race(str(path), events=events, bot=','.join(bot), frames=frames, sheet=sheet,
                          more={'WIPEOUT_BOT_BRANCH': str(target), 'WIPEOUT_BOT_STRIP': aim})
        result = describe(track.road, lanes, name, rows)
        result['events'] = [e for e in events if e['lap'] == 1]
        return dict(**result, sheet=sheet.name)

    with ThreadPoolExecutor(2) as pool:
        results = list(pool.map(test, ['main', *lanes, *shoulders]))
    report = path.with_suffix('.json')
    report.write_text(json.dumps(dict(track=track.name, model=track.model_name, driver=DRIVER, routes=results), indent=2) + '\n')
    for r in results:
        print('  %s %s' % (r['requested'], 'PASS' if r['passed'] else 'CHECK'), r.get('error') or
              '%.2fs, branches %s, %d repair frames, %d rescues, %d sudden speed drops' % (
                  r['seconds'] or 0, r['observed_branches'], r['repair_frames'], len(r['rescues']), r['drops']))
    print(report, flush=True)
    return all(r['passed'] for r in results)
