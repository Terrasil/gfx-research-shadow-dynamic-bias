#version 460 core

uniform sampler2D positions, gradients, inputError, depthSlope;
uniform usampler2D casterPlanes;
uniform int mapSize, radius;
uniform float alpha, parameter;
out vec4 color;

float gammaN(float operations) {
    float u = operations * 5.960464477539063e-8;
    return u / (1.0-u);
}

vec2 warp(vec2 p) {
    return ((1.0+alpha)*p)/(1.0+alpha*abs(p));
}

vec2 inverseWarp(vec2 q) {
    return q/(1.0+alpha-alpha*abs(q));
}

vec2 warpDerivative(vec2 p) {
    vec2 d = 1.0+alpha*abs(p);
    return (1.0+alpha)/(d*d);
}

vec2 inverseError(vec2 lo, vec2 hi) {
    vec2 m = max(abs(lo),abs(hi));
    vec2 qe = gammaN(4.0)*(1.0+m);
    if (alpha == 0.0) return qe;
    vec2 re = qe+gammaN(1.0)*m;
    vec2 denom = 1.0+alpha-alpha*m;
    vec2 de = gammaN(2.0)*(1.0+alpha+alpha*m)+alpha*re;
    vec2 q = m/denom;
    return (re+q*de)/(denom-de)+gammaN(1.0)*q;
}

vec2 casterGradient(ivec2 pixel, out bool valid) {
    uint packedPlane = texelFetch(casterPlanes,pixel,0).r;
    vec2 e = unpackSnorm2x16(packedPlane);
    float z = 1.0-abs(e.x)-abs(e.y);
    valid = packedPlane != 0x7fff7fffu && abs(z) > 1e-7;
    float correction = clamp(-z,0.0,1.0);
    e += mix(vec2(correction),vec2(-correction),greaterThanEqual(e,vec2(0.0)));
    return valid ? -0.25*e/z : vec2(0.0);
}

