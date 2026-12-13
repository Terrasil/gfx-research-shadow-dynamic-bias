"""Reproduce the two held-out tables of the untimed post profile (standard library)."""
import argparse
import csv
from itertools import product
from pathlib import Path
from statistics import mean

METHODS = {
    ('constant', .0001): r'Constant $10^{-4}$',
    ('constant-sscs', .0001): r'Constant $10^{-4}$ + SSCS',
    ('constant', .003): r'Constant $0.003$',
    ('constant-sscs', .003): r'Constant $0.003$ + SSCS',
    ('receiver', .000002): r'Receiver $2\cdot10^{-6}$',
    ('numeric', 2): 'Numerics',
    ('footprint', 2): 'Footprint',
    ('full', 2): 'Full',
    ('dynamic', 2): r'\textbf{Dynamic}',
    ('dynamic-sscs', 2): 'Dynamic + SSCS'
}

def require(ok, message):
    if not ok:
        raise ValueError(message)

def analyze(root):
    meta = dict(x.split("=", 1) for x in (root/'raster_manifest.txt').read_text().splitlines() if x)
    require(meta.get('profile')=='post' and meta.get('completed')=='1' and meta.get('planned')=='192',
            "Expected a complete --raster-study=post run")
    cases, ids = {}, {}
    with (root/'raster_quality.csv').open(newline='',encoding='utf-8-sig') as file:
        for r in csv.DictReader(file):
            key = (r['scene'], r['view'], *(int(r[k]) for k in ('resolution','warp','elevation','pcf_radius')))
            require(r['split']==('calibration' if key[0]=='ramp' else 'held-out'), f"Wrong split {key}")
            require(ids.setdefault(int(r['case']), key)==key, f"Inconsistent case ID {key}")
            method = r['method'],round(float(r['parameter']), 8)
            case = cases.setdefault(key,{})
            require(method in METHODS and method not in case,f"Unexpected or duplicate arm {key} {method}")
            counts = {k:int(r[k]) for k in ('eligible','excluded','lit','shadow','contact','false_shadow','missed_shadow','missed_contact')}
            t=counts
            require(t['lit']>0 and t['shadow']>0 and t['lit']+t['shadow']==t['eligible']-t['excluded']
                    and 0<=t['false_shadow']<=t['lit'] and 0<=t['missed_contact']<=t['missed_shadow']<=t['shadow']
                    and t['missed_contact']<=t['contact']<=t['shadow'], f"Bad counts in {key}")
            case[method]=counts
    grid=set(product(('ramp','hills','terraces','ridge'),('overview','contact'),(1024,2048),(0,8,16),(18,38),(0,1)))
    require(set(ids)==set(range(192)) and set(cases)==grid, 'Incomplete grid')
    def darker(a,b):
        return (a['false_shadow']>=b['false_shadow'] and a['missed_shadow']<=b['missed_shadow']
                and a['missed_contact']<=b['missed_contact'])
    for k,c in cases.items():
        require(set(c)==set(METHODS), f'Missing method in {k}')
        for col in ('lit','shadow','contact','eligible','excluded'):
            require(len({t[col] for t in c.values()})==1, f'Different {col} support at {k}')
        require(darker(c['numeric',2],c['dynamic',2]), f'Endpoint monotonicity failed in {k}')
        for name,value in METHODS:
            if name.endswith('-sscs'):
                require(darker(c[name,value], c[name[:-5],value]), f'Contact monotonicity failed at {k}')
    result,tex=[],[]
    for m,label in METHODS.items():
        row=[label]
        for radius in (0,1):
            t=[a[m] for k,a in cases.items() if k[0]!='ramp' and k[-1]==radius]
            fs=100*mean(x['false_shadow']/x['lit'] for x in t)
            ms=100*mean(x['missed_shadow']/x['shadow'] for x in t)
            near=sum(x['contact'] for x in t)
            miss=sum(x['missed_contact'] for x in t)
            result.append(dict(method=m[0],parameter=m[1],radius=radius,cases=len(t),
                               fs_percent=fs,ms_percent=ms,near=near,near_missed=miss))
            row.extend((f'{fs:.3f}',f'{ms:.3f}',str(miss)))
        tex.append(' & '.join(row)+r'\\')
    with (root/'post_summary.csv').open('w',newline='') as file:
        w=csv.DictWriter(file,fieldnames=result[0])
        w.writeheader()
        w.writerows(result)
    (root/'post_rows.tex').write_text(r'\newcommand{\PostRows}{%'+'\n'+'\n'.join(tex)+'%\n}\n',encoding='utf-8')
    print('PASS 192 cases, 10 arms each. Held-out near samples per filter:', result[0]['near'])

if __name__ == '__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('run',type=Path)
    analyze(p.parse_args().run)
