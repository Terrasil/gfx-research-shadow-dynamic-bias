#!/usr/bin/env python3
"""Validate complete surface-study output and summarize by filter and warp.
Requires Python 3.10+ and no third-party packages. Raw files stay unchanged.
"""
import csv
import math
import statistics as st
import sys
from collections import defaultdict
from pathlib import Path

MODES = {0: 'hard', 1: 'pcf3x3', 2: 'pcss', 3: 'pcss_min_pcf'}
ARMS = {('constant', .0001), ('constant', .003), ('slope', .5), ('receiver', .000002),
        ('numeric', 2.), ('footprint', 2.), ('full', 2.), ('dynamic', 2.),
        ('surface', 1.), ('surface-curved', 1.), ('surface-bounded', 1.)}

def rows(path):
    with path.open(newline='', encoding='utf-8-sig') as f:
        return list(csv.DictReader(f))

def key(r):
    return (int(r['case']), r['method'], round(float(r['parameter']), 8))

def write(path, fields, data):
    with path.open('w', newline='', encoding='utf-8') as f:
        w=csv.writer(f); w.writerow(fields); w.writerows(data)

def rate(a,b):
    return a/b if b else None

def main(root):
    manifest=dict(line.split('=',1) for line in (root/'raster_manifest.txt').read_text().splitlines() if '=' in line)
    if manifest.get('completed') != '1' or not manifest.get('profile','').startswith('surface-'):
        raise ValueError('Not a completed surface study')
    expected=int(manifest['planned']); samples=int(manifest['samples'])
    arms=ARMS | ({('coverage',1.)} if manifest.get('coverage_is_geometry_control')=='1' else set())
    if manifest.get('surface_normal_candidates') == '3x3': arms.add(('surface-normal',1.))
    if manifest.get('surface_complete') == 'conservative_bins_fp32_reject_fp64_confirm': arms.add(('surface-complete',1.))
    if manifest.get('adaptive') == 'fp32_interval_fp64_fallback_v034': arms.add(('adaptive',1.))
    if int(manifest['arms']) != len(arms): raise ValueError('Unexpected arm count')
    quality=rows(root/'raster_quality.csv'); timing=rows(root/'raster_timing.csv'); soft=rows(root/'soft_quality.csv')
    q={key(r):r for r in quality}; t=defaultdict(list); s={key(r):r for r in soft}
    if len(q)!=len(quality) or len(s)!=len(soft): raise ValueError('Duplicate quality row')
    for r in timing: t[key(r)].append((int(r['sample']),int(r['gpu_ns'])))
    required={(i,m,p) for i in range(expected) for m,p in arms}
    if set(q)!=required or set(t)!=required: raise ValueError('Missing or unexpected case/method')
    if any(sorted(i for i,_ in v)!=list(range(samples)) or min(x for _,x in v)<=0 for v in t.values()):
        raise ValueError('Incomplete timing or invalid timestamp')
    if set(s)!={k for k,r in q.items() if int(r['pcf_radius'])>=2}: raise ValueError('Incomplete soft reference')
    groups=defaultdict(list); cases=defaultdict(list)
    for k,r in q.items():
        n={a:int(r[a]) for a in ('lit','shadow','false_shadow','missed_shadow','contact','missed_contact','eligible','excluded')}
        if n['lit']+n['shadow']!=n['eligible']-n['excluded'] or n['false_shadow']>n['lit'] or n['missed_shadow']>n['shadow'] or n['missed_contact']>n['contact'] or n['contact']>n['shadow']:
            raise ValueError(f'Invalid class counts: {k}')
        if k in s:
            z=s[k]
            if int(z['scored'])!=n['lit']+n['shadow'] or int(z['near_blocker_pixels'])!=n['contact'] or any(not 0<=float(z[x])<=1 for x in ('mae','mse','near_blocker_mae')):
                raise ValueError(f'Invalid soft metrics: {k}')
        setting=(r['scene'],r['split'],r['view'],r['resolution'],r['warp'],r['elevation'],r['pcf_radius'],*(n[x] for x in ('lit','shadow','contact','eligible','excluded')))
        cases[k[0]].append(setting)
        mode=int(r['pcf_radius'])
        filter_name=MODES[mode]
        if k[1] in ('surface-complete','adaptive') and manifest.get('surface_complete_filter_model')=='anchored_rays_v033':
            filter_name={0:'hard',1:'anchored_fixed9',2:'angular_disk13',3:'angular_disk13_min_footprint'}[mode]
        group=(filter_name,int(r['warp']),r['split'],k[1],k[2])
        groups[group].append((n,st.median(v for _,v in t[k]),s.get(k)))
    if any(len(set(v))!=1 for v in cases.values()): raise ValueError('Unmatched case metadata')
    out=[]
    for group,data in sorted(groups.items()):
        sums={a:sum(n[a] for n,_,_ in data) for a in data[0][0]}
        softs=[z for _,_,z in data if z is not None]
        # Equal weight per case for timings; pooled denominators for class counts and soft errors.
        mae=rate(sum(float(z['mae'])*int(z['scored']) for z in softs),sum(int(z['scored']) for z in softs))
        mse=rate(sum(float(z['mse'])*int(z['scored']) for z in softs),sum(int(z['scored']) for z in softs))
        cmae=rate(sum(float(z['near_blocker_mae'])*int(z['near_blocker_pixels']) for z in softs),sum(int(z['near_blocker_pixels']) for z in softs))
        fs=rate(sums['false_shadow'],sums['lit']); ms=rate(sums['missed_shadow'],sums['shadow']); mc=rate(sums['missed_contact'],sums['contact'])
        out.append((*group,len(data),sums['lit'],sums['shadow'],sums['contact'],fs,ms,mc,(fs+ms)/2 if fs is not None and ms is not None else None,mae,math.sqrt(mse) if mse is not None else None,cmae,st.median(v for _,v,_ in data)/1000))
    write(root/'surface_summary.csv',['filter','warp','split','method','parameter','cases','lit','shadow','near_blockers','false_shadow_rate','missed_shadow_rate','missed_contact_rate','balanced_error','soft_mae','soft_rmse','soft_near_mae','median_case_gpu_us'],out)
    if manifest.get('adaptive') == 'fp32_interval_fp64_fallback_v034':
        pair=rows(root/'adaptive_agreement.csv')
        if sorted(int(r['case']) for r in pair)!=list(range(expected)):
            raise ValueError('Incomplete paired agreement measurements')
        paired=[]
        for r in pair:
            case=int(r['case']); a=(case,'adaptive',1.); b=(case,'surface-complete',1.)
            if int(r['scored'])!=int(q[a]['lit'])+int(q[a]['shadow']) or not 0<=int(r['mismatched'])<=int(r['scored']):
                raise ValueError('Invalid paired agreement count')
            ma=st.median(v for _,v in t[a]); mb=st.median(v for _,v in t[b]); z=q[a]
            paired.append((case,z['scene'],z['view'],z['resolution'],z['warp'],z['pcf_radius'],r['scored'],r['mismatched'],r['mean_absolute_error'],r['max_absolute_error'],mb/1000,ma/1000,mb/ma))
        write(root/'adaptive_paired.csv',['case','scene','view','resolution','warp','filter_mode','scored','mismatched','mae','max_error','complete_gpu_us','adaptive_gpu_us','speedup'],paired)
        print(f"Adaptive mask differences: {sum(int(r['mismatched']) for r in pair)} / {sum(int(r['scored']) for r in pair)} scored pixels; paired median speedup {st.median(r[-1] for r in paired):.3f}x")
        print(root/'adaptive_paired.csv')
    print(f'Validated {expected} cases, {len(q)} quality rows, {len(timing)} timing samples, {len(s)} soft rows.')
    print(root/'surface_summary.csv')

if __name__=='__main__':
    if len(sys.argv)!=2: raise SystemExit('Usage: python tests/surface_report.py RESULTS_DIRECTORY')
    main(Path(sys.argv[1]))
