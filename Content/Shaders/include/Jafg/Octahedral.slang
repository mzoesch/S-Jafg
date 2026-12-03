// Copyright mzoesch. All rights reserved.

///
/// Octahedral maps: Every direction on one square texture, so that a whole environment fits into the bindless array of
/// 2D textures. [Cigolle et al. 2014, "A Survey of Efficient Representations for Independent Unit Vectors"]
///

#pragma once

namespace Jafg
{

/// Where a direction (need not be normalized) is on an octahedral map, in [0,1].
float2 octahedral_encode(float3 direction)
{
    float3 n = direction / max(abs(direction.x) + abs(direction.y) + abs(direction.z), 1e-8);
    float2 p = n.xy;
    if (n.z < 0.0)
    {
        p = (1.0 - abs(n.yx)) * select(n.xy >= 0.0, float2(1.0, 1.0), float2(-1.0, -1.0));
    }
    return p * 0.5 + 0.5;
}

/// The direction (normalized) at a place of an octahedral map in [0,1].
float3 octahedral_decode(float2 uv)
{
    float2 f = uv * 2.0 - 1.0;
    float3 n = float3(f, 1.0 - abs(f.x) - abs(f.y));
    float t = saturate(-n.z);
    n.xy += select(n.xy >= 0.0, float2(-t, -t), float2(t, t));
    return normalize(n);
}

} /* ~Namespace Jafg */
