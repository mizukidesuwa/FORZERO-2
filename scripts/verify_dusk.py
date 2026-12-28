"""Sample a native dam ride in daylight, late sun, reverse view and valley mist."""
import argparse
import json
import math
from pathlib import Path

from PIL import Image, ImageStat

from compare_frames import motion, run
from render_samples import capture
from runtime_content import ROOT


def cycle(build, out):
    # Ride slowly along the first straight, then accelerate into the bend.
    # A six-minute game day takes 10,800 simulation ticks from noon to 18:00.
    path = out/'day.jsonl'
    with path.open('x', encoding='utf8') as stream:
        for tick in range(10920):
            steer = .08 if 10200 <= tick < 10610 else 0.
            row = dict(tick=tick, tMs=tick*1000/120, gas=True, gasPressure=.095 if tick < 10080 else 1,
                       brake=False, brakePressure=0, digitalBrake=False, steering=steer, left=False,
                       right=steer>0, sprint=False, brakePress=0)
            print(json.dumps(row), file=stream)
    ticks = (2, 1800, 3600, 5400, 7200, 9000, 9900, 10080, 10320,
             *range(10440, 10460, 2), 10560, 10680, 10800, 10920)
    capture(build, out/'cycle', 'tai-tam-tuk',
            ['--headless', '--day-minutes=6', '--sky-lighting', '--surface-response'],
            '12:00', 'cloudy', ticks, path)


def check_cycle(out):
    rows = read_trace(out/'cycle', 10920)
    frames = metadata(out/'cycle')
    minutes = [f['minute'] for f in frames]
    if (len(frames) != 23 or not (720 <= minutes[0] < 721 and abs(minutes[-1]-1084) < .01)
            or not all(a < b for a, b in zip(minutes, minutes[1:]))
            or any(abs(f['minute'] - (720 + f['seconds']*4)) > .01 for f in frames)):
        raise ValueError('Incorrect continuous day cycle')
    if any(not r['terrainContact']['groundedSupport'] for r in rows):
        raise ValueError('Lost contact with road')
    if any(b['travel'] <= a['travel'] for a, b in zip(rows[60:], rows[61:])):
        raise ValueError('Rider stopped during the lighting sweep')
    turn = abs(rows[-1]['heading'] - rows[5039]['heading'])
    fast = min(r['speed'] for r in rows[5219:])*3.6
    if fast < 40 or turn < .2:
        raise ValueError(f'Missing high speed turn, {fast} km/h, {turn} rad')
    return dict(minute=minutes, travel=rows[-1]['travel'], turn=turn, minKmh=fast,
                frames=len(rows), bend=bend_diagnostics(out/'cycle', (500, 310, 570, 354), 10440))


def reservoirs(path):
    # Two near-sea elevations qualify for planar reflection. The third,
    # elevated pond is ordinary scenery. Retain the unmodified author fixture.
    data = json.loads((ROOT/'tools/map-kit/scripts/fixtures/harbor-ugc.json').read_text(encoding='utf8'))
    data["schemaVersion"] = 2
    data["terrain"]["heights"] = [-1]*6
    data["water"] = [dict(minX=11, maxX=63, minZ=8, maxZ=21, level=.02),
                     dict(minX=18, maxX=43, minZ=-21, maxZ=-8, level=.12),
                     dict(minX=47, maxX=55, minZ=-21, maxZ=-8, level=1.5)]
    path.write_text(json.dumps(data, indent=2), encoding="utf8")


def samples(build, out):
    source = out/'reservoirs.json'
    reservoirs(source)
    wind = ['--headless', '--wind=4,0', '--gusts']
    lighting = wind + ['--sky-lighting', '--surface-response']
    site = 'tai-tam-tuk'
    bend = (10, 320, 500, *range(630, 650, 2), 780, 860, 1020)
    for name, clock, sky, ticks, camera, options in [
            ('noon', '12:00', 'clear', (10, 500, 860), 'third', lighting),
            ('dusk', '17:30', 'cloudy', bend, 'third', lighting + ['--day-minutes=6']),
            ('back', '17:30', 'cloudy', bend, 'second', lighting + ['--day-minutes=6']),
            ('mist', '17:50', 'mist', (10, 500, 860), 'third', lighting),
            ('off', '17:50', 'cloudy', (10, 500, 860), 'third', wind)]:
        capture(build, out/name, site, options, clock, sky, ticks=ticks, camera=camera)
    capture(build, out/'levels', source.as_posix(), lighting, '17:50', 'cloudy', ticks=(10, 180, 350))


