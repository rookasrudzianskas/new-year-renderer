#pragma once
#include "Fireworks.hpp"

// Deposit the history of each star at nearly constant spacing along its
// trajectory. This avoids accumulating all the smoke at the end of a trail.
inline void vapor(const Display& display, float time, std::vector<Wisp>& motes) {
    motes.clear();
    auto dab=[&](float3 position,float sigma,float power) {
        float3 grid=(position+float3{nx*spacing*.5f,11.5f,50.f})/spacing;
        motes.push_back({v4(grid,sigma/spacing),{power,0,0,0}});
    };
    for(size_t j=0;j<display.shells.size();j++) {
        const auto& s=display.shells[j];
        const float age=time-s.time;
        if(age<0||age>10.5f) continue;
        float fade=smooth(10.5f,5.3f,age);
        float3 wind={1.14f,.38f,.04f};
        for(auto& star:display.bursts[j]) {
            if(star.inner)continue;
            Random rnd{star.seed};
            float t=0, t1=std::min(age,star.life);
            float strength=rnd.r(.14f,1.3f)*(star.sprays?.78f:.48f);
            while(t<t1) {
                float step=.72f/(2.2f+star.speed*expf(-t*star.resistance));
                float a=age-t;
                float3 pos=s.p+Display::flight(star,t)+wind*a;
                float radius=.275f+.25f*sqrtf(a)+.086f*a;
                float intensity=fade*strength*smooth(star.life,.36f*star.life,t)*smooth(.0f,.064f,t);
                intensity*=rnd.r(.15f,1.4f)*sat((t1-t)/step);
                dab(pos,radius,intensity*.0075f/(radius*radius));
                t+=step;
            }
        }
        // The break charge makes a turbulent, long-lived knot of powder smoke.
        Random rnd{uint32_t(0x19580+j*172347)};
        for(int i=0;i<130;i++){
            float3 v=rnd.sphere()*rnd.r(.01f,1.f);
            float radius=rnd.r(1.05f,2.1f)+.23f*age;
            float3 pos=s.p+wind*age+v*(4.f+5.4f*damp(age,.61f));
            dab(pos,radius,.033f*fade/(radius*radius)*rnd.r(.04f,1.f));
        }
    }
}
