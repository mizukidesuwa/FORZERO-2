"""Capture matching scenery, rider or all-map views before and after an art change."""
import argparse
import json
import math
from pathlib import Path

from compare_frames import motion
from measure_performance import avenue_inputs
from render_samples import capture
from runtime_content import MAPS, ROOT, checked, digest
from verify_rain import approach, controls


def straight_inputs(path, last_tick, pressure):
    with (ROOT/'tools/render/ride.jsonl').open(encoding='utf8') as source:
        start_input = json.loads(source.readline())
    with path.open('x', encoding='utf8') as out:
        for tick in range(last_tick+1):
            row = dict(start_input, tick=tick, tMs=tick*1000/120, gasPressure=pressure)
            print(json.dumps(row), file=out)


def rides(build, dest, *, riders=False, atlas=False, landmarks=False, university=False,
          london_streets=False, portable=False):
    dest.mkdir(parents=True, exist_ok=False)
    runtime = (ROOT / build).resolve() if portable else ROOT
    assets = runtime / 'assets'
    # The process working directory selects the actual map, independently
    # of the client binary. Record both for comparisons across builds.
    sources = {'executable': digest(checked(ROOT / build / 'FORZERO 2.exe')),
               'runtime': str(runtime), 'maps': {}}
    light = ['--sky-lighting', '--surface-response']
    dressed = [*light, '--place-dressing']

    def ride(name, ticks, *, site='tai-tam-tuk', time='12:00', sky='clear',
             camera='third', options=(), inputs='tools/render/ride.jsonl', quality='clear', size=(1280,720)):
        output = dest/name
        if site not in sources['maps']:
            sources['maps'][site] = digest(checked(assets/'maps'/site/'scene.fzmb'))
            (dest/'sources.json').write_text(json.dumps(sources, indent=2)+'\n', encoding='utf8')
        capture(build, output, site, ['--headless', *options], time, sky, ticks, inputs,
                size=size, camera=camera, low_power=False, quality=quality, runtime_root=runtime)
        with (output/'motion.jsonl').open(encoding='utf8') as trace:
            actual = [json.loads(row)['tick'] for row in trace]
        if actual != list(range(2, ticks[-1]+1, 2)):
            raise ValueError(f'Incomplete ride in {output}')

    if london_streets:
        # Straight runs on the surveyed streets. Each target is beyond the
        # crossing or shopfront, so a rider stopped by a prop cannot pass.
        streets = (
            ('gower-north', (-170.1, -124.9), (-91, -7), 1600),
            ('gower-quad', (-76.1, 15.2), (11.2, 145.3), 1750),
            ('gower-south', (104.2, 282.4), (188.3, 406.5), 1680),
            ('euston', (-42, -268.3), (44, -313.3), 1140),
            ('woburn', (193.3, 45), (238.2, 110.8), 970),
            ('torrington', (13, 178.2), (95.7, 124.7), 1160),
            ('tottenham-market', (-330.2, -57), (-292.8, 32.5), 1140),
            ('tottenham-shops', (-288.2, 43.4), (-219.9, 162.4), 1550),
            ('tottenham-south', (-124, 326), (-54.4, 433), 1480),
            ('warren', (-466.9, -11), (-350.3, -52.8), 1400),
            ('store', (29.8, 509.7), (155, 424), 1700),
        )
        inputs = dest/'straight.jsonl'
        straight_inputs(inputs, max(route[-1] for route in streets), 1)
        for street, (x, z), target, last in streets:
            heading = math.atan2(target[1]-z, target[0]-x)
            start = f'--script-start={x},{z},{heading}'
            ticks = (10, 360, 600, (last//8)*6, last)
            for suffix, camera, time, sky in [('', 'first', '11:00', 'clear'),
                                              ('-wet', 'third', '20:15', 'rain')]:
                name = street+suffix
                ride(name, ticks, site='bloomsbury', camera=camera, time=time, sky=sky,
                     options=[*dressed, start], inputs=inputs)
                path = dest/name/'motion.jsonl'
                # Samples are 1/60 s apart. A 40 cm step already implies
                # 86 km/h on a straight urban bicycle run without sprint.
                previous = None
                with path.open(encoding='utf8') as trace:
                    for line in trace:
                        row = json.loads(line)
                        pos = row['position']
                        step = math.dist(pos, previous) if previous else math.dist(pos[::2], (x, z))
                        if not (step <= .4 and row['paved'] and row['terrainContact']['groundedSupport']):
                            raise ValueError(f"Broken street ride at tick {row['tick']} in {path}")
                        previous = pos
                if previous is None or math.dist(previous[::2], target) > 3:
                    raise ValueError(f'Street exit missed in {path}')
        return

    if university:
        # Follow both street approaches and the reverse faces of the campus.
        approaches = {
            'quad': '-80,-52.1,-.595', 'anatomy': '-96.6,-7,.8193',
            'darwin': '-49.7,60.3,.7893', 'roberts': '58.1,151.5,-.7058',
            'engineering': '83.1,129.7,-2.2307', 'malet': '56.2,90,-2.1179',
            'byng': '103.6,120.7,-1.2473', 'transept': '133.3,93.2,-2.3012',
            'chapel': '153,50.9,-2.5476', 'gordon': '55.5,-98.1,.9754',
            'square': '173.7,47.7,-.6339', 'woburn': '243.7,61.8,.8959',
            'ioe-west': '289.6,141.9,-.7328', 'bedford': '306.8,3.4,1.0751',
            'ioe-east': '363.7,85.6,-2.5637', 'ials': '423.3,176.9,-2.4418',
            'senate': '234.7,353.1,-.383', 'passage': '267.8,334.3,-.5952',
            'stewart': '335.6,307.7,2.5453', 'torrington': '255.2,246.2,-2.1781',
            'student-central': '149.3,216.5,-1.9253', 'birkbeck': '220.7,230.9,-2.7399',
            'physics': '23.3,-143.9,-2.7139',
            'cruciform': '-124.2,-58.4,1.517',
            'cruciform-door': '-115.5,-47.3,1.967',
            'lewis': '-169.6,-125.4,.205',
            'dilke': '116,164,2.56',
            'west-halls': '-358,193,-2.34',
            'pharmacy': '744.8,-95.5,-2.06',
            'passfield': '153,-121.9,-1.35',
            'gower-south': '188.5,402.6,.595',
            'warburg': '212.8,73.2,-2.732',
            'woburn-row': '241.5,62.1,.331',
            'philips': '297,146,2.73',
            'library': '272.4,107.7,1.788',
            'gordon-garden': '112.4,-56.9,.74',
            'torrington-garden': '199.1,170.6,1.21',
            'russell': '462,267.8,-.38',
            'russell-east': '479.2,238,1.34',
        }
        for name, start in approaches.items():
            for suffix, camera, time, sky in [('', 'first', '11:00', 'clear'),
                                              ('-wet', 'third', '20:15', 'rain')]:
                ride(name+suffix, (10, 170, 300), site='bloomsbury', camera=camera,
                     time=time, sky=sky, options=[*dressed, '--script-start='+start])
        for name, start, ticks in (
            ('ioe-ramp', '308.8,140.8,-.97909', (10, 300, 440, 570)),
            ('ioe-door', '366.3,94.7,2.54317', (10, 160, 240)),
            ('north-arch', '273.4,330,-.59582', (10, 300, 396, 520)),
            ('south-arch', '314.5,324.7,2.54337', (10, 300, 396, 520)),
            ('church', '147.5,94.5,-2.63036', (10, 210, 380)),
            ('soas', '248.4,232.7,-1.82249', (10, 210, 380)),
            ('slade', '214,72,2.48', (10, 160, 240)),
            ('students-union', '-161,-100,-.65', (10, 160, 240)),
            ('gordon-rail', '110,-10.6,-.88', (10, 160, 240)),
            ('memorial', '122,-43,-2.71', (10, 160, 240)),
            ('woburn-bench', '224,56,1.86', (10, 160, 240)),
            ('torrington-walk', '194.3,195.6,.955', (10, 160, 240)),
            ('fountain', '477,264,-.57', (10, 160, 240)),
            ('birkbeck-entry', '159,238,-.31', (10, 160, 240)),
            ('soas-entry', '269,243,-1.71', (10, 160, 240)),
        ):
            ride(name, ticks, site='bloomsbury', time='15:30', options=[*dressed, '--script-start='+start])
        # Straight, partial throttle to the landing, in addition to the
        # standard full-speed ride. Exercise the ordinary contact solver.
        inputs = dest/'concourse.jsonl'
        straight_inputs(inputs, 1324, .385)
        ride('ioe-walkway', (10, 840, 1180, 1324), site='bloomsbury', time='09:15', camera='first',
             inputs=inputs, options=[*dressed, '--script-start=308.8,140.8,-.97909'])
        for name in ('ioe-ramp', 'ioe-walkway', 'north-arch', 'south-arch'):
            path = dest/name/'motion.jsonl'
            track = [json.loads(line) for line in path.read_text(encoding='utf8').splitlines()]
            start, end = track[0]['position'], track[-1]['position']
            if name.startswith('ioe-'):
                if end[1]-start[1] < 2 or math.dist(end[::2], (328.5, 111.9)) > 2:
                    raise ValueError(f'Missed IOE Level 4 landing in {path}')
                if name == 'ioe-walkway' and any(not row['terrainContact']['groundedSupport'] for row in track):
                    raise ValueError(f'Lost contact on the IOE approach in {path}')
            else:
                exit_point = (302.7, 310.5) if name == 'north-arch' else (285.4, 344.2)
                if math.dist(start[::2], end[::2]) < 31 or math.dist(end[::2], exit_point) > 3:
                    raise ValueError(f'Senate House passage blocked in {path}')
        return

    if landmarks:
        def spot(name, site, start, ticks, time='12:00', sky='clear', camera='third', **kwargs):
            ride(name,ticks,site=site,time=time,sky=sky,camera=camera,
                 options=[*dressed,'--script-start='+start],**kwargs)

        dam = 'tai-tam-tuk'
        spot('dam-side',dam,'-54,118,-.615',(10,100),'11:15',camera='first')
        spot('harbour',dam,'60,185,1.42',(10,190,300),'15:15',camera='first')
        spot('harbour-night',dam,'60,185,1.42',(10,190,300),'20:10',camera='first')
        spot('bridge',dam,'118.74,149.19,-2.05',(10,180,340,466))
        spot('sunrise',dam,'-71,116.66,.081',(10,186,270,410,770,1180,1530,2010),'06:45')
        spot('gough','bloomsbury','1304.4,-13.6,.977',(10,206,340,406,540))
        spot('gough-late','bloomsbury','1304.4,-13.6,.977',(10,236,310,420),'18:00','cloudy','first')
        spot('gough-night','bloomsbury','1311.4,-3.2,.977',(10,310),'20:10','rain')
        spot('gough-portrait','bloomsbury','1304.4,-13.6,.977',(10,240,380),size=(414,896))
        spot('stop','whut','591,-848,2.53',(10,96),'08:25')
        spot('field','whut','587.2,-712,2.39',(10,106),'15:35',camera='first')
        spot('stop-night','whut','591,-848,2.53',(10,96),'20:10','rain')
        spot('lotus','shunde','-50.8,22,2.07',(10,130,220),'07:25')
        spot('shore','shunde','-62,38,2.44',(10,120,206),'16:45',camera='first')
        spot('lilies','shunde','-57,32,1.95',(10,96,168),'09:15',camera='first')
        spot('boat-night','shunde','-50.8,22,2.07',(10,130,220),'19:35')
        spot('swan','yuehai','-174.54685,156.21909,-0.57666',(10,170,260,320,380),'10:35')
        spot('cygnet','yuehai','-157.78109,145.31453,2.56493',(10,166,250,320),'11:40',camera='first')
        spot('dragon','gdut','110,123.54,0.705568',(10,230,350,420,540),'11:10')
        spot('oar','gdut','178,158.02,-2.983824',(10,220,330,460,550),'15:40',camera='first')
        return

    if atlas:
        for site in MAPS:
            ride(site+'-day', (10, 360, 720, 960), site=site, options=dressed)
            data = json.loads((assets/'maps'/site/'official.json').read_bytes())
            (x, z), (x1, z1) = data['courses'][0]['preview'][:2]
            start = f'--script-start={x},{z},{math.atan2(z1-z,x1-x)}'
            ride(site+'-late', (10, 210, 420), site=site, camera='first', time='16:45',
                 options=[start, *dressed, '--motion-filter'])
        return

    if riders:
        for vehicle in ('bike', 'trail'):
            option = '--vehicle=' + vehicle
            for camera in ('third', 'first', 'side', 'second'):
                ticks = (30, 280, 500, 960) if camera == 'third' else (30, 360, 740)
                ride(f'{vehicle}-{camera}', ticks, camera=camera, options=[option])
            ride(f'{vehicle}-night', (120, 500, 860), quality='ultra', time='20:15', sky='rain',
                 options=[option, *dressed, '--motion-filter', '--temporal', '--transfer-lighting'])
        _, inputs, start = avenue_inputs(dest/'shade')
        ride('shade', (380, 900, 1200, 1560), site='whut', time='07:45',
             options=['--vehicle=bike', *dressed, start], inputs=inputs.removeprefix('--script-inputs='))
        ride('dusk', (30, 860, 1540, 1740), time='17:35', sky='cloudy',
             options=['--vehicle=bike', *dressed, '--motion-filter'])
        return

    reservoir = (10, 360, 500, 860, 1350, 1700, 1980)
    ride('auto', reservoir, quality='auto')
    ride('night', reservoir, quality='ultra', time='20:15', sky='rain',
         options=[*light, '--motion-filter', '--temporal', '--place-dressing', '--transfer-lighting'])
    ride('day', (10, 360, 500, 860, 1100, 1350, 1490, 1600, 1700, 1800, 1940, 2050, 2200, 2490, 2820))
    ride('first', (50, 480, 1000, 1400, 1530, 1700, 1980), camera='first')
    ride('late', (30, 620, 1100, 1540, 1740, 2100, 2450), time='17:35', sky='cloudy',
         options=[*dressed, '--motion-filter'])
    ride('rain', (10, 500, 860, 1280, 1600, 1780), time='16:20', sky='rain', options=light)
    ride('bank', (10, 60, 100), camera='first', options=['--script-start=123,219.5,0.56'])
    ride('joints', tuple(range(460, 484, 2)), camera='first')
    _, inputs, start = avenue_inputs(dest/'avenue')
    ride('avenue', (50, 450, 900, 1200, 1500, 1800, 2200), site='whut', time='07:45',
         options=[*dressed, start], inputs=inputs.removeprefix('--script-inputs='))
    path = dest/'controls.jsonl'
    controls(path)
    _, start = approach('bloomsbury')
    for time, sky in [('20:15', 'rain'), ('12:00', 'clear')]:
        ride('london-'+sky, (10, 210, 360, 510, 600, 700), site='bloomsbury', time=time, sky=sky,
             options=[start, *dressed], inputs=path)
    ride('bookshop', (30,), site='bloomsbury', time='20:15', sky='rain', camera='first',
         options=[*dressed, '--script-start=40.21,164.77,1.031'])


def compare_views(before, after):
    rows = motion(before, after)
    report = after/'comparison.json'
    report.write_text(json.dumps(rows, indent=2)+'\n', encoding='utf8')
    if any(row['changed'] for row in rows):
        raise ValueError(f'Camera or riding changed, see {report}')
    # Equal motion is insufficient if a capture is missing or was taken at
    # a different hour. The mesh and its lighting response may change.
    frames = {f.relative_to(after) for f in after.glob('*/frame-*.bmp')}
    baseline = {f.relative_to(before) for f in before.glob('*/frame-*.bmp')}
    if not frames or frames != baseline:
        raise ValueError(f'Unmatched scenery frames: {sorted(frames ^ baseline)}')
    for frame in sorted(frames):
        metadata = frame.with_suffix('.lighting.json')
        a, b = (json.loads((folder/metadata).read_bytes()) for folder in (before, after))
        for key in ('map', 'revision', 'seconds', 'camera', 'minute', 'rain',
                    'skyLighting', 'surfaceResponse', 'transferLighting', 'motionFilter', 'temporal'):
            if a[key] != b[key]:
                raise ValueError(f'Unmatched {key} at {frame}')
    print(len(frames), 'matching views')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    source = parser.add_mutually_exclusive_group()
    source.add_argument('--build', type=Path, default=Path('build'),
                        help='Client build directory, using assets from the checkout')
    source.add_argument('--portable', type=Path,
                        help='Extracted client directory containing both FORZERO 2.exe and assets')
    group = parser.add_mutually_exclusive_group()
    group.add_argument('--riders', action='store_true', help='Capture the rider on the bicycle and trail motorcycle')
    group.add_argument('--atlas', action='store_true', help='Compare all official maps in chase and first-person views')
    group.add_argument('--landmarks', action='store_true', help='Local approaches in daylight, dawn, dusk and rain')
    group.add_argument('--university', action='store_true', help='Bloomsbury street and courtyard approaches')
    group.add_argument('--london-streets', action='store_true', help='Ride London crossings and shopfronts in sun and rain')
    parser.add_argument('--out', required=True, type=Path, help='A new folder for the native captures')
    parser.add_argument('--compare', type=Path, help='Earlier capture directory to check for motion changes')
    args = parser.parse_args()
    out = args.out.resolve()
    rides(args.portable.resolve() if args.portable else args.build, out,
          riders=args.riders, atlas=args.atlas, landmarks=args.landmarks,
          university=args.university, london_streets=args.london_streets, portable=bool(args.portable))
    if args.compare:
        compare_views(args.compare.resolve(), out)
