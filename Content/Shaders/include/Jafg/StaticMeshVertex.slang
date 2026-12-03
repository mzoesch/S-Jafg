// Copyright mzoesch. All rights reserved.

#include "Jafg.slang"

namespace Jafg
{

[[CxxName("Jafg::LStaticMesh::Vertex")]]
struct StaticMeshVertex
{
    float3 pos: POSITION;
    float3 normal: NORMAL;
    float2 uv: TEXCOORD0;
    float4 tangent: TANGENT;
    /// How much the surface bends around the vertex, in 1 / mesh units. @see LStaticMesh::Vertex::Curvature
    float curvature: CURVATURE;
};

///
/// The curvature of a vertex in the world (1 / m). The model matrix scales the areas in the tangent plane by the
/// length of the normal through its cofactor matrix. The surface bends less by the square root of that.
///
float static_mesh_world_curvature(float3x3 model, float3 normal, float curvature)
{
    float3 cofactor_normal = float3(
        dot(cross(model[1], model[2]), normal),
        dot(cross(model[2], model[0]), normal),
        dot(cross(model[0], model[1]), normal));
    float area_scale = length(cofactor_normal);
    return area_scale > 1e-12 ? curvature * rsqrt(area_scale) : curvature;
}

} /* ~Namespace Jafg */
