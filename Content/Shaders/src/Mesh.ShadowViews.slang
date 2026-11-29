// Copyright mzoesch. All rights reserved.

///
/// Shadow pass into many views of the shadow atlas at once: Like Mesh.Shadow, but every instance of a draw is one view
/// (see the PbrShadowView of the instance index) and goes into its own viewport, its tile of the atlas. A mesh is drawn
/// once, instanced over the contiguous range of views that it is in. @see LWorld::DrawInfo::LMultiView
///
/// Requires viewport arrays (multiViewport and shaderOutputViewportIndex). @see LFrontendVk::Vk_SupportsViewportArrays
///

#include "Jafg.slang"
#include "Jafg/MeshPbrCoverage.slang"
#include "Jafg/PbrShadowView.slang"

[[CxxName("Jafg::PC::MeshPbrViews")]]
struct MeshPbrViews
{
    float4x4 model;
    /// The pbr material the mesh is drawn with otherwise or INVALID_INDEX.
    uint material;
    /// The view that the first viewport of the draw is bound for. The viewport of a view is its index minus this one.
    uint viewport_base;
    uint _pad0;
    uint _pad1;
};

[[vk::push_constant]] MeshPbrViews mesh;

/// Only the views are read. The lights are bound at the same set.
[[vk::binding(1, 2),Shared("Jafg::SSBO::PbrLights")]] StructuredBuffer<Jafg::PbrShadowView> shadow_views;

struct FRInput
{
    float4 pos: SV_POSITION;
    float2 uv: TEXCOORD0;
};

struct VSOutput
{
    FRInput fragment;
    uint viewport: SV_ViewportArrayIndex;
};

[[shader("vertex")]]
VSOutput vertMain(Jafg::StaticMeshVertex input, uint view: SV_VulkanInstanceID)
{
    VSOutput result;
    result.fragment.pos = mul(shadow_views[view].view_proj, mul(mesh.model, float4(input.pos, 1.0)));
    result.fragment.uv = input.uv;
    result.viewport = view - mesh.viewport_base;
    return result;
}

[[shader("fragment")]]
void fragMain(FRInput input)
{
    float coverage;
    Jafg::PbrMaterial material;
    if (!Jafg::mesh_pbr_coverage_of(mesh.material, input.uv, coverage, material))
    {
        discard;
    }
    if (mesh.material != INVALID_INDEX)
    {
        float blocked = Jafg::pbr_material_shadow_coverage(material, coverage);
        if (blocked < 1.0 && Jafg::interleaved_gradient_noise(input.pos.xy) >= blocked)
        {
            discard;
        }
    }
}