#if METHOD == 12 || METHOD == 13 || METHOD == 14 || METHOD == 15
// Coverage control: every projected triangle overlapping the light-space bin
// is a candidate. A plane is evaluated only if its actual triangle covers q.
// This does not rely on the depth at a discrete texel center.
layout(std430,binding=0) readonly buffer CoverageVertices { vec4 coverageVertices[]; };
layout(std430,binding=1) readonly buffer CoverageOffsets { uint coverageOffsets[]; };
layout(std430,binding=2) readonly buffer CoverageIndices { uint coverageIndices[]; };
const int coverageSide=512;
double cross2(dvec2 a,dvec2 b) { return a.x*b.y-a.y*b.x; }
bool triangleDepth(uint id, dvec2 q, bool requireCoverage, out double z) {
    uint base=3u*id;
    if(base+2u>=uint(coverageVertices.length())) return false;
    dvec3 a=dvec3(coverageVertices[base].xyz);
    dvec3 u=dvec3(coverageVertices[base+1u].xyz)-a;
    dvec3 v=dvec3(coverageVertices[base+2u].xyz)-a;
    double area=cross2(u.xy,v.xy);
    if(abs(area)<=1e-20LF) return false;
    dvec2 r=q-a.xy;
    dvec2 b=dvec2(cross2(r,v.xy),cross2(u.xy,r))/area;
    if(requireCoverage && (b.x < -1e-12LF || b.y < -1e-12LF || b.x+b.y > 1.0LF+1e-12LF)) return false;
    z=a.z+b.x*u.z+b.y*v.z;
    return z>0.0LF && z<1.0LF;
}
// A candidate can be discarded only when both signs of the edge function are
// certain. Error bound covers three float subtractions/products per term;
// uncertain signs deliberately fall back to the FP64 coverage reference.
vec2 edgeWithError(vec2 a, vec2 b, vec2 q) {
    precise vec2 u=a-q, v=b-q;
    precise float p=u.x*v.y, n=u.y*v.x;
    precise float e=p-n;
    return vec2(e, gammaN(12.0)*(abs(p)+abs(n))+1e-30);
}
bool possiblyCovers(uint id, vec2 q, float zrUpper) {
    uint base=3u*id;
    if(base+2u>=uint(coverageVertices.length())) return false;
    vec3 a=coverageVertices[base].xyz;
    vec3 b=coverageVertices[base+1u].xyz;
    vec3 c=coverageVertices[base+2u].xyz;
    // Strict bounds with small padding also cover the reference's barycentric
    // boundary tolerance. Depth is affine inside the triangle.
    const float pad=2e-6;
    if(any(lessThan(q,min(a.xy,min(b.xy,c.xy))-pad)) ||
       any(greaterThan(q,max(a.xy,max(b.xy,c.xy))+pad))) return false;
    if(min(a.z,min(b.z,c.z))>zrUpper+pad) return false;
    vec2 e0=edgeWithError(a.xy,b.xy,q);
    vec2 e1=edgeWithError(b.xy,c.xy,q);
    vec2 e2=edgeWithError(c.xy,a.xy,q);
    // The FP64 control accepts barycentric weights down to -1e-12.
    // Add a conservative absolute edge margin for that policy.
    vec3 edge=vec3(e0.x,e1.x,e2.x);
    vec3 err=vec3(e0.y,e1.y,e2.y)+vec3(2e-7);
    return !(any(greaterThan(edge,err)) && any(lessThan(edge,-err)));
}
bool coverageTap(vec2 target, vec4 pos, vec4 g, float inputBound,
                 out float shownBias, out float depthGap) {
    shownBias=0.0; depthGap=0.0;
    if(any(greaterThan(abs(target),vec2(1.0)))) return false;
    // gl_PrimitiveID is stored as an exactly representable one-based float.
    uint receiver=uint(texelFetch(inputError,ivec2(gl_FragCoord.xy),0).g);
    if(receiver==0u) return false; // available only in the native geometry path
    --receiver;
    dvec2 q=dvec2(target);
    double zr=double(pos.z)+dot(dvec2(g.xy),q-dvec2(pos.xy));
    double exactReceiver=0.0LF;
    if(triangleDepth(receiver,q,false,exactReceiver)) zr=exactReceiver;
    if(zr<=0.0LF || zr>=1.0LF) return false;
    // No footprint-sized or curvature bias: only a small numerical tolerance.
    double epsilon=max(double(inputBound),double(gammaN(4.0))*(1.0LF+abs(zr)));
    shownBias=float(epsilon);
    ivec2 cell=clamp(ivec2(floor((target*0.5+0.5)*float(coverageSide))),ivec2(0),ivec2(coverageSide-1));
    uint bin=uint(cell.y*coverageSide+cell.x);
    if(bin+1u>=uint(coverageOffsets.length())) return false;
    uint end=coverageOffsets[bin+1u];
    double nearest=zr;
    for(uint i=coverageOffsets[bin];i<end;++i) {
        uint id=coverageIndices[i];
        if(id==receiver) continue;
#if METHOD == 14 || METHOD == 15
        if(!possiblyCovers(id,target,float(zr))) continue;
#endif
        double zc=0.0LF;
        if(triangleDepth(id,q,true,zc) && zc<nearest) {
            nearest=zc;
            // Fixed filters only need a binary result. PCSS requires nearest depth.
            if(radius<=1 && zr-nearest>epsilon) {depthGap=float(zr-nearest);return true;}
        }
    }
    depthGap=float(zr-nearest);
    return zr-nearest>epsilon;
}
#if METHOD == 14 || METHOD == 15
// Filtered visibility must originate at the real receiver, not at a point
// extrapolated outside its triangle. In light coordinates a ray is
// q(z) = origin.xy + slope * (origin.z - z), with z decreasing toward light.
// Shearing the candidate triangle by this ray direction reduces its intersection
// to the same exact 2-D coverage test used by the central hard ray.
#if METHOD == 15
// Error-enclosed FP32 predicate. Return -1 for ambiguous cases; the original
// FP64 test remains authoritative near triangle edges and depth boundaries.
vec2 adaptiveEdge(vec2 a, vec2 ea, vec2 b, vec2 eb) {
    precise float p=a.x*b.y, n=a.y*b.x;
    precise float value=p-n;
    float error=dot(abs(a),eb.yx)+dot(abs(b),ea.yx)+dot(ea,eb.yx)
              +gammaN(8.0)*(abs(p)+abs(n));
    return vec2(value,error*1.00001+1e-30);
}
vec2 shearError(vec3 a, vec3 o, vec2 slope) {
    // Includes rounding of the FP64 origin and direction to float, differences,
    // product, and sum. Inputs are in normalized light coordinates.
    return gammaN(16.0)*(abs(a.xy)+abs(o.xy)+abs(slope)*(abs(o.z)+abs(a.z)))+vec2(1e-30);
}
int adaptivePredicate(vec3 a, vec3 b, vec3 c, dvec3 origin, dvec2 slope, double epsilon) {
    vec3 o=vec3(origin); vec2 d=vec2(slope);
    precise vec2 x=a.xy-o.xy-d*(o.z-a.z);
    precise vec2 y=b.xy-o.xy-d*(o.z-b.z);
    precise vec2 w=c.xy-o.xy-d*(o.z-c.z);
    vec2 ex=shearError(a,o,d), ey=shearError(b,o,d), ew=shearError(c,o,d);
    vec2 e0=adaptiveEdge(y,ey,w,ew),e1=adaptiveEdge(w,ew,x,ex),e2=adaptiveEdge(x,ex,y,ey);
    vec3 e=vec3(e0.x,e1.x,e2.x), err=vec3(e0.y,e1.y,e2.y);
    // Include the FP64 control's tiny permitted negative barycentric weights.
    float areaUpper=dot(abs(e)+err,vec3(1.0));
    err+=vec3(areaUpper*2e-12+1e-30);
    bvec3 positive=greaterThan(e,err), negative=lessThan(e,-err);
    if(any(positive)&&any(negative)) return 0;
    if(all(negative)) e=-e;
    else if(!all(positive)) return -1;
    // Strictly interior. Compare depth using unnormalized barycentric weights;
    // avoid a division. Enclose weighted sum and depth-threshold rounding.
    vec3 z=vec3(a.z,b.z,c.z);
    float areaLower=dot(e-err,vec3(1.0));
    if(areaLower<=1e-20) return -1;
    float threshold=float(origin.z-epsilon);
    float zRound=gammaN(8.0)*(abs(o.z)+abs(float(epsilon))+abs(threshold)+1.0);
    if(min(z.x,min(z.y,z.z))>threshold+zRound || max(z.x,max(z.y,z.z)) < -zRound) return 0;
    if(max(z.x,max(z.y,z.z))<threshold-zRound && min(z.x,min(z.y,z.z))>zRound) return 1;
    vec3 dz=z-vec3(threshold);
    float depthError=gammaN(8.0)*(abs(o.z)+abs(float(epsilon))+abs(threshold));
    vec3 de=gammaN(4.0)*(abs(z)+abs(threshold))+vec3(depthError);
    precise float gap=dot(e,dz);
    float gapError=(dot(err,abs(dz))+dot(abs(e)+err,de)+gammaN(8.0)*dot(abs(e),abs(dz)))*1.00001+1e-30;
    precise float nearValue=dot(e,z);
    float nearError=(dot(err,abs(z))+gammaN(8.0)*dot(abs(e),abs(z)))*1.00001+1e-30;
    if(gap>gapError || nearValue < -nearError) return 0;
    if(gap < -gapError && nearValue > nearError) return 1;
    return -1;
}
#endif
bool anchoredCandidate(uint id, uint receiver, dvec3 origin, dvec2 slope, double epsilon) {
    if(id==receiver) return false;
    uint base=3u*id;
    if(base+2u>=uint(coverageVertices.length())) return false;
    vec3 af=coverageVertices[base].xyz, bf=coverageVertices[base+1u].xyz, cf=coverageVertices[base+2u].xyz;
    vec3 of=vec3(origin); vec2 sf=vec2(slope);
    if(min(af.z,min(bf.z,cf.z))>of.z+2e-6) return false;
    // Cheap conservative AABB rejection in the sheared ray coordinates.
    vec2 a0=af.xy-of.xy-sf*(of.z-af.z);
    vec2 b0=bf.xy-of.xy-sf*(of.z-bf.z);
    vec2 c0=cf.xy-of.xy-sf*(of.z-cf.z);
    vec2 pad=2e-6*(vec2(1.0)+abs(sf));
    if(any(greaterThan(min(a0,min(b0,c0)),pad)) ||
       any(lessThan(max(a0,max(b0,c0)),-pad))) return false;
#if METHOD == 15
    int decision=adaptivePredicate(af,bf,cf,origin,slope,epsilon);
    if(decision>=0) return decision!=0;
#endif
    dvec3 a=dvec3(af), b=dvec3(bf), c=dvec3(cf);
    dvec2 x=a.xy-origin.xy-slope*(origin.z-a.z);
    dvec2 y=b.xy-origin.xy-slope*(origin.z-b.z);
    dvec2 w=c.xy-origin.xy-slope*(origin.z-c.z);
    dvec2 u=y-x, v=w-x;
    double area=cross2(u,v);
    if(abs(area)<=1e-20LF) return false;
    dvec2 bary=dvec2(cross2(-x,v),cross2(u,-x))/area;
    if(bary.x < -1e-12LF || bary.y < -1e-12LF || bary.x+bary.y>1.0LF+1e-12LF) return false;
    double z=a.z+bary.x*(b.z-a.z)+bary.y*(c.z-a.z);
    return z>0.0LF && origin.z-z>epsilon;
}

