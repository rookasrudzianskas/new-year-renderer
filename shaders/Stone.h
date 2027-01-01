#pragma once
#include "Water.h"

// The stone is ray traced twice, directly and through the perturbed water
// normal. Heights are in slow-motion time, with continuous position across
// contacts and energy lost to water at every bounce.
inline float3 stoneCenter(float time){
    float2 p;
    float h;
    if(time<hits[0].z){
        float t=time-hits[0].z;
        p=hits[0].xy+float2(1.58f,.854f)*t;
        h=-.71f*t-.745f*t*t;
    }else if(time<hits[4].z){
        uint i=time<hits[1].z?0:(time<hits[2].z?1:(time<hits[3].z?2:3));
        float duration=hits[i+1].z-hits[i].z;
        float t=time-hits[i].z;
        p=mix(hits[i].xy,hits[i+1].xy,t/duration);
        h=.745f*t*(duration-t);
    }else {
        float t=time-hits[4].z;
        p=hits[4].xy+travel*.112f*(1.f-exp(-t*7.f));
        h=-.21f*t-.41f*t*t;
    }
    return float3(p.x,h+.004f,p.y);
}
inline float3x3 pebbleFrame(float time){
    float angle=(time-11.34f)*23.f;
    float3 up=normalize(float3(-.212f+.063f*sin(angle*.42f),1.f,-.127f+.059f*cos(angle*.41f)));
    float3 axis=normalize(cross(up,float3(sin(angle),0,cos(angle))));
    return float3x3(axis,up,cross(axis,up));
}
inline float4 stone(float3 originRay,float3 ray,float limit,float time,texture3d<half> lut){
    float3 from=stoneCenter(time)-originRay;
    float close=dot(from,ray);
    float3 delta=from-close*ray;
    if(dot(delta,delta)>.0028f||close<-.05f||close>limit+.05f)return 0;
    float3 dims=float3(.0468f,.0142f,.0376f);
    float3x3 basis=pebbleFrame(time);
    float3 o=(-from*basis)/dims;
    float3 v=(ray*basis)/dims;
    float a=dot(v,v),b=dot(o,v);
    float root=b*b-a*(dot(o,o)-1.f);
    if(root<=0)return 0;
    float t=(-b-sqrt(root))/a;
    if(t<0||t>limit)return 0;
    float3 st=o+v*t;
    // Slightly asymmetric planes on a worn, flattened river stone.
    float3 facet=float3(.123f*sin(st.z*4.f)-.081f*st.y,
                        .061f*st.x-.087f*st.z,.094f*cos(st.x*5.f));
    float3 localNormal=normalize((st+facet)/dims);
    float3 stoneTexture=float3(lut.sample(tile,st*.35f).rgb);
    float veins=noise3(lut,st*3.1f)+.6f*noise3(lut,st*15.3f)+.25f*(stoneTexture.r-.5f);
    float3 n=normalize(basis*(localNormal+(stoneTexture-.5f)*.146f));
    float3 rim=normalize(float3(-.28f,.42f,1.f));
    float3 side=normalize(float3(.41f,.84f,.34f));
    float grazing=1.f-abs(dot(n,ray));
    float key=pow(saturate(dot(n,rim)),1.6f);
    float diffuse=key*.81f+saturate(dot(n,side))*.62f;
    float3 albedo=mix(float3(.006f,.0095f,.014f),float3(.025f,.016f,.011f),smoothstep(-.26f,.31f,veins));
    float3 I=albedo*(diffuse+.064f)*(.793f+.53f*veins+.42f*stoneTexture.r);
    float3 reflected=reflect(ray,n);
    float wet=pow(saturate(dot(reflected,rim)),65.f);
    float gold=pow(saturate(dot(reflected,side)),105.f);
    float edge=pow(grazing,2.52f);
    I+=float3(.50f,.71f,1.f)*(.45f*wet+edge*.13f);
    I+=float3(1,.62f,.32f)*(1.15f*gold+.19f*edge)*(.57f+.6f*stoneTexture.g);
    I+=float3(1,.63f,.29f)*pow(saturate(dot(reflected,normalize(float3(-.26f,.58f,.61f)))),20.f)*.21f;
    // A broad, soft reflection of the cool sky on the upward facet.
    I+=float3(.009f,.016f,.026f)*pow(saturate(n.y),3.7f);
    float seam=abs(st.x+.317f*st.z-.26f+.08f*veins+.12f*st.z*st.z);
    I+=float3(.032f,.037f,.041f)*fade(.072f,.018f,seam)*saturate(n.y);
    I*=max(.41f,1.f+.51f*veins);
    return float4(I,1);
}
