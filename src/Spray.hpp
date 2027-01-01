#pragma once
#include "Scene.hpp"

// Lagrangian water elements. A glancing impact throws a scalloped sheet
// to either side of the stone. Strands leave its thin leading edge and
// separate in flight. All lengths are metres, times in the film clock.
struct Spray {
    std::vector<Wisp> beads;
    static float3 orient(float forward,float side,float up) {
        return {travel.x*forward-travel.y*side,up,travel.y*forward+travel.x*side};
    }
    void emit(int index,float3 position,float radius,float weight=1.f) {
        if(position.y<-.008f)return;
        float3 grid=(position-splashBase)/cellSize;
        if(grid.x<2||grid.y<2||grid.z<2||grid.x>sx-2||grid.y>sy-2||grid.z>sz-2)return;
        float width=std::max(radius/cellSize,.71f);
        beads.push_back({v4(grid,width),{weight,float(index%4),0,0}});
    }
    void impact(int i,float age,Frame& frame){
        if(age<0||age>1.72f)return;
        Random rnd{uint32_t(i)*83231u+60321u};
        float energy=sqrtf(hits[i].w);
        const float gravity=1.86f;
        const float3 down={0,-.5f*gravity,0};
        const float phase=rnd.r(0,2*kPi);
        // The rim is seeded continuously along the instantaneous cavity.
        for(int j=0;j<196;j++){
            float theta=(2*kPi*j)/196.f;
            float lobes=.53f*sinf(theta*7+phase)+.32f*cosf(theta*16.0f)+.21f*sinf(theta*27-phase);
            float sn=sinf(theta),cs=cosf(theta);
            float speed=energy*(.365f+.18f*lobes+.10f*sn*sn);
            float3 base=orient(.047f*cs,.023f*sn,0);
            float3 horizontal=orient((.148f+.166f*cs)*energy,.235f*sn*energy,0);
            float contactTime=.024f*(1.f+cs);
            for(int k=0;k<37;k++){
                float u=float(k)/36.f;
                float t=age-contactTime-.035f*(1-u);
                float vy=speed*(.06f+u*.94f);
                if(t<0||vy*t+down.y*t*t<-.008f)continue;
                float3 pos=base+horizontal*(damp(t,1.28f)*(.60f+.40f*u))+down*t*t;
                pos.y+=vy*t;
                pos+=orient(.004f*sinf(theta*14+u*5+phase),.003f*cosf(theta*13+u*3),0);
                pos+=float3{.0015f,.0015f,.0015f}*sinf(theta*37+u*12);
                float sigma=.00228f-.00061f*u+.00124f*smooth(.90f,1.f,u);
                float atten=1.f-smooth(.16f+.15f*lobes,.48f+.19f*lobes,t);
                emit(i,pos,sigma*energy,.54f*atten);
            }
        }
        // Ligaments pull away and separate into unequal beads.
        for(int j=0;j<52;j++){
            float a=rnd.r(-1.f,1.f),sign=rnd.chance(.5f)?-1.f:1.f;
            float side=sign*sqrtf(1.f-a*a);
            float3 foot=orient(.049f*a,.022f*side,.001f);
            float3 velocity=orient(.184f+.144f*a+rnd.r(-.13f,.26f),side*rnd.r(.128f,.478f),rnd.r(.29f,.79f))*energy;
            float born=rnd.r(0,.067f);
            float size=rnd.r(.00125f,.00365f)*energy;
            int n=12+int(rnd.u()*19);
            for(int k=0;k<n;k++){
                float u=float(k)/n;
                float t=age-born-.015f*u;
                float3 v=velocity*(1-.39f*u)+rnd.sphere()*rnd.r(.001f,.024f);
                float radius=size*rnd.r(.44f,1.15f)*(k==0?1.39f:1.f);
                if(k==0&&j%3==0){
                    // Solve for the time at which this tip falls back into the lake.
                    float duration=2.f*v.y/gravity;
                    for(int step=0;step<4;step++) {
                        float y=v.y*damp(duration,.66f)-.5f*gravity*duration*duration;
                        float slope=v.y*expf(-.66f*duration)-gravity*duration;
                        duration-=y/slope;
                    }
                    float3 landing=foot+v*damp(duration,.66f);
                    frame.secondary[i][j/3]={hits[i].x+landing.x,hits[i].y+landing.z,
                        hits[i].z+born+duration,std::min(1.1f,radius*226.f)};
                }
                if(t<0)continue;
                float3 pos=foot+v*damp(t,.66f)+down*t*t;
                emit(i,pos,radius);
            }
        }
        // Fine spindrift, followed by a narrow rebound at the cavity center.
        for(int j=0;j<430;j++) {
            float t=age-rnd.r(0,.095f);
            float3 v=orient(rnd.r(-.23f,.69f),rnd.r(-.44f,.56f),rnd.r(.09f,.95f))*energy;
            float3 foot=orient(rnd.r(-.036f,.044f),rnd.r(-.022f,.022f),0);
            float r=rnd.r(.00068f,.00191f)*energy;
            if(t>0)emit(i,foot+v*damp(t,.94f)+down*t*t,r,rnd.r(.66f,1.21f));
            else (void)rnd.u();
        }
        for(int j=0;j<68;j++) {
            float t=age-.118f-float(j)*.00235f;
            float3 v=orient(.095f,.04f,.57f-j*.0051f)*energy;
            float3 pos=v*t+down*t*t;
            if(t>0)emit(i,pos,.0048f+.002f*sinf(j*.24f));
        }
    }
    void evaluate(Frame& frame){
        beads.clear();
        for(int i=0;i<5;i++)impact(i,frame.pose.w-hits[i].z,frame);
    }
};
