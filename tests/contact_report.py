"""Measure the optional --contact-check captures. The near mask is a light-ray test,
not the old 2 m plan-distance box metric. No thresholds are fitted on these scenes.
"""
import argparse, csv
from collections import defaultdict
from pathlib import Path
from PIL import Image
import numpy as np

# Image origin at upper left. Both windows frame fixed architectural junctions.
windows={'arch-valley':(1620,1120,880,480), 'temple-steps':(1850,820,880,480)}
def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source',type=Path)
    parser.add_argument('output',type=Path)
    args=parser.parse_args()
    args.output.mkdir(parents=True,exist_ok=True)
    views=defaultdict(dict)
    with (args.source/'frames.csv').open() as f:
        for record in csv.DictReader(f):
            if (record['width'],record['height'])!=('3840','2160'):raise ValueError('Use --gallery-width=3840')
            if record['pcf_radius']!='0' or record['resolution']!='2048':raise ValueError(record)
            views[record['scene'],int(record['warp'])][record['method']]=record
    if set(views)!={(s,w) for s in windows for w in (0,8,16)}:raise ValueError("Incomplete --contact-check run")
    rows=[]
    pairs=[]
    for (scene,warp),view in sorted(views.items()):
        if set(view)!={'reference','constant','constant-ramp','slope','receiver','footprint','full','selective',
                        'constant-sscs','constant-ramp-sscs','full-sscs','dynamic','dynamic-sscs','numeric'}:
            raise ValueError(f'Incomplete methods for {scene}/{warp}')
        stem=f'{scene}-detail-w{warp}'
        def file(code):return args.source/f'{stem}-{code}.png'
        def mask(code):
            with Image.open(file(code)) as im:
                if im.size!=(3840,2160):raise ValueError(file(code))
                return np.asarray(im.getchannel(0))<128
        valid=mask('excluded')
        near=mask('near')
        ref=mask('reference-visibility')
        if valid.sum()!=int(view['reference']['matched']) or np.any(near & ~(ref & valid)):
            raise ValueError(f'Invalid support for {stem}')
        dynamic=mask("dynamic-visibility")
        for method,r in view.items():
            prediction=mask(method+'-visibility')
            if method.endswith('-sscs'):
                off=mask(method[:-5]+'-visibility')
                if np.any(valid & off & ~prediction):raise ValueError('Contact pass removed an occlusion')
            if warp==8 and method in ('reference','constant','constant-ramp','constant-sscs','constant-ramp-sscs','dynamic','dynamic-sscs'):
                x,y,w,h=windows[scene]
                with Image.open(file(method+'-shaded')) as im:
                    im.convert('RGB').crop((x,y,x+w,y+h)).save(args.output/f'{scene}-{method}-contact.png',compress_level=9)
            if method=='reference':continue
            for region,(x,y,w,h) in [('frame',(0,0,3840,2160)),('junction',windows[scene])]:
                box=np.s_[y:y+h,x:x+w]
                occ=ref[box]&valid[box]
                lit=~ref[box]&valid[box]
                pred=prediction[box]
                short=near[box]
                if method in ("constant-sscs","constant-ramp-sscs","full","numeric","dynamic-sscs"):
                    hit=dynamic[box]
                    both=short & hit & pred
                    pairs.append(dict(scene=scene,warp=warp,region=region,baseline=method,
                                support=valid[box].sum(),different=((hit^pred)&valid[box]).sum(),
                                near=short.sum(),both_hit=both.sum(),both_missed=(short&~hit&~pred).sum(),
                                restored=(short&hit&~pred).sum(),lost=(short&~hit&pred).sum(),
                                false_removed=(lit&~hit&pred).sum(),false_added=(lit&hit&~pred).sum()))
                n=int(short.sum())
                missed=int((short&~pred).sum())
                rows.append(dict(scene=scene,warp=warp,region=region,x=x,y=y,width=w,height=h,
                              method=method,parameter=r['parameter'],lit=lit.sum(),false_shadow=(lit&pred).sum(),
                              occluded=occ.sum(),missed_shadow=(occ&~pred).sum(),near=n,near_missed=missed,
                              near_missed_percent=round(100*missed/n,6) if n else ''))
    with (args.output/'paired_contacts.csv').open('w',newline='') as f:
        writer=csv.DictWriter(f,fieldnames=pairs[0]);writer.writeheader();writer.writerows(pairs)
    with (args.output/'contacts.csv').open('w',newline='') as f:
        writer=csv.DictWriter(f,fieldnames=rows[0]);writer.writeheader();writer.writerows(rows)
    print('PASS',len(views),'views,',len(rows),'sets of counts')
if __name__=='__main__':main()
