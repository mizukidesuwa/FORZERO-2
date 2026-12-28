"""Check the frame tail independently of scene timings and diagnostic outliers."""
import argparse
import json
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

from compare_performance import metrics, read, signature
from measure_performance import check_resolution, measure_runs, RIDE_FRAMES, avenue_inputs, fast_ride, summarize, shader_digest
from perf_summary import low_fps


def trace(intervals):
    frames = [500] * 120 + intervals
    lines = [
        f"app exited cleanly: adapter=[GPU] driver=vulkan map=zzu drawable=1600x900 render=1600x900 "
        f"quality=clear scale=100 present=offscreen hdr=hdr time=20:00 weather=rain ticks=0 "
        f"validFrames={len(frames)} skippedFrames=0 ws=1 peak=1 priv=1",
        "[FIELDS] frame,interval,font_bytes,font_wait,gate_bytes,field,main_draws,main_tris,"
        "sign_draws,sign_tris,shadow_draws,shadow_tris",
    ]
    for i, interval in enumerate(frames, 1):
        lines.append(f"[FRAME] {i},{interval},0,0,0,0,1,2,3,4,5,6")
        lines.append("[SCENE] probe=full static=1 props=1 sky=1 signs=1 dynamicFx=1")
    return "\n".join(lines)


class FrameTailTest(unittest.TestCase):
    def test_fsr_resolution(self):
        row=dict(drawable="1600x900",render="1067x600",scale=67,quality="clear",
                 fsr="quality",fsrActive=1,fsrSharpness=25)
        check_resolution(row,"quality",100,25)
        check_resolution(dict(row,quality="ultra"),"quality",100,25,quality="ultra")
        with self.assertRaises(ValueError):
            check_resolution(row,"quality",100,25,quality="ultra")
        with self.assertRaises(ValueError):
            check_resolution(dict(row,fsrActive=0),"quality",100,25)
        with self.assertRaises(ValueError):
            check_resolution(dict(row,render="1072x603"),"quality",100,25)
        check_resolution(dict(row,render="1600x900",scale=100,fsr="custom",fsrActive=0),"custom",100,25)

    def test_input_to_submission(self):
        def scripted(last):
            lines = trace([14, 15]).splitlines()
            lines[1] += ',work,input_submit_ms,tick,x,z'
            for i in range(1, 123):
                lines[2*i] += f',12,{last if i == 122 else 7},{i*2},{i},0'
            return '\n'.join(lines)
        row = summarize(scripted(11), 'zzu')
        self.assertEqual(row['input_submit_ms']['count'], 2)
        self.assertEqual(row['fast']['input_submit_ms']['mean'], 9)
        self.assertNotIn('input_submit_ms', summarize(trace([14, 15]), 'zzu'))
        self.assertNotIn('input_submit_ms', summarize(scripted(-1), 'gates'))
        for bad in (-1, 0, 13, 'nan'):
            with self.assertRaises(ValueError):
                summarize(scripted(bad), 'zzu')

    def test_paired_runs_preserve_clients_and_alternate(self):
        with TemporaryDirectory() as folder:
            root=Path(folder)
            old,new=root/'old',root/'new'
            for client in (old,new):
                client.mkdir()
                (client/'FORZERO 2.exe').write_bytes(b'test')
            args=argparse.Namespace(build=new,baseline_build=old,cases=['ride'],repeat=3,visible=False)
            def sample(options,directory,case,i):
                return dict(sha256=options.build.name,adapter='test',shader_sha256='same',hdr=1,
                            driver='test',present='offscreen',index=i)
            with patch('measure_performance.run',side_effect=sample) as run:
                rows=measure_runs(args,root/'pair')
                self.assertEqual([c.args[0].build for c in run.call_args_list],[old,new,new,old,old,new])
                self.assertEqual([r['sha256'] for r in rows],['new']*3)
                ref=json.loads((root/'pair-baseline/report.json').read_bytes())
                self.assertEqual([r['sha256'] for r in ref],['old']*3)
                with self.assertRaises(FileExistsError):
                    measure_runs(args,root/'pair')
                args.baseline_build=new
                with self.assertRaises(ValueError):
                    measure_runs(args,root/'another')

    def test_avenue_runs_on_free_ride_input(self):
        with TemporaryDirectory() as folder:
            base=Path(folder)/'avenue'
            route=b'{"courses":[{"id":"avenue","preview":[[2,3],[5,3]]}]}'
            with patch.object(Path,'read_bytes',return_value=route):
                args=avenue_inputs(base)
            self.assertIn('--map=whut',args)
            self.assertIn('--script-inputs='+base.with_suffix('.jsonl').as_posix(),args)
            self.assertIn('--script-start=2,3,0.0',args)
            inputs=base.with_suffix('.jsonl').read_text(encoding='utf8').splitlines()
            self.assertEqual(len(inputs),2*RIDE_FRAMES)
            for step,line in enumerate(inputs):
                command=json.loads(line)
                self.assertEqual(command['tick'],step)
                self.assertAlmostEqual(command['tMs'],step*1000/120)
                self.assertTrue(command['gas'] and command['sprint'])
                self.assertFalse(command['brake'] or command['steering'])

    def test_high_speed_uses_simulation_distance_and_whole_tail(self):
        # 101 qualifying frames. The first follows warmup and must count.
        rows=[dict(tick=i*2,x=0,z=i*.2,interval=500 if i<120 else 10) for i in range(221)]
        rows[120]['interval']=40
        rows[170]['interval']=20
        rows.extend([dict(tick=440,x=4,z=48,interval=500),  # no simulation step
                     dict(tick=442,x=4,z=48.1,interval=200)])  # slow
        result=fast_ride(rows)
        self.assertEqual(result['wall']['count'],101)
        self.assertEqual(result['wall']['p99'],20)
        self.assertEqual(result['over_60hz'],2)
        self.assertEqual(result['over_30hz'],1)
        self.assertAlmostEqual(result['one_percent_low_fps'],1000/30)

    def test_comparison_rejects_partial_runs_and_hidden_waits(self):
        with TemporaryDirectory() as folder:
            path=Path(folder)
            log='\n'.join(line for line in trace([8,9]).splitlines() if not line.startswith('[SCENE]'))
            log=log.replace('present=offscreen', 'shadowCache=on present=offscreen')
            row=summarize(log,'zzu')
            row.update(case='zzu', log='one.log', gpu='off', capture=False,
                       sha256='client', shader_sha256='shader', requested_repeats=3)
            report=path/'report.json'
            report.write_text(json.dumps([row]),encoding='utf8')
            (path/'one.log').write_text(log,encoding='utf8')
            with self.assertRaisesRegex(ValueError,'Incomplete zzu'):
                read(path,None)
            row['requested_repeats']=1
            report.write_text(json.dumps([row]),encoding='utf8')
            sample=read(path,None)['zzu'][0]
            self.assertNotEqual(signature('zzu',sample), signature('zzu',dict(sample,shadowCache='off')))
            for marker in ('[GPU-FRAME]', '[GPU-STAGES]'):
                (path/'one.log').write_text(log+'\n'+marker,encoding='utf8')
                with self.assertRaisesRegex(ValueError,'Diagnostic GPU waits'):
                    read(path,None)

    def test_motion_is_part_of_workload(self):
        def workload(scale):
            lines=[]
            for line in trace([8,18,50]).splitlines():
                if line.startswith('[FIELDS] '):
                    line+=',x,z,tick'
                elif line.startswith('[FRAME] '):
                    i=int(line[8:].split(',')[0])
                    line+=f',{scale*i},0,{2*i}'
                lines.append(line)
            row=summarize('\n'.join(lines),'zzu')
            row['visuals']=[]
            return row
        a,b=workload(.2),workload(.3)
        self.assertNotEqual(signature('zzu',a),signature('zzu',b))
        self.assertEqual(metrics('zzu',a)['fast_one_percent_low_fps'],20)
        self.assertEqual(metrics('zzu',a)['over_60hz'],2)
        self.assertNotIn('fast',workload(.01))
        with self.assertRaises(ValueError):
            summarize(trace([10]*1101),'avenue')

    def test_traffic_part_of_workload(self):
        log = trace([10] * 100)
        tagged = "[PERF-TRAFFIC] density=3 fleet=301\n" + log
        def workload(text):
            row = summarize(text, "zzu")
            row["visuals"] = []
            return signature("zzu", row)
        self.assertNotEqual(workload(log), workload(tagged))
        self.assertNotEqual(workload(tagged), workload(tagged.replace("fleet=301", "fleet=1")))
        self.assertNotEqual(workload(tagged), workload(tagged.replace('quality=clear', 'quality=clear fxaaQuality=high')))
        with self.assertRaises(ValueError):
            workload(tagged.replace("fleet=301", ""))

    def test_shader_only_change(self):
        with TemporaryDirectory() as folder:
            root = Path(folder)
            with self.assertRaises(ValueError):
                shader_digest(root)
            shader = root/"test.frag.spv"
            shader.write_bytes(b"first")
            before = shader_digest(root)
            shader.write_bytes(b"second")
            self.assertNotEqual(before, shader_digest(root))

    def test_full_tail_after_warmup(self):
        # 1,101 samples require twelve frames, including two outside the top ten.
        row = summarize(trace([10] * 1091 + [28] * 10), "zzu")
        self.assertEqual(row["wall"]["count"], 1101)
        self.assertEqual(len(row["slowest"]), 10)
        self.assertEqual(metrics("zzu", row)["one_percent_low_fps"], 40)
        self.assertEqual(set(row["wall"]), {"count", "mean", "p50", "p95", "p99", "max"})
        self.assertEqual(set(row["wall"]), set(row["scene_ms"]["static"]))

    def test_legacy_report_needs_original_intervals(self):
        log = trace([10] * 99 + [20])
        row = dict(case="zzu", log="ride.log", wall=summarize(log, "zzu")["wall"])
        with patch.object(Path, "read_text", return_value=log):
            self.assertEqual(low_fps(row, Path(".")), 50)
        with patch.object(Path, "read_text", side_effect=FileNotFoundError):
            self.assertIsNone(low_fps(row, Path(".")))
