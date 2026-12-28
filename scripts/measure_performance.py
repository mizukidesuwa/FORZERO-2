"""Client event traces, repeatable scenarios and memory observations. Use a fresh --name per run."""
from __future__ import annotations
import argparse
import csv
import hashlib
import json
import math
import os
from pathlib import Path
import re
from statistics import median, mean
import subprocess
import sys
from capture_retention import rotate
from runtime_content import ROOT, checked, digest, MAPS

VISUAL_FLAGS = ('--sky-lighting', '--surface-response', '--motion-filter', '--temporal',
                '--place-dressing', '--transfer-lighting')
RIDE_FRAMES = 1221


def number(s):
    try:
        return int(s) if s.isdecimal() else float(s)
    except ValueError:
        return s


def fields(line):
    return {k: number(v) for k,v in re.findall(r'(\w+)=([^\s\]]+)',line)}


def shader_digest(folder):
    # A shader-only build can have the same executable as its predecessor.
    modules=sorted(folder.glob('*.spv'))
    if not modules:
        raise ValueError("Missing shader modules in "+str(folder))
    key=hashlib.sha256()
    for path in modules:
        key.update(path.name.encode('utf8')+b'\0'+bytes.fromhex(digest(path)))
    return key.hexdigest()


def distribution(items):
    data=sorted(items)
    def q(p):
        index=p*(len(data)-1)
        a=int(index)
        return data[a]+(data[min(len(data)-1,a+1)]-data[a])*(index-a)
    return dict(count=len(data),mean=mean(data),p50=q(.5),p95=q(.95),p99=q(.99),max=data[-1])


