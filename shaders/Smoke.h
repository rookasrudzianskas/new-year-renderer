#pragma once
#include "Optics.h"
kernel void mist(texture2d<half,access::write> result [[texture(0)]],
                 constant Frame& f [[buffer(0)]], constant Plume* plumes [[buffer(1)]],
                 uint2 tid [[thread_position_in_grid]]) {
    float2 ndc=centerUV(tid,result.get_width(),result.get_height())*2-1;
    float3 d=skyRay(ndc*f.size.z,f);
    float3 rgb=0;
    for(uint i=0;i<f.counts.x;i++){
        Plume p=plumes[i];
        float3 v=p.center.xyz;
        float3 b=d*max(0.f,dot(d,v))-v;
        float r=length(b)/p.light.w;
        rgb+=p.light.rgb*(.034f*exp(-1.6f*r*r)+.003f*exp(-.35f*r*r));
    }
    result.write(half4(half3(rgb),1.h),tid);
}
