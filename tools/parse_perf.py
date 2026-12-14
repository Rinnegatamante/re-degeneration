"""Summarize comparable 120-frame Vita profiling windows (not instant FPS)."""
import argparse,collections,re,statistics
from pathlib import Path
p=argparse.ArgumentParser(description=__doc__);p.add_argument('log',type=Path);p.add_argument('--draws',type=int,default=76);p.add_argument('--indices-min',type=int,default=322000);p.add_argument('--indices-max',type=int,default=325000);a=p.parse_args()
raw=a.log.read_bytes();s=raw.decode('utf-16' if raw.startswith((b'\xff\xfe',b'\xfe\xff')) else 'utf-8',errors='replace')
rows=collections.defaultdict(list)
for line in s.splitlines():
    if 'RDG PERF:' not in line or ' n=' not in line:continue
    d={k:int(v) for k,v in re.findall(r'\b(\w+)=(\d+)\b',line)}
    if d.get('draw')!=a.draws*d['n'] or not a.indices_min<=d.get('idx',0)<=a.indices_max:continue
    rows[d.get('ab',0)].append(d)
for key,group in sorted(rows.items()):
    n=sum(d['n'] for d in group);us=sum(d['us'] for d in group)
    print(f'variant={key} windows={len(group)} frames={n} ms={us/n/1000:.3f} fps={n*1e6/us:.3f} p95-window-median={statistics.median(d["p95ms"] for d in group)}ms')
    for k in ('hud_us','input_us','map_us','draw_us','swap_us','yield_us','clock_us','sync_us','upload_us','mem_us','run'):
        if k in group[0]:print(f'  {k}/frame={sum(d[k] for d in group)/n:.2f}us')
    if 'map_n' in group[0]:print(f'  map calls/window={statistics.mean(d["map_n"] for d in group):.1f}')
    if sum(d.get('clock_n',0) for d in group):print(f'  clock us/call={sum(d["clock_us"] for d in group)/sum(d["clock_n"] for d in group):.3f}')
if not rows:raise SystemExit('No comparable windows')
