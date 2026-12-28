"""Pulse the brakes by a surveyed pool for an entire rain front, including drainage."""
import argparse
import json
import math
from pathlib import Path

from compare_frames import motion, run
from render_samples import capture
from runtime_content import ROOT
from verify_rain import approach


SECONDS = (1, 30, 47, 62, 77, 85, 99, 108, 117, 124, 125, 126, 127, 132, 136)
TICKS = tuple(t * 120 for t in SECONDS)


def ride(build, out):
    index, start = approach('bloomsbury')
    x, z, angle = map(float, start.split('=')[1].split(','))
    x, z = x + 28 * math.cos(angle), z + 28 * math.sin(angle)
    path = out/'hold.jsonl'
    with path.open('x', encoding='utf8') as stream:
        for tick in range(TICKS[-1]):
            # Holding from rest would request reverse. Release briefly at 8 Hz.
            brake = tick % 15 != 14
            print(json.dumps(dict(tick=tick, tMs=tick*1000/120, gas=False, gasPressure=0,
                                  brake=brake, brakePressure=int(brake), digitalBrake=brake,
                                  steering=0, left=False, right=False, sprint=False, brakePress=tick//15+1)),
                  file=stream)
    capture(build, out/'front', 'bloomsbury',
            ['--headless', '--sky-lighting', '--surface-response', '--trace-puddles',
             f'--script-start={x},{z},{angle}'], '20:15', 'changing', TICKS, path, size=(640, 360))
    return index


def check(folder, index):
    samples = []
    count = 0
    with (folder/'puddle_trace.jsonl').open(encoding='utf8') as stream:
        for count, line in enumerate(stream, 1):
            row = json.loads(line)
            if row['tick'] != count or row['skyMode'] != 'changing':
                raise ValueError(f'Unexpected tick or weather at {count}')
            if (row['nearestPuddle'] != index or abs(row['nearestDist']-8) > .1
                    or not row['grounded'] or not row['paved'] or abs(row['speed']) > .05
                    or row['sprayCount'] or row['splashEvent']):
                raise ValueError(f'Lost stationary control at {count}: {row}')
            if count in TICKS:
                samples.append((count//120, row['rain'], row['wetness'], row['weatherWetness']))
    if count != TICKS[-1]:
        raise ValueError(f'Incomplete rain front, got {count} ticks')
    if samples[0][2] != 0 or samples[2][1] < .99 or samples[3][2] < .99:
        raise ValueError('Missing dry start or rain peak')
    tail = samples[4:]
    if (any(rain > .0001 for _, rain, _, _ in tail) or tail[0][2] < .95 or tail[-1][2] != 0
            or not all(a[2] > b[2] and a[3] > b[3] for a, b in zip(tail, tail[1:]))):
        raise ValueError(f'Expected progressive drainage after rain stopped, got {tail}')
    return dict(puddle=index, ticks=count, samples=samples)


def compare_front(reference, out):
    before, after = reference/'front', out/'front'
    if (before/'puddle_trace.jsonl').read_bytes() != (after/'puddle_trace.jsonl').read_bytes():
        raise ValueError('Rain or stationary ride changed')
    movements = motion(before, after)
    if any(row['changed'] or row['frames'] != TICKS[-1]//2 for row in movements):
        raise ValueError('Incomplete or changed motion')
    frames = run(before, after)
    changes = {int(Path(row['name']).stem.split('tick')[-1]): row['pixels'] for row in frames}
    if (set(changes) != set(TICKS) or any(changes[t*120] for t in (1, 30, 62, 77, 127, 132, 136))
            or not changes[108*120] or not changes[126*120]):
        raise ValueError(f'Expected changed draining pools and unchanged full or dry road, got {changes}')
    return dict(frames=frames, motion=movements)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build', type=Path, default=Path('build'))
    parser.add_argument('--out', type=Path, required=True)
    parser.add_argument('--reference', type=Path, help='Earlier build without pool retreat and glint fade')
    parser.add_argument('--analyze-only', action='store_true')
    args = parser.parse_args()
    dest = ROOT/args.out
    if args.analyze_only:
        index, _ = approach('bloomsbury')
    else:
        dest.mkdir(parents=True, exist_ok=False)
        index = ride(args.build, dest)
    report = check(dest/'front', index)
    print(report)
    if args.reference:
        report['comparison'] = compare_front(ROOT/args.reference, dest)
    (dest/'report.json').write_text(json.dumps(report, indent=2), encoding='utf8')
