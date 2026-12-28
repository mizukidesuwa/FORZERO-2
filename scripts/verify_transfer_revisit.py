"""Check cold, warm and edited player lighting with independent native clients."""
import argparse
import json
from pathlib import Path
import subprocess
import time

from compare_frames import motion, run
from render_samples import capture
from runtime_content import ROOT


def ride(build, folder, source, enabled, expected):
    switches = ['--headless', '--sky-lighting', '--surface-response']
    if enabled:
        switches.append('--transfer-lighting')
    original = source.read_bytes()
    capture(build, folder, source.as_posix(), switches, ticks=(10, 180, 360))
    if source.read_bytes() != original:
        raise ValueError(f'Client changed the player source {source}')
    frames = [json.loads(p.read_text(encoding='utf8')) for p in sorted(folder.glob('*.lighting.json'))]
    if len(frames) != 3 or any(f['transferLighting'] != expected for f in frames):
        raise ValueError(f'Unexpected lighting state or a mid-ride switch in {folder}')
    identities = {(f['map'], f['revision'], int(f['meshCrc'])) for f in frames}
    if len(identities) != 1:
        raise ValueError(f'Unexpected map identity change in {folder}')
    return identities.pop()


def check_pixels(out):
    results = {}
    for source, target in [('first-cold', 'first-warm'), ('edited-cold', 'edited-warm'), ('edited-cold', 'off')]:
        results[source+' '+target] = run(out/source, out/target)
    (out/'rgb.json').write_text(json.dumps(results, indent=2), encoding='utf8')
    if any(row['max'] for row in results['edited-cold off']):
        raise ValueError('Unfinished lighting changed the initial ride')


def verify_attached(build, out, document):
    source, copy = out/'original.json', out/'attached.json'
    original = json.dumps(document, indent=2).encode('utf8')
    source.write_bytes(original)
    command = [ROOT/build/'forzero_transfer.exe', '--attach', source, copy]
    subprocess.run(command, cwd=ROOT, check=True)
    attached = copy.read_bytes()
    if (subprocess.run(command, cwd=ROOT).returncode == 0 or copy.read_bytes() != attached
            or source.read_bytes() != original):
        raise ValueError('Authoring must preserve both existing files')
    plain = json.loads(attached)
    data = plain.pop('lightingTransfer')
    if plain != document or not bytes.fromhex(data).startswith(b'FZTR'):
        raise ValueError('Unexpected map or cache in the attached copy')
    first = ride(build, out/'on', copy, True, True)
    if first != ride(build, out/'off', copy, False, False):
        raise ValueError('Disabling author lighting changed the map')
    for name, field in [('unsupported', data[:8]+'ffffffff'+data[16:]),
                        ('corrupt', data[:-1]+('0' if data[-1]!='0' else '1')),
                        ('edited', data)]:
        variant = dict(document, lightingTransfer=field)
        if name == 'edited':
            variant['assets'][-1]['x'] = 48
        target = out/(name+'.json')
        target.write_text(json.dumps(variant), encoding='utf8')
        identity = ride(build, out/name, target, True, False)
        if first[:2] != identity[:2] or (first[2] != identity[2]) != (name == 'edited'):
            raise ValueError(f'Unexpected identity for {name}')
    for name in ('on', 'unsupported', 'corrupt'):
        rows = motion(out/'off', out/name)
        if len(rows) != 1 or rows[0]['frames'] != 180 or rows[0]['changed']:
            raise ValueError(f'Incomplete or changed motion for {name}')
        if name != 'on' and any(row['max'] for row in run(out/'off', out/name)):
            raise ValueError(f'Unexpected fallback pixels for {name}')
    print('PASS attached map on first visit, disabled, unsupported, corrupt and edited', first)


def verify(build, out, attached=False):
    out.mkdir(parents=True, exist_ok=False)
    document = json.loads((ROOT/'tools/map-kit/scripts/fixtures/harbor-ugc.json').read_text(encoding='utf8'))
    # Use an unused revision so this test never has to erase a pre-existing cache.
    document['mapRevision'] = str(time.time_ns())
    if attached:
        verify_attached(build, out, document)
        return
    identities = []
    for variant in ('first', 'edited'):
        if variant == 'edited':
            # Move a non-colliding barrier far enough to change occupied probe cells.
            document['assets'][-1]['x'] = 48
        source = out/(variant+'.json')
        source.write_text(json.dumps(document, indent=2), encoding='utf8')
        cold, warm = out/(variant+'-cold'), out/(variant+'-warm')
        identity = ride(build, cold, source, True, False)
        if identity != ride(build, warm, source, True, True):
            raise ValueError('Different map on revisit')
        if variant == 'edited' and identity != ride(build, out/'off', source, False, False):
            raise ValueError('Different map when lighting is disabled')
        for target in ([warm, out/'off'] if variant == 'edited' else [warm]):
            rows = motion(cold, target)
            if len(rows) != 1 or rows[0]['frames'] != 180 or rows[0]['changed']:
                raise ValueError(f'Incomplete or changed motion in {target}')
        identities.append(identity)
    check_pixels(out)
    before, after = identities
    if before[:2] != after[:2] or before[2] == after[2]:
        raise ValueError(f'Expected a changed mesh at the same revision, got {identities}')
    print('PASS cold, warm, edited, revisited and disabled', identities)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build', type=Path, default=Path('build'))
    parser.add_argument('--out', type=Path, required=True)
    parser.add_argument('--attached', action='store_true', help='Exercise an authored copy and fallback cases')
    args = parser.parse_args()
    verify(args.build, ROOT/args.out, args.attached)
