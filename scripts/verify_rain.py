"""Ride through a surveyed puddle, brake and turn in the native client."""
import argparse
import csv
import json
import math
from pathlib import Path

from PIL import Image, ImageChops

from audit_puddle_mesh import parse_fzwq
from compare_frames import motion, run
from render_samples import capture
from runtime_content import ROOT


def approach(scene):
    """Prefer a long straight with room to brake beyond the water."""
    world = parse_fzwq(ROOT/'assets/maps'/scene/'world.fzwq')
    runs = []
    for water in world['puddles']:
        for x, z, end_x, end_z, width in world['road_segments']:
            span = math.hypot(end_x-x, end_z-z)
            if span < 60 or width < 2:
                continue
            dx, dz = (end_x-x)/span, (end_z-z)/span
            sx, sz = water['x']-x, water['z']-z
            along = sx*dx + sz*dz
            if abs(sx*dz - sz*dx) > water['r']*.5 or not 0 <= along <= span:
                continue
            if along < span-along:
                along, dx, dz = span-along, -dx, -dz
            if along >= 36 and span-along >= 10:
                runs.append((span, water['index'], water['x']-36*dx, water['z']-36*dz,
                             math.atan2(dz, dx)))
    if not runs:
        raise ValueError('No paved approach to a mapped puddle')
    _, index, x, z, direction = max(runs)
    return index, f'--script-start={x},{z},{direction}'


def controls(path):
    with path.open('x', encoding='utf8') as stream:
        for tick in range(700):
            pedal = tick < 520
            steer = .24 if 525 <= tick < 580 else 0
            row = dict(tick=tick, tMs=tick*1000/120, gas=pedal, gasPressure=int(pedal),
                       brake=not pedal, brakePressure=.78*int(not pedal), digitalBrake=False,
                       steering=steer, left=False, right=steer>0, sprint=False, brakePress=int(not pedal))
            print(json.dumps(row), file=stream)


def samples(build, out, start):
    path = out/'controls.jsonl'
    controls(path)
    road = ['--headless', '--trace-puddles', start]
    active = road + ['--sky-lighting', '--surface-response']
    for name, weather, options, ticks in [
            ('wet', 'rain', active, (10, 210, 350, 400, 430, 450, 470, 490, 520, 550, 580, 620, 700)),
            ('dry', 'clear', active, (210, 450, 700)),
            ('off', 'rain', road, (210, 450, 700)),
            ('sky', 'rain', road + ['--sky-lighting'], (210, 450, 700)),
            ('traffic', 'rain', active + ['--capture-ride', '--capture-traffic', '--place-dressing'],
             (210, 350, 450, *range(518, 538, 2), 550, 580, 620, 700))]:
        capture(build, out/name, 'bloomsbury', options, '20:15', weather, ticks, path)


def trace(folder):
    rows = [json.loads(line) for line in (folder/'puddle_trace.jsonl').read_text().splitlines()]
    if [row['tick'] for row in rows] != list(range(1, 701)):
        raise ValueError(f'Incomplete puddle trace in {folder}')
    return rows


def check(out, index):
    wet, dry, off, traffic = [trace(out/name) for name in ('wet', 'dry', 'off', 'traffic')]
    if wet != off or wet != trace(out/'sky'):
        raise ValueError('Surface or sky rendering changed wet ride')
    water = [r for r in wet if r['inPuddle'] and r['insidePuddle'] == index]
    if not water or not all(r['grounded'] and r['paved'] for r in water):
        raise ValueError('Missed target puddle')
    if not any(r['splashEvent'] for r in water) or not max(r['sprayCount'] for r in water):
        raise ValueError('Missing splash or spray')
    if not any(r['insidePuddle'] == index for r in dry) or any(r['inPuddle'] or r['sprayCount'] for r in dry):
        raise ValueError('Dry control missed the site or produced spray')
    peak = max(r['speed'] for r in wet)*3.6
    turn = abs(wet[-1]['heading']-wet[519]['heading'])
    if peak < 40 or wet[-1]['speed'] >= wet[519]['speed'] or turn < .02:
        raise ValueError(f'Missing speed, brake or bend, peak {peak}, turn {turn}')
    with (out/'traffic'/'sound.csv').open(encoding='utf8') as stream:
        audio = list(csv.DictReader(stream))
    if (len(audio) != 350 or not any(int(row['others']) for row in audio)
            or not any(float(row['braking']) > 0 for row in audio)):
        raise ValueError('Missing traffic or listener records')
    if not any(r['inPuddle'] and r['insidePuddle'] == index for r in traffic):
        raise ValueError('Traffic ride missed the target puddle')
    for name, channels in [('ride.f32', 1), ('stereo.f32', 2)]:
        if (out/'traffic'/name).stat().st_size != 350*800*channels*4:
            raise ValueError(f'Incomplete audio capture in {name}')
    return dict(puddle=index, entry=water[0]['tick'], exit=water[-1]['tick'],
                maxSpray=max(r['sprayCount'] for r in wet), peakKmh=peak,
                endKmh=wet[-1]['speed']*3.6, turn=turn, trafficHits=int(audio[-1]['impacts']),
                nearest=min(float(r['nearest']) for r in audio if int(r['others'])))


