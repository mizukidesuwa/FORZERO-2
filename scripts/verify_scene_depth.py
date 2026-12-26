"""Ride past the WHUT facade and check both window visibility and temporal stability."""
import argparse
from datetime import datetime
import json
import math
from pathlib import Path
from statistics import mean
from PIL import Image
from render_samples import capture
from runtime_content import ROOT
from storage_policy import active_lock


# Route preview index, first simulation tick. Only the leftmost four windows
# remain visible between the trees at the most distant camera position.
CASES = dict(far=(89, 520), parked=(149, 120), bend=(144, 390), first=(144, 390),
             turn=(144, 400), approach=(144, 1120), close=(144, 1340))


def pixel(camera, column):
    # Top row of the 41 x 13 facade on the registered WHUT map. Reproject
    # each centre with the captured camera so movement doesn't sample the jamb.
    u = (column + .5) / 41
    point = (-1194.33228 + 119.83704*u, 45.97077, 655.29248 + 31.87921*u)
    delta = [p-e for p, e in zip(point, camera['eye'])]

    def dot(axis):
        return sum(a*b for a, b in zip(delta, camera[axis]))

    z = -dot('back')
    return (camera['width'] * .5 * (1 + dot('right') / z / camera['tanHalfX']) - .5,
            camera['height'] * .5 * (1 - dot('up') / z / camera['tanHalfY']) - .5)


def sample(image, x, y):
    i, j = math.floor(x), math.floor(y)
    if not (0 <= i < image.width-1 and 0 <= j < image.height-1):
        raise ValueError("Facade outside the capture")
    light = 0.
    for u, a in ((i, 1-x+i), (i+1, x-i)):
        for v, b in ((j, 1-y+j), (j+1, y-j)):
            red, green, blue = image.getpixel((u, v))[:3]
            light += a*b * (.2126*red + .7152*green + .0722*blue)
    return light


def measure(folder, case, ticks):
    log = (folder/'capture.log').read_text(encoding='utf8')
    if 'app exited cleanly:' not in log or 'skippedFrames=0' not in log:
        raise ValueError(f'Incomplete run in {folder}')
    columns = range(4) if case == 'far' else range(4, 16)
    values, weakest = [], []
    for i, tick in enumerate(ticks, 1):
        path = folder/f'frame-{i:02d}-tick{tick}.bmp'
        record = json.loads(path.with_suffix('.lighting.json').read_bytes())
        camera = record['camera']
        if record['revision'] != 'whut-1' or camera['near'] != (.2 if case == 'first' else .56):
            raise ValueError(f'Check facade and camera for {path}')
        with Image.open(path) as frame:
            panes = [sample(frame, *pixel(camera, col)) for col in columns]
            contrasts = [sample(frame, *pixel(camera, col+.5))-pane
                         for col, pane in zip(columns, panes)]
        values.append(mean(panes))
        weakest.append(min(contrasts))
    peak = max(abs(x-y) for x, y in zip(values, values[1:]))
    # A blank wall or empty sky could also be stable. Check every pane against
    # its adjacent mullion. Close views include shading inside the windows.
    ok = min(weakest) > 15 and peak < (6 if case in ('close', 'approach') else 2)
    print(f'{case}  frames={len(ticks)}  peakDeltaY={peak:.3f}  minContrast={min(weakest):.2f}  ok={ok}')
    return dict(ticks=ticks, luma=values, minPaneContrast=weakest, peakDeltaY=peak, passed=ok)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build', type=Path, default=Path('build'))
    parser.add_argument('--low-power', action='store_true')
    parser.add_argument('--cases', nargs='+', choices=CASES, default=list(CASES))
    args = parser.parse_args()
    if len(set(args.cases)) != len(args.cases):
        parser.error('Select each case once')
    out = ROOT/'build/scratch'/datetime.now().strftime('scene-depth-%Y%m%d-%H%M%S-%f')
    out.mkdir(parents=True)
    with active_lock(out, 'scene-depth'):
        run_cases(args, out)


def run_cases(args, out):
    data = json.loads((ROOT/'assets/maps/whut/official.json').read_bytes())
    route = next(c['preview'] for c in data['courses'] if c['id'] == 'night-return')
    report = {}
    for case in args.cases:
        index, start = CASES[case]
        x, z = route[index]
        x1, z1 = route[index+1]
        ticks = list(range(start, start + (16 if case == 'parked' else 40), 2))
        inputs = out/(case+'.jsonl')
        with inputs.open('w', encoding='utf8') as f:
            for t in range(ticks[-1]):
                moving = case != 'parked'
                steer = .23 if case == 'turn' and t >= 390 else 0.
                print(json.dumps(dict(tick=t, tMs=t*1000/120, gas=moving, gasPressure=int(moving),
                                      brake=False, brakePressure=0, digitalBrake=False, steering=steer,
                                      left=False, right=False, sprint=False, brakePress=0)), file=f)
        start_pose = f'--script-start={x},{z},{math.atan2(z1-z,x1-x)}'
        capture(args.build, out/case, 'whut', [start_pose, '--render-scale=100',
                '--exit-after-frames='+str(ticks[-1]//2+20)], inputs=inputs, ticks=ticks,
                size=(1600, 900), camera='first' if case == 'first' else 'third', low_power=args.low_power)
        report[case] = measure(out/case, case, ticks)
        (out/'report.json').write_text(json.dumps(report, indent=2), encoding='utf8')
    if not all(r['passed'] for r in report.values()):
        raise SystemExit(f'Window visibility or flicker regression in {out}')


if __name__ == '__main__':
    main()