bool anchoredRay(uint receiver, dvec3 origin, dvec2 slope, double epsilon, uint seed) {
#if METHOD == 15
    // A shadow-map primitive can certify occlusion, never absence of occlusion.
    bool interiorRay=all(lessThanEqual(abs(origin.xy),dvec2(1.0LF))) &&
       all(lessThanEqual(abs(origin.xy+slope*origin.z),dvec2(1.0LF)));
    if(!interiorRay) seed=0xffffffffu;
    const uint compactBase=uint(2*coverageSide*coverageSide+1);
    bool compact=interiorRay && uint(coverageOffsets.length())>=compactBase+uint(coverageSide*coverageSide+1);
    if(seed!=0xffffffffu && anchoredCandidate(seed,receiver,origin,slope,epsilon)) return true;
#endif
    // Traverse all bins intersected by the segment toward the light near plane.
    // The projected triangle grid is conservatively padded, including borders.
    // Stop at the first blocker; no nearest-depth search is required for visibility.
    dvec2 grid=(origin.xy*0.5LF+0.5LF)*double(coverageSide);
    dvec2 velocity=slope*(0.5LF*double(coverageSide));
    ivec2 c=clamp(ivec2(floor(grid)),ivec2(0),ivec2(coverageSide-1));
    ivec2 stepDir=ivec2(sign(velocity));
    dvec2 next=dvec2(1e30LF), delta=dvec2(1e30LF);
    for(int k=0;k<2;++k) if(stepDir[k]!=0) {
        double boundary=double(c[k]+(stepDir[k]>0?1:0));
        next[k]=max(0.0LF,(boundary-grid[k])/velocity[k]);
        delta[k]=abs(1.0LF/velocity[k]);
    }
    for(int step=0;step<2*coverageSide+2;++step) {
        if(any(lessThan(c,ivec2(0))) || any(greaterThanEqual(c,ivec2(coverageSide)))) break;
        uint bin=uint(c.y*coverageSide+c.x);
        if(bin+1u>=uint(coverageOffsets.length())) break;
#if METHOD == 15
        // The optional tail of the CSR offset buffer stores conservative min-Z
        // for every bin. A bin behind the ray segment cannot contain a hit.
        uint depthIndex=uint(coverageSide*coverageSide+1)+bin;
        bool possible=true;
        if(depthIndex<uint(coverageOffsets.length())) {
            float zmin=uintBitsToFloat(coverageOffsets[depthIndex]);
            // Global receiver bound is safe even if a candidate spans many bins.
            possible=double(zmin)<=origin.z+2e-6LF;
        }
        uint listBin=compact ? compactBase+bin : bin;
        if(possible)
#else
        uint listBin=bin;
#endif
        for(uint i=coverageOffsets[listBin];i<coverageOffsets[listBin+1u];++i) {
#if METHOD == 15
            uint id=coverageIndices[i];
            if(compact && coverageVertices[id*3u].w>float(origin.z)+2e-6) break;
            if(id==seed) continue;
#endif
            if(anchoredCandidate(coverageIndices[i],receiver,origin,slope,epsilon)) return true;
        }
        double t=min(next.x,next.y);
        if(t>origin.z) break;
        // Step across one boundary at a time (ties include the corner cell).
        int axis=next.x<=next.y?0:1;
        c[axis]+=stepDir[axis]; next[axis]+=delta[axis];
    }
    return false;
}

