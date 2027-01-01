#pragma once
#include "Stone.h"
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
                      texture2d<half> wake [[texture(3)]],
                      texture3d<half> lut [[texture(4)]],
                      constant Frame& f [[buffer(0)]], uint2 tid [[thread_position_in_grid]]){
    float2 ndc=(float2(tid)+.5f+f.offset.xy)/f.size.xy*2.f-1.f;
    float3 d=skyRay(ndc,f);
    float time=f.pose.w;
    float3 rgb=0;
    if(d.y<0.f){
        d.y=-d.y;
        rgb=radiance(d,f,sky,bank);
    }else{
        float3 incident=d*float3(1,-1,1);
        float distance=f.size.w/max(d.y,.0001f);
        float2 point=incident.xz*distance;
        float3 s=0;
        if(time>11.34f&&time<19.29f&&distance<7.f){
            s=surface(point,time,wake);
            point=incident.xz*((f.size.w-s.x)/d.y);
            s=surface(point,time,wake);
        }
        float2 slope=s.yz+breeze(point,time,distance);
        float3 N=normalize(float3(-slope.x,1.f,-slope.y));
        float3 reflection=reflect(incident,N);
        reflection.y=abs(reflection.y);
        float cosI=abs(dot(N,incident));
        float exposure=1.f/(.004f+fresnel(f.pose.x));
        float spec=pow(fresnel(cosI)*exposure,.59f);
        rgb=spec*radiance(reflection,f,sky,bank);
        if(time>10.9f&&time<13.39f){
            float3 originRay=float3(0,f.size.w,0);
            float3 waterPosition=float3(point.x,s.x,point.y);
            float4 mirror=stone(waterPosition,reflection,1.f,time,lut);
            float4 direct=stone(originRay,incident,distance-s.x/d.y,time,lut);
            rgb=mix(rgb,mirror.rgb*.49f,mirror.a);
            rgb=mix(rgb,direct.rgb,direct.a);
        }
        rgb+=float3(.00017f,.00057f,.00068f)*(1.f-fresnel(cosI));
    }
    if(f.exposure.x>.5f) rgb+=sum.read(tid).rgb;
    sum.write(float4(rgb,1),tid);
}
