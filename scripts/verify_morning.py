"""Ride from Zhiyuan dorm to the canteen, checking the approach and tyre support."""
import argparse
import json
import math
from pathlib import Path

from compare_frames import motion, run
from render_samples import capture
from runtime_content import ROOT


def write_controls(path):
    with path.open("x", encoding="utf8") as output:
        for i in range(1250):
            turn = round(-.77 * max(0, min(1, (i-817)/32, (1040-i)/32)), 5)
            row = dict(tick=i, tMs=i*1000/120, gas=i<940, gasPressure=int(i<940),
                       brake=i>=940, brakePressure=int(i>=940), digitalBrake=i>=940,
                       steering=turn, left=turn<0, right=False, sprint=False, brakePress=max(0, i-940))
            print(json.dumps(row, separators=(',', ':')), file=output)


def ride(build, out, reference, exact):
    out.mkdir(parents=True, exist_ok=False)
    controls = out/'ride.jsonl'
    write_controls(controls)
    samples = (10, 250, 420, 570, 680, 740, 800, 860, 920, 980, 1040, 1100, 1200)
    # Consecutive frames at the shade boundary, plus a second view without dressing.
    for name, camera, flags, ticks in [
        ('approach', 'third', ['--place-dressing'], tuple(sorted(set(samples) | set(range(770, 802, 2))))),
        ('first', 'first', [], (420, 680, 800, 920, 1100, 1200)),
    ]:
        folder = out/name
        capture(build, folder, 'whut', ['--headless', '--script-start=-852,79.37,0.17', *flags],
                '07:45', ticks=ticks, inputs=controls, camera=camera)
        rows = [json.loads(line) for line in (folder/'motion.jsonl').read_text().splitlines()]
        if [row['tick'] for row in rows] != list(range(2, ticks[-1]+1, 2)):
            raise ValueError(f'Incomplete morning ride in {folder}')
        x, _, z = rows[-1]['position']
        if not (math.hypot(x+774, z-85) < 2.5 and abs(rows[-1]['speed']) < .1):
            raise ValueError(f'Missed the canteen stop in {folder}')
        contacts = [row['terrainContact'] for row in rows]
        both = sum(c['front'] and c['rear'] for c in contacts)
        gaps = [abs(c[k]) for c in contacts for k in ('frontGap', 'rearGap')]
        # There is a small step off the road. Suspension can unload with both
        # tyres in contact. Compare the full contact trace to the reference.
        unloaded = [row['tick'] for row in rows if not row['terrainContact']['groundedSupport']]
        if not all(map(math.isfinite, gaps)) or both != len(rows):
            raise ValueError(f'Missing wheel contact in {folder}')
        print(name, 'stop', round(x, 3), round(z, 3), 'both wheels', both,
              'max gap', max(gaps), 'unloaded ticks', unloaded)
    if reference:
        traces = motion(reference, out)
        images = run(reference, out)
        (out/'comparison.json').write_text(json.dumps(dict(motion=traces, images=images), indent=2))
        if any(row['changed'] for row in traces) or (exact and any(row['max'] for row in images)):
            raise ValueError('Morning ride differs from reference')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build', type=Path, default=Path('build'))
    parser.add_argument('--out', type=Path, required=True)
    parser.add_argument('--reference', type=Path)
    parser.add_argument('--exact', action='store_true')
    args = parser.parse_args()
    if args.exact and not args.reference:
        parser.error('--exact requires --reference')
    ride(args.build, ROOT/args.out, ROOT/args.reference if args.reference else None, args.exact)