float anchoredFilter(vec4 pos, vec4 g, vec2 uv, float cell, float inputBound, out float shownBias) {
    uint receiver=uint(texelFetch(inputError,ivec2(gl_FragCoord.xy),0).g);
    shownBias=0.0;
    if(receiver==0u) return 0.0;
    --receiver;
    dvec3 origin=dvec3(pos.xyz);
    double exactZ=0.0LF;
    if(triangleDepth(receiver,origin.xy,false,exactZ)) origin.z=exactZ;
    if(origin.z<=0.0LF || origin.z>=1.0LF) return 0.0;
    double epsilon=max(double(inputBound),double(gammaN(4.0))*(1.0LF+abs(origin.z)));
    shownBias=float(epsilon);
    int shadow=0,total=0;
    uint seed=0xffffffffu;
#if METHOD == 15
    ivec2 texel=clamp(ivec2(uv*float(mapSize)),ivec2(0),ivec2(mapSize-1));
    uint encoded=uint(texelFetch(depthSlope,texel,0).w);
    if(encoded!=0u && encoded-1u!=receiver) seed=encoded-1u;
    if(radius==0) {
        if(any(greaterThan(abs(pos.xy),vec2(1.0)))) return 0.0;
        return anchoredRay(receiver,origin,dvec2(0.0LF),epsilon,seed)?1.0:0.0;
    }
#endif
    if(radius==1) {
        // Fixed PCF-style 3x3 angular footprint: each ray reaches the intended
        // inverse-warped tap at the near plane. All originate at this receiver.
        for(int y=-1;y<=1;++y) for(int x=-1;x<=1;++x) {
            vec2 target=inverseWarp(clamp(uv+vec2(x,y)*cell,0.0,1.0)*2.0-1.0);
            dvec2 slope=(dvec2(target)-origin.xy)/origin.z;
            if(x==0 && y==0) slope=dvec2(0.0LF);
            shadow+=anchoredRay(receiver,origin,slope,epsilon,seed)?1:0; ++total;
        }
    } else {
        // Geometry-assisted alternative to PCSS: direct angular disk visibility.
        // No blocker-search approximation; penumbra grows with blocker distance
        // naturally. Normalized depth / light-plane scale ratio is 4.
        dvec2 extent=dvec2(4.0LF*0.00464261LF);
        if(radius==3) {
            vec2 lo=inverseWarp(clamp(uv-cell,0.0,1.0)*2.0-1.0);
            vec2 hi=inverseWarp(clamp(uv+cell,0.0,1.0)*2.0-1.0);
            extent=max(extent,max(abs(dvec2(lo)-origin.xy),abs(dvec2(hi)-origin.xy))/origin.z);
        }
        for(int y=-2;y<=2;++y) for(int x=-2;x<=2;++x) {
            if(x*x+y*y>4) continue;
            shadow+=anchoredRay(receiver,origin,dvec2(x,y)*0.5LF*extent,epsilon,seed)?1:0; ++total;
        }
    }
    return float(shadow)/float(total);
}
#endif

