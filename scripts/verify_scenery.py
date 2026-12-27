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


def rides(build, dest, *, riders=False, atlas=False, landmarks=False, portable=False):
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
    parser.add_argument('--out', required=True, type=Path, help='A new folder for the native captures')
    parser.add_argument('--compare', type=Path, help='Earlier capture directory to check for motion changes')
    args = parser.parse_args()
    out = args.out.resolve()
    rides(args.portable.resolve() if args.portable else args.build, out,
          riders=args.riders, atlas=args.atlas, landmarks=args.landmarks, portable=bool(args.portable))
    if args.compare:
        compare_views(args.compare.resolve(), out)
