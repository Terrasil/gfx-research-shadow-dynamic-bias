#version 460 core
// Untimed screen-space control, used for split display and paired measurements.
// The G-buffer stores the nearest camera-visible surface in light coordinates.
// This pass has no access to the ray reference or to the near-blocker mask.
uniform sampler2D positions;
uniform vec3 lightU, lightV, sunDirection;
uniform float lightHalf, depthRange;
uniform mat4 viewProjection;
layout(location=0) out vec2 result;

vec4 cameraClip(vec3 p) {
    vec3 world = lightHalf*(lightU*p.x + lightV*p.y)
               + depthRange*(0.5-p.z)*sunDirection;
    return viewProjection*vec4(world,1.0);
}

void main() {
    result=vec2(0.0);
    ivec2 pixel=ivec2(gl_FragCoord.xy), size=textureSize(positions,0);
    vec4 receiver=texelFetch(positions,pixel,0);
    if(receiver.w<2.0) return;
    vec4 start=cameraClip(receiver.xyz);
    vec4 delta=viewProjection*vec4(sunDirection*(0.25/16.0),0.0);
    for(int i=1;i<=16;++i) {
        vec4 sampleClip=start+float(i)*delta;
        if(sampleClip.w<=0.0 || abs(sampleClip.z)>sampleClip.w) break;
        vec2 uv=0.5*(sampleClip.xy/sampleClip.w)+0.5;
        if(any(lessThan(uv,vec2(0))) || any(greaterThanEqual(uv,vec2(1)))) break;
        ivec2 tap=min(ivec2(uv*vec2(size)),size-1);
        if(all(equal(tap,pixel))) continue;
        vec4 scene=texelFetch(positions,tap,0);
        if(scene.w==0.0) continue;
        // The perspective camera's clip w equals positive linear view depth.
        float gap=sampleClip.w-cameraClip(scene.xyz).w;
        if(gap>0.01 && gap<0.10) {
            result.r=1.0;
            return;
        }
    }
}