// Normal-based signed surface alignment with a bounded set of sampled caster IDs.
// A projected plane is never extended past its own triangle. The vertex data
// make the coverage test and plane depth exact for the stored float geometry.
// 3x3 candidates are NOT conservative for geometry missing from every texel.
bool normalTap(ivec2 tap, vec2 target, vec4 pos, vec4 g, float inputBound,
               out float shownBias, out float depthGap) {
    shownBias=0.0; depthGap=0.0;
    if(any(greaterThan(abs(target),vec2(1.0)))) return false;
    uint receiver=uint(texelFetch(inputError,ivec2(gl_FragCoord.xy),0).g);
    if(receiver==0u) return false;
    --receiver;
    dvec2 q=dvec2(target);
    // Receiver plane correction from the geometric G-buffer gradient.
    double zr=double(pos.z)+dot(dvec2(g.xy),q-dvec2(pos.xy));
    // Evaluate the same plane from the triangle vertices to eliminate normal
    // quantization and instability at grazing angles; no curvature blend.
    double exactReceiver=0.0LF;
    if(triangleDepth(receiver,q,false,exactReceiver)) zr=exactReceiver;
    if(zr<=0.0LF || zr>=1.0LF) return false;
    double epsilon=max(double(inputBound),double(gammaN(4.0))*(1.0LF+abs(zr)));
    shownBias=float(epsilon);
    double nearest=zr;
    uint seen[9]; int count=0;
    for(int y=-1;y<=1;++y) for(int x=-1;x<=1;++x) {
        ivec2 sampleTexel=tap+ivec2(x,y);
        if(any(lessThan(sampleTexel,ivec2(0))) || any(greaterThanEqual(sampleTexel,ivec2(mapSize)))) continue;
        uint id=uint(texelFetch(depthSlope,sampleTexel,0).w);
        if(id==0u || id-1u==receiver) continue;
        --id;
        bool duplicate=false;
        for(int i=0;i<count;++i) if(seen[i]==id) duplicate=true;
        if(duplicate) continue;
        seen[count++]=id;
        double zc=0.0LF;
        // Barycentric evaluation equals signed transport along the caster's
        // geometric normal, but also checks whether that caster covers q.
        if(triangleDepth(id,q,true,zc) && zc<nearest) {
            nearest=zc;
            if(radius<=1 && zr-nearest>epsilon) {depthGap=float(zr-nearest);return true;}
        }
    }
    depthGap=float(zr-nearest);
    return zr-nearest>epsilon;
}

