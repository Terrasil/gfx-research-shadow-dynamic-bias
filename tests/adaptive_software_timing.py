"""Software-only wall-clock pilot, NOT a GPU benchmark. Compare matched shaders.
Usage: python tests/adaptive_software_timing.py /path/to/coverage-terrain-fixture
"""
from surface_gl_fixture import *
import subprocess, sys, tempfile, time, statistics
from pathlib import Path
exe=Path(sys.argv[1]).resolve(); root=Path(__file__).resolve().parents[1]
finish=sig(g,'glFinish',None,[])
with tempfile.TemporaryDirectory() as tmp:
 path=Path(tmp)/'ridge.bin'
 subprocess.run([str(exe),str(root/'heightmaps/ridge.pgm'),str(path),'8','512'],check=True)
 with path.open('rb') as f:
  w,h,size,side,nv,no,ni=map(int,np.fromfile(f,np.uint32,7)); assert side==512
  vertices=np.fromfile(f,np.float32,nv*4).reshape(-1,4)
  offsets=np.fromfile(f,np.uint32,no);indices=np.fromfile(f,np.uint32,ni)
  px=np.fromfile(f,np.float32,h*w*14).reshape(h,w,14)
  tex=np.fromfile(f,np.float32,size*size*4).reshape(size,size,4);assert not f.read(1)
 ssbo(0,vertices);ssbo(1,offsets);ssbo(2,indices)
 upload(0,np.ascontiguousarray(px[:,:,:4]));upload(1,np.ascontiguousarray(px[:,:,4:8]));upload(2,np.ascontiguousarray(px[:,:,8:10]),0x8230,0x8227)
 upload(3,tex);upload(4,np.zeros((size,size),np.uint32),0x8236,0x8D94,0x1405);upload(5,np.zeros((h,w,4),np.float32));viewport(0,0,w,h)
 def bind(m,mode):
  pr=programs[m*2];use(pr)
  for i,n in enumerate(names):ui(ul(pr,n.encode()),i)
  ui(ul(pr,b'mapSize'),size);uf(ul(pr,b'alpha'),8);uf(ul(pr,b'parameter'),1);ui(ul(pr,b'radius'),mode)
 print('Software wall-clock milliseconds (llvmpipe), not GPU timing:')
 for mode in range(4):
  t={14:[],15:[]}
  for m in (14,15):
   bind(m,mode)
   for _ in range(4):draw(4,0,3);finish()
  for rep in range(11):
   for m in ((14,15) if rep%2==0 else (15,14)):
    bind(m,mode);finish();start=time.perf_counter_ns();draw(4,0,3);finish();t[m].append((time.perf_counter_ns()-start)/1e6)
  a,b=(statistics.median(t[m]) for m in (14,15))
  print(f'mode={mode} complete={a:.6f} ms adaptive={b:.6f} ms ratio={a/b:.3f}',flush=True)
 assert geterr()==0
