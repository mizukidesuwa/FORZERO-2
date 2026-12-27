"""Inspect a paved stop facing the first shop facade in a local map."""
import argparse
import json
import math
from pathlib import Path
import struct

from compare_frames import motion, run
from render_samples import capture
from runtime_content import ROOT


def shop(scene):
    data = (ROOT/'assets/maps'/scene/'scene.fzmesh').read_bytes()
    magic, version, count = struct.unpack_from('<4sII', data)
    if magic != b'FZMS' or version not in (4, 5):
        raise ValueError('Expected a local FZMS v4/v5 mesh')
    for i in range(count):
        _, material, nv, _, _, start, _ = struct.unpack_from(
            '<32sIIIIQQ', data, (156 if version == 4 else 280) + 64*i)
        if material != 0:
            continue
        previous = None
        for vertex in struct.iter_unpack('<11f', memoryview(data)[start:start+44*nv]):
            # A horizontal sill spanning multiple windows in the shop family.
            if (previous and previous[9] == 384 and 386 <= vertex[9] < 512
                    and previous[10] == vertex[10] == -32 and previous[3:6] == vertex[3:6]):
                x, z = (previous[0]+vertex[0])/2, (previous[2]+vertex[2])/2
                dx, dz = vertex[3], vertex[5]
                return f'--script-start={x+6*dx},{z+6*dz},{math.atan2(-dz, -dx)}'
            previous = vertex
    raise ValueError('No suitable shop frontage')


def inspect(build, scene, out, source):
    start = shop(scene)
    switches = ['--headless', '--sky-lighting', '--place-dressing', '--trace-puddles', start]
    for case, weather in [('wet','rain'), ('dry','clear'), ('off','rain')]:
        dest = out/case
        capture(build, dest, scene, switches + ([] if case == 'off' else ['--surface-response']),
                '20:15', weather, (20, 40, 60), source, camera='first')
        rows = [json.loads(line) for line in (dest/'puddle_trace.jsonl').read_text().splitlines()]
        if [row['tick'] for row in rows] != list(range(1,61)) or any(
                not row['grounded'] or not row['paved'] or abs(row['speed']) > .05 for row in rows):
            raise ValueError(f'Lost stationary control at {dest}')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build',type=Path,default=Path('build'))
    parser.add_argument('--scene',default='bloomsbury')
    parser.add_argument('--out',type=Path,required=True)
    parser.add_argument('--reference-build',type=Path)
    args = parser.parse_args()
    out = ROOT/args.out
    out.mkdir(parents=True,exist_ok=False)
    source = out/'parked.jsonl'
    source.write_text(json.dumps(dict(tick=0,tMs=0,gas=False,gasPressure=0,brake=False,brakePressure=0,
                                      digitalBrake=False,steering=0,left=False,right=False,sprint=False,
                                      brakePress=0))+'\n',encoding='utf8')
    inspect(args.build,args.scene,out/'current',source)
    if args.reference_build:
        inspect(args.reference_build,args.scene,out/'before',source)
        traces = motion(out/'before',out/'current')
        frames = run(out/'before',out/'current')
        if (len(traces)!=3 or any(t['changed'] or t['frames']!=30 for t in traces)
                or len(frames)!=9 or any(bool(f['max']) != f['name'].startswith('wet/') for f in frames)):
            raise ValueError('Expected wet display changes only and the same stationary ride')
        (out/'report.json').write_text(json.dumps(dict(traces=traces,frames=frames),indent=2),encoding='utf8')
