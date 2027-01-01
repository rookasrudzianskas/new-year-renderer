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
                float speed=s.radius*rnd.r(.845f,1.11f)/damp(s.duration*.74f,drag);
                float life=s.duration*rnd.r(.64f,1.15f);
                float3 color=s.hot, end=s.end;
                bool spray=s.kind!=Peony&&s.kind!=Strobe;
                if(inner) {
                    speed*=s.kind==Crown?.49f:.55f;
                    color=s.kind==Crown?(j==2?blue:(j==8?champagne:ruby)):(s.kind==Peony?champagne:cherry);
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
        // Uneven burning produces a small, slowly turning side force.
        float angle=a.phase+t*1.85f;
        p+=float3{cosf(angle),sinf(angle*1.18f),cosf(.73f*angle)}*(t*.35f);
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
            if(j>=17&&j<21&&age>=-1.42f&&age<.57f){
                // Incandescent lift composition, seen both above and below
                // the far bank as the camera tilts through the horizon.
                float duration=j==20?1.27f:1.04f;
                float u=(age+duration)/duration;
                float3 base=s.p;
                base.y=3.f;
                base.x+=j%2?7.f:-7.f;
                auto ascend=[&](float v){
                    float3 p=base+(s.p-base)*(v*(1.38f-.38f*v));
                    p.x+=.26f*sinf(v*9.f)*sinf(kPi*v);
                    return p;
                };
                if(u>0&&u<1)stroke(ascend(u),ascend(std::max(0.f,u-.036f)),.86f,champagne*8.f,.20f,.016f);
                Random rand{uint32_t(j)*373u+189};
                for(int n=0;n<266;n++){
                    float v=(n+rand.u())/266.f;
                    float t=(u-v)*duration;
                    float cool=t/rand.r(.13f,.54f);
                    float3 vel=rand.sphere()*rand.r(.06f,.94f);
                    float radius=rand.r(.25f,.76f);
                    float b=rand.r(.45f,3.8f);
                    if(cool<0||cool>1)continue;
                    float3 p=ascend(v)+vel*t+float3{.0f,-1.7f*t*t,.0f};
                    stroke(p,p+vel*.034f,radius,(honey*(1-cool)+copper*cool)*b*(1-cool),.45f);
                }
            }
            if(age<-.03f||age>10.5f) continue;
            float d=simd_length(s.p), scale=std::clamp(145.f/d,.45f,1.32f);
            float flash=expf(-std::abs(age)*13.f)*smooth(-.03f,0.f,age);
            float b=sat((age+.04f)/s.duration);
            float3 blastColor=s.hot*.52f+champagne*.48f;
            float3 glow=(s.hot*(1-b)+s.end*b)*smooth(1.f,.32f,b);
            if(s.kind==Peony||s.kind==Strobe)glow*=1.38f;
            if(j>=21){flash*=.15f;glow*=.31f;}
            float size=s.radius*damp(std::max(age,.0f),1.35f)*1.35f;
            float3 source=s.p+float3{1.14f,.38f,.04f}*age;
            fog.push_back({v4(source,size*.76f+5.f+age*1.1f),v4(s.p,age),
                v4(flash*blastColor*1.9f+glow*.236f,7.f+size*.66f),
                {smooth(10.5f,4.f,age),flash,float(j),size}});
            if(age>s.duration*1.16f+1.92f)continue;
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
                if(t<0||t>a.life+1.92f)continue;
                float k=sat(t/a.life);
                float transition=smooth(.44f,.83f,k);
                float3 sp=a.color*(1-transition)+transition*a.cooled;
                float3 pos=s.p+flight(a,t);
                float flicker=.88f+.12f*sinf(t*27.f+a.phase)+.09f*cosf(t*58.f+a.phase);
                float intensity=smooth(1,.69f,k)*flicker;
                if(s.kind==Kamuro||s.kind==Brocade||s.kind==Palm) {
                    intensity*=1.f-.61f*smooth(.28f,.61f,t);
                }
                if(s.kind==Strobe||(!a.sprays&&s.kind==Kamuro))
                    intensity*=.05f+.95f*smooth(-.2f,.74f,sinf(a.phase+t*(18.f+a.phase*.16f)));
                if(t<a.life) {
                    float light=intensity*a.mass*(a.inner?7.f:9.6f);
                    float radius=scale*(a.inner?.94f:1.12f)*(.66f+.34f*a.mass)*(1-.3f*k);
                    stroke(pos,s.p+flight(a,std::max(0.f,t-.009f)),radius,sp*light,.52f,.012f);
                    // Short incandescent core. More persistent in the weeping shells.
                    if(a.sprays||!a.inner){
                        float lifetime=(a.sprays?.072f:.020f)*(.36f+.57f*a.mass);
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
                // Timed crackling compositions burst a second time, in miniature.
                if(!a.inner && (s.kind==Brocade||s.kind==Palm||s.kind==Strobe)) {
                    Random studs{a.seed^0xb47ffa17u};
                    bool crackle=studs.chance(s.kind==Strobe?.19f:.57f);
                    float delay=a.life*studs.r(.52f,.98f);
                    float u=t-delay;
                    if(crackle&&u>=0&&u<.72f) {
                        float3 o=s.p+flight(a,delay);
                        float energy=studs.r(.36f,1.64f);
                        stroke(o,o,scale*.91f,champagne*energy*43.f*expf(-u*51.f),1.f,.063f);
                        for(int i=0;i<34;i++){
                            float3 velocity=studs.sphere()*studs.r(2.85f,9.47f);
                            velocity.y-=2.2f;
                            float q=u/studs.r(.16f,.72f);
                            float w=studs.r(.33f,.76f);
                            float light=studs.r(.42f,5.9f)*energy*smooth(1.f,.0f,q);
                            if(q<1){
                                float3 p=o+velocity*damp(u,2.6f);
                                stroke(p,p-velocity*(.026f*expf(-u*2.6f)),scale*w,
                                       (champagne*(1-q)+honey*q)*light,.46f);
                            }
                        }
                    }
                }
                if(!a.sprays) {
                    if(!a.inner&&t<a.life+.34f) {
                        // Faint delayed flecks trail the colored points.
                        for(int n=int(t*98.f);n>=0&&n>int(t*98.f)-34;n--){
                            Random q{a.seed+uint32_t(n)*23770471u};
                            float born=(n+q.u())/98.f;
                            float u=(t-born)/q.r(.067f,.345f);
                            if(u<0||u>1||born>a.life)continue;
                            float3 c=q.chance(.26f)?honey:sp;
                            float3 e=s.p+flight(a,born)+q.sphere()*(.32f*u);
                            float power=q.r(.11f,1.67f)*smooth(1.f,.61f,born/a.life)*a.mass;
                            stroke(e,e,q.r(.38f,.71f)*scale,c*(power*(1-u)));
                        }
                    }
                    continue;
                }
                float persistence=s.kind==Kamuro?1.86f:(s.kind==Brocade?1.42f:(s.kind==Palm?1.71f:.77f));
                const int hz=s.kind==Palm?549:(s.kind==Kamuro?263:187);
                int first=std::max(0,int((t-persistence)*hz));
                int last=int(std::min(t,a.life)*hz);
                for(int i=first;i<=last;i++){
                    Random f{a.seed+uint32_t(i)*191739u};
                    float born=(i+f.u())/hz;
                    float h=t-born;
                    float life=persistence*f.r(.24f,1.f);
                    if(h<0||h>=life||born>a.life)continue;
                    float q=h/life;
                    bool glitter=f.chance(s.kind==Brocade?.27f:.09f);
                    float3 e=flight(a,born);
                    float3 v=a.axis*(a.speed*expf(-a.resistance*born));
                    v.y-=4.45f*damp(born,a.resistance);
                    float spread=s.kind==Palm?6.1f:3.64f;
                    v=f.r(.00f,.63f)*v+f.sphere()*f.r(.18f,spread);
                    float3 p=s.p+e+v*damp(h,4.3f);
                    p.y-=1.73f*h*h;p.x+=.66f*h*h;
                    float3 v1=v*expf(-h*4.3f); v1.y-=4.4f*h;
                    float light=(1-q)*(1-q)*f.r(.19f,2.61f);
                    light*=.62f+.38f*sinf(born*48.f+a.phase);
                    float3 filament=sp*(1-q)+copper*q;
                    if(glitter){
                        float x=(q-f.r(.14f,.76f))*15.f;
                        light+=6.8f*expf(-x*x);
                        filament=champagne;
                    }
                    light*=a.mass*smooth(1.f,.56f,born/a.life)*(.72f+.28f*sinf(t*81.f+i));
                    if(light<.006f) continue;
                    stroke(p,p-v1*.025f,scale*f.r(.33f,.84f),filament*light,.6f);
                }
            }
        }
    }
};
