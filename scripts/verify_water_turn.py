"""Track the red sails and their reflection through a first-person turn."""
import argparse
import json
from pathlib import Path

from PIL import Image, ImageChops

from render_samples import capture
from runtime_content import ROOT


def red_center(image, top, bottom):
    # Separate the sails from the lake and sky in this fixed daylight view.
    red, green, _ = image.crop((0, top, 450, bottom)).convert('RGB').split()
    pixels = ImageChops.subtract(red, green).tobytes()
    xs = [i % red.width for i, value in enumerate(pixels) if value > 16]
    if len(xs) < 200:
        raise ValueError(f'Lost red sails in rows {top} to {bottom}')
    return sum(xs) / len(xs)


def verify(build, out):
    out.mkdir(parents=True, exist_ok=False)
    ticks = range(148, 200, 2)
    inputs = out/'turn.jsonl'
    with inputs.open('x', encoding='utf8') as stream:
        for tick in range(ticks[-1]+1):
            row = dict(tick=tick, tMs=tick*1000/120, gas=True, gasPressure=1,
                       brake=False, brakePressure=0, digitalBrake=False, brakePress=0,
                       steering=.37 if tick >= 85 else 0, left=False, right=tick >= 85, sprint=False)
            print(json.dumps(row), file=stream)
    folder = out/'harbour'
    capture(build, folder, 'tai-tam-tuk',
            ['--headless', '--isolate-script-input', '--perf-frames', '--sky-lighting',
             '--surface-response', '--place-dressing', '--script-start=60,185,1.42'],
            ticks=ticks, inputs=inputs, camera='first', size=(960, 540), quality='clear', low_power=False)
    lines = (folder/'capture.log').read_text(encoding='utf8').splitlines()
    keys = next(line for line in lines if line.startswith('[FIELDS] ')).split()[1].split(',')
    frames = [dict(zip(keys, line[8:].split(','), strict=True)) for line in lines if line.startswith('[FRAME] ')]
    if [int(f['tick']) for f in frames] != list(range(2, ticks[-1]+1, 2)):
        raise ValueError('Incomplete turn trace')
    samples = []
    for index, tick in enumerate(ticks, 1):
        with Image.open(folder/f'frame-{index:02d}-tick{tick}.bmp') as image:
            samples.append(dict(tick=tick, refreshed=int(frames[tick//2-1]['reflection']),
                                sail=red_center(image, 116, 218), mirror=red_center(image, 260, 314)))
    # Compare displacements, not absolute positions. Waves distort the
    # silhouette and the shore hides part of the reflected sail.
    drift = [row['mirror']-row['sail'] for row in samples]
    peak = max(abs(a-b) for a, b in zip(drift, drift[1:]))
    reused = sum(row['refreshed'] == 0 for row in samples)
    report = dict(reused=reused, peakStepErrorPx=peak, samples=samples)
    (out/'report.json').write_text(json.dumps(report, indent=2), encoding='utf8')
    print(f'{reused}/{len(samples)} reused, peak displacement error {peak:.2f} px')
    if reused < len(samples)//3 or reused == len(samples) or samples[0]['sail']-samples[-1]['sail'] < 120:
        raise ValueError('Expected a moving sail and both refreshed and reused reflections')
    if peak > 4:
        raise ValueError('Reflection failed to follow the sail during the turn')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build', type=Path, default=Path('build'))
    parser.add_argument('--out', type=Path, required=True)
    args = parser.parse_args()
    verify(args.build, ROOT/args.out)
