#pragma once
#include "Scene.hpp"

// A break throws burning stars through air. Each star sheds much smaller
// fragments which cool and slow down independently of the parent.
struct Star {
    float3 axis, color, cooled;
    float speed, resistance, life, onset, mass, phase;
    uint32_t seed;
    bool inner, sprays;
};

struct Display {
    std::vector<Shell> shells=choreography();
    std::vector<std::vector<Star>> bursts;
    Display() {
        for(size_t j=0;j<shells.size();++j) {
            const auto& s=shells[j];
            auto& stars=bursts.emplace_back();
            Random rnd{uint32_t(1914+j*719)};
            int petals=s.kind==Crown||s.kind==Peony||s.kind==Kamuro ? s.count/2:0;
            float3 wind=rnd.sphere()*.043f;
            for(int i=0;i<s.count+petals;++i){
                bool inner=i>=s.count;
                int n=inner?petals:s.count;
                // Pack the main layer like stars around an actual shell casing.
                float z=1-2*(float(i%s.count)+.5f)/float(n);
                float phi=i*2.39996323f+float(j)*.93f;
                float r=sqrtf(1-z*z);
                float3 d={r*cosf(phi),r*sinf(phi),z};
                d=simd_normalize(d+rnd.sphere()*rnd.r(.02f,.15f))+wind;
                float drag=rnd.r(1.05f,1.48f);
                if (s.kind==Kamuro) drag*=.80f;
                float speed=s.radius*rnd.r(.89f,1.07f)/damp(s.duration*.74f,drag);
                float life=s.duration*rnd.r(.70f,1.15f);
                float3 color=s.hot, end=s.end;
                bool spray=s.kind!=Peony&&s.kind!=Strobe;
                if(inner) {
                    speed*=s.kind==Crown?.49f:.55f;
                    color=s.kind==Crown?ruby:(s.kind==Peony?champagne:cherry);
                    end=s.kind==Kamuro?honey:champagne;
                    life*=.66f;
                    spray=false;
                }
                if(s.kind==Dahlia&&rnd.chance(.38f)) color=champagne;
                if(s.kind==Strobe&&rnd.chance(.4f)) color=silver;
                if(s.kind==Palm) speed*=rnd.r(.70f,1.17f);
                float mass=rnd.r(.44f,1.46f)*rnd.r(.63f,1.30f);
                stars.push_back({d,color,end,speed,drag,life,rnd.r(-.012f,.026f),mass,rnd.r(0,40),rnd.bits(),inner,spray});
            }
        }
    }

    static float3 flight(const Star& a,float t) {
        float v=damp(t,a.resistance);
        float3 p=a.axis*(v*a.speed);
        p.y-=4.45f*(t-v)/a.resistance;
        p.x+=.7f*(t-v);
        return p;
    }

