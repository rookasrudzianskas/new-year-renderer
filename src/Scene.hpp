#pragma once
#include "Types.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

constexpr float kPi = 3.14159265359f;
constexpr float rad = kPi / 180.f;
constexpr float aspect = 16.f/9.f;
constexpr float tanF = 0.81f;
constexpr float guard = 1.38f;
constexpr float eye = 1.6f;
inline float sat(float x) {return std::clamp(x,0.f,1.f);}
inline float smooth(float a,float b,float x) {
    float u=sat((x-a)/(b-a)); return u*u*(3.f-2.f*u);
}
inline float damp(float t,float rate){return -std::expm1(-rate*t)/rate;}
inline float4 v4(float3 p,float w) {return {p.x,p.y,p.z,w};}

// Independent deterministic streams keep the film identical when rendered in chunks.
struct Random {
    uint32_t s;
    uint32_t bits() {
        s=s*747796405u+2891336453u;
        uint32_t h=((s>>((s>>28)+4))^s)*277803737u;
        return h^(h>>22);
    }
    float u(){return (bits()>>8)*(1.f/16777216.f);}
    float r(float a,float b){return a+(b-a)*u();}
    bool chance(float p){return u()<p;}
    float3 sphere(){
        float z=r(-1,1), a=r(0,2*kPi), f=sqrtf(1-z*z);
        return {f*cosf(a),z,f*sinf(a)};
    }
};

inline float pitch(float t) {
    float tilt=sat((t-11.52f)/6.92f);
    tilt=tilt*tilt*tilt*(10+tilt*(-15+6*tilt));
    return rad*(52.35f-.068f*t+.12f*sinf(.84f*t)-49.05f*tilt);
}
inline Frame camera(float t,int width,int height,int sample,int samples,float shutter,uint32_t seed) {
    float theta=pitch(t);
    Random rng{seed};
    Frame f{};
    f.pose={sinf(theta),cosf(theta),tanF*(1.f+.059f*smooth(14.f,18.86f,t)),t};
    f.size={float(width),float(height),guard,eye};
    f.exposure={float(sample),float(samples),shutter,rng.u()};
    // A low-discrepancy pupil sequence with slightly oval defocus. The
    // focus mark follows the stone, then pulls back out across the lake.
    auto fract=[](float x){return x-floorf(x);};
    float u=fract(.5f+sample*.7548776662f),v=fract(.5f+sample*.5698402910f);
    float angle=2*kPi*v;
    float radius=samples==1?0.f:.0074f*sqrtf(u)*(1.f-.014f*cosf(angle*9.f));
    float pull=smooth(10.85f,11.54f,t)*smooth(15.27f,13.07f,t);
    float mark=1.746f+.68f*smooth(11.45f,13.29f,t);
    float focus=1.f/(pull/mark+(1.f-pull)/158.f);
    float roll=rad*(.11f*sinf(.61f*t)+.079f*cosf(.33f*t))*smooth(17.5f,14.f,t);
    float pan=rad*(.82f*sinf(.31f*t-.81f)+.10f*sinf(.91f*t));
    f.offset={samples==1 ? 0.f:rng.r(-.5f,.5f),samples==1 ? 0.f:rng.r(-.5f,.5f),roll,0};
    f.lens={radius*.83f*cosf(angle),radius*1.14f*sinf(angle),focus,pan};
    return f;
}
inline float3 skyPoint(float x,float y,float distance,float angle=52*rad) {
    float v=y*tanF/aspect;
    return simd_normalize(float3{x*tanF,sinf(angle)+v*cosf(angle),cosf(angle)-v*sinf(angle)})*distance;
}

enum Kind { Kamuro, Peony, Crown, Palm, Brocade, Dahlia, Strobe };
struct Shell {
    float time;
    float3 p;
    Kind kind;
    int count;
    float radius, duration;
    float3 hot, end;
};
constexpr float3 honey={1,.435f,.096f}, champagne={1,.71f,.361f}, copper={1,.208f,.027f};
constexpr float3 ruby={1,.016f,.048f}, cherry={1,.062f,.084f}, blue={.17f,.38f,1};
constexpr float3 silver={.83f,.94f,1}, celadon={.16f,1,.64f}, lilac={.59f,.27f,1};
inline std::vector<Shell> choreography(){
    return {
        {-1.85f,skyPoint(-.57f,-.40f,139),Kamuro,114,54,3.5f,honey,copper},
        {-.55f,skyPoint(.37f,-.04f,128),Brocade,165,55,3.35f,champagne,honey},
        {.55f,skyPoint(-.32f,.11f,133),Crown,188,51,2.50f,champagne,honey},
        {1.48f,skyPoint(.275f,.27f,153),Peony,169,42,2.04f,ruby,champagne},
        {1.78f,skyPoint(.54f,-.29f,175),Dahlia,98,35,2.09f,cherry,honey},
        {2.92f,skyPoint(-.082f,-.07f,123),Kamuro,192,60,4.35f,honey,copper},
        {4.65f,skyPoint(-.65f,.29f,193),Strobe,145,38,2.01f,celadon,silver},
        {4.82f,skyPoint(.60f,.18f,162),Strobe,129,47,2.18f,celadon,silver},
        {5.57f,skyPoint(.22f,-.21f,155),Crown,146,52,2.95f,lilac,copper},
        {6.37f,skyPoint(-.27f,.03f,142),Brocade,171,55,3.78f,champagne,honey},
        {7.86f,skyPoint(.53f,-.21f,156),Peony,125,39,2.18f,cherry,ruby},
        {8.13f,skyPoint(-.57f,.27f,170),Peony,119,38,2.3f,ruby,cherry},
        {8.92f,skyPoint(.09f,-.04f,124),Kamuro,228,60,5.68f,champagne,honey},
        {9.18f,skyPoint(-.364f,-.18f,162),Palm,37,44,4.64f,champagne,copper},
        {9.40f,skyPoint(.38f,.42f,169),Brocade,123,46,5.64f,honey,champagne},
        {13.68f,skyPoint(-.32f,.16f,169,37*rad),Crown,160,52,3.18f,honey,champagne},
        {14.51f,skyPoint(.42f,-.05f,190,20.5f*rad),Dahlia,123,40,2.7f,cherry,honey},
        {15.60f,skyPoint(-.092f,0,222,13.4f*rad),Kamuro,154,38,4.34f,champagne,honey},
        {16.32f,skyPoint(-.53f,0,246,11*rad),Peony,126,37,2.40f,cherry,honey},
        {16.48f,skyPoint(.6f,0,240,10.8f*rad),Brocade,101,32,2.8f,champagne,copper},
        {17.68f,skyPoint(.23f,0,255,11.1f*rad),Crown,136,35,2.56f,honey,champagne},
        {15.31f,skyPoint(-.73f,0,302,8.1f*rad),Dahlia,58,14,1.73f,honey,ruby},
        {16.71f,skyPoint(.324f,0,312,6.6f*rad),Peony,57,14,1.32f,ruby,honey},
        {16.94f,skyPoint(.441f,0,303,7.3f*rad),Strobe,43,12,1.27f,silver,honey}
    };
}
