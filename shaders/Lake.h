#pragma once
#include "Optics.h"
inline float3 radiance(float3 direction, constant Frame& f, texture2d<half> sky,texture2d<half> bank,float rough=0.f) {
    float2 xy=project(direction,f);
    float2 uv=xy*.5f+.5f;
    float3 color=float3(sky.sample(linearClamp,uv).rgb);
    color=mix(color,air(direction),smoothstep(.95f,1.f,max(abs(xy.x),abs(xy.y))));
    if(direction.y<.153f){
        float2 at=float2(.5f+atan2(direction.x,direction.z)/2.5f,asin(direction.y)/.15625f);
        constexpr sampler mip(filter::linear,mip_filter::linear,address::clamp_to_edge);
        float4 forest=float4(bank.sample(mip,at,level(max(0.f,log2(8400.f/f.size.x)+rough))));
        color=color*(1-forest.w)+forest.xyz;
    }
    return color;
}
kernel void integrate(texture2d<half> sky [[texture(0)]],
                      texture2d<float,access::read_write> sum [[texture(1)]],
                      texture2d<half> bank [[texture(2)]],
                      constant Frame& f [[buffer(0)]], uint2 tid [[thread_position_in_grid]]){
    float2 ndc=(float2(tid)+.5f+f.offset.xy)/f.size.xy*2.f-1.f;
    float3 d=skyRay(ndc,f);
    d.y=abs(d.y);
    float3 rgb=radiance(d,f,sky,bank);
    if(f.exposure.x>.5f) rgb+=sum.read(tid).rgb;
    sum.write(float4(rgb,1),tid);
}
