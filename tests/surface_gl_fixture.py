import os,ctypes as C,pathlib
os.environ['EGL_PLATFORM']='surfaceless';os.environ['MESA_GL_VERSION_OVERRIDE']='4.6';os.environ['MESA_GLSL_VERSION_OVERRIDE']='460'
e=C.CDLL('libEGL.so.1'); g=C.CDLL('libGL.so.1'); I=C.c_int; P=C.c_void_p; U=C.c_uint

def sig(lib,n,rest,args):
 f=getattr(lib,n); f.restype=rest;f.argtypes=args;return f
get=sig(e,'eglGetDisplay',P,[P]); init=sig(e,'eglInitialize',I,[P,C.POINTER(I),C.POINTER(I)]); bind=sig(e,'eglBindAPI',I,[U]); choose=sig(e,'eglChooseConfig',I,[P,C.POINTER(I),C.POINTER(P),I,C.POINTER(I)]); create=sig(e,'eglCreateContext',P,[P,P,P,C.POINTER(I)]); current=sig(e,'eglMakeCurrent',I,[P,P,P,P]);
d=get(None);a=I();b=I();assert init(d,C.byref(a),C.byref(b));assert bind(0x30A2);cfg=P();num=I();assert choose(d,(I*5)(0x3040,8,0x3033,1,0x3038),C.byref(cfg),1,C.byref(num)) and num.value
ctx=create(d,cfg,None,(I*7)(0x3098,4,0x30FB,6,0x30FD,1,0x3038));assert ctx;assert current(d,None,None,ctx)
print(sig(g,'glGetString',C.c_char_p,[U])(0x1F02).decode(),sig(g,'glGetString',C.c_char_p,[U])(0x1F01).decode())
cs=sig(g,'glCreateShader',U,[U]);ss=sig(g,'glShaderSource',None,[U,I,C.POINTER(C.c_char_p),C.POINTER(I)]);co=sig(g,'glCompileShader',None,[U]);iv=sig(g,'glGetShaderiv',None,[U,U,C.POINTER(I)]);log=sig(g,'glGetShaderInfoLog',None,[U,I,C.POINTER(I),C.c_char_p]);cp=sig(g,'glCreateProgram',U,[]);attach=sig(g,'glAttachShader',None,[U,U]);link=sig(g,'glLinkProgram',None,[U]);pi=sig(g,'glGetProgramiv',None,[U,U,C.POINTER(I)]);pl=sig(g,'glGetProgramInfoLog',None,[U,I,C.POINTER(I),C.c_char_p]);
def compile(src,kind):
 s=cs(kind);raw=C.c_char_p(src.encode());ss(s,1,C.byref(raw),None);co(s);ok=I();iv(s,0x8B81,C.byref(ok));buf=C.create_string_buffer(8192);log(s,8192,None,buf);assert ok.value,buf.value.decode();return s
p=pathlib.Path(__file__).resolve().parents[1]/'shaders';vs=compile((p/'fullscreen.vert').read_text(),0x8B31);src=(p/'shadow.frag').read_text();programs=[]
for m in range(16):
 for diag in range(2):
  frag=compile(src.replace('#version 460 core',f'#version 460 core\n#define METHOD {m}\n#define DIAGNOSTICS {diag}'),0x8B30);pr=cp();attach(pr,vs);attach(pr,frag);link(pr);ok=I();pi(pr,0x8B82,C.byref(ok));buf=C.create_string_buffer(8192);pl(pr,8192,None,buf);assert ok.value,buf.value.decode();programs.append(pr)