    void evaluate(float time,std::vector<Stroke>& lines,std::vector<Plume>& fog) const {
        lines.clear(); fog.clear();
        auto stroke=[&](float3 start,float3 end,float w,float3 color,float fade=1.f,float glow=.0f){
            lines.push_back({v4(start,w),v4(end,fade),v4(color,glow)});
        };
        for(size_t j=0;j<shells.size();++j){
            const auto& s=shells[j];
            float age=time-s.time;
            if(age<-.03f||age>10.5f) continue;
            float d=simd_length(s.p), scale=std::clamp(145.f/d,.45f,1.32f);
            float flash=expf(-std::abs(age)*13.f)*smooth(-.03f,0.f,age);
            float b=sat((age+.04f)/s.duration);
            float3 blastColor=s.hot*.52f+champagne*.48f;
            float3 glow=(s.hot*(1-b)+s.end*b)*smooth(1.f,.22f,b);
            float size=s.radius*damp(std::max(age,.0f),1.35f)*1.35f;
            float3 source=s.p+float3{1.14f,.38f,.04f}*age;
            fog.push_back({v4(source,size*.76f+5.f+age*1.1f),v4(s.p,age),
                v4(flash*blastColor*1.7f+glow*.145f,7.f+size*.66f),
                {smooth(10.5f,4.f,age),flash,float(j),size}});
            if(age>s.duration*1.16f+.96f)continue;
            if(flash>.002f) {
                stroke(s.p,s.p,(3.f+8.f*sqrtf(flash))*scale,flash*100.f*champagne,1,.09f);
                Random rand{uint32_t(j)*941u+46};
                for(int i=0;i<60;i++){
                    float3 v=rand.sphere()*rand.r(.12f,1.45f);
                    stroke(s.p+v*(age*8),s.p+v*(age*12),scale*rand.r(.8f,1.8f),champagne*flash*25.f,.1f);
                }
            }
            for(const Star& a:bursts[j]){
                float t=age-a.onset;
                if(t<0||t>a.life+.96f)continue;
                float k=sat(t/a.life);
                float transition=smooth(.44f,.83f,k);
                float3 sp=a.color*(1-transition)+transition*a.cooled;
                float3 pos=s.p+flight(a,t);
                float flicker=.88f+.12f*sinf(t*27.f+a.phase)+.09f*cosf(t*58.f+a.phase);
                float intensity=smooth(1,.70f,k)*flicker;
                if(s.kind==Strobe||(!a.sprays&&s.kind==Kamuro))
                    intensity*=.05f+.95f*smooth(-.2f,.74f,sinf(a.phase+t*(18.f+a.phase*.16f)));
                if(t<a.life) {
                    float light=intensity*a.mass*(a.inner?5.f:9.f);
                    float radius=scale*(a.inner?.95f:1.26f)*(.66f+.34f*a.mass)*(1-.3f*k);
                    stroke(pos,s.p+flight(a,std::max(0.f,t-.009f)),radius,sp*light,.52f,.012f);
                    // Short incandescent core. More persistent in the weeping shells.
                    if(a.sprays||!a.inner){
                        float lifetime=(a.sprays?.138f:.042f)*(.7f+.3f*a.mass);
                        float3 p0=pos;
                        for(int q=1;q<=5;q++){
                            float u=q*.2f;
                            float3 p1=s.p+flight(a,std::max(0.f,t-lifetime*u));
                            stroke(p0,p1,radius*(.73f-u*.35f),sp*light*(1.22f-u)*(a.sprays?.39f:.12f),(.99f-u)/(1.21f-u));
                            p0=p1;
                            if(t<lifetime*u)break;
                        }
                    }
                }
                if(!a.sprays) continue;
                float persistence=s.kind==Kamuro?.91f:(s.kind==Brocade?.75f:.52f);
                const int hz=s.kind==Palm?110:74;
                int first=std::max(0,int((t-persistence)*hz));
                int last=int(std::min(t,a.life)*hz);
                for(int i=first;i<=last;i++){
                    Random f{a.seed+uint32_t(i)*191739u};
                    float born=(i+f.u())/hz;
                    float h=t-born;
                    float life=persistence*f.r(.24f,1.f);
                    if(h<0||h>=life||born>a.life)continue;
                    float q=h/life;
                    bool glitter=f.chance(s.kind==Brocade?.30f:.10f);
                    float3 e=flight(a,born);
                    float3 v=a.axis*(a.speed*expf(-a.resistance*born));
                    v.y-=4.45f*damp(born,a.resistance);
                    v=f.r(.03f,.52f)*v+f.sphere()*f.r(.13f,2.25f);
                    float3 p=s.p+e+v*damp(h,4.3f);
                    p.y-=2.2f*h*h;
                    float3 v1=v*expf(-h*4.3f); v1.y-=4.4f*h;
                    float light=(1-q)*(1-q)*f.r(.16f,1.96f);
                    float3 filament=sp*(1-q)+copper*q;
                    if(glitter){
                        float x=(q-f.r(.14f,.76f))*8.f;
                        light+=8.f*expf(-x*x);
                        filament=champagne;
                    }
                    light*=a.mass*smooth(1.f,.56f,born/a.life)*(.86f+.14f*sinf(t*81.f+i));
                    if(light<.006f) continue;
                    stroke(p,p-v1*.015f,scale*f.r(.36f,.81f),filament*light,.6f);
                }
            }
        }
    }
};
