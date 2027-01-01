#include "Sky.h"
#include "Smoke.h"
#include "Lake.h"

kernel void average(texture2d<float,access::read> src [[texture(0)]],
                    texture2d<half,access::write> out [[texture(1)]],
                    constant Frame& f [[buffer(0)]],uint2 p [[thread_position_in_grid]]) {
    out.write(half4(src.read(p)/f.exposure.y),p);
}
// Area filters for the lens point spread function. Each scale scatters
// some energy into the next, reproducing the veil around hot sources.
kernel void reduce(texture2d<half> src [[texture(0)]],texture2d<half,access::write> dst [[texture(1)]],
                   uint2 p [[thread_position_in_grid]]) {
    float2 uv=centerUV(p,dst.get_width(),dst.get_height());
    float2 px=1.f/float2(src.get_width(),src.get_height());
    float3 sum=0;
    for(int y=-1;y<=1;y++) for(int x=-1;x<=1;x++){
        float w=float(x==0?2:1)*float(y==0?2:1)*.0625f;
        sum+=w*float3(src.sample(linearClamp,uv+float2(x,y)*px*1.35f).rgb);
    }
    dst.write(half4(half3(sum),1),p);
}
kernel void diffuse(texture2d<half> blur [[texture(0)]],
                    texture2d<half,access::read_write> dst [[texture(1)]],
                    uint2 p [[thread_position_in_grid]]) {
    float2 uv=centerUV(p,dst.get_width(),dst.get_height());
    float2 px=.4f/float2(blur.get_width(),blur.get_height());
    float3 halo=0;
    for(int y=-1;y<=1;y+=2)for(int x=-1;x<=1;x+=2)
        halo+=.25f*float3(blur.sample(linearClamp,uv+float2(x,y)*px).rgb);
    dst.write(dst.read(p)+half4(half3(halo*.91f),0),p);
}
// Weak cylindrical glare from the lens coating. A factored horizontal
// convolution keeps a continuous profile even at UHD resolution.
kernel void anamorphic(texture2d<half> src [[texture(0)]],texture2d<half,access::write> dst [[texture(1)]],
                        uint2 p [[thread_position_in_grid]]) {
    float2 uv=centerUV(p,dst.get_width(),dst.get_height());
    float3 value=0;
    float total=0;
    for(int i=-12;i<=12;i++){
        float2 at=uv+float2(float(i)/src.get_width(),0);
        float3 c=float3(src.sample(linearClamp,at).rgb);
        float w=exp(-.108f*abs(float(i)));
        value+=c*smoothstep(.15f,.89f,max3(c.r,c.g,c.b))*w;
        total+=w;
    }
    dst.write(half4(half3(value/total),1),p);
}
kernel void streak(texture2d<half> src [[texture(0)]],texture2d<half,access::write> dst [[texture(1)]],
                   uint2 p [[thread_position_in_grid]]) {
    float2 uv=centerUV(p,dst.get_width(),dst.get_height());
    float3 value=0;
    float total=0;
    for(int i=-20;i<=20;i++){
        float step=float(i)*.0042f;
        float3 c=float3(src.sample(linearClamp,uv+float2(step,0)).rgb);
        float w=exp(-.203f*abs(float(i)));
        value+=w*c;
        total+=w;
    }
    dst.write(half4(half3(value/total),1),p);
}
inline float3 filmic(float3 x) {
    float high=max(x.x,max(x.y,x.z));
    float3 soft=mix(x,float3(high),.69f*smoothstep(1.3f,12.f,high));
    // Film toe, then a soft shoulder and gentle warm highlight roll-off.
    float3 toe=soft*soft/(soft+.011f);
    return 1.045f*toe/(toe+.24f);
}
kernel void printFilm(texture2d<half> src [[texture(0)]], texture2d<half> bloom [[texture(1)]],
                      texture2d<float,access::write> output [[texture(2)]],
                      texture2d<half> streaks [[texture(3)]],
                      constant Frame& f [[buffer(0)]],uint2 p [[thread_position_in_grid]]) {
    float2 uv=centerUV(p,output.get_width(),output.get_height());
    float2 lens=(uv-.5f)*float2(2.f,1.125f);
    float r2=dot(lens,lens);
    float2 fringe=(uv-.5f)*r2*.000226f;
    float3 color=float3(src.sample(linearClamp,uv+fringe).r,
                        src.sample(linearClamp,uv).g,
                        src.sample(linearClamp,uv-fringe*.72f).b);
    float3 glow=float3(bloom.sample(linearClamp,uv).rgb);
    color=.843f*color+.065f*glow*float3(1.16f,.98f,.96f);
    float3 streak=float3(streaks.sample(linearClamp,uv).rgb);
    color+=float3(.014f,.023f,.038f)*dot(streak,float3(.48f,.41f,.11f));
    color*=1.f-.34f*r2;
    float3 out=pow(saturate(filmic(color)),float3(1.f/2.35f));
    uint index=p.x+p.y*53939u+uint(f.pose.w*5139.f)*31337u;
    float grain=(hash(index)+hash(index^0x981e3acu)-1.f);
    out+=.0064f*grain;
    output.write(float4(out,1),p);
}
