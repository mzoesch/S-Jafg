// Copyright mzoesch. All rights reserved.

///
/// For passes that draw every mesh with the same material, but still respect the coverage of the pbr material that the
/// mesh is drawn with otherwise (e.g., alpha masks in the shadows). @see Jafg::PC::MeshPbr
///

#pragma once

#include "Jafg.slang"
#include "Jafg/MeshPbrCoverage.slang"

[[CxxName("Jafg::PC::MeshPbr")]]
struct MeshPbr
{
    float4x4 model;
    float4x4 view;
    float4x4 proj;
    /// The pbr material the mesh is drawn with otherwise or INVALID_INDEX.
    uint material;
    uint _pad0;
    uint _pad1;
    uint _pad2;
};

[[vk::push_constant]] MeshPbr mesh;

namespace Jafg
{

///
/// The coverage of the pbr material of the mesh at the uv of the mesh. False if alpha masked away. One for meshes
/// without a pbr material. Has to be called in uniform control flow.
///
bool mesh_pbr_coverage(float2 uv, out float coverage, out PbrMaterial material)
{
    return mesh_pbr_coverage_of(mesh.material, uv, coverage, material);
}

} /* ~Namespace Jafg */
