#pragma once
#include "../src/Types.h"
constexpr sampler linearClamp(filter::linear, address::clamp_to_edge);
constexpr sampler tile(filter::linear, address::repeat);
constant float pi = 3.14159265359f;
inline float fade(float a,float b,float x) {
    float q=saturate((x-a)/(b-a)); return q*q*(3.f-2.f*q);
}
inline float3 skyRay(float2 ndc,constant Frame& f) {
    float2 xy=ndc*f.pose.z;
    xy.y*=f.size.y/f.size.x;
    return normalize(float3(xy.x,f.pose.x+xy.y*f.pose.y,f.pose.y-xy.y*f.pose.x));
}
inline float3 localFrame(float3 p,constant Frame& f) {
    return float3(p.x,p.y*f.pose.y-p.z*f.pose.x,p.z*f.pose.y+p.y*f.pose.x);
}
inline float2 project(float3 direction,constant Frame& f) {
    float3 p=localFrame(direction,f);
    return p.xy/float2(1.f,f.size.y/f.size.x)/max(.005f,p.z*f.pose.z*f.size.z);
}
inline float3 random3(float3 p) {
    p=fract(p*float3(.1031f,.1030f,.0973f));
    p+=dot(p,p.yxz+33.33f);
    return fract((p.xxy+p.yxx)*p.zyx);
}
inline float hash(uint n) {
    n=(n^(n>>16))*0x7feb352du; n=(n^(n>>15))*0x846ca68bu;
    return float(n^(n>>16))*(1.0f/4294967296.0f);
}
inline float2 centerUV(uint2 p,uint w,uint h) {return (float2(p)+.5f)/float2(w,h);}
inline float3 air(float3 d) {
    float y=max(.001f,d.y);
    float3 zenith=float3(.00104f,.00232f,.00462f);
    float3 haze=float3(.0084f,.0168f,.0275f);
    return zenith*(1.f+.42f*(1.f-y))+haze*exp(-6.f*y);
}