def read_trace(folder, last=1020):
    rows = [json.loads(line) for line in (folder/'motion.jsonl').read_text().splitlines()]
    if [row['tick'] for row in rows] != list(range(2, last+1, 2)):
        raise ValueError(f'Incomplete ride in {folder}')
    if not all(row['paved'] for row in rows):
        raise ValueError(f'Rider left the dam road in {folder}')
    return rows


def metadata(folder):
    return [json.loads(path.read_text(encoding='utf8')) for path in sorted(folder.glob('*.lighting.json'))]


def bend_diagnostics(folder, box, first=630):
    # A fixed screen patch is an observation of the moving view, not a
    # motion-compensated error metric. Keep raw values for visual follow-up.
    levels = []
    for tick in range(first, first+20, 2):
        path, = folder.glob(f'frame-*-tick{tick}.bmp')
        with Image.open(path) as image:
            rgb = ImageStat.Stat(image.crop(box)).mean
            levels.append(round(sum(w*c for w, c in zip((.2126, .7152, .0722), rgb)), 3))
    return dict(box=box, levels=levels, peakStep=round(max(abs(a-b) for a, b in zip(levels, levels[1:])), 3))


def check(out, legacy):
    forward = read_trace(out/'dusk')
    reverse = read_trace(out/'back')
    if any((r['position'], r['speed']) != (s['position'], s['speed']) for r, s in zip(forward, reverse)):
        raise ValueError('Rider changed with camera')
    turn = abs(forward[429]['heading'] - forward[249]['heading'])
    fast = min(r['speed'] for r in forward[249:430])*3.6
    if not (fast >= 40 and turn > .15):
        raise ValueError(f'No high speed bend, speed {fast}, heading change {turn}')
    if not all(sum(x*y for x, y in zip(r['back'], s['back'])) < -.75
               for r, s in zip(forward[249:430], reverse[249:430])):
        raise ValueError('Reverse camera did not look back')
    dusk = metadata(out/'dusk')
    if not dusk[-1]['minute'] > dusk[0]['minute']+30:
        raise ValueError('Day cycle did not reach sunset')
    if not metadata(out/'mist')[0]['extinction'] > dusk[0]['extinction']:
        raise ValueError('Mist did not shorten visibility')
    report = dict(minKmh=fast, headingDelta=turn, minutes=[dusk[0]['minute'], dusk[-1]['minute']],
                  sky=bend_diagnostics(out/'dusk', (215, 35, 410, 95)),
                  road=bend_diagnostics(out/'dusk', (500, 310, 570, 354)),
                  shore=bend_diagnostics(out/'back', (846, 235, 928, 265)))
    if not legacy:
        if not all(frame['meanWind'] == [4, 0] for frame in dusk):
            raise ValueError('Unexpected mean wind')
        if dusk[0]['wind'] == dusk[-1]['wind']:
            raise ValueError('Missing gusts')
        dx = dusk[-1]['cloudDrift'][0] - dusk[0]['cloudDrift'][0]
        expected = -4*(dusk[-1]['seconds'] - dusk[0]['seconds'])*1.61/(26*200)
        if abs(dx-expected) > 1e-5:
            raise ValueError('Cloud displacement changed with gusts')
        levels = [frame['reflectionPlane'] for frame in metadata(out/'levels')]
        if len(levels) != 3 or not all(v is not None and math.isclose(v, .02, abs_tol=1e-4)
                                       for v in levels):
            raise ValueError(f'Reflection should follow the largest surface, got {levels}')
        report.update(cloudDelta=dx, planes=levels)
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build', type=Path, default=Path('build'))
    parser.add_argument('--out', type=Path, required=True)
    parser.add_argument('--reference', type=Path)
    parser.add_argument('--legacy', action='store_true', help='Archive an old build without wind and plane metadata')
    parser.add_argument('--analyze-only', action='store_true')
    parser.add_argument('--cycle', action='store_true', help='Ride continuously from 12:00 to 18:04')
    args = parser.parse_args()
    if args.legacy and args.reference:
        parser.error('Use --legacy for the reference build only')
    out = ROOT/args.out
    if not args.analyze_only:
        out.mkdir(parents=True, exist_ok=False)
        (cycle if args.cycle else samples)(args.build, out)
    report = check_cycle(out) if args.cycle else check(out, args.legacy)
    print(report)
    if args.reference:
        report['motion'] = motion(ROOT/args.reference, out)
        report['images'] = run(ROOT/args.reference, out)
        if any(r['changed'] for r in report['motion']):
            raise ValueError('Motion differs from reference')
    (out/'report.json').write_text(json.dumps(report, indent=2), encoding='utf8')


if __name__ == '__main__':
    main()
