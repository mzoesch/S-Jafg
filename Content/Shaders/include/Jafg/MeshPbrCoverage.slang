// Copyright mzoesch. All rights reserved.

///
/// The coverage of the pbr material that a mesh is drawn with otherwise, for passes that draw every mesh with the same
/// material (e.g., alpha masks in the shadows). Declares the bindless resources and the pbr materials. The push
/// constants are up to the including shader. @see Jafg/MeshPbr.slang
///

#pragma once

#include "Jafg.slang"
#include "Jafg/PbrMaterial.slang"
#include "Jafg/StaticMeshVertex.slang"

[[vk::binding(0, 0),Shared("Jafg::UBO::Bindless")]] SamplerState[] samplers;
[[vk::binding(1, 0),Shared("Jafg::UBO::Bindless")]] Texture2D[] bindless_textures;

[[vk::binding(0, 1),Shared("Jafg::SSBO::PbrMaterials")]] StructuredBuffer<Jafg::PbrMaterial> materials;

namespace Jafg
{

///
/// The coverage of the pbr material at the uv of the mesh. False if alpha masked away. One for meshes without a pbr
/// material (material_index is INVALID_INDEX). Has to be called in uniform control flow.
///
bool mesh_pbr_coverage_of(uint material_index, float2 uv, out float coverage, out PbrMaterial material)
{
    coverage = 1.0;
    material = (PbrMaterial)0;
    if (material_index == INVALID_INDEX)
    {
        return true;
    }

    material = materials[material_index];
    // The material is uniform for the whole draw call.
    float alpha = 1.0;
    uint alpha_texture = pbr_material_alpha_texture(material);
    if (pbr_material_uses_alpha(material) && alpha_texture != INVALID_INDEX)
    {
        alpha = bindless_textures[NonUniformResourceIndex(alpha_texture)]
            .Sample(samplers[NonUniformResourceIndex(material.sampler)], pbr_material_uv(material, uv)).a;
    }
    return pbr_material_coverage(material, alpha, coverage);
}

} /* ~Namespace Jafg */
