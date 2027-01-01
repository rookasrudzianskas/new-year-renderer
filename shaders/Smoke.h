#pragma once
#include "Optics.h"
inline float3 gridSize(){return float3(nx,ny,nz);}
inline float3 origin(){return float3(nx*spacing*.5f,11.5f,50.f);}
inline uint gridIndex(uint3 p){return (p.z*ny+p.y)*nx+p.x;}

// Scatter the source kernels in optical depth at fixed point precision.
// Addition is order independent, including for overlapping shells.
kernel void deposit(device atomic_uint* grid [[buffer(0)]],device const Wisp* motes [[buffer(1)]],
                    uint2 tid [[thread_position_in_grid]]){
    Wisp v=motes[tid.y];
    float sigma=v.ball.w;
    float3 c=v.ball.xyz-.5f;
    int r=min(14,int(2.42f*sigma+.5f));
    int k=r*2+1;
    int3 start=int3(floor(c+.5f))-r;
    for(int lane=tid.x;lane<k*k;lane+=32){
        int3 q=start+int3(lane%k,lane/k,0);
        if(q.x<0||q.y<0||q.x>=nx||q.y>=ny)continue;
        float2 diff=float2(q.xy)-c.xy;
        float d2=dot(diff,diff);
        float f=-.5f/(sigma*sigma);
        if(d2*f< -3.2f)continue;
        float scale=1048576.f*v.weight.x*exp(f*d2);
        for(int z=max(0,q.z);z<=min(nz-1,q.z+2*r);z++){
            float dz=z-c.z;
            uint tap=uint(scale*exp(f*dz*dz));
            if(tap)atomic_fetch_add_explicit(&grid[gridIndex(uint3(q.x,q.y,z))],tap,memory_order_relaxed);
        }
    }
}
kernel void convertGrid(texture3d<half,access::write> density [[texture(0)]],device const uint* grid [[buffer(0)]],
                        uint3 p [[thread_position_in_grid]]){
    density.write(half4(float(grid[gridIndex(p)])/1048576.f),p);
}
kernel void makeNoise(texture3d<half,access::write> noise [[texture(0)]],uint3 tid [[thread_position_in_grid]]){
    uint idx=tid.x+tid.y*64123u+tid.z*4816001u;
    noise.write(half4(hash(idx),hash(idx+7937),hash(idx+5523),hash(idx+7137861)),tid);
}
kernel void illuminate(texture3d<half,access::write> light [[texture(0)]],
                       texture3d<half> smoke [[texture(1)]],
                       constant Frame& f [[buffer(0)]],constant Plume* plumes [[buffer(1)]],
                       uint3 tid [[thread_position_in_grid]]){
    float3 pos=(float3(tid)+.5f)*(spacing*4.f)-origin();
    float3 sum=float3(.0032f,.007f,.0145f);
    float envelope=0;
    for(uint i=0;i<f.counts.x;i++){
        Plume p=plumes[i];
        float age=p.source.w;
        float3 q=pos-p.source.xyz;
        float r=length(q);
        float a=p.light.w;
        float g=1.f/(1.f+(r*r)/(a*a));
        float hot=exp(-abs(r-p.scatter.w)/max(3.f,a*.29f));
        // Visibility to the break charge along a short shadow ray.
        float energy=g*g*.27f+hot*.31f+4.8f*p.scatter.y/(1.f+.016f*r*r);
        if(energy>.004f&&p.source.w<6.8f) {
            float tau=0.f;
            for(int j=0;j<8;j++){
                float3 sample=mix(pos,p.source.xyz,(float(j)+.5f)*.104f);
                tau+=float(smoke.sample(linearClamp,(sample+origin())/(gridSize()*spacing)).x);
            }
            float visibility=exp(-tau*min(8.f,.104f*r));
            sum+=p.light.rgb*energy*mix(.51f,1.f,visibility);
        }
        float falloff=r/p.center.w;
        envelope+=p.scatter.x*exp(-1.35f*falloff*falloff)*fade(.0f,.48f,age);
    }
    light.write(half4(half3(sum),half(envelope)),tid);
}

