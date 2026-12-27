"""Record two controlled ride comparisons with the native headless client."""
import argparse
import json
import math
from pathlib import Path

from render_samples import capture
from runtime_content import ROOT

# Stick samples every 0.25 s, in thousandths of full travel. Both runs use
# exactly this steering trace, including the turn-in for the second bend.
STEER = (
    -78, -57, -16, -19, -28, -35, -55, -80, -99, -112, -125, -130,
    -131, -122, -111, -104, -111, -130, -169, -213, -245, -261, -262,
    -256, -255, -286, -365, -376, -367, -427, -529, -644, -714, -721,
    -651, -481, -321, -198, -136, -130, -183, -227, -232, -204, -144,
    -75, -9, 53, 124, 212, 265, 279, 262, 232, 201, 189, 224, 396, 672,
    619, 486, 279, 239, 310, 375, 368, 261, 141, 29,
)
BRAKE = {'early': 705, 'late': 810}
GEARS = ('short', 'long')
CORNICHE = 'tai-tam-tuk'
AVENUE = 'yuehai'


def route(site, course):
    data = json.loads((ROOT / 'assets/maps' / site / 'official.json').read_text(encoding='utf8'))
    return next(c['preview'] for c in data['courses'] if c['id'] == course)


def controls(tick, name):
    pressure = steer = 0
    if name in BRAKE:
        steer = STEER[tick // 30] / 1000
        if BRAKE[name] <= tick < BRAKE[name] + 50:
            pressure = .65
        elif 1710 <= tick < 1810:
            pressure = .78
    return dict(tick=tick, tMs=tick*1000/120, gas=not pressure, gasPressure=int(not pressure),
                brake=bool(pressure), brakePressure=pressure, digitalBrake=False,
                left=steer < 0, right=steer > 0, steering=steer, sprint=False, brakePress=0)


def loadout(gear):
    return dict(schema='forzero-loadout-v1', vehicle='bike', build=dict(
        name=gear, parts=['stock', gear, 'stock', 'stock', 'stock'], paint='classic',
        tuning=dict(tyrePressure=0, brakeBias=0, steerResponse=0, gearTrim=0, rearTyre='',
                    frontBrakeShare=0, driveRatio=0),
        look=dict(category='campus', rim='auto', sidewall='black', accessory='none', trim='coal')))


def ride(build, out, name):
    options = ['--headless', '--isolate-script-input', '--script-mode=standard']
    if name in BRAKE:
        site = CORNICHE
        path = route(site, 'corniche-road-gp')
        (x, z), (x2, z2) = path[373:375]
        ticks = (600, 720, 810, 870, 940, 1040, 1400, 1740, 1800, 1900, 1980, 2040)
    else:
        site = AVENUE
        path = route(site, 'shuttle-run')
        (x, z), (x2, z2) = path[0], path[82]
        options += ['--script-loadout=' + json.dumps(loadout(name), separators=(',', ':')),
                    '--script-budget=400']
        ticks = (120, 240, 420, 840, 1500, 2280, 2520, 2560, 2640)
    options.append(f'--script-start={x},{z},{math.atan2(z2-z, x2-x)}')
    inputs = out / (name + '.jsonl')
    with inputs.open('x', encoding='utf8') as stream:
        for tick in range(ticks[-1]):
            print(json.dumps(controls(tick, name)), file=stream)
    capture(build, out / name, site, options, ticks=ticks, inputs=inputs)

def read(out, name):
    folder = out / name
    records = [json.loads(x) for x in (folder / 'motion.jsonl').read_text().splitlines()]
    last = 2040 if name in BRAKE else 2640
    if [r['tick'] for r in records] != list(range(2, last+1, 2)):
        raise ValueError(f'Incomplete ride: {name}')
    for r in records:
        if not r['paved'] or (r['tick'] > 2 and not r['speed'] > 0):
            raise ValueError(f'Left pavement or stopped in {name} at {r["tick"]}')
    if any(not 0 < math.dist(a['position'], b['position']) < .5 for a, b in zip(records, records[1:])):
        raise ValueError(f'Discontinuous ride: {name}')
    return records


def crossing(rows, path, index):
    # Interpolate a forward crossing of a fixed road section in world space.
    x, z = path[index]
    (x0, z0), (x1, z1) = path[index-1], path[index+1]
    length = math.hypot(x1-x0, z1-z0)
    u, v = (x1-x0)/length, (z1-z0)/length
    prev = None
    for r in rows:
        dx, dz = r['position'][0]-x, r['position'][2]-z
        ahead, side = dx*u+dz*v, dz*u-dx*v
        if prev and prev[0] < 0 <= ahead and abs(side) < 4:
            f = -prev[0]/(ahead-prev[0])
            return {'sec': (r['tick']-2+2*f)/120, 'offset': prev[1]+(side-prev[1])*f,
                    'kmh': (prev[2]+(r['speed']-prev[2])*f)*3.6}
        prev = ahead, side, r['speed']
    raise ValueError(f'Missed road section {index}')


def analyze(out):
    result = {}
    road = route(CORNICHE, 'corniche-road-gp')
    for name in BRAKE:
        rows = read(out, name)
        start, turn, end = [crossing(rows, road, i) for i in (385, 409, 425)]
        if not start['sec'] < BRAKE[name]/120 < turn['sec'] < end['sec']:
            raise ValueError('Brake and section order mismatch')
        result[name] = dict(first=turn['sec']-start['sec'], second=end['sec']-turn['sec'],
                            total=end['sec']-start['sec'], entry=start, transition=turn, exit=end,
                            peakGripLoad=max(r['gripLoad'] for r in rows),
                            peakSlideDeg=max(abs(math.degrees(r['slideAngle'])) for r in rows),
                            unloaded=[r['tick'] for r in rows if not r['terrainContact']['groundedSupport']])
    road = route(AVENUE, 'shuttle-run')
    for name in GEARS:
        rows = read(out, name)
        log = (out / name / 'capture.log').read_text(encoding='utf8')
        prefix = '[SCRIPT] budget=400 price='
        line, = [s[len(prefix):] for s in log.splitlines() if s.startswith(prefix)]
        price, actual = line.split(' loadout=')
        if not 0 <= int(price) <= 400 or json.loads(actual) != loadout(name):
            raise ValueError(f'Incorrect installed loadout: {name}')
        result[name] = dict(price=int(price), kmh2s=rows[119]['speed']*3.6,
                            to30=next(r['tick']/120 for r in rows if r['speed']*3.6 >= 30),
                            exit=crossing(rows, road, 82))
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build', type=Path, default=Path('build'))
    parser.add_argument('--out', type=Path, required=True)
    args = parser.parse_args()
    out = ROOT / args.out
    out.mkdir(parents=True, exist_ok=False)
    for name in (*BRAKE, *GEARS):
        ride(args.build, out, name)
    report = json.dumps(analyze(out), indent=2)
    print(report)
    (out / 'report.json').write_text(report, encoding='utf8')


if __name__ == '__main__':
    main()