def compare_rides(reference, out):
    rows = motion(reference, out)
    if any(r['changed'] for r in rows):
        raise ValueError('Motion differs from reference')
    for name in ('wet', 'dry', 'off', 'sky', 'traffic'):
        if trace(reference/name) != trace(out/name):
            raise ValueError(f'Puddle trace changed for {name}')
    for name in ('ride.f32', 'stereo.f32', 'sound.csv'):
        if (out/'traffic'/name).read_bytes() != (reference/'traffic'/name).read_bytes():
            raise ValueError(f'Audio or listener trace changed for {name}')
    return rows


def tail_lamp(reference, out):
    # Fixed 960x540 controls. Keep the lamp itself separate from the road
    # behind it throughout ten consecutive frames at the onset of braking.
    lens = (436, 358, 475, 381)
    road = (408, 446, 486, 540)
    values = []
    for tick in range(518, 538, 2):
        path, = (out/'traffic').glob(f'*-tick{tick}.bmp')
        with Image.open(reference/'traffic'/path.name) as before, Image.open(path) as after:
            diff = ImageChops.difference(before.crop(road).convert('RGB'), after.crop(road).convert('RGB'))
            values.append(dict(tick=tick, before=before.crop(lens).getextrema()[0][1],
                               after=after.crop(lens).getextrema()[0][1],
                               roadMaxDelta=max(hi for lo, hi in diff.getextrema())))
    if any(r['roadMaxDelta'] for r in values):
        raise ValueError('Road changed behind the tail lamp')
    if max(r['after'] for r in values[2:]) <= max(r['after'] for r in values[:2]):
        raise ValueError('Missing visible brake response')
    return dict(lampBox=lens, roadBox=road, values=values)


def approach_traffic(build, out, start):
    """A separate capture so the fixed pool and lamp comparisons remain identical."""
    coords = [float(value) for value in start.split(',')]
    if len(coords) != 3 or not all(map(math.isfinite, coords)):
        raise ValueError('Expected finite x,z,heading')
    path = out/'controls.jsonl'
    controls(path)
    options = ['--headless', '--trace-puddles', '--script-start='+start,
               '--sky-lighting', '--surface-response', '--capture-ride',
               '--capture-traffic', '--place-dressing']
    capture(build, out/'traffic', 'bloomsbury', options, '20:15', 'rain',
            (60, 210, 350, 430, 500, 520, 536, 550, 580, 620, 700), path)


def check_traffic(folder):
    ride = trace(folder)
    with (folder/'sound.csv').open(encoding='utf8') as stream:
        audio = list(csv.DictReader(stream))
    if len(audio) != 350 or any(int(row['impacts']) for row in audio):
        raise ValueError('Missing traffic samples or collision')
    # Listener distance can switch cars. Inspect the frames to establish
    # direction and identity. Never interpret nearest as bumper clearance.
    braking = audio[260:275]
    if not all(int(row['others']) and float(row['nearest']) > 0 for row in braking):
        raise ValueError('No traffic during braking')
    peak = max(row['speed'] for row in ride) * 3.6
    if (peak < 40 or not all(row['grounded'] and row['paved'] and row['wetness'] > .9
                             for row in ride[499:580]) or not any(float(r['braking']) > 0 for r in braking)
            or ride[-1]['speed'] >= ride[519]['speed'] or abs(ride[-1]['heading']-ride[519]['heading']) < .02):
        raise ValueError('Incomplete wet braking and turn')
    return dict(peakKmh=peak, endKmh=ride[-1]['speed']*3.6, impacts=0,
                nearestDuringBrake=min(float(row['nearest']) for row in braking))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build', type=Path, default=Path('build'))
    parser.add_argument('--out', type=Path, required=True)
    parser.add_argument('--reference', type=Path, help='Same lamp settings with the earlier material shaders')
    parser.add_argument('--lamp-reference', type=Path, help='Original client before tail lamp changes')
    parser.add_argument('--follow-start', metavar='X,Z,HEADING',
                        help='Separate ride to review following traffic and braking on a chosen approach')
    parser.add_argument('--analyze-only', action='store_true')
    args = parser.parse_args()
    out = ROOT/args.out
    if args.follow_start:
        if args.reference or args.lamp_reference:
            parser.error('--follow-start uses its own route and cannot use puddle references')
        if not args.analyze_only:
            out.mkdir(parents=True, exist_ok=False)
            approach_traffic(args.build, out, args.follow_start)
        report = check_traffic(out/'traffic')
        (out/'report.json').write_text(json.dumps(report, indent=2), encoding='utf8')
        print(report)
        return
    index, start = approach('bloomsbury')
    if not args.analyze_only:
        out.mkdir(parents=True, exist_ok=False)
        samples(args.build, out, start)
    report = check(out, index)
    print(report)
    if args.reference:
        reference = ROOT/args.reference
        report['motion'] = compare_rides(reference, out)
        report['images'] = run(reference, out)
        if any(row['max'] for row in report['images'] if row['name'].startswith(('off/', 'sky/', 'dry/'))):
            raise ValueError('Disabled or dry path changed')
    if args.lamp_reference:
        reference = ROOT/args.lamp_reference
        report['lampMotion'] = compare_rides(reference, out)
        report['tailLamp'] = tail_lamp(reference, out)
    (out/'report.json').write_text(json.dumps(report, indent=2), encoding='utf8')


if __name__ == '__main__':
    main()
