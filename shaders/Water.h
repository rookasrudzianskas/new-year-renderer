#pragma once
#include "Optics.h"
// X, Z, arrival in seconds, relative strength.
constant float4 hits[5]={
    float4(-.759f,.706f,11.34f,1.f),
    float4(.086f,1.161f,12.12f,.86f),
    float4(.725f,1.487f,12.67f,.69f),
    float4(1.135f,1.682f,13.04f,.55f),
    float4(1.381f,1.792f,13.28f,.47f)
};
constant float2 travel=float2(.889f,.45791f);
inline float2 waterPulse(texture2d<half> wake,float r,float t) {
    float2 st=float2(r/3.5f,t/6.f);
    float2 uv=st+(.5f-st)/float2(wake.get_width(),wake.get_height());
    return float2(wake.sample(linearClamp,uv).rg);
}
// Superpose interacting wave packets and return (elevation, dY/dX, dY/dZ).
inline float3 surface(float2 p,float time,texture2d<half> wake) {
    float3 field=0;
    for(int i=0;i<5;i++){
        float age=time-hits[i].z;
        if(age<0||age>6.f)continue;
        float strength=hits[i].w;
        float2 offset=p-hits[i].xy;
        float r=length(offset);
        if(r>min(3.49f,.31f+age*1.41f))continue;
        float2 outward=offset/max(r,.0001f);
        float forward=dot(travel,outward);
        float radius=r-.022f*strength*forward*forward*fade(0.f,.09f,r);
        float2 wave=waterPulse(wake,radius,age);
        float weight=strength*(1.f-.26f*forward*forward)*fade(6.f,4.7f,age);
        field+=float3(wave.x,outward*wave.y)*weight;
    }
    return field;
}
// A sheltered pocket close to camera is nearly still. Farther offshore
// a light breeze makes short, predominantly cross-frame wavefronts.
inline float2 breeze(float2 p,float time,float distance){
    float2 g=0;
    float shelter=fade(2.6f,11.f,distance);
    for(uint i=0;i<32;i++){
        float a=(hash(i*9001u+5u)-.5f)*2.65f;
        float2 d=float2(sin(a),cos(a));
        float k=5.f*exp2(float(i)*.163f);
        float phase=dot(d,p)*k;
        float w=sqrt(9.81f*k+.000073f*k*k*k);
        float offset=hash(i+180u)*2.f*pi;
        float sign=hash(i+1800u)>.31f?1.f:-1.f;
        float energy=(1.f-.56f*float(i)/32.f);
        g+=d*(sin(phase+offset+sign*w*time*.54f)*energy);
    }
    return g*(.000023f+shelter*.0059f);
}
inline float fresnel(float x){
    x=saturate(x);
    float r=1.f-x;
    return .021f+.979f*r*r*r*r*r;
}
