#version 460 core

uniform sampler2D positions, surface, visibility, depthSlope, gradients;
uniform mat4 inverseViewProjection;
uniform vec3 eye, sunDirection, lightU, lightV;
uniform vec2 resolution;
uniform int displayMode, splitX;

uniform int figureScene;
uniform sampler2D cameraDepth;
out vec4 color;
vec3 mountainSky(vec3 ray){
    vec3 col=mix(vec3(1.,.86,.685),vec3(.255,.606,.82),smoothstep(.0,.47,ray.y));
    float a=atan(ray.x,-ray.z);
    for(int i=0;i<3;i++){
        float k=float(i),x=a*3.1+22.*k;
        float h=.064-.041*k+.042*sin(x*2.7)+.021*sin(x*5.7)+.011*cos(x*9.3)+.004*sin(x*38.1);
        vec3 ridge=mix(vec3(.63,.69,.74),vec3(.245,.465,.52),k*.49);
        col=mix(col,ridge,1.-smoothstep(h-.001,h+.001,ray.y));
    }
    return col;
}

vec3 biasColor(float value) {
    vec3 dark = vec3(0.055, 0.11, 0.26);
    vec3 blue = vec3(0.09, 0.66, 0.78);
    vec3 gold = vec3(0.99, 0.72, 0.25);
    return mix(mix(dark, blue, smoothstep(0.0, 0.55, value)), gold, smoothstep(0.55, 1.0, value));
}

vec3 background(vec2 uv) {
    vec4 p = inverseViewProjection * vec4(uv * 2.0 - 1.0, 1.0, 1.0);
    vec3 ray = normalize(p.xyz / p.w - eye);
    float zenith = smoothstep(-0.82, 0.23, ray.y);
    vec3 deep = vec3(0.095, 0.131, 0.153);
    vec3 mist = vec3(0.25, 0.32, 0.36);
    float glow = pow(max(dot(ray, sunDirection), 0.0), 8.0);
    return mix(deep, mist, zenith) + vec3(0.09, 0.065, 0.035) * glow;
}

void main() {
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    // Binary support image used only by the figure exporter.
    if (displayMode == 6) {
        color = vec4(vec3(1.0 - texelFetch(visibility, pixel, 0).r), 1.0);
        return;
    }
    vec2 uv = gl_FragCoord.xy / resolution;
    vec4 receiver = texelFetch(positions, pixel, 0);
    vec3 c = background(uv);
    if (displayMode == 3) {
        float size = min(resolution.x, resolution.y) * 0.91;
        vec2 mapUV = (gl_FragCoord.xy - resolution * vec2(0.59, 0.50)) / size + 0.5;
        if (all(greaterThanEqual(mapUV, vec2(0.0))) && all(lessThan(mapUV, vec2(1.0)))) {
            float z = texture(depthSlope, mapUV).r;
            float value = z < 1.0 ? clamp((0.75 - z) * 1.8, 0.0, 1.0) : 0.055;
            c = vec3(value);
        }
    } else if (receiver.w > 0.0) {
        vec4 base = texelFetch(surface, pixel, 0);
        vec2 shadow = texelFetch(visibility, pixel, 0).rg;
        c = base.rgb * (1.0 - shadow.r * (0.38 + 0.32 * base.a));
        if (displayMode == 4) c = base.rgb;
        if (displayMode == 5) {
            vec2 g = texelFetch(gradients, pixel, 0).xy;
            // Valid receivers face the light. The gradient stores -0.25*n.xy/n.z.
            vec3 n = normalize(4.0*g.x*lightU + 4.0*g.y*lightV + sunDirection);
            c = receiver.w >= 2.0 ? 0.5+0.5*n : vec3(0.18);
        }
        if (displayMode == 1) c = vec3(0.12 + 0.76 * (1.0 - shadow.r));
        if (displayMode == 2) c = receiver.w >= 2.0 ? biasColor(shadow.g) : vec3(0.19);
    }
    if(figureScene!=0 && displayMode==0){
        float z=texelFetch(cameraDepth,pixel,0).r;
        vec4 w=inverseViewProjection*vec4(uv*2.-1.,z*2.-1.,1.);
        vec3 dir=w.xyz/w.w-eye;
        vec3 haze=mountainSky(normalize(dir));
        if(receiver.w==0.)c=haze;
        else{
            vec4 base=texelFetch(surface,pixel,0);
            float s=texelFetch(visibility,pixel,0).r;
            c=base.rgb*mix(vec3(1.),vec3(.41,.52,.65),s);
            c=mix(c,vec3(.54,.65,.685),.72*smoothstep(42.,133.,length(dir)));
        }
    }
    if (splitX >= 0 && displayMode != 3 && pixel.x == splitX)
        c = mix(c, vec3(0.68, 0.76, 0.84), 0.55);
    color = vec4(c, 1.0);
}
