"""Capture deterministic outdoor frames and the matching offline lighting metadata."""
import argparse
import json
import os
from pathlib import Path
import subprocess
from ride_capture import read_motion
from runtime_content import ROOT, checked


def capture(build, dest, scene, switches, time='12:00', sky='clear', ticks=(360,),
            inputs='tools/render/ride.jsonl',probe=False, *,
            size=(960,540), camera='third', low_power=True, quality='clear', runtime_root=None):
    dest.mkdir(parents=True,exist_ok=False)
    if runtime_root is not None:
        # A portable build reads assets from its own directory. Test inputs
        # stay in the checkout and outputs stay in the caller's scratch space.
        inputs = (ROOT / inputs).resolve()
        dest = dest.resolve()
    map_arg = '--preview-map='+scene if scene.endswith('.json') else '--map='+scene
    cmd=[str(checked(ROOT/build/'FORZERO 2.exe')),map_arg,'--no-audio',
         '--present-mode=immediate','--quality='+quality,'--width='+str(size[0]),'--height='+str(size[1]),
         '--camera='+camera,'--script-inputs='+str(inputs),
         '--trace-camera','--sky='+sky,'--time='+time,'--save-dir='+(dest/'profile').as_posix(),
         '--capture-dir='+dest.as_posix(),'--capture-ticks='+','.join(map(str,ticks)),
         '--exit-after-ticks='+str(ticks[-1]),*switches]
    if low_power: cmd.append('--low-power')
    print(dest,flush=True)
    (dest/'command.json').write_text(json.dumps(cmd,indent=2),encoding='utf-8')
    with (dest/'capture.log').open('xb') as log:
        subprocess.run(cmd,check=True,cwd=runtime_root or ROOT,timeout=180,stdout=log,stderr=subprocess.STDOUT,
                       env=dict(os.environ,FZ_LIGHTING_REFERENCE='1',FZ_HISTORY_PROBE='1' if probe else '0'),
                       creationflags=getattr(subprocess,'CREATE_NO_WINDOW',0))
    for i,tick in enumerate(ticks,1):
        bmp=checked(dest/f'frame-{i:02d}-tick{tick}.bmp')
        record=json.loads(bmp.with_suffix('.lighting.json').read_text(encoding='utf-8'))
        if (record['version']!=1 or (record['camera']['width'],record['camera']['height'])!=size
                or (scene in ('whut','tai-tam-tuk') and record['transferLighting']!=('--transfer-lighting' in switches))
                or record['skyLighting']!=('--sky-lighting' in switches)
                or record['surfaceResponse']!=('--surface-response' in switches)
                or (not scene.endswith('.json') and record['map']!=scene)):
            raise ValueError(f'Unexpected capture parameters for {bmp}')
    return read_motion(dest, ticks[-1])


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--build',type=Path,default=Path('build'))
    p.add_argument('--name',required=True)
    p.add_argument('--reference-only',action='store_true')
    p.add_argument('--transfer-lighting',action='store_true')
    args=p.parse_args()
    if not args.name.replace('-','').replace('_','').isalnum(): p.error('Use a new folder name')
    out=ROOT/'build/performance'/args.name
    out.mkdir(parents=True,exist_ok=False)
    lit=['--sky-lighting','--surface-response']
    if args.transfer_lighting: lit.append('--transfer-lighting')
    for scene in ('tai-tam-tuk','whut'):
        capture(args.build,out/scene,scene,lit)
    if not args.reference_only:
        capture(args.build,out/'disabled','whut',[])
        capture(args.build,out/'sunset','tai-tam-tuk',lit,'17:50','cloudy')
        capture(args.build,out/'rain','bloomsbury',lit,'20:00','rain')
        capture(args.build,out/'player','tools/map-kit/scripts/fixtures/harbor-ugc.json',lit)