def slow_tail(slowest):
    # Average every interval in the slowest 1%, including any beyond the ten
    # outliers retained in the report. Never infer this number from P99.
    ms=[r['interval'] for r in slowest]
    tail=mean(ms[:(len(ms)+99)//100])
    if tail<=0:
        raise ValueError("Nonpositive frame interval in slowest 1%")
    return dict(one_percent_low_fps=1000/tail,
                over_60hz=sum(t>1000/60 for t in ms),over_30hz=sum(t>1000/30 for t in ms))


def fast_frames(frames):
    # Use horizontal travel per fixed simulation step, independent of wall
    # time. Include the first post-warmup interval. Ignore paused phone ticks.
    for prev,cur in zip(frames[119:-1],frames[120:],strict=True):
        if cur['tick']-prev['tick']!=2:
            continue
        metres=math.hypot(cur['x']-prev['x'],cur['z']-prev['z'])
        if metres*60*3.6>=40:
            yield cur


def fast_ride(frames):
    fast=sorted(fast_frames(frames),key=lambda r:-r['interval'])
    if fast:
        return dict(min_kmh=40,wall=distribution(r['interval'] for r in fast),**slow_tail(fast))


def parse_frames(lines,out):
    keys=next(s for s in lines if s.startswith('[FIELDS] ')).split()[1].split(',')
    frames=[{k:number(v) for k,v in zip(keys,row,strict=True)} for row in
            csv.reader(s[8:] for s in lines if s.startswith('[FRAME] '))]
    if len(frames)!=out['validFrames'] or out['skippedFrames'] or any(r['frame']!=i+1 for i,r in enumerate(frames)):
        raise ValueError("Incomplete frame stream")
    if len(frames)<=120:
        raise ValueError("No frames after warm-up")
    return frames


def split_ao_ms(samples):
    keys=('ssao_raw_ms','ssao_blur_ms','ssao_ms')
    for row in samples:
        if any(not isinstance(row.get(k),(int,float)) or not math.isfinite(row[k]) or row[k]<=0 for k in keys):
            raise ValueError("Expected complete stages-ao timings for every measured frame")
        # Each reported interval is rounded to five decimal places.
        if abs(row['ssao_raw_ms']+row['ssao_blur_ms']-row['ssao_ms'])>0.0000151:
            raise ValueError("Inconsistent SSAO stage total")
    return {k:mean(r[k] for r in samples) for k in keys}


def summarize(log,case,loops=2,*,include_frames=False):
    lines=log.splitlines()
    meta=next(line for line in lines if 'app exited cleanly:' in line)
    info=fields(meta)
    out={k:info[k] for k in ('driver','map','drawable','render','quality','scale','present','hdr',
                              'time','weather','ticks','validFrames','skippedFrames','ws','peak','priv')}
    out['priv']=float(out['priv'].removesuffix("MiB")) if isinstance(out['priv'],str) else out['priv']
    out['adapter']=re.search(r'adapter=\[([^\]]+)\]',meta)[1]
    for key in ('fxaaQuality','shadowCache','fsr','fsrActive','fsrSharpness'):
        if key in info:
            out[key]=info[key]
    traffic=[fields(s) for s in lines if s.startswith('[PERF-TRAFFIC] ')]
    if traffic:
        if len(traffic)!=1 or not {'density','fleet'}<=traffic[0].keys():
            raise ValueError("Invalid scripted traffic report")
        out['traffic']=traffic[0]
    frames=parse_frames(lines,out)
    if include_frames:
        out['frames']=frames
    keys=frames[0].keys()
    samples=frames[120:]
    out['wall']=distribution(r['interval'] for r in samples)
    slowest=sorted(samples,key=lambda r:-r['interval'])
    out.update(slow_tail(slowest))
    if case!='maps' and {'tick','x','z'}<=set(keys):
        route=[(r['tick'],r['x'],r['z']) for r in frames]
        out['trajectory']=hashlib.sha256(json.dumps(route,separators=(',',':')).encode()).hexdigest()
        fast=fast_ride(frames)
        if fast:
            out['fast']=fast
    # Earlier clients do not report this interval. Menu and transition
    # fixtures have no script input, and must not count as zero latency.
    if case in ('avenue', *MAPS) and 'input_submit_ms' in keys:
        for row in frames:
            elapsed=row['input_submit_ms']
            if not isinstance(elapsed,(int,float)) or not 0 < elapsed <= row['work']:
                raise ValueError(f"Invalid scripted input timing at frame {row['frame']}")
        out['input_submit_ms']=distribution(r['input_submit_ms'] for r in samples)
        if 'fast' in out:
            out['fast']['input_submit_ms']=distribution(r['input_submit_ms'] for r in fast_frames(frames))
    if case=='avenue' and (len(frames)!=RIDE_FRAMES or out['map']!='whut' or 'fast' not in out):
        raise ValueError("Incomplete high-speed avenue traversal")
    passes=[fields(line) for line in lines if line.startswith('[SCENE] ')]
    if passes:
        if len(passes)!=len(frames) or len({r['probe'] for r in passes})!=1:
            raise ValueError('Incomplete or mixed main scene probe')
        out['scene_probe']=passes[0]['probe']
        stages=('static','props','sky','signs','dynamicFx')
        if 'depth' in passes[0]: stages=('depth',*stages)
        out['scene_ms']={key:distribution(row[key] for row in passes[120:]) for key in stages}
    out['slowest']=slowest[:10]
    out['font_bytes']=sum(r['font_bytes'] for r in frames[1:])
    out['font_wait']=sum(r['font_wait'] for r in frames[1:])
    out['first_font_bytes']=frames[0]['font_bytes']
    out['font_updates']=sum(bool(r['font_bytes']) for r in frames[1:])
    out['gate_bytes']=sum(r['gate_bytes'] for r in frames)
    out['gate_updates']=sum(bool(r['gate_bytes']) for r in frames)
    if 'gates_reused' in keys:
        out['gate_reuses']=sum(r['gates_reused'] for r in frames)
        if any(r['gates_reused'] and r['gate_bytes'] for r in frames):
            raise ValueError("Reused gate also uploaded")
    if 'prop_grown_buffers' in keys:
        out['prop_grown_buffers']=sum(r['prop_grown_buffers'] for r in frames)
    out['refreshes']=[r for r in samples if r['field']]
    # GPU work appears later in a queued presentation path. Keep individual
    # intervals, not just the duration of the CPU submission with the flag.
    out['refresh_windows']=[dict(frame=r['frame'],intervals=[f['interval'] for f in
        frames[r['frame']-1:r['frame']+4]]) for r in out['refreshes']]
    for k in ('main_draws','main_tris','sign_draws','sign_tris','shadow_draws','shadow_tris'):
        out[k]=mean(r[k] for r in samples)
    if case=='ride':
        out['phone']={r['event']:r for r in samples if r['event'] in ('home','messages','home_again','messages_again')}
        if len(out['phone'])!=4 or len(out['refreshes'])<2 or len(frames)!=1800:
            raise ValueError("Incomplete avenue or phone interaction")
        out['avenue']=distribution(r['interval'] for r in samples if r['event']=='avenue')
        out['last']=frames[-1]
    if case=='maps':
        out['hops']=[fields(s) for s in lines if s.startswith('[HOP] ')]
        if [(h['map'],h['visit']) for h in out['hops']]!=[(m,n) for n in range(1,loops+1) for m in ('yuehai','bloomsbury')]:
            raise ValueError("Map revisit missing")
        requests=[r['frame'] for i,r in enumerate(frames) if r['event']=='request'
                  and (not i or frames[i-1]['event']!='request')]
        for start,hop in zip(requests,out['hops'],strict=True):
            end=hop['frame']
            if end<=start or frames[end-1]['event']!='commit':
                raise ValueError('Missing map handover')
            # The first hop starts during the regular 120-frame warm-up.
            # Include it here, and allow queued GPU work to reach the display.
            window=frames[start-1:end+4]
            hop.update(request_frame=start,commit_interval=frames[end-1]['interval'],
                       max_interval=max(r['interval'] for r in window),
                       max_work=max(r['work'] for r in window))
        out['transition_max']=max(h['max_interval'] for h in out['hops'])
    return out


def check_fixture(path,case):
    """Only functional invariants here. Time budgets depend on the adapter."""
    try:
        row=summarize(path.read_text(encoding="utf8",errors="replace"),case)
    except (StopIteration,IndexError,TypeError) as error:
        raise ValueError("Missing client event stream") from error
    if case=='ride':
        first=row['phone']['messages']
        again=row['phone']['messages_again']
        if (row['font_wait'] or not first['glyphs'] or
                not 0<first['font_bytes']<row['first_font_bytes'] or again['font_bytes'] or again['glyphs']):
            raise ValueError("Font update was missing, blocking or redundant")
        if any(not r['field_draws'] or not r['field_tris'] for r in row['refreshes']):
            raise ValueError("Empty canopy refresh")
    elif case=='gates':
        if not row['gate_updates'] or not row['gate_reuses']:
            raise ValueError("Missing route gate uploads or reuse")
    elif case=='maps':
        for hop in row['hops']:
            if not (0<hop['assets']<=hop['ready']<=hop['old_released']<=hop['ctrl']<=hop['first_submit']):
                raise ValueError("Incomplete map timing")
            if not (0<hop['staging']<hop['new_static'] and hop['upload_frames']>1 and hop['geometry']):
                raise ValueError("Missing staged GPU transfer")
        for previous,current in zip(row['hops'],row['hops'][1:]):
            if previous['new_static']!=current['old_static']:
                raise ValueError("Map resource accounting changed during ride")
        for previous,current in zip(row['hops'],row['hops'][2:]):
            if previous['new_static']!=current['new_static']:
                raise ValueError("Static resources grew on revisit")


def avenue_inputs(base):
    # Start on the authored straight. Use the same input stream and vehicle
    # simulation as other free rides, with weather and traffic selectable.
    data=json.loads((ROOT/'assets/maps/whut/official.json').read_bytes())
    course=next(c for c in data['courses'] if c['id']=='avenue')
    (x,z),(x1,z1)=course['preview'][:2]
    path=base.with_suffix('.jsonl')
    with path.open('x',encoding='utf8') as stream:
        for tick in range(2*RIDE_FRAMES):
            print(json.dumps(dict(tick=tick,tMs=tick*1000/120,gas=True,gasPressure=1,brake=False,
                                  brakePressure=0,digitalBrake=False,steering=0,left=False,right=False,
                                  sprint=True,brakePress=0)),file=stream)
    return ['--map=whut','--script-inputs='+path.as_posix(),
            f'--script-start={x},{z},{math.atan2(z1-z,x1-x)}']


FSR_RATIOS={'ultra-quality':13,'quality':15,'balanced':17,'performance':20}


def check_resolution(row, mode, scale, sharpness, quality='clear'):
    ratio=FSR_RATIOS.get(mode)
    def edge(n):
        return (n*10+ratio//2)//ratio if ratio else (n*scale+50)//100
    expected=(1000+ratio//2)//ratio if ratio else scale
    if (row['drawable']!='1600x900' or row['render']!=f'{edge(1600)}x{edge(900)}' or
            row['quality']!=quality or row['scale']!=expected):
        raise ValueError("Unexpected graphics settings")
    if (row.get('fsr','off')!=mode or row.get('fsrActive',0)!=int(mode!='off' and expected<100)
            or (mode!='off' and row.get('fsrSharpness')!=sharpness)):
        raise ValueError("FSR settings or active pipeline mismatch")


def run(args,folder,case,index):
    exe=checked(ROOT/args.build/'FORZERO 2.exe')
    name=f'{case}-{args.adapter}-{args.gpu}-{index}'
    base=folder/name
    cmd=[str(exe),'--no-audio','--width=1600','--height=900','--quality='+args.quality,f'--render-scale={args.render_scale}',
         '--present-mode=immediate','--warmup-frames=120','--save-dir='+(base/'profiles').as_posix()]
    if args.fsr!='off':
        cmd.extend(['--fsr='+args.fsr,f'--fsr-sharpness={args.fsr_sharpness}'])
    if args.adapter=='low': cmd.append('--low-power')
    cmd.append('--visible' if args.visible else '--headless')
    visuals=[flag for flag in VISUAL_FLAGS if getattr(args,flag[2:].replace('-','_'))]
    cmd.extend(visuals)
    if args.gpu!='off': cmd.append('--profile-gpu='+args.gpu)
    if case in ('maps','ride'):
        cmd.extend(['--verify-perf-'+case,'--map-loops='+str(args.loops)])
    else:
        cmd.extend(avenue_inputs(base) if case=='avenue' else ['--map='+case,'--script-inputs=tools/render/ride.jsonl'])
        cmd.extend(['--perf-frames','--camera=third',f'--exit-after-frames={RIDE_FRAMES}',
                    '--sky=rain' if args.weather=='heavy' else '--weather='+args.weather])
        if args.traffic_density is not None:
            cmd.append('--traffic-density='+str(args.traffic_density))
    if args.time: cmd.append('--time='+args.time)
    if args.capture:
        base.mkdir(exist_ok=True,parents=True)
        cmd+=['--capture-dir='+base.as_posix()]
        if case not in ('maps','ride'):
            cmd+=['--trace-camera','--capture-ticks=120,360,620,1500,1950,2200,2440']
    path=base.with_suffix('.log')
    print(name,flush=True)
    env=os.environ.copy()
    env.pop('FZ_SCENE_PROBE',None)
    if args.scene_probe: env['FZ_SCENE_PROBE']=args.scene_probe
    with path.open('xb') as log:
        result=subprocess.run(cmd,cwd=ROOT,env=env,stdout=log,stderr=subprocess.STDOUT,timeout=420,
                              creationflags=getattr(subprocess,'CREATE_NO_WINDOW',0))
    text=path.read_text(encoding='utf-8',errors='replace')
    if result.returncode or 'app exited cleanly' not in text or 'Garage meshes:' in text:
        raise RuntimeError(str(path)+'\n'+text[-800:])
    split=args.gpu=='stages-ao'
    row=summarize(text,case,args.loops,include_frames=split)
    if split:
        row['ao_fence_ms']=split_ao_ms(row.pop('frames')[120:])
        print('Diagnostic SSAO waits (ms)',row['ao_fence_ms'])
    if args.traffic_density is not None:
        traffic=row.get('traffic',{})
        if traffic.get('density')!=args.traffic_density or (args.traffic_density and not traffic['fleet']):
            raise ValueError('Missing or unexpected traffic in '+str(path))
    if args.weather=='heavy' and row['weather']!='rain':
        raise ValueError('Expected heavy rain in '+str(path))
    if row.get('scene_probe')!=args.scene_probe:
        raise ValueError('Client did not produce requested scene probe in '+str(path))
    if args.scene_probe:
        print('Diagnostic scene waits (ms)',{k:round(v['mean'],3) for k,v in row['scene_ms'].items()})
    row['visuals']=visuals
    if args.time and row['time']!=args.time:
        raise ValueError('Unexpected time in '+str(path))
    try:
        check_resolution(row,args.fsr,args.render_scale,args.fsr_sharpness,args.quality)
    except ValueError as e:
        raise ValueError(f'{e} in {path}') from e
    row.update(case=case,log=path.name,command=cmd,sha256=digest(exe),capture=args.capture,gpu=args.gpu)
    row['shader_sha256']=shader_digest(exe.parent/'shaders')
    print(row['adapter'],{k:round(v,3) for k,v in row['wall'].items()},
          '1% Low',round(row['one_percent_low_fps'],3),'FPS',
          'font',row['font_bytes'],'peak',row['peak'],flush=True)
    return row


def measure_runs(args,folder):
    # Keep the same report layout as a single run. Reverse each pair on
    # alternate repeats so the second build does not always get warm caches.
    batches=[(args,folder,[])]
    if args.baseline_build:
        baseline=argparse.Namespace(**vars(args))
        baseline.build=args.baseline_build
        batches.insert(0,(baseline,folder.with_name(folder.name+'-baseline'),[]))
        if (ROOT/baseline.build).resolve()==(ROOT/args.build).resolve():
            raise ValueError('The baseline needs its own preserved client directory')
    for options,directory,_ in batches:
        checked(ROOT/options.build/'FORZERO 2.exe')
        if directory.exists():
            raise FileExistsError(directory)
    for _,directory,_ in batches:
        directory.mkdir(parents=True,exist_ok=False)
        print(directory,"window" if args.visible else "offscreen (no display presentation)",flush=True)
    for i in range(args.repeat):
        for case in args.cases:
            for options,directory,rows in (reversed(batches) if i%2 else batches):
                if args.baseline_build:
                    print(directory.name,flush=True)
                row=run(options,directory,case,i)
                if rows and any(row[k]!=rows[0][k] for k in ('adapter','sha256','shader_sha256','hdr','driver','present')):
                    raise ValueError('Inconsistent device or program')
                row['requested_repeats']=args.repeat
                rows.append(row)
                (directory/'report.json').write_text(json.dumps(rows,ensure_ascii=False,indent=2),encoding='utf-8')
    return batches[-1][2]


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--visible',action='store_true',help='Measure window presentation instead of offscreen output')
    p.add_argument('--build',type=Path,default=Path('build'))
    p.add_argument('--baseline-build',type=Path,
                   help='Interleave timing runs with a preserved client and write <name>-baseline alongside <name>')
    p.add_argument('--name',required=True)
    p.add_argument('--quality',choices=('economy','standard','clear','ultra'),default='clear')
    p.add_argument('--fsr',choices=('off',*FSR_RATIOS,'custom'),default='off')
    p.add_argument('--render-scale',type=int,choices=range(50,101,5),default=100)
    p.add_argument('--fsr-sharpness',type=int,choices=range(101),metavar='0..100',default=25)
    p.add_argument('--adapter',choices=('low','high'),default='low')
    p.add_argument('--gpu',choices=('off','stages','stages-ao','frame'),default='off',
                   help='stages-ao adds a diagnostic fence between SSAO generation and filtering')
    p.add_argument('--scene-probe',choices=('full','geometry'),
                   help='Dry scene diagnostic only. Geometry uses a 1x1 scissor and cannot measure final frame cost.')
    for flag in VISUAL_FLAGS: p.add_argument(flag,action='store_true')
    p.add_argument('--weather',choices=('day','rain','heavy'),default='day',
                   help='Legacy rain selects showers, heavy selects the rain sky preset')
    p.add_argument('--traffic-density',type=int,choices=range(4),
                   help='Use fixed free-ride traffic for both timing and camera captures')
    p.add_argument('--time',help='Use a fixed time of day for scripted rides, e.g. 20:00')
    p.add_argument('--cases',nargs='+',choices=('ride','maps','avenue',*MAPS),default=['ride','maps'])
    p.add_argument('--repeat',type=int,default=3)
    p.add_argument('--loops',type=int,choices=range(1,101),metavar='1..100',default=2,
                   help='Number of London to Yuehai round trips per maps run')
    p.add_argument('--capture',action='store_true')
    args=p.parse_args()
    if args.gpu=='stages-ao' and (args.capture or 'maps' in args.cases):
        p.error('Use stages-ao on a ride or individual map without captures')
    if args.scene_probe and (args.gpu!='stages' or args.capture or args.weather!='day' or 'maps' in args.cases):
        p.error('Scene probes require --gpu stages with a dry ride or individual map, without captures')
    if not re.fullmatch(r'[\w-]+',args.name) or args.repeat<=0 or len(set(args.cases))!=len(args.cases):
        p.error('Use a fresh label, positive repeat count and unique cases')
    if args.capture and 'maps' in args.cases: p.error("Use individual map names for captures")
    if args.time and not re.fullmatch(r'(?:[01]\d|2[0-3]):[0-5]\d',args.time): p.error('Use HH:MM')
    if (args.weather!='day' or args.time or args.traffic_density is not None) and set(args.cases)&{'ride','maps'}:
        p.error("The two fixtures use fixed weather, time and traffic")
    if args.baseline_build and (args.capture or args.gpu!='off'):
        p.error('Use --baseline-build for timings without captures or GPU probes')
    folder=ROOT/'build/performance'/args.name
    rows=measure_runs(args,folder)
    for case in args.cases:
        selected=[row for row in rows if row['case']==case]
        print(case,'median',{k:round(median(r['wall'][k] for r in selected),3) for k in selected[0]['wall']},
              '1% Low',round(median(r['one_percent_low_fps'] for r in selected),3),'FPS')
        if all('fast' in r for r in selected):
            fast=[r['fast'] for r in selected]
            print(case,'>=40 km/h median',{k:round(median(r['wall'][k] for r in fast),3) for k in fast[0]['wall']},
                  '1% Low',round(median(r['one_percent_low_fps'] for r in fast),3),'FPS')
        if all('input_submit_ms' in r for r in selected):
            for label,batch in [('all',selected),('fast',[r['fast'] for r in selected if 'fast' in r])]:
                if len(batch)==len(selected):
                    print(case,label,'script input to submission median (ms)',
                          {k:round(median(r['input_submit_ms'][k] for r in batch),3) for k in ('p50','p95','p99')})
        if case=='maps':
            print('First visit and repeats included, median worst transition interval',
                  round(median(r['transition_max'] for r in selected),3),'ms')
    if args.capture:
        key=[args.adapter,args.gpu,args.weather,args.time,sorted(args.cases)]
        if args.quality!='clear': key.append(args.quality)
        if args.traffic_density is not None: key.append(args.traffic_density)
        if rows[0]['visuals']: key.append(rows[0]['visuals'])
        if args.fsr!='off' or args.render_scale!=100:
            key.extend([args.fsr,args.render_scale,args.fsr_sharpness])
        series=json.dumps(key)
        rotate(folder,series=series)
    return 0


if __name__=='__main__':
    sys.exit(main())
