"""Offline regression on actual Ridge geometry, not a native raster/GPU benchmark.
Usage: python tests/surface_terrain_gl.py /path/to/coverage-terrain-fixture [map-size]
Requires software EGL/OpenGL and numpy (same as surface_gl_fixture.py).
"""
from surface_gl_fixture import *
import subprocess, sys, tempfile
from pathlib import Path
exe=Path(sys.argv[1]).resolve(); root=Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory() as tmp:
 for alpha in (0,8,16):
  path=Path(tmp)/'ridge.bin'
  subprocess.run([str(exe),str(root/'heightmaps/ridge.pgm'),str(path),str(alpha),sys.argv[2] if len(sys.argv)>2 else '256'],check=True)
  with path.open('rb') as f:
   w,h,size,side,nv,no,ni=map(int,np.fromfile(f,np.uint32,7)); assert side==512
   vertices=np.fromfile(f,np.float32,nv*4).reshape(-1,4)
   offsets=np.fromfile(f,np.uint32,no);indices=np.fromfile(f,np.uint32,ni)
   px=np.fromfile(f,np.float32,h*w*14).reshape(h,w,14)
   tex=np.fromfile(f,np.float32,size*size*4).reshape(size,size,4);assert not f.read(1)
  ssbo(0,vertices);ssbo(1,offsets);ssbo(2,indices)
  upload(0,np.ascontiguousarray(px[:,:,:4]));upload(1,np.ascontiguousarray(px[:,:,4:8]));upload(2,np.ascontiguousarray(px[:,:,8:10]),0x8230,0x8227)
  upload(3,tex);upload(4,np.zeros((size,size),np.uint32),0x8236,0x8D94,0x1405);upload(5,np.zeros((h,w,4),np.float32));viewport(0,0,w,h)
  valid=px[:,:,3]>=2; truth=px[:,:,10]>0.5
  for mode in range(4):
   masks={}
   for m in (12,13,14,15):
    pr=programs[m*2];use(pr)
    for i,n in enumerate(names):ui(ul(pr,n.encode()),i)
    ui(ul(pr,b'mapSize'),size);uf(ul(pr,b'alpha'),alpha);uf(ul(pr,b'parameter'),1);ui(ul(pr,b'radius'),mode)
    draw(4,0,3);v=np.empty((h,w,4),np.float32);read(0,0,w,h,0x1908,0x1406,v.ctypes.data);masks[m]=v[:,:,0].copy()
   matched=np.count_nonzero(masks[14][valid]!=masks[15][valid]); assert matched==0,(alpha,mode,matched)
   print(f"  adaptive vs complete: {matched} mismatches",flush=True)
   reference=px[:,:,10+mode]
   diff=np.abs(masks[14][valid]-reference[valid]); old=np.abs(masks[12][valid]-reference[valid])
   mismatch=np.count_nonzero(diff>1e-5)
   print(f'Ridge map={size} alpha={alpha} mode={mode}: {np.count_nonzero(valid)} valid; old/control MAE={old.mean():.7f}; anchored MAE={diff.mean():.7f}; anchored mismatches={mismatch}',flush=True)
   # Independent BVH uses unrounded world geometry; tolerate no more than 0.1%
   # of eligible pixels differing (projection rounding at silhouettes).
   assert mismatch<=int(np.count_nonzero(valid)*.001),(alpha,mode,mismatch)
   if mode==0:
    for m in (12,13,14,15):
     pred=masks[m]>.5; fp=np.count_nonzero(valid & pred & ~truth);fn=np.count_nonzero(valid & ~pred & truth)
     print(f'  method={m}: false shadows={fp}, missed shadows={fn}; lit={np.count_nonzero(valid & ~truth)}, shadow={np.count_nonzero(valid & truth)}',flush=True)
assert geterr()==0