inline float noise3(texture3d<half> lut,float3 p){
    return float(lut.sample(tile,p/128.f).x)-.5f;
}
inline float3 warp(texture3d<half> lut,float3 p){
    float3 a=float3(lut.sample(tile,p/128.f).yzw)-.5f;
    float3 b=float3(lut.sample(tile,(p.yzx*2.08f+a*.42f)/128.f).zyw)-.5f;
    float3 c=float3(lut.sample(tile,(p.zxy*4.29f+b*.55f)/128.f).wyz)-.5f;
    return a+.51f*b+.27f*c;
}

// Front-to-back transport in an advected volume. The lower-frequency light
// grid is independent from the sharply resolved trails. Temporal jitter
// turns residual slice banding into noise that integrates over the shutter.
kernel void mist(texture2d<half,access::write> result [[texture(0)]],
                 texture3d<half> density [[texture(1)]],texture3d<half> light [[texture(2)]],
                 texture3d<half> lut [[texture(3)]],
                 constant Frame& f [[buffer(0)]],constant Plume* plumes [[buffer(1)]],
                 uint2 tid [[thread_position_in_grid]]) {
    float2 ndc=centerUV(tid,result.get_width(),result.get_height())*2-1;
    float3 d=skyRay(ndc*f.size.z,f);
    float3 rgb=0;
    float time=f.pose.w;
    float3 wind=float3(1.14f,.38f,.04f)*time;
    float trans=1.f;
    float near=400.f,far=0;
    for(uint i=0;i<f.counts.x;i++){
        Plume p=plumes[i];
        float3 v=p.center.xyz;
        float z=dot(d,v);
        float3 b=d*max(0.f,z)-v;
        float r=length(b)/p.light.w;
        rgb+=p.light.rgb*(.006f*exp(-1.6f*r*r)+.00023f*exp(-.35f*r*r));
        float bound=p.center.w*1.82f+8.f;
        float h=bound*bound-dot(b,b);
        if(h>0&&z>0){
            float m=sqrt(h);
            near=min(near,z-m);far=max(far,z+m);
        }
    }
    float step=f.size.x<1800.f?1.52f:1.04f;
    float jitter=fract(hash(tid.x+tid.y*15791u)+f.exposure.x*.618033989f);
    float3 scale=1.f/(spacing*gridSize());
    far=min(far,352.f);
    near=max(near,36.f);
    for(float t=near+jitter*step;t<far;t+=step){
        float3 p=d*t;
        float3 coord=(p+origin())*scale;
        if(any(coord>1.f)||any(coord<0.f))break;
        float4 L=float4(light.sample(linearClamp,coord));
        if(L.w<.004f)continue;
        float3 world=p-wind;
        float3 w=warp(lut,(world+time*float3(.025f,.18f,.15f))*.098f);
        w+=.19f*warp(lut,world*.87f+w);
        float3 q=world+5.4f*w;
        float rho=float(density.sample(linearClamp,coord+scale*5.4f*w).r);
        float cloud=noise3(lut,q*.142f)+.54f*noise3(lut,q.yzx*.29f)+.31f*noise3(lut,q.zxy*.61f)
                   +.19f*noise3(lut,q*1.31f)+.13f*noise3(lut,q.yzx*2.64f);
        float thick=max(.0f,.235f+cloud*2.74f);
        thick=thick*thick*min(2.f,thick);
        rho=(.73f*rho+.0022f*L.w)*thick;
        float alpha=1.f-exp(-rho*step);
        rgb+=trans*alpha*L.rgb;
        trans*=1.f-alpha;
        if(trans<.005f)break;
    }
    result.write(half4(half3(rgb),half(trans)),tid);
}