print('32 GLSL variants compiled and linked.')
# Execute each new program on 1x1 synthetic receiver and 16x16 affine shadow map.
import numpy as np
F=C.c_float
createTex=sig(g,'glGenTextures',None,[I,C.POINTER(U)]);active=sig(g,'glActiveTexture',None,[U]);bt=sig(g,'glBindTexture',None,[U,U]);tp=sig(g,'glTexParameteri',None,[U,U,I]);ti=sig(g,'glTexImage2D',None,[U,I,I,I,I,I,U,U,P]);genfb=sig(g,'glGenFramebuffers',None,[I,C.POINTER(U)]);bf=sig(g,'glBindFramebuffer',None,[U,U]);att=sig(g,'glFramebufferTexture2D',None,[U,U,U,U,I]);chk=sig(g,'glCheckFramebufferStatus',U,[U]);genvao=sig(g,'glGenVertexArrays',None,[I,C.POINTER(U)]);bvao=sig(g,'glBindVertexArray',None,[U]);viewport=sig(g,'glViewport',None,[I,I,I,I]);use=sig(g,'glUseProgram',None,[U]);ul=sig(g,'glGetUniformLocation',I,[U,C.c_char_p]);ui=sig(g,'glUniform1i',None,[I,I]);uf=sig(g,'glUniform1f',None,[I,F]);draw=sig(g,'glDrawArrays',None,[U,I,I]);read=sig(g,'glReadPixels',None,[I,I,I,I,U,U,P]);geterr=sig(g,'glGetError',U,[])
textures=(U*6)();createTex(6,textures)
def upload(slot,arr,internal=0x8814,fmt=0x1908,typ=0x1406):
 active(0x84C0+slot);bt(0x0DE1,textures[slot]);tp(0x0DE1,0x2801,0x2600);tp(0x0DE1,0x2800,0x2600);ti(0x0DE1,0,internal,arr.shape[1],arr.shape[0],0,fmt,typ,arr.ctypes.data)
upload(5,np.zeros((1,1,4),np.float32)); fb=U();genfb(1,C.byref(fb));bf(0x8D40,fb);att(0x8D40,0x8CE0,0x0DE1,textures[5],0);assert chk(0x8D40)==0x8CD5;vao=U();genvao(1,C.byref(vao));bvao(vao);viewport(0,0,1,1)
upload(2,np.zeros((1,1),np.float32),0x822E,0x1903);upload(4,np.zeros((16,16),np.uint32),0x8236,0x8D94,0x1405)
names=['positions','gradients','inputError','depthSlope','casterPlanes'];count=0
for alpha in [0,8,16]:
 def inv(x):return x/(1+alpha-alpha*abs(x))
 px,py=inv(.02),inv(.03)
 for sign in [-1,1]:
  gx,gy=.25*sign,-.1
  upload(0,np.array([[[px,py,.5,2]]],np.float32));upload(1,np.array([[[gx,gy,0,0]]],np.float32))
  for blocked in [False,True]:
   tex=np.zeros((16,16,4),np.float32)
   for y in range(16):
    for x in range(16):tex[y,x,:3]=[.5+gx*(inv((2*x+1)/16-1)-px)+gy*(inv((2*y+1)/16-1)-py)-(.00005 if blocked else 0),gx,gy]
   upload(3,tex)
   for method in [8,9,10]:
    pr=programs[method*2];use(pr)
    for i,n in enumerate(names):ui(ul(pr,n.encode()),i)
    ui(ul(pr,b'mapSize'),16);uf(ul(pr,b'alpha'),alpha);uf(ul(pr,b'parameter'),1)
    for mode in range(4):
     ui(ul(pr,b'radius'),mode);draw(4,0,3);v=(F*4)();read(0,0,1,1,0x1908,0x1406,v);assert abs(v[0]-int(blocked))<1e-6,(alpha,sign,blocked,method,mode,v[0]);count+=1
assert geterr()==0
print(f'{count} GLSL execution cases passed: same plane/near blocker, both slope signs, 3 warp strengths, 4 filters, 3 candidates.')
# Additional native geometry-control tests. Receiver ID 1, same-plane neighbor ID 2,
# actual occluder ID 3; candidate IDs in existing alpha component of depthSlope.
# Test coverage separately from depth: a near triangle may cover a texel center
# without covering the continuous query position, and vice versa.
genbuf=sig(g,'glGenBuffers',None,[I,C.POINTER(U)])
bindbuf=sig(g,'glBindBuffer',None,[U,U])
bufferdata=sig(g,'glBufferData',None,[U,C.c_ssize_t,P,U])
bindbase=sig(g,'glBindBufferBase',None,[U,U,U])
buffers=(U*3)();genbuf(3,buffers)
def ssbo(slot,arr):
 bindbuf(0x90D2,buffers[slot]);bufferdata(0x90D2,arr.nbytes,arr.ctypes.data,0x88E4);bindbase(0x90D2,slot,buffers[slot])
