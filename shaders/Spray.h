#pragma once
#include "Optics.h"
// Reconstruct a continuous free surface from the ballistic particle set.
// The four local grids can share the powder accumulator during this pass.
inline uint dropIndex(uint3 p){return (p.z*sy+p.y)*(4*sx)+p.x;}
kernel void shapeWater(device atomic_uint* grid [[buffer(0)]],device const Wisp* drops [[buffer(1)]],
                       uint2 tid [[thread_position_in_grid]]){
    Wisp m=drops[tid.y];
    float sigma=m.ball.w;
    float3 c=m.ball.xyz-.5f;
    int r=min(13,int(2.56f*sigma+.5f));
    int k=r*2+1;
    int3 start=int3(floor(c+.5f))-r;
    for(int lane=tid.x;lane<k*k;lane+=32){
        int3 q=start+int3(lane%k,lane/k,0);
        if(q.x<=0||q.y<=0||q.x>=sx-1||q.y>=sy-1)continue;
        float2 diff=float2(q.xy)-c.xy;
        float f=-.5f/(sigma*sigma);
        float scale=65536.f*m.weight.x*exp(f*dot(diff,diff));
        for(int z=max(1,q.z);z<=min(sz-2,q.z+2*r);z++){
            float dz=z-c.z;
            uint tap=uint(scale*exp(f*dz*dz));
            uint3 site=uint3(q.x+sx*int(m.weight.y),q.y,z);
            if(tap)atomic_fetch_add_explicit(&grid[dropIndex(site)],tap,memory_order_relaxed);
        }
    }
}
kernel void packWater(texture3d<half,access::write> volume [[texture(0)]],device const uint* grid [[buffer(0)]],
                      uint3 p [[thread_position_in_grid]]){
    volume.write(half4(float(grid[dropIndex(p)])*(1.f/65536.f)),p);
}

inline float waterDensity(texture3d<half> volume,float3 g){
    return float(volume.sample(linearClamp,g/float3(4*sx,sy,sz)).x);
}
inline float3 dropNormal(texture3d<half> volume,float3 p){
    const float h=.69f;
    float3 dx=float3(h,0,0),dy=dx.yxz,dz=dx.zyx;
    return normalize(float3(waterDensity(volume,p-dx)-waterDensity(volume,p+dx),
                            waterDensity(volume,p-dy)-waterDensity(volume,p+dy),
                            waterDensity(volume,p-dz)-waterDensity(volume,p+dz)));
}
inline float4 spraySurface(float3 start,float3 ray,float limit,float time,texture3d<half> volume){
    constexpr float iso=.318f;
    float4 nearest=float4(0,0,0,limit);
    for(int i=0;i<5;i++) {
        float age=time-hits[i].z;
        if(age<0||age>1.17f) continue;
        float3 low=float3(hits[i].x,0,hits[i].y)+splashBase;
        float3 hi=low+float3(sx,sy,sz)*cellSize;
        float3 p0=(low-start)/ray,p1=(hi-start)/ray;
        float3 lower=min(p0,p1),upper=max(p0,p1);
        float near=max(max3(lower.x,lower.y,lower.z),.0001f);
        float far=min(min3(upper.x,upper.y,upper.z),nearest.w);
        if(far<=near)continue;
        float3 p=(start+near*ray-low)/cellSize+float3(sx*(i%4),0,0);
        float count=(far-near)/cellSize;
        for(float t=0;t<count;t+=.91f){
            float3 g=p+t*ray;
            if(waterDensity(volume,g)<iso)continue;
            float a=t-.91f,b=t;
            for(int j=0;j<5;j++) {
                float m=(a+b)*.5f;
                if(waterDensity(volume,p+m*ray)>iso)b=m;else a=m;
            }
            float3 n=dropNormal(volume,p+b*ray);
            nearest=float4(n,near+b*cellSize);
            break;
        }
    }
    return nearest;
}
