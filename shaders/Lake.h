#pragma once
#include "Stone.h"
#include "Spray.h"
inline float3 radiance(float3 direction, constant Frame& f, texture2d<half> sky,texture2d<half> bank,float rough=0.f) {
    float2 xy=project(direction,f);
    float2 uv=xy*.5f+.5f;
    float3 color=float3(sky.sample(linearClamp,uv).rgb);
    color=mix(color,air(direction),smoothstep(.95f,1.f,max(abs(xy.x),abs(xy.y))));
    if(direction.y<.153f){
        float2 at=float2(.5f+atan2(direction.x,direction.z)/2.5f,asin(direction.y)/.15625f);
        constexpr sampler mip(filter::linear,mip_filter::linear,address::clamp_to_edge);
        float4 forest=float4(bank.sample(mip,at,level(max(0.f,log2(8400.f/f.size.x)+rough))));
        float lamp=smoothstep(.011f,.051f,forest.r);
        color=color*(1-forest.w)+forest.xyz*(1.f+.58f*lamp);
    }
    return color;
}
inline float3 dropLight(float3 ray,float3 n,constant Frame& f,texture2d<half> sky,texture2d<half> bank){
    float3 r=reflect(ray,n);
    float3 refr=refract(ray,n,.751f);
    float cosine=abs(dot(ray,n));
    float F=fresnel(cosine);
    r.y=abs(r.y);
    refr.y=abs(refr.y);
    float3 reflected=radiance(r,f,sky,bank,1.f);
    float3 through=radiance(refr,f,sky,bank,1.f);
    float3 a=normalize(float3(-.21f,.54f,1.f));
    float3 b=normalize(float3(.55f,.81f,.23f));
    float silver=pow(saturate(dot(a,r)),12.f);
    float gold=pow(saturate(dot(b,r)),19.f);
    float3 rim=float3(1,.61f,.26f)*(.49f*gold+.021f*F)+float3(.52f,.79f,1.f)*(.31f*silver+.037f*F);
    return rim+reflected*(.82f+F*.56f)+through*(.29f-.21f*F)+float3(.001f,.002f,.003f);
}
kernel void integrate(texture2d<half> sky [[texture(0)]],
                      texture2d<float,access::read_write> sum [[texture(1)]],
                      texture2d<half> bank [[texture(2)]],
                      texture2d<half> wake [[texture(3)]],
                      texture3d<half> lut [[texture(4)]],
                      texture3d<half> foam [[texture(5)]],
                      constant Frame& f [[buffer(0)]], uint2 tid [[thread_position_in_grid]]){
    float2 ndc=(float2(tid)+.5f+f.offset.xy)/f.size.xy*2.f-1.f;
    float2 gate=float2(ndc.x,ndc.y*f.size.y/f.size.x);
    gate*=f.pose.z*(1.f-.012f*dot(gate,gate));
    gate+=float2(-gate.y,gate.x)*f.offset.z;
    gate+=float2(f.lens.w,0);
    float3 right=float3(1,0,0),down=float3(0,-f.pose.y,-f.pose.x);
    float3 axis=float3(0,-f.pose.x,f.pose.y);
    float3 pupil=f.lens.x*right+f.lens.y*down;
    float3 originRay=float3(0,f.size.w,0)+pupil;
    float3 incident=normalize(axis+gate.x*right+gate.y*down-pupil/f.lens.z);
    float3 d=incident*float3(1,-1,1);
    float time=f.pose.w;
    float3 rgb=0;
    if(d.y<0.f){
        d.y=-d.y;
        rgb=radiance(d,f,sky,bank);
    }else{
        float distance=originRay.y/max(d.y,.0001f);
        float2 point=originRay.xz+incident.xz*distance;
        float3 s=0;
        if(time>11.34f&&time<19.29f&&distance<7.f){
            s=surface(point,time,wake);
            point=originRay.xz+incident.xz*((originRay.y-s.x)/d.y);
            s=surface(point,time,wake);
            if(time<15.0f)s.yz+=reentry(point,f);
        }
        float2 slope=s.yz+breeze(point,time,distance);
        float3 N=normalize(float3(-slope.x,1.f,-slope.y));
        float3 reflection=reflect(incident,N);
        reflection.y=abs(reflection.y);
        float cosI=abs(dot(N,incident));
        float exposure=1.f/(.004f+fresnel(f.pose.x));
        float spec=pow(fresnel(cosI)*exposure,.59f);
        rgb=spec*radiance(reflection,f,sky,bank);
        // Glancing sky light and refraction on steep, close ripple faces.
        float2 gradient=s.yz;
        float slope2=dot(gradient,gradient);
        float catching=slope2/(slope2+.0067f);
        float ice=saturate(.49f+dot(gradient,float2(-3.3f,4.36f)));
        float glints=pow(saturate(6.7f*dot(gradient,float2(.78f,-.6258f))),4.f);
        rgb+=catching*(float3(.0092f,.019f,.029f)*ice+float3(.021f,.011f,.004f)*glints);
        if(time>10.9f&&time<14.50f){
            float3 waterPosition=float3(point.x,s.x,point.y);
            float4 mirror=stone(waterPosition,reflection,1.f,time,lut);
            float4 direct=stone(originRay,incident,distance-s.x/d.y,time,lut);
            rgb=mix(rgb,mirror.rgb*.41f,mirror.a);
            if(f.counts.y){
                float4 reflected=spraySurface(waterPosition,reflection,1.2f,time,foam);
                if(reflected.w<1.2f)rgb=dropLight(reflection,reflected.xyz,f,sky,bank)*.63f;
            }
            rgb=mix(rgb,direct.rgb,direct.a);
            if(f.counts.y){
                float limit=distance-s.x/d.y;
                float4 hit=spraySurface(originRay,incident,limit,time,foam);
                if(hit.w<limit)rgb=dropLight(incident,hit.xyz,f,sky,bank);
            }
        }
        rgb+=float3(.00017f,.00057f,.00068f)*(1.f-fresnel(cosI));
    }
    if(f.exposure.x>.5f) rgb+=sum.read(tid).rgb;
    sum.write(float4(rgb,1),tid);
}
