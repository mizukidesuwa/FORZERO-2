"""Client event traces, repeatable scenarios and memory observations. Use a fresh --name per run."""
from __future__ import annotations
import argparse
import csv
import json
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


def number(s):
    try:
        return int(s) if s.isdecimal() else float(s)
    except ValueError:
        return s


def fields(line):
    return {k: number(v) for k,v in re.findall(r'(\w+)=([^\s\]]+)',line)}


def distribution(items):
    data=sorted(items)
    def q(p):
        index=p*(len(data)-1)
        a=int(index)
        return data[a]+(data[min(len(data)-1,a+1)]-data[a])*(index-a)
    return dict(count=len(data),mean=mean(data),p50=q(.5),p95=q(.95),p99=q(.99),max=data[-1])


def summarize(log,case,loops=2):
    lines=log.splitlines()
    meta=next(line for line in lines if 'app exited cleanly:' in line)
    info=fields(meta)
    out={k:info[k] for k in ('driver','map','drawable','render','quality','scale','present','hdr',
                              'time','weather','ticks','validFrames','skippedFrames','ws','peak','priv')}
    out['priv']=float(out['priv'].removesuffix("MiB")) if isinstance(out['priv'],str) else out['priv']
    out['adapter']=re.search(r'adapter=\[([^\]]+)\]',meta)[1]
    keys=next(s for s in lines if s.startswith('[FIELDS] ')).split()[1].split(',')
    frames=[{k:number(v) for k,v in zip(keys,row,strict=True)} for row in
            csv.reader(s[8:] for s in lines if s.startswith('[FRAME] '))]
    if len(frames)!=out['validFrames'] or out['skippedFrames'] or any(r['frame']!=i+1 for i,r in enumerate(frames)):
        raise ValueError("Incomplete frame stream")
    samples=frames[120:]
    out['wall']=distribution(r['interval'] for r in samples)
    passes=[fields(line) for line in lines if line.startswith('[SCENE] ')]
    if passes:
        if len(passes)!=len(frames) or len({r['probe'] for r in passes})!=1:
            raise ValueError('Incomplete or mixed main scene probe')
        out['scene_probe']=passes[0]['probe']
        stages=('static','props','sky','signs','dynamicFx')
        if 'depth' in passes[0]: stages=('depth',*stages)
        out['scene_ms']={key:distribution(row[key] for row in passes[120:]) for key in stages}
    out['slowest']=sorted(samples,key=lambda r:-r['interval'])[:10]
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


def run(args,folder,case,index):
    exe=checked(ROOT/args.build/'FORZERO 2.exe')
    name=f'{case}-{args.adapter}-{args.gpu}-{index}'
    base=folder/name
    cmd=[str(exe),'--no-audio','--width=1600','--height=900','--quality=clear','--render-scale=100',
         '--present-mode=immediate','--warmup-frames=120','--save-dir='+(base/'profiles').as_posix()]
    if args.adapter=='low': cmd.append('--low-power')
    visuals=[flag for flag in VISUAL_FLAGS if getattr(args,flag[2:].replace('-','_'))]
    cmd.extend(visuals)
    if args.gpu!='off': cmd.append('--profile-gpu='+args.gpu)
    if case in ('maps','ride'):
        cmd.extend(['--verify-perf-'+case,'--map-loops='+str(args.loops)])
    else:
        cmd.extend(['--map='+case,'--perf-frames','--script-inputs=baselines/hk-dam-r5/drive_inputs.jsonl',
                    '--camera=third','--exit-after-frames=1221','--weather='+args.weather])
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
    row=summarize(text,case,args.loops)
    if row.get('scene_probe')!=args.scene_probe:
        raise ValueError('Client did not produce requested scene probe in '+str(path))
    if args.scene_probe:
        print('Diagnostic scene waits (ms)',{k:round(v['mean'],3) for k,v in row['scene_ms'].items()})
    row['visuals']=visuals
    if args.time and row['time']!=args.time:
        raise ValueError('Unexpected time in '+str(path))
    if row['drawable']!='1600x900' or row['render']!='1600x900' or row['quality']!='clear' or row['scale']!=100:
        raise ValueError("Unexpected graphics settings in "+str(path))
    row.update(case=case,log=path.name,command=cmd,sha256=digest(exe),capture=args.capture,gpu=args.gpu)
    print(row['adapter'],{k:round(v,3) for k,v in row['wall'].items()},
          'font',row['font_bytes'],'peak',row['peak'],flush=True)
    return row


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--build',type=Path,default=Path('build'))
    p.add_argument('--name',required=True)
    p.add_argument('--adapter',choices=('low','high'),default='low')
    p.add_argument('--gpu',choices=('off','stages','frame'),default='off')
    p.add_argument('--scene-probe',choices=('full','geometry'),
                   help='Dry scene diagnostic only. Geometry uses a 1x1 scissor and cannot measure final frame cost.')
    for flag in VISUAL_FLAGS: p.add_argument(flag,action='store_true')
    p.add_argument('--weather',choices=('day','rain'),default='day')
    p.add_argument('--time',help='Use a fixed time of day for scripted rides, e.g. 20:00')
    p.add_argument('--cases',nargs='+',choices=('ride','maps',*MAPS),default=['ride','maps'])
    p.add_argument('--repeat',type=int,default=3)
    p.add_argument('--loops',type=int,choices=range(1,101),metavar='1..100',default=2,
                   help='Number of London to Yuehai round trips per maps run')
    p.add_argument('--capture',action='store_true')
    args=p.parse_args()
    if args.scene_probe and (args.gpu!='stages' or args.capture or args.weather!='day' or 'maps' in args.cases):
        p.error('Scene probes require --gpu stages with a dry ride or individual map, without captures')
    if not re.fullmatch(r'[\w-]+',args.name) or args.repeat<=0 or len(set(args.cases))!=len(args.cases):
        p.error('Use a fresh label, positive repeat count and unique cases')
    if args.capture and 'maps' in args.cases: p.error("Use individual map names for captures")
    if args.time and not re.fullmatch(r'(?:[01]\d|2[0-3]):[0-5]\d',args.time): p.error('Use HH:MM')
    if (args.weather!='day' or args.time) and set(args.cases)&{'ride','maps'}:
        p.error("The two fixtures use fixed weather and time")
    folder=ROOT/'build/performance'/args.name
    folder.mkdir(parents=True,exist_ok=False)
    print(folder,flush=True)
    rows=[]
    for i in range(args.repeat):
        for case in args.cases:
            row=run(args,folder,case,i)
            if rows and any(row[k]!=rows[0][k] for k in ('adapter','sha256','hdr','driver','present')):
                raise ValueError('Inconsistent device or program')
            rows.append(row)
            (folder/'report.json').write_text(json.dumps(rows,ensure_ascii=False,indent=2),encoding='utf-8')
    for case in args.cases:
        selected=[row for row in rows if row['case']==case]
        print(case,'median',{k:round(median(r['wall'][k] for r in selected),3) for k in selected[0]['wall']})
        if case=='maps':
            print('First visit and repeats included, median worst transition interval',
                  round(median(r['transition_max'] for r in selected),3),'ms')
    if args.capture:
        key=[args.adapter,args.gpu,args.weather,args.time,sorted(args.cases)]
        if rows[0]['visuals']: key.append(rows[0]['visuals'])
        series=json.dumps(key)
        rotate(folder,series=series)
    return 0


if __name__=='__main__':
    sys.exit(main())
