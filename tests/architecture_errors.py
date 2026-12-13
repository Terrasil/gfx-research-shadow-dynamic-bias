from pathlib import Path
import numpy as np,csv,sys
from PIL import Image
root=Path(sys.argv[1])
def mask(f):
    m=np.asarray(Image.open(root/f).convert('L'))
    values=np.unique(m)
    return m<128
rows=[]
for r in csv.DictReader((root/'frames.csv').open()):
 stem=r['scene']+'-'+r['pose']
 if r['method']=='reference':continue
 valid=mask(stem+'-excluded.png')
 assert valid.sum()==int(r['matched'])
 ref=mask(stem+'-reference-visibility.png')
 err=mask(stem+'-'+r['method']+'-visibility.png')
 lit=valid&~ref
 occ=valid&ref
 for k in ['reference',r['method']]:
    assert set(np.unique(np.asarray(Image.open(root/(stem+'-'+k+'-visibility.png')).convert('L'))[valid]))=={31,224}
 fs=100*err[lit].mean()
 ms=100*(~err[occ]).mean()
 rows.append(dict(scene=r['scene'],pose=r['pose'],method=r['method'],parameter=r['parameter'],matched=valid.sum(),lit=lit.sum(),occluded=occ.sum(),fs=fs,ms=ms,be=(fs+ms)/2))
with (root/'architecture_errors.csv').open('w',newline='') as f:
 out=csv.DictWriter(f,fieldnames=rows[0]);out.writeheader();out.writerows(rows)
for m in sorted(set(r['method'] for r in rows)):
 print(m,*(round(float(np.mean([r[k] for r in rows if r['method']==m])),5) for k in ['fs','ms','be']))
