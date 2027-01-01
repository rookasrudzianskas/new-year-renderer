#pragma once
#include "Optics.h"
inline float3 radiance(float3 direction, constant Frame& f, texture2d<half> sky) {
    float2 xy=project(direction,f);
    float2 uv=xy*.5f+.5f;
    float3 color=float3(sky.sample(linearClamp,uv).rgb);
    return mix(color,air(direction),smoothstep(.95f,1.f,max(abs(xy.x),abs(xy.y))));
}
kernel void integrate(texture2d<half> sky [[texture(0)]],
                      texture2d<float,access::read_write> sum [[texture(1)]],
                      constant Frame& f [[buffer(0)]], uint2 tid [[thread_position_in_grid]]){
    float2 ndc=(float2(tid)+.5f+f.offset.xy)/f.size.xy*2.f-1.f;
    float3 d=skyRay(ndc,f);
    d.y=abs(d.y);
    float3 rgb=radiance(d,f,sky);
    if(f.exposure.x>.5f) rgb+=sum.read(tid).rgb;
    sum.write(float4(rgb,1),tid);
}
