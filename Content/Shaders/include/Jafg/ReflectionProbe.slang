// Copyright mzoesch. All rights reserved.

///
/// What the passes of the reflection probe share. @see Jafg::LReflectionProbe
///

#pragma once

#include "Jafg.slang"
#include "Jafg/Octahedral.slang"

namespace Jafg
{

struct ProbeFRInput
{
    float4 pos: SV_POSITION;
};

/// A single triangle that covers the whole target.
ProbeFRInput probe_fullscreen_triangle(uint vertex_id)
{
    float2 positions[3] = { float2(-1.0, -1.0), float2(-1.0, 3.0), float2(3.0, -1.0) };
    ProbeFRInput result;
    result.pos = float4(positions[vertex_id], 0.0, 1.0);
    return result;
}

/// The i-th of n points of a low discrepancy sequence in [0,1)^2. [Hammersley]
float2 probe_hammersley(uint i, uint n)
{
    return float2((float(i) + 0.5) / float(n), float(reversebits(i)) * 2.3283064365386963e-10);
}

/// Two directions perpendicular to n and to each other.
void probe_basis(float3 n, out float3 t, out float3 b)
{
    t = normalize(cross(abs(n.y) < 0.999 ? float3(0.0, 1.0, 0.0) : float3(1.0, 0.0, 0.0), n));
    b = cross(n, t);
}

///
/// The mip of the source to sample a direction at, so that the sample covers as much of the sphere as it stands for:
/// 1 / (count * pdf). [Colbert and Krivanek 2007, "GPU-Based Importance Sampling"]
///
float probe_source_lod(float pdf, uint count, float source_extent)
{
    float sample_solid_angle = 1.0 / (float(count) * max(pdf, 1e-6));
    float texel_solid_angle = 4.0 * PI / (source_extent * source_extent);
    return max(0.5 * log2(sample_solid_angle / texel_solid_angle) + 1.0, 0.0);
}

} /* ~Namespace Jafg */
