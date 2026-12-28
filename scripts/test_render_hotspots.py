"""Check that diagnostics keep repeats separate and cannot silently downgrade the SSAO probe."""
import json
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

from measure_performance import split_ao_ms
from render_hotspots import aligned_tail, analyze, refresh_groups, shadow_tail


def trace(first_ms=10, last_ms=10, last_refresh=(0, 0, 0)):
    lines = [
        "app exited cleanly: adapter=[GPU] driver=vulkan map=test drawable=1600x900 render=1600x900 "
        "quality=clear scale=100 present=offscreen hdr=hdr time=20:00 weather=rain ticks=244 "
        "validFrames=122 skippedFrames=0 ws=1 peak=1 priv=1",
        "[FIELDS] frame,tick,x,z,interval,font_bytes,font_wait,gate_bytes,field,main_draws,main_tris,"
        "sign_draws,sign_tris,shadow_draws,shadow_tris,shadow,reflection,"
        "scene_pre_wet_ms,ssao_ms,ssao_raw_ms,ssao_blur_ms",
    ]
    for i in range(1, 123):
        timing = "8,7,4,3" if i <= 120 else "4,3,2,1"
        ms = first_ms if i == 121 else last_ms if i == 122 else 10
        field, shadow, reflection = last_refresh if i == 122 else (0, 0, 0)
        lines.append(f"[FRAME] {i},{i*2},{i},0,{ms},0,0,0,{field},1,2,3,4,5,6,{shadow},{reflection},{timing}")
    lines += ["[STATS] samples=2", "[GPU-STAGES] shadow=1.5 preWet=4 ssao=3"]
    return "\n".join(lines)