#endif

// target is the intended unwarped sample coordinate, before texel rounding.
// depthGap is the actual tested depth separation (positive = blocker closer).
bool compareTap(ivec2 tap, vec2 target, vec4 pos, vec4 g, float bias, float cell, float inputBound,
                out float shownBias, out float depthGap) {
#if METHOD == 12 || METHOD == 14 || METHOD == 15
    return coverageTap(target,pos,g,inputBound,shownBias,depthGap);
#elif METHOD == 13
    return normalTap(tap,target,pos,g,inputBound,shownBias,depthGap);
#else
    shownBias=bias; depthGap=0.0;
    if (any(lessThan(tap,ivec2(0))) || any(greaterThanEqual(tap,ivec2(mapSize)))) return false;
    vec3 depths=texelFetch(depthSlope,tap,0).rgb;
    if (depths.x>=1.0) return false;
    vec2 p=inverseWarp((vec2(tap)+0.5)*cell*2.0-1.0);
    vec2 offset=p-pos.xy;
    float z=pos.z, allowance=bias;
#if METHOD == 1
    vec2 s=abs(depths.yz)/warpDerivative(p);
    allowance+=parameter*2.0*cell*max(s.x,s.y);
#elif METHOD >= 2 && METHOD != 11
    float receiverShift=dot(g.xy,offset);
    float shifted=z+receiverShift;
    if (shifted>0.0 && shifted<1.0) z=shifted;
#if METHOD >= 3
    vec2 uncertainty=gammaN(5.0)*(1.0+abs(p)+(1.0+abs(warp(p)))/warpDerivative(p));
#if (METHOD >= 8 && METHOD <= 10)
    allowance+=dot(g.zw,abs(offset))+dot(abs(g.xy),uncertainty);
#else
    allowance+=parameter*(dot(g.zw,abs(offset))+dot(abs(g.xy),uncertainty));
#endif
#if METHOD == 7
    if (!(shifted>0.0 && shifted<1.0)) receiverShift=0.0;
    allowance+=max(0.0,receiverShift-dot(depths.yz,offset));
#endif
#endif
#endif
    float caster=depths.x;
#if (METHOD >= 8 && METHOD <= 10)
    // Signed transport of both local planes to the same continuous location.
    vec2 dr=target-pos.xy, dc=target-p;
    float zr=pos.z+dot(g.xy,dr), zc=depths.x+dot(depths.yz,dc);
    vec2 rg=abs(g.xy), cg=abs(depths.yz);
    if (all(lessThanEqual(abs(target),vec2(1.0))) && zr>0.0 && zr<1.0 && zc>0.0 && zc<1.0) {
        vec2 et=gammaN(5.0)*(1.0+abs(target)+(1.0+abs(warp(target)))/warpDerivative(target));
        vec2 ep=gammaN(5.0)*(1.0+abs(p)+(1.0+abs(warp(p)))/warpDerivative(p));
        z=zr; caster=zc;
        float curvatureMargin=0.0;
#if METHOD == 9 || METHOD == 10
        float length2=dot(offset,offset);
        float tr=length2>1e-20 ? clamp(dot(dr,offset)/length2,0.0,1.0) : 0.0;
        float tc=length2>1e-20 ? clamp(-dot(dc,offset)/length2,0.0,1.0) : 0.0;
        float zr2=zr+0.5*tr*dot(depths.yz-g.xy,dr);
        float zc2=zc+0.5*tc*dot(g.xy-depths.yz,dc);
        if(zr2>0.0 && zr2<1.0 && zc2>0.0 && zc2<1.0) {
            z=zr2; caster=zc2;
#if METHOD == 10
            vec2 variation=abs(depths.yz-g.xy);
            curvatureMargin=0.5*(tr*dot(variation,abs(dr))+tc*dot(variation,abs(dc)));
#endif
        }
#endif
        allowance=inputBound+2.5/16777215.0
            +dot(g.zw,abs(dr))+dot(rg+cg,et)+dot(cg,ep)
            +gammaN(8.0)*(abs(zr)+abs(zc)+dot(rg,abs(dr))+dot(cg,abs(dc)))+curvatureMargin;
    }
#endif
    depthGap=z-caster;
    shownBias=allowance;
    return depthGap>allowance;
#endif
}

