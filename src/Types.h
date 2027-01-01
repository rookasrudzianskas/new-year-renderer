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
    uint4 counts;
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
