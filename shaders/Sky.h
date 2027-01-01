#pragma once
#include "Optics.h"
struct ScreenVertex {float4 position [[position]];float2 uv;};
vertex ScreenVertex backdropVertex(uint vid [[vertex_id]]) {
    float2 uv=float2((vid<<1)&2,vid&2);
    return {float4(uv*float2(2,-2)+float2(-1,1),0,1),uv};
}

inline float3 stars(float3 d,float width) {
    // A sparse, fixed star field on a stereographic chart.
    float2 xy=d.xz/(1.f+d.y)*115.f;
    float3 rnd=random3(float3(floor(xy),70));
    float l=max(.9f,3840.f/width);
    float r=length(fract(xy)-(.16f+.68f*rnd.xy));
    float magnitude=.11f*pow(rnd.z,20.f);
    float3 tint=mix(float3(.55f,.72f,1.f),float3(1,.82f,.62f),rnd.x);
    return tint*magnitude*exp(-1600*r*r/(l*l))/(l*l)*smoothstep(.06f,.54f,d.y);
}

fragment half4 backdrop(ScreenVertex vert [[stage_in]],constant Frame& f [[buffer(0)]],
                        texture2d<half> vol [[texture(0)]]) {
    float3 d=skyRay((vert.uv*2-1)*f.size.z,f);
    float4 medium=float4(vol.sample(linearClamp,vert.uv));
    return half4(half3((air(d)+stars(d,f.size.x))*medium.a+medium.rgb),1.h);
}

struct RayVertex {
    float4 position [[position]];
    float2 xy [[center_no_perspective]];
    float4 color [[flat]];
    float4 params [[flat]];
};
vertex RayVertex sparkVertex(uint vid [[vertex_id]],uint instance [[instance_id]],
        constant Frame& f [[buffer(0)]],device const Stroke* strokes [[buffer(1)]]) {
    const Stroke e=strokes[instance];
    float3 v0=localFrame(e.from.xyz,f);
    float3 v1=localFrame(e.to.xyz,f);
    float2 start=v0.xy/max(.01f,v0.z), end=v1.xy/max(.01f,v1.z);
    float px=.5f*f.size.x/f.pose.z;
    float2 delta=(end-start)*px;
    float len=length(delta);
    float2 d=len>.0001f?delta/len:float2(1,0);
    float width=e.from.w*f.size.x/3840.f;
    float sigma=sqrt(width*width+.32f*.32f);
    float r=4.8f*sigma;
    float2 along=float2((vid&1)?len+r:-r,(vid&2)?r:-r);
    float2 ndc=(start*px+d*along.x+float2(-d.y,d.x)*along.y)*float2(2,-2)/(f.size.xy*f.size.z);
    if(v0.z<.02f||v1.z<.02f)ndc=float2(-5);
    float adjustment=(len+2.50663f*width)*width/((len+2.50663f*sigma)*sigma);
    return {float4(ndc,0,1),along/sigma,float4(e.emission.xyz*adjustment,e.emission.w),
            float4(len/sigma,e.to.w,v0.z,e.from.y)};
}
fragment half4 spark(RayVertex v [[stage_in]]) {
    float u=clamp(v.xy.x,0.f,v.params.x);
    float intensity=mix(1.f,v.params.y,u/max(.001f,v.params.x));
    float2 sep=v.xy-float2(u,0);
    float r2=dot(sep,sep);
    float g=exp(-.5f*r2)+v.color.w*exp(-.09f*r2);
    return half4(half3(g*intensity*v.color.xyz),0.h);
}
