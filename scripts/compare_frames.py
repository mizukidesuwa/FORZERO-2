"""Compare original native BMP captures. Report RGB error and the largest local changes."""
from __future__ import annotations
import argparse
from pathlib import Path
import json
from itertools import zip_longest
from PIL import Image, ImageChops, ImageStat

from ride_capture import motion_row


def compare(before,after):
    with Image.open(before) as left, Image.open(after) as right:
        if left.size!=right.size:
            raise ValueError(f'Different frame sizes at {after}: {left.size}, {right.size}')
        delta=ImageChops.difference(left.convert('RGB'),right.convert('RGB'))
    bounds=delta.getbbox()
    mae=0
    maximum=changed=0
    region=None
    if bounds:
        stat=ImageStat.Stat(delta)
        mae=sum(stat.mean)/3
        r,g,b=delta.split()
        peaks=ImageChops.lighter(ImageChops.lighter(r,g),b)
        changed=delta.width*delta.height-peaks.histogram()[0]
        maximum=peaks.getextrema()[1]
        # Locate concentrated errors even when the frame-wide mean rounds to 0.
        peak_area=peaks.point([0]*maximum+[255]*(256-maximum))
        region=peak_area.getbbox()
    return dict(width=delta.width,height=delta.height,mae=mae,max=maximum,pixels=changed,
                bounds=bounds,maximum_bounds=region)


def motion(before,after):
    traces={p.relative_to(before) for p in before.rglob('motion.jsonl')}
    if not traces or traces!={p.relative_to(after) for p in after.rglob('motion.jsonl')}:
        raise ValueError('Missing or unexpected motion traces')
    rows=[]
    for name in sorted(traces):
        changed=frames=0
        first=None
        with (before/name).open(encoding='utf8') as a,(after/name).open(encoding='utf8') as b:
            for line,(left,right) in enumerate(zip_longest(a,b),1):
                x=motion_row(left, before/name, line) if left else {}
                y=motion_row(right, after/name, line) if right else {}
                frames+=1
                if x==y: continue
                changed+=1
                if first is None:
                    keys=sorted(k for k in x.keys()|y.keys() if x.get(k)!=y.get(k) or (k in x)!=(k in y))
                    first=dict(line=line,tick=x.get('tick',y.get('tick')),
                               fields={k:[x.get(k),y.get(k)] for k in keys})
        if not frames: raise ValueError('Empty trace '+str(name))
        rows.append(dict(name=name.as_posix(),frames=frames,changed=changed,first=first))
        if first: print(name,'first difference',first)
    print(sum(r['frames'] for r in rows),'motion samples,',sum(r['changed'] for r in rows),'different')
    return rows


def run(before,after):
    sources={p.relative_to(before) for p in before.rglob('*.bmp')}
    outputs={p.relative_to(after) for p in after.rglob('*.bmp')}
    if not sources or sources!=outputs:
        raise ValueError(f"Missing or unexpected native frames: {sources^outputs}")
    rows=[]
    for path in sorted(sources):
        row=dict(name=path.as_posix(),**compare(before/path,after/path))
        rows.append(row)
        if row['max']:
            print(path,'MAE',round(row['mae'],7),'max',row['max'],'changed pixels',row['pixels'],
                  'worst region',row['maximum_bounds'])
    print(len(rows),'compared,',sum(not r['max'] for r in rows),'identical,',
          'worst frame MAE',round(max(r['mae'] for r in rows),7),'peak',max(r['max'] for r in rows))
    return rows


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('before',type=Path)
    p.add_argument('after',type=Path)
    p.add_argument('--out',type=Path)
    p.add_argument('--motion-out',type=Path,help='Compare motion.jsonl next to each set of captures')
    p.add_argument('--exact',action='store_true',help='Fail on any RGB change, only for reproducible scenes')
    args=p.parse_args()
    rows=run(args.before,args.after)
    if args.out:
        args.out.write_text(json.dumps(rows,ensure_ascii=False,indent=2),encoding='utf8')
    mismatch=any(r['max'] for r in rows)
    if args.motion_out:
        traces=motion(args.before,args.after)
        args.motion_out.write_text(json.dumps(traces,ensure_ascii=False,indent=2),encoding='utf8')
        mismatch |= any(r['changed'] for r in traces)
    if args.exact and mismatch:
        raise SystemExit(1)
