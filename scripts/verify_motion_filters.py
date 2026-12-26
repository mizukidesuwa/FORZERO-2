"""Compare temporal geometry rejection and RGB on matching deterministic rides."""
import argparse
import json
from pathlib import Path
from statistics import mean

from PIL import Image, ImageChops, ImageFilter, ImageStat
from compare_frames import compare, motion
from render_samples import ROOT, capture


def regions(dest):
    # The last ten frames in this fixed camera trace, at 960 x 540.
    # Includes image motion, not a motion-compensated perceptual score.
    zones = dict(line=(530,310,580,513),crown=(646,136,798,241),
                 rail=(673,260,918,365),wheel=(434,377,475,440))
    result = {}
    for key in ('off','temporal','filter','combined'):
        files = sorted((dest/key).glob('*.bmp'))[-10:]
        frames = [read_frame(f).convert('L') for f in files]
        result[key] = {}
        for label, rect in zones.items():
            samples = [f.crop(rect).tobytes() for f in frames]
            values = (abs(a-2*b+c) for i in range(len(samples)-2)
                      for a,b,c in zip(*samples[i:i+3]))
            result[key][label] = round(mean(values),5)
    return dict(zones=zones, secondDifference=result)


def read_frame(path):
    with Image.open(path) as src:
        return src.convert('RGB')


def masked_error(delta, tags, color):
    mask = ImageChops.difference(tags, Image.new('RGB', tags.size, color))
    r, g, b = mask.split()
    mask = ImageChops.lighter(r, ImageChops.lighter(g, b)).point([255]+[0]*255)
    pixels = mask.histogram()[255]
    stats = {'pixels': pixels}
    # The four diagonals and the FXAA tangent have a footprint outside a
    # single rejected pixel. Preserve both raw and interior error numbers.
    for name in ('full', 'inside'):
        if name == 'inside':
            mask = mask.filter(ImageFilter.MinFilter(5))
        if mask.getbbox():
            value = ImageStat.Stat(delta, mask)
            stats[name] = {'count':value.count[0], 'mae':sum(value.mean)/3,
                           'max':max(x[1] for x in value.extrema)}
    return stats


def check(dest, ticks):
    off, temporal, probe = [dest / name for name in ('off', 'temporal', 'probe')]
    for path in (temporal, probe, dest / 'filter', dest / 'combined'):
        if any(m['changed'] for m in motion(off, path)):
            raise RuntimeError(f'Camera or simulation diverged at {path}')
    rows = []
    for i, tick in enumerate(ticks, 1):
        name = f'frame-{i:02d}-tick{tick}.bmp'
        metadata = json.loads((temporal / name).with_suffix('.lighting.json').read_text('utf8'))
        diagnostic = json.loads((probe / name).with_suffix('.lighting.json').read_text('utf8'))
        if not diagnostic['historyProbe'] or not metadata['temporal'] or metadata['historyProbe']:
            raise RuntimeError('History probe or temporal path unavailable')
        a, b, tags = map(read_frame, [off/name, temporal/name, probe/name])
        delta = ImageChops.difference(a, b)
        row = dict(tick=tick, reused=metadata['historyReused'],
                   temporal=compare(off/name,temporal/name),
                   filter=compare(off/name,dest/'filter'/name),
                   combined=compare(off/name,dest/'combined'/name))
        if not row['reused'] and row['temporal']['max']:
            raise RuntimeError('Rejected frame differs from original')
        for label, color in [('depth',(255,255,0)), ('revealed',(255,0,0)),
                             ('moving',(0,0,255)), ('eligible',(0,255,0))]:
            row[label] = masked_error(delta, tags, color)
        rows.append(row)
    if rows[0]['reused'] or not any(row['eligible']['pixels'] for row in rows):
        raise RuntimeError('History did not reset and recover')
    return rows


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build',type=Path,default=Path('build'))
    parser.add_argument('--name',required=True)
    parser.add_argument('--analyze-only',action='store_true')
    args = parser.parse_args()
    if not args.name.replace('-','').replace('_','').isalnum():
        parser.error('Invalid folder name')
    out = ROOT / 'build/performance' / args.name
    out.mkdir(parents=True, exist_ok=args.analyze_only)
    idle = out/'idle.jsonl'
    if not args.analyze_only:
        idle.write_text(json.dumps(dict(tick=0,tMs=0,gas=False,gasPressure=0,brake=False,
            brakePressure=0,digitalBrake=False,steering=0,left=False,right=False,
            sprint=False,brakePress=0))+'\n',encoding='utf8')
    report = {}
    for scene, ticks, inputs in [
        ('idle',(2,4,6,20,22,24),idle),
        ('ride',(2,4,6,*range(620,640,2)),'baselines/hk-dam-r5/drive_inputs.jsonl')]:
        dest = out/scene
        if not args.analyze_only:
            for name,flags in [('off',[]),('temporal',['--temporal']),('probe',['--temporal']),
                               ('filter',['--motion-filter']),('combined',['--temporal','--motion-filter'])]:
                capture(args.build, dest/name, 'tai-tam-tuk', flags, ticks=ticks,
                        inputs=inputs, probe=name=='probe')
        report[scene] = check(dest,ticks)
        (out/'report.json').write_text(json.dumps(report,indent=2),encoding='utf8')
    if sum(row['revealed']['pixels']>0 for row in report['ride'])<2:
        raise RuntimeError('No repeated disocclusion coverage')
    (out/'regions.json').write_text(json.dumps(regions(out/'ride'),indent=2),encoding='utf8')


if __name__=='__main__':
    main()
