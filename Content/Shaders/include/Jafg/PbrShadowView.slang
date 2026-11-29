// Copyright mzoesch. All rights reserved.

///
/// The views of the shadow atlas, without any resource bindings. Read by the scene that samples the shadows and by the
/// shadow pass that renders all views at once.
///

#pragma once

#include "Jafg.slang"

namespace Jafg
{

///
/// How a tile of the shadow atlas was rendered. A light references a contiguous range of these:
/// directional: One per cascade, from the closest (sharpest) to the farthest.
/// spot:        Exactly one.
/// point:       Six cube faces along +right, -right, +up, -up, +direction, -direction of the light,
///              with up = cross(right, direction).
/// rect:        The first five cube faces of a point light. Nothing is emitted towards -direction.
/// @see Engine/include/Rhi/Shadow.h
///
[[CxxName("Jafg::SSBO::PbrShadowView")]]
struct PbrShadowView
{
    /// World space to clip space of the tile.
    float4x4 view_proj;
    /// xy: Offset and zw: Size of the tile inside the atlas, in uv space.
    float4 atlas_rect;
    /// Bindless index of the shadow atlas.
    uint atlas_texture;
    /// One over the extent of the atlas in texels.
    float atlas_texel_size;
    /// World space normal offset: normal_bias + normal_bias_per_meter * (distance to the light).
    float normal_bias;
    float normal_bias_per_meter;
};

} /* ~Namespace Jafg */