void main() {
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    vec4 pos = texelFetch(positions,pixel,0);
    color = vec4(0.0,0.0,0.0,1.0);
    if (pos.w < 2.0) return;
#if METHOD == 11
    color.r = step(3.0,pos.w);
#else
    float cell = 1.0/float(mapSize);
    vec2 uv = warp(pos.xy)*0.5+0.5;
    ivec2 center = clamp(ivec2(uv/cell),ivec2(0),ivec2(mapSize-1));
#if METHOD >= 2
    vec4 g = texelFetch(gradients,pixel,0);
#else
    vec4 g = vec4(0.0);
#endif
#if METHOD >= 3
    vec2 low = clamp(uv-cell,0.5*cell,1.0-0.5*cell);
    vec2 high = clamp(uv+cell,0.5*cell,1.0-0.5*cell);
    vec2 f = max(abs(inverseWarp(2.0*low-1.0)-pos.xy),abs(inverseWarp(2.0*high-1.0)-pos.xy));
    vec2 eta = inverseError(2.0*low-1.0,2.0*high-1.0);
    float bias = texelFetch(inputError,pixel,0).r+dot(abs(g.xy),eta)+2.5/16777215.0
               + gammaN(5.0)*(pos.z+1.0+dot(abs(g.xy),f));
#if METHOD == 4 || METHOD == 5 || METHOD == 6
    bias += 0.9*dot(abs(g.xy)+g.zw,f*0.5);
#endif
#if METHOD == 5 || METHOD == 6
    bool valid;
    vec2 caster = casterGradient(center,valid);
    if (valid) {
        float mismatch = 0.9*dot(abs(g.xy-caster),f*0.5);
#if METHOD == 6
        float receiverFootprint = 0.9*dot(abs(g.xy)+g.zw,f*0.5);
        if (mismatch <= 0.5*receiverFootprint) bias += mismatch;
#else
        bias += mismatch;
#endif
    }
#endif
#if (METHOD < 8 || METHOD > 10)
    bias *= parameter;
#endif
#elif METHOD == 1
    float bias = 0.000002;
#else
    float bias = parameter;
#endif
    float inputBound=0.0;
#if (METHOD >= 8 && METHOD <= 10) || METHOD == 12 || METHOD == 13 || METHOD == 14 || METHOD == 15
    inputBound=texelFetch(inputError,pixel,0).r;
#endif
    int shadow=0, total=0;
    float shownBias=bias;
#if METHOD == 14 || METHOD == 15
    if(radius>0 || METHOD == 15) {
        color.r=anchoredFilter(pos,g,uv,cell,inputBound,shownBias);
#if DIAGNOSTICS == 1
        color.g=clamp((log2(max(shownBias,1e-9))*0.301029996+7.0)/5.0,0.0,1.0);
#endif
        return;
    }
#endif
    // Historical filter modes: 0 hard, 1 fixed PCF, 2 PCSS, 3 PCSS with fixed-PCF minimum.
    if (radius<=1) {
        for (int y=-radius;y<=radius;++y) for (int x=-radius;x<=radius;++x) {
            ivec2 offset=ivec2(x,y);
            vec2 target=inverseWarp((uv+vec2(offset)*cell)*2.0-1.0);
#if METHOD == 12 || METHOD == 13 || METHOD == 14 || METHOD == 15
            if(all(equal(offset,ivec2(0)))) target=pos.xy;
#endif
            float b, gap;
            if(compareTap(center+offset,target,pos,g,bias,cell,inputBound,b,gap)) ++shadow;
            if(x==0 && y==0) shownBias=b;
            ++total;
        }
    } else {
        // Directional-light PCSS pilot: 25 blocker-search taps, fixed 4-texel reach.
        // The same bias test is used in both stages. Radius is in unwarped light NDC.
        float gapSum=0.0; int blockers=0;
        for(int y=-2;y<=2;++y) for(int x=-2;x<=2;++x) {
            ivec2 offset=ivec2(x,y)*2;
            vec2 target=inverseWarp((uv+vec2(offset)*cell)*2.0-1.0);
#if METHOD == 12 || METHOD == 13 || METHOD == 14 || METHOD == 15
            if(all(equal(offset,ivec2(0)))) target=pos.xy;
#endif
            float b,gap;
            if(compareTap(center+offset,target,pos,g,bias,cell,inputBound,b,gap)) {gapSum+=gap; ++blockers;}
        }
        // Sun angular radius 0.266 degrees; depthRange/lightHalf = 4.
        float penumbra=blockers>0 ? (gapSum/float(blockers))*4.0*0.00464261 : 0.0;
        vec2 extent=vec2(penumbra);
        if(radius==3) {
            vec2 lo=inverseWarp(clamp(uv-cell,0.0,1.0)*2.0-1.0);
            vec2 hi=inverseWarp(clamp(uv+cell,0.0,1.0)*2.0-1.0);
            extent=max(extent,max(abs(lo-pos.xy),abs(hi-pos.xy)));
        }
        if(max(extent.x,extent.y)==0.0) {
            float b,gap;
            shadow=compareTap(center,pos.xy,pos,g,bias,cell,inputBound,b,gap)?1:0; total=1; shownBias=b;
        } else {
            for(int y=-2;y<=2;++y) for(int x=-2;x<=2;++x) {
                if(x*x+y*y>4) continue;
                vec2 target=pos.xy+vec2(x,y)*0.5*extent;
                float b,gap;
                bool inside=all(lessThan(abs(target),vec2(1.0)));
                if(inside) {
                    ivec2 tap=ivec2(floor((warp(target)*0.5+0.5)*float(mapSize)));
                    if(compareTap(tap,target,pos,g,bias,cell,inputBound,b,gap)) ++shadow;
                    if(x==0 && y==0) shownBias=b;
                }
                ++total;
            }
        }
    }
    color.r=float(shadow)/float(total);
#if DIAGNOSTICS == 1
    color.g = clamp((log2(max(shownBias,1e-9))*0.301029996+7.0)/5.0,0.0,1.0);
#endif
#endif
}