def tri(xy,zfn):
 return [[x,y,zfn(x,y),0] for x,y in xy]
count2=0
for alpha in [0,8,16]:
 def inv(x):return x/(1+alpha-alpha*abs(x))
 px,py=inv(.02),inv(.03)
 for sign in [-1,1]:
  gx,gy=.25*sign,-.1
  def plane(x,y):return .5+gx*(x-px)+gy*(y-py)
  upload(0,np.array([[[px,py,.5,2]]],np.float32));upload(1,np.array([[[gx,gy,0,0]]],np.float32));upload(2,np.array([[[0,1]]],np.float32),0x8230,0x8227)
  # two different triangles on the same plane, plus a third closer one
  big=[(-.9,-.9),(.9,-.9),(0,.9)]
  for case in ['coplanar','blocker','off_target','unsampled']:
   # off_target is on the other side of the light plane, never covering query.
   # unsampled exists in the geometry but is absent from shadow-map candidate IDs.
   blocker=[(.65,.65),(.8,.65),(.7,.8)] if case=='off_target' else big
   verts=np.array(tri(big,plane)+tri(big,plane)+tri(blocker,lambda x,y:plane(x,y)-.00005),np.float32)
   ssbo(0,verts);ssbo(1,np.arange(512*512+1,dtype=np.uint32)*3);ssbo(2,np.tile(np.arange(3,dtype=np.uint32),512*512))
   # For coplanar, omit occluder from both geometry bins and map.
   if case=='coplanar':
    ssbo(1,np.arange(512*512+1,dtype=np.uint32)*2);ssbo(2,np.tile(np.arange(2,dtype=np.uint32),512*512))
   tex=np.zeros((16,16,4),np.float32)
   for y in range(16):
    for x in range(16):
     z=plane(inv((2*x+1)/16-1),inv((2*y+1)/16-1));id=3 if case in ['blocker','off_target'] else 2
     tex[y,x]=[z-(.00005 if id==3 else 0),gx,gy,id]
   upload(3,tex)
   for method in [12,13,14,15]:
    pr=programs[method*2];use(pr)
    for i,n in enumerate(names):ui(ul(pr,n.encode()),i)
    ui(ul(pr,b'mapSize'),16);uf(ul(pr,b'alpha'),alpha);uf(ul(pr,b'parameter'),1)
    for mode in range(4):
     ui(ul(pr,b'radius'),mode);draw(4,0,3);v=(F*4)();read(0,0,1,1,0x1908,0x1406,v)
     expected=case=='blocker' or (case=='unsampled' and method in [12,14,15])
     assert abs(v[0]-int(expected))<1e-6,(case,alpha,sign,method,mode,v[0]);count2+=1
assert geterr()==0
print(f'{count2} geometry tests passed: adjacent coplanar primitives, real blockers, extrapolation rejection and explicitly unsampled blockers.')
# Compile/link actual scene and geometry-map pipelines too (not just post-pass).
for files in [[('scene.vert',0x8B31),('scene.frag',0x8B30)],[('light.vert',0x8B31),('light.geom',0x8DD9),('light.frag',0x8B30)]]:
 pr=cp()
 for file,kind in files:attach(pr,compile((p/file).read_text(),kind))
 link(pr);ok=I();pi(pr,0x8B82,C.byref(ok));buf=C.create_string_buffer(8192);pl(pr,8192,None,buf);assert ok.value,buf.value.decode()
print('Scene and shadow-map shader pipelines compiled and linked.')
pr=cp();attach(pr,vs);attach(pr,compile((p/'live_shade.frag').read_text(),0x8B30));link(pr);ok=I();pi(pr,0x8B82,C.byref(ok));buf=C.create_string_buffer(8192);pl(pr,8192,None,buf);assert ok.value,buf.value.decode()
print('Display/normal diagnostic shader compiled and linked.')
