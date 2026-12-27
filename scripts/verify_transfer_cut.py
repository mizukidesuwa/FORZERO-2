"""Verify one-shot activation on a real low-speed camera cut in a dense player map."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import time

from runtime_content import ROOT


def scene():
    doc = json.loads((ROOT/'tools/map-kit/scripts/fixtures/harbor-ugc.json').read_text(encoding='utf8'))
    doc['mapRevision'] = str(time.time_ns())
    doc['assetVersion'] = 7
    doc['assets'].extend(dict(id='colonial-house', x=x, z=z, width=12, depth=8, height=10,
                              style='brick', yaw=0)
                         for x in range(8, 92, 13) for z in (-9, 9))
    return json.dumps(doc, indent=2).encode('utf8')


def inspect(dest, variant):
    log = (dest/'client.log').read_text(encoding='utf8', errors='replace')
    if ('[PASS] SDL QSS 2' not in log or 'skippedFrames=0' not in log
            or log.count('Transfer cache adopted on camera cut') != int(variant == 'cold')):
        raise ValueError(f'Unexpected camera cut in {dest}')
    columns, = [line[9:].split(',') for line in log.splitlines() if line.startswith('[FIELDS] ')]
    frames = [dict(zip(columns, line[8:].split(','), strict=True))
              for line in log.splitlines() if line.startswith('[FRAME] ')]
    if not frames or f'validFrames={len(frames)} ' not in log:
        raise ValueError(f'Incomplete frame trace in {dest}')
    uploaded = [row for row in frames if int(row['transfer_bytes'])]
    if [int(r['transfer_bytes']) for r in uploaded] != ([] if variant == 'off' else [256*256*4]):
        raise ValueError(f'Unexpected transfer uploads in {dest}')
    if uploaded and int(uploaded[0]['history_reused']):
        raise ValueError('Reused history on a camera cut')
    before = ['01-try', '01-side', '02-drop', '03-ride', '04-pedal']
    after = ['04-grips', '04-braking', '05-default']
    keys = set()
    for name in before + after:
        info = json.loads((dest/(name+'.lighting.json')).read_text(encoding='utf8'))
        keys.add((info['map'], info['revision'], info['meshCrc']))
        if name == '04-grips' and info['historyReused']:
            raise ValueError('Expected fresh camera history in first-person view')
        expected = variant == 'warm' or (variant == 'cold' and name in after)
        if info['transferLighting'] != expected or not info['temporal']:
            raise ValueError(f'Unexpected actual lighting or temporal state at {dest/name}')
    identity, = keys
    print(variant, identity, len(frames), 'frames, upload frames', [r['frame'] for r in uploaded])
    return identity


def verify(build, out):
    out.mkdir(parents=True, exist_ok=False)
    source = out/'street.json'
    original = scene()
    source.write_bytes(original)
    identities = set()
    for variant in ('cold', 'warm', 'off'):
        dest = out/variant
        dest.mkdir()
        # The production skin flow pedals, presses V, brakes and switches back to the default skin.
        cmd = [str(ROOT/build/'FORZERO 2.exe'), '--preview-map='+source.as_posix(), '--headless',
               '--no-audio', '--low-power', '--verify-skin', '--quality=clear', '--width=960',
               '--height=540', '--temporal', '--perf-frames', '--capture-dir='+dest.as_posix()]
        if variant != 'off':
            cmd.append('--transfer-lighting')
        with (dest/'client.log').open('xb') as log:
            subprocess.run(cmd, check=True, cwd=ROOT, timeout=90, env=dict(os.environ, FZ_LIGHTING_REFERENCE='1'),
                           stdout=log, stderr=subprocess.STDOUT, creationflags=getattr(subprocess, 'CREATE_NO_WINDOW', 0))
        if source.read_bytes() != original:
            raise ValueError('Client changed player source')
        identities.add(inspect(dest, variant))
    if len(identities) != 1:
        raise ValueError(f'Inconsistent mesh across processes: {identities}')
    print('PASS cold camera cut, warm revisit and disabled lighting')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build', type=Path, default=Path('build'))
    parser.add_argument('--out', type=Path, required=True)
    opts = parser.parse_args()
    verify(opts.build, ROOT/opts.out)