class HotspotTest(unittest.TestCase):
    def test_all_speeds_rank_before_grouping(self):
        rows = [dict(frame=i+121, interval=10, shadow=0, reflection=0, field=0)
                for i in range(101)]
        rows[0].update(interval=25, shadow=1, reflection=1, field=1)
        rows[1].update(interval=24, reflection=1)
        rows[2].update(interval=23, shadow=1, reflection=1)
        stats = refresh_groups(rows, False)
        self.assertEqual(stats['tail_frames'], [121, 122])
        self.assertEqual(stats['tail_shadow_reflection'], 1)
        self.assertEqual(stats['interval_ms']['p99'], 24)
        groups = {(g['shadow'],g['reflection'],g['field']): g for g in stats['groups']}
        self.assertEqual(groups[0,0,0]['interval_ms']['count'], 98)
        self.assertEqual(groups[1,1,1]['tail_count'], 1)
        self.assertEqual(groups[1,1,0]['tail_count'], 0)
        self.assertEqual(groups[0,1,0]['tail_count'], 1)
        self.assertNotIn('reflect_ms', groups[0,1,0])

    def test_paced_ride_keeps_slow_frames_and_per_run_tail(self):
        with TemporaryDirectory() as folder:
            paths = [Path(folder)/name for name in ('a.log', 'b.log')]
            for path, last_ms in zip(paths, (15, 9)):
                # Nonuniform tick steps disqualify both measured frames
                # from the fixed-step high-speed analysis.
                text = trace(10, last_ms, (0,1,1)).replace('121,242,','121,241,')
                path.write_text(text, encoding='utf8')
            stats = analyze(paths)
            self.assertEqual(stats['fast_40_kmh']['fast'], 0)
            a, b = (stats['all_speeds'][str(p)] for p in paths)
            self.assertEqual(a['interval_ms']['count'], 2)
            self.assertEqual(a['tail_shadow_reflection'], 1)
            self.assertEqual(b['tail_shadow_reflection'], 0)
            self.assertEqual(a['groups'][1]['ssao_ms'], 3)
            self.assertNotIn('shadow_ms', a['groups'][1])

    def test_shadow_groups_require_valid_stage_times(self):
        lines = trace(last_refresh=(0, 1, 1)).splitlines()
        for i, line in enumerate(lines):
            if line.startswith('[FIELDS]'):
                lines[i] += ',shadow_ms'
            if line.startswith('[FRAME]'):
                lines[i] += ',2' if line.startswith('[FRAME] 122,') else ',1'
        with TemporaryDirectory() as folder:
            path = Path(folder)/'probe.log'
            path.write_text('\n'.join(lines), encoding='utf8')
            groups = analyze([path])['all_speeds'][str(path)]['groups']
            self.assertEqual([group['shadow_ms'] for group in groups], [1, 2])
            path.write_text('\n'.join(lines).replace('shadow=1.5', 'shadow=1.6'), encoding='utf8')
            with self.assertRaisesRegex(ValueError, 'shadow_ms'):
                analyze([path])

    def test_filtered_neighbors_and_tail_rounding(self):
        rows = [dict(frame=i+1, tick=2*i, x=i, z=0, interval=500 if i<120 else 10,
                     field=0, shadow=0, reflection=0) for i in range(221)]
        rows[120].update(interval=30, shadow=1)
        rows[121].update(interval=20, field=1)
        rows[122].update(interval=18, reflection=1)
        rows[123].update(interval=12)
        stats = shadow_tail(rows)
        self.assertEqual(stats['fast'], 101)
        self.assertEqual(stats['tail_frames'], [121, 122])
        self.assertEqual(stats['tail_shadow'], 1)
        self.assertEqual(stats['shadow_delta_ms'], 19)
        self.assertEqual(stats['reflection_matched'], 1)
        self.assertEqual(stats['reflection_delta_ms'], 7)
        rows[122]['shadow'] = 1
        self.assertIsNone(shadow_tail(rows)['reflection_delta_ms'])
        rows[-1]['tick'] -= 2
        self.assertEqual(shadow_tail(rows)['tail'], 1)

    def test_rank_aligned_medians_before_selecting_slowest_frames(self):
        runs = [dict(intervals={121: ms, 122: 15}) for ms in (10, 75, 9)]
        self.assertEqual(aligned_tail(runs), [dict(frame=122, median_ms=15, per_run_ms=[15, 15, 15])])
        self.assertEqual(aligned_tail([dict(intervals={})]), [])
        runs[0]['intervals'] = {121: 10, 123: 15}
        with self.assertRaises(ValueError):
            aligned_tail(runs)

    def test_aligned_refresh_counts_use_matching_positions(self):
        with TemporaryDirectory() as folder:
            logs = []
            for i, (ms, flags) in enumerate([(10, (1, 1, 0)), (11, (1, 0, 1)), (25, (1, 1, 1))]):
                path = Path(folder)/f'{i}.log'
                path.write_text(trace(ms, 15, flags), encoding='utf8')
                logs.append(path)
            top, = analyze(logs)['aligned_fast_tail']
            self.assertEqual(top['frame'], 122)
            self.assertEqual(top['refresh_runs'], dict(shadow=2, field=3, reflection=2))

    def test_reflection_cost_only_counts_refreshes(self):
        with TemporaryDirectory() as folder:
            log = Path(folder)/'run.log'
            lines = trace(last_refresh=(0, 0, 1)).splitlines()
            lines[1] += ',reflect_ms,reflect_draws,reflect_tris,reflected_sign_faces'
            for i, line in enumerate(lines):
                if line.startswith('[FRAME] '):
                    lines[i] += ',2,3,100,8' if line.startswith('[FRAME] 122,') else ',0,0,0,0'
            lines[-1] += ' reflect=1'
            full = '\n'.join(lines)
            log.write_text(full, encoding='utf8')
            timing = analyze([log])['median']
            self.assertEqual(timing['fast_refresh_reflect_ms'], 2)
            self.assertEqual(timing['fast_refresh_reflect_tris'], 100)
            self.assertEqual(timing['reflect_ms'], 1)
            for bad in (full.replace('reflect=1', 'reflect=2'), full.replace(',2,3,100,8', ',0,3,100,8')):
                log.write_text(bad, encoding='utf8')
                with self.assertRaises(ValueError):
                    analyze([log])

    def test_fence_probe_requires_both_stages_on_every_frame(self):
        ok = dict(ssao_raw_ms=1.20001, ssao_blur_ms=.2, ssao_ms=1.4)
        for bad in [{}, dict(ok, ssao_raw_ms=0), dict(ok, ssao_blur_ms=float('nan')),
                    dict(ok, ssao_ms=1.5)]:
            with self.assertRaises(ValueError):
                split_ao_ms([ok, bad])

    def test_repeats_exclude_warmup_and_reject_mixed_runs(self):
        with TemporaryDirectory() as folder:
            a, b = (Path(folder)/name for name in ('a.log', 'b.log'))
            a.write_text(trace(), encoding='utf8')
            b.write_text(trace(), encoding='utf8')
            stats = analyze([a, b])
            self.assertEqual(stats['settings']['mode'], 'stages-ao')
            self.assertEqual(stats['median']['ssao_raw_ms'], 2)
            self.assertEqual(stats['median']['ssao_blur_ms'], 1)
            self.assertEqual(stats['fast_40_kmh']['tail'], 2)
            for bad in (trace().replace('4,3,2,1', '4,3,0,0'), trace().replace('122,244,122', '122,244,124'),
                        trace().replace('samples=2', 'samples=1')):
                b.write_text(bad, encoding='utf8')
                with self.assertRaises(ValueError):
                    analyze([a, b])
            meta = [dict(log=a.name, gpu='stages-ao', capture=True)]
            (Path(folder)/'report.json').write_text(json.dumps(meta), encoding='utf8')
            with self.assertRaises(ValueError):
                analyze([a])
