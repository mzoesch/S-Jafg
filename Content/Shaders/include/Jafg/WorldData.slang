// Copyright mzoesch. All rights reserved.

#include "Jafg.slang"

namespace Jafg
{

#if JAFG_WITH_EDITOR
    static const uint WORLD_FLAG_SHOW_DIRECTIONAL_LIGHTS = 0x1 <<  0;
    static const uint WORLD_FLAG_SHOW_POINT_LIGHTS       = 0x1 <<  1;
    static const uint WORLD_FLAG_SHOW_SPOT_LIGHTS        = 0x1 <<  2;
    static const uint WORLD_FLAG_SHOW_RECT_LIGHTS        = 0x1 <<  3;
    static const uint WORLD_FLAG_SHOW_IBL                = 0x1 <<  4;
    static const uint WORLD_FLAG_SHOW_ALBEDO             = 0x1 <<  5;
    static const uint WORLD_FLAG_SHOW_NORMAL             = 0x1 <<  6;
    static const uint WORLD_FLAG_SHOW_OCCLUSION          = 0x1 <<  7;
    static const uint WORLD_FLAG_SHOW_ROUGHNESS          = 0x1 <<  8;
    static const uint WORLD_FLAG_SHOW_METALLIC           = 0x1 <<  9;
    static const uint WORLD_FLAG_SHOW_EMISSIVE           = 0x1 << 10;
    static const uint WORLD_FLAG_SHOW_SSAO               = 0x1 << 11;
    static const uint WORLD_FLAG_SHOW_SHADOWS            = 0x1 << 12;
    /// Not set by default. @see Hair.slang
    static const uint WORLD_FLAG_DEBUG_HAIR_OCCLUSION    = 0x1 << 13;
    static const uint WORLD_FLAG_DEBUG_HAIR_RANDOM       = 0x1 << 14;
    static const uint WORLD_FLAG_DEBUG_HAIR_INTERCEPT    = 0x1 << 15;
    /// Not set by default. Surfaces show only what the reflection probe reflects at their roughness.
    static const uint WORLD_FLAG_DEBUG_REFLECTIONS       = 0x1 << 16;
#endif /* JAFG_WITH_EDITOR */

[[CxxName("Jafg::UBO::WorldData")]]
struct WorldData
{
    float4x4 view;
    float4x4 proj;

    /// rgb: The ambient light.
    /// a:   Exposure.
    float4 ambient;

    /// Gamma correction. We use sRGB only for now. So this is currently unused.
    float gamma;

    /// IBL parameters
    float    ibl_specular_max_lod;
    float    ibl_diffuse_intensity;
    float    ibl_specular_intensity;

    uint _pad0; // float ibl_rotation;
    /// Bindless index of the screen space ambient occlusion for this view or INVALID_INDEX.
    uint ssao_texture;

#if JAFG_WITH_EDITOR
    uint Flags;
#else /* JAFG_WITH_EDITOR */
    float _pad2;
#endif /* !JAFG_WITH_EDITOR */

    float cam_pos_x;
    float cam_pos_y;
    float cam_pos_z;

    float viewport_height;
    float vertical_fov;

    /// Bindless index of a copy of everything opaque that was drawn for this view, with blurred mips, or INVALID_INDEX.
    /// Translucent draws see it through themselves.
    uint scene_color_texture;
    ///
    /// Bindless index of the linear view space depth (m) of the closest back faces of the translucent draws that need
    /// the thickness of their volume, or INVALID_INDEX. Zero where there is no back face.
    ///
    uint scene_thickness_texture;
    /// Bindless indices of the octahedral maps of the reflection probe of this view, or INVALID_INDEX: The specular one
    /// (a mip per perceptual roughness, from 0 to 1) and the irradiance one. @see Jafg::LReflectionProbe
    uint reflection_texture;
    uint irradiance_texture;

    /// From how far (m) from the eye the reflection probe fades into the uniform ambient light, and from how far on only
    /// that is left. @see Jafg::LWorld::GetReflectionFadeStart
    float reflection_fade_start;
    float reflection_fade_end;
    /// Bindless index of how far the reflection probe sees in each direction (m), or INVALID_INDEX.
    uint reflection_distance_texture;
    float _pad5;
    /// Where the maps of the reflection probe were made from.
    float3 reflection_center;
    float _pad6;
};

} /* ~Namespace Jafg */
