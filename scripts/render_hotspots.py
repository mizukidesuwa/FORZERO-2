"""Diagnose one offscreen ride across repeats. Fence waits include submission and synchronization.

python -B scripts/render_hotspots.py "build/performance/my-run/avenue-low-off-*.log"
"""
import argparse
from collections import Counter, defaultdict
from glob import glob
import json
import math
from pathlib import Path
from statistics import mean, median

from compare_performance import signature
from measure_performance import distribution, fast_frames, fields, split_ao_ms, summarize


def refresh_groups(samples, stage):
    """Count coincident updates in the slowest 1% of the whole run.

    A paced ride can stay below 40 km/h and advance by varying tick counts.
    Rank once before grouping, so small groups do not get their own tail.
    """
    ranked = sorted(samples, key=lambda r: -r['interval'])
    tail = ranked[:(len(ranked)+99)//100]
    flags = ('shadow', 'reflection', 'field')
    groups = defaultdict(list)
    for row in ranked:
        groups[tuple(row[k] for k in flags)].append(row)
    tail_ids = {r['frame'] for r in tail}
    result = []
    for key, group in sorted(groups.items()):
        item = dict(zip(flags, key))
        item['interval_ms'] = distribution(r['interval'] for r in group)
        item['tail_count'] = sum(r['frame'] in tail_ids for r in group)
        if stage:
            # Some archives have only per-run means. Do not infer group
            # timings from them, or report disabled probes as zero cost.
            for name in ('shadow_ms', 'reflect_ms', 'scene_pre_wet_ms', 'ssao_ms'):
                if name in group[0] and (name != 'reflect_ms' or item['reflection']):
                    item[name] = mean(r[name] for r in group)
        result.append(item)
    return dict(interval_ms=distribution(r['interval'] for r in ranked),
                tail_frames=[r['frame'] for r in tail],
                tail_shadow_reflection=sum(r['shadow'] and r['reflection'] for r in tail),
                groups=result)


def shadow_tail(frames):
    fast = sorted(fast_frames(frames), key=lambda r: -r['interval'])
    tail = fast[:(len(fast)+99)//100]
    refreshes = [r for r in fast if r['shadow']]
    deltas = []
    for row in refreshes:
        i = row['frame'] - 1
        nearby = [r['interval'] for r in frames[max(120, i-4):i+5]
                  if not r['shadow'] and not r['field'] and r['reflection'] == row['reflection']]
        if nearby:
            deltas.append(row['interval'] - median(nearby))
    # Compare within the same high-speed window, excluding field and far
    # shadow updates on both sides. Keep all frames in the actual tail.
    fast_ids = {r['frame'] for r in fast}
    mirrors = [r for r in fast if r['reflection']]
    mirror_deltas = []
    for row in mirrors:
        if row['shadow'] or row['field']:
            continue
        i = row['frame'] - 1
        nearby = [r['interval'] for r in frames[max(120, i-2):i+3]
                  if r['frame'] in fast_ids and not r['reflection'] and not r['shadow'] and not r['field']]
        if nearby:
            mirror_deltas.append(row['interval'] - median(nearby))
    return dict(fast=len(fast), shadow=len(refreshes), tail=len(tail),
                reflection=len(mirrors), reflection_matched=len(mirror_deltas),
                reflection_delta_ms=median(mirror_deltas) if mirror_deltas else None,
                tail_shadow=sum(r['shadow'] for r in tail),
                tail_field=sum(r['field'] for r in tail),
                tail_reflection=sum(r['reflection'] for r in tail),
                tail_frames=[r['frame'] for r in tail],
                intervals={r['frame']: r['interval'] for r in fast},
                refreshes={r['frame']: (r['shadow'], r['field'], r['reflection']) for r in fast},
                matched=len(deltas), shadow_delta_ms=median(deltas) if deltas else None)


def read_run(path):
    log = path.read_text(encoding='utf8', errors='replace')
    if any(tag in log for tag in ('[COST]', '[SCENE]', '[HOP]', '[GPU-FRAME]')):
        raise ValueError(f'Use off, stages or stages-ao ride logs without additional probes in {path}')
    row = summarize(log, 'scripted', include_frames=True)
    frames = row.pop('frames')
    if row['present'] != 'offscreen' or 'trajectory' not in row:
        raise ValueError(f'Expected an offscreen ride in {path}')
    samples = frames[120:]
    if any(not math.isfinite(r['interval']) or r['interval'] <= 0 or
           any(r[k] not in (0, 1) for k in ('shadow', 'field', 'reflection')) for r in samples):
        raise ValueError(f'Invalid frame intervals or refresh flags in {path}')
    stage = [fields(line) for line in log.splitlines() if line.startswith('[GPU-STAGES] ')]
    mode = 'stages' if stage else 'off'
    timing = {'wall_ms': row['wall']['mean']}
    if stage:
        stats = [fields(s)['samples'] for s in log.splitlines() if s.startswith('[STATS] ')]
        if len(stage) != 1 or stats != [len(samples)]:
            raise ValueError(f'Incomplete stage data in {path}')
        # Archived logs only report the per-run stage means.
        timing.update(scene_pre_wet_ms=stage[0]['preWet'], shadow_ms=stage[0]['shadow'],
                      ssao_ms=stage[0]['ssao'])
        if 'scene_pre_wet_ms' in samples[0] and 'ssao_ms' not in samples[0]:
            raise ValueError(f'Missing SSAO stage in {path}')
        for key in ('scene_pre_wet_ms', 'ssao_ms', 'shadow_ms'):
            if key not in samples[0]:
                continue
            if any(not math.isfinite(r[key]) or r[key] < 0 for r in samples):
                raise ValueError(f'Invalid {key} in {path}')
            avg = mean(r[key] for r in samples)
            if not math.isclose(avg, timing[key], abs_tol=.00051):
                raise ValueError(f'Stage summary disagrees with frame data for {key} in {path}')
            timing[key] = avg
        if 'scene_pre_wet_ms' in samples[0]:
            fast = list(fast_frames(frames))
            if fast:
                timing['fast_scene_pre_wet_ms'] = mean(r['scene_pre_wet_ms'] for r in fast)
    mirror_keys = ('reflect_ms', 'reflect_draws', 'reflect_tris', 'reflected_sign_faces')
    if any(k in samples[0] for k in mirror_keys):
        if stage and 'reflect' not in stage[0]:
            raise ValueError(f'Missing reflection stage in {path}')
        for r in samples:
            if any(k not in r or not math.isfinite(r[k]) or r[k] < 0 for k in mirror_keys):
                raise ValueError(f'Incomplete reflection data in {path}')
            if (not r['reflection'] and any(r[k] for k in mirror_keys)) or (
                    (r['reflect_ms'] > 0) != bool(stage and r['reflection'])):
                raise ValueError(f'Inconsistent reflection refresh in {path}')
        refreshed = [r for r in fast_frames(frames) if r['reflection']]
        if refreshed:
            for key in mirror_keys:
                if stage or key != 'reflect_ms':
                    timing['fast_refresh_' + key] = mean(r[key] for r in refreshed)
    if stage and 'reflect' in stage[0]:
        timing['reflect_ms'] = stage[0]['reflect']
        if 'reflect_ms' in samples[0]:
            avg = mean(r['reflect_ms'] for r in samples)
            if not math.isclose(avg, timing['reflect_ms'], abs_tol=.00051):
                raise ValueError(f'Reflection summary disagrees with frame data in {path}')
            timing['reflect_ms'] = avg
    if any(r.get('ssao_raw_ms') or r.get('ssao_blur_ms') for r in samples):
        if not stage:
            raise ValueError(f'Missing stage summary in {path}')
        mode = 'stages-ao'
        timing.update(split_ao_ms(samples))

    # Raw diagnostic archives predate report.json. With a manifest, also
    # verify capture mode and prevent pooling executables or shader builds.
    manifest = path.with_name('report.json')
    meta = {}
    if manifest.is_file():
        records = json.loads(manifest.read_text(encoding='utf8'))
        matches = [r for r in records if r['log'] == path.name]
        if len(matches) != 1 or matches[0]['capture'] or matches[0]['gpu'] != mode:
            raise ValueError(f'Expected one matching timing record in {manifest} for {path.name}')
        meta = matches[0]
    row['visuals'] = meta.get('visuals', [])
    row['sky_override'] = [s for s in meta.get('command', []) if s.startswith('--sky=')]
    settings = signature('scripted', row)
    settings.update(mode=mode, sha256=meta.get('sha256'), shader_sha256=meta.get('shader_sha256'))
    return settings, timing, shadow_tail(frames), refresh_groups(samples, bool(stage))


def aligned_tail(tails):
    # Rank after alignment. A single scheduling hitch should not mask a
    # reproducible hotspot at the same camera position on every run.
    samples = [tail['intervals'] for tail in tails]
    frames = samples[0].keys()
    if any(run.keys() != frames for run in samples[1:]):
        raise ValueError('Different high-speed frame sets')
    ranked = sorted(((median(run[i] for run in samples), i) for i in frames),
                    key=lambda pair: (-pair[0], pair[1]))
    return [dict(frame=i, median_ms=ms, per_run_ms=[run[i] for run in samples])
            for ms, i in ranked[:(len(frames)+99)//100]]


def analyze(paths):
    if not paths or len(set(paths)) != len(paths):
        raise ValueError('Expected unique input logs')
    settings, timings, tails, groups = zip(*(read_run(p) for p in paths))
    if any(s != settings[0] for s in settings) or any(t.keys() != timings[0].keys() for t in timings):
        raise ValueError('Mixed devices, builds, trajectories or diagnostic modes')
    totals = {k: sum(t[k] for t in tails) for k in
              ('fast', 'shadow', 'tail', 'tail_shadow', 'tail_field', 'tail_reflection', 'matched',
               'reflection', 'reflection_matched')}
    counts = Counter(f for t in tails for f in t['tail_frames'])
    aligned = aligned_tail(tails)
    # The repeatable tail need not contain any single run's worst frames.
    # Count actual refreshes at these positions across all repetitions.
    for entry in aligned:
        flags = [t['refreshes'][entry['frame']] for t in tails]
        entry['refresh_runs'] = dict(zip(('shadow', 'field', 'reflection'), map(sum, zip(*flags))))
    return dict(settings=settings[0], runs=len(paths),
                median={k: median(t[k] for t in timings) for k in timings[0]},
                all_speeds={str(p): group for p, group in zip(paths, groups)},
                fast_40_kmh=totals, tail_frame_counts=dict(sorted(counts.items())),
                aligned_fast_tail=aligned,
                reflection_neighbor_delta_ms={str(p): t['reflection_delta_ms'] for p, t in zip(paths, tails)},
                shadow_neighbor_delta_ms={str(p): t['shadow_delta_ms'] for p, t in zip(paths, tails)})


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('logs', nargs='+', help='Logs or quoted glob patterns for one case and mode')
    args = parser.parse_args()
    files = []
    for pattern in args.logs:
        matches = sorted(glob(pattern))
        if not matches:
            parser.error('No matching logs for ' + pattern)
        files.extend(Path(p).resolve() for p in matches)
    print(json.dumps(analyze(files), indent=2, ensure_ascii=False, allow_nan=False))
