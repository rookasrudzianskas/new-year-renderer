#pragma once
#ifdef __METAL_VERSION__
#include <metal_stdlib>
using namespace metal;
#else
#include <simd/simd.h>
using simd::float2;
using simd::float3;
using simd::float4;
using simd::uint4;
#endif

// All physical positions use metres, with Y vertical and Z into the scene.
// The sky pass sees the camera mirrored through the mean water plane.
struct Frame {
    float4 pose;      // sin(pitch), cos(pitch), tan(horizontal fov / 2), seconds
    float4 size;      // film width, height, sky guard factor, eye height
    float4 exposure;  // sample number, sample count, shutter (s), per-sample seed
    float4 offset;    // principal point jitter (pixels), tilt of horizon, flash
    float4 lens;      // aperture sample (m), focus distance, pan angle
    uint4 counts;
    float4 secondary[5][18]; // landing x, z, time and speed of returning drops
};

struct Stroke {
    float4 from;      // xyz, gaussian radius in pixels at 2160p
    float4 to;        // xyz, end/start flux ratio
    float4 emission;  // linear spectrum, broad aureole
};

struct Plume {
    float4 center;    // xyz, radius
    float4 source;    // xyz, age
    float4 light;     // rgb, soft light radius
    float4 scatter;
};

// These are the bounds of the simulated air above the display site.
#ifdef __METAL_VERSION__
constant int nx=640,ny=320,nz=608;
constant float spacing=.64f;
#else
constexpr int nx=640,ny=320,nz=608;
constexpr float spacing=.64f;
#endif
struct Wisp {
    float4 ball; // grid position and sigma
    float4 weight;
};

#ifdef __METAL_VERSION__
#define SCENE_DATA constant
#else
#define SCENE_DATA inline constexpr
#endif
SCENE_DATA int sx=384,sy=160,sz=352;
SCENE_DATA float cellSize=.00162f;
SCENE_DATA float3 splashBase={-.226f,-.015f,-.220f};
SCENE_DATA float4 hits[5]={
    {-.759f,.706f,11.34f,1.f},
    {.086f,1.161f,12.12f,.86f},
    {.725f,1.487f,12.67f,.69f},
    {1.135f,1.682f,13.04f,.55f},
    {1.381f,1.792f,13.28f,.47f}
};
SCENE_DATA float2 travel={.889f,.45791f};
#undef SCENE_DATA
