// Copyright mzoesch. All rights reserved.

#pragma once

#include "Rhi/MeshScene.h"
#include "Rhi/Material.h"
#include "Rhi/PhysicalRendering.h"
#include "Framework/PhysicsCore.h"
#include "Framework/PhysicsBody.h"
#include "Framework/ColliderComponent.h"

namespace Jafg
{

class LWorld;
class AActor;
class ASceneComponent;
class ARigidComponent;
class AStaticMeshComponent;
class AColliderComponent;

//#
//# Nodes whose names start with one of these are collision, modeled by hand (e.g., in Blender "JBX_Floor",
//# "JBX_Floor.001"). They are never rendered. Each one becomes a piece of the collider of its parent node, so it moves
//# with that node (e.g., with an animated ramp). Collision nodes at the root belong to the parent of the projection.
//# Their children are ignored.
//#
//# Boxes and spheres are read from the mesh of the node: A box from its corners, a sphere from its vertices (all as
//# far from the center), wherever and however the node and the mesh are rotated or scaled. A mesh that is no box or
//# sphere is an error, and its convex hull is used instead.
//#
//# A box. Exactly the eight corners, no bevels or loop cuts.
inline constexpr LStringView MeshSceneBoxPrefix{ "JBX_" };
//# A sphere. Any sphere mesh (UV or ico, not fewer faces than an icosahedron). Its vertices lie on the sphere.
inline constexpr LStringView MeshSceneSpherePrefix{ "JSP_" };
//#
//# The convex hull of the mesh. Anything else that is convex (wedges, slanted slabs). Meshes that are not convex (or
//# several pieces in one object) are filled up by their hull and logged.
//#
inline constexpr LStringView MeshSceneConvexPrefix{ "JCX_" };
//#
//# The triangles of the mesh. For simplified meshes that are not convex, e.g., a low-poly skin of a hull that
//# characters walk around and into. Only as cheap as the mesh is simple.
//#
inline constexpr LStringView MeshSceneTrianglesPrefix{ "JTR_" };

//# The shape that a node is the collision of by its name. #EColliderShape::None: The node is no collision.
NODISCARD constexpr EColliderShape GetMeshSceneCollisionShape(LStringView NodeName) noexcept
{
    if (NodeName.starts_with(MeshSceneBoxPrefix))
    {
        return EColliderShape::Box;
    }
    if (NodeName.starts_with(MeshSceneSpherePrefix))
    {
        return EColliderShape::Sphere;
    }
    if (NodeName.starts_with(MeshSceneConvexPrefix))
    {
        return EColliderShape::Convex;
    }
    if (NodeName.starts_with(MeshSceneTrianglesPrefix))
    {
        return EColliderShape::Triangles;
    }
    return EColliderShape::None;
}

//# What a collision mesh is brought to, whatever the other meshes of a scene are (never to the device).
inline constexpr EStaticMeshState MeshSceneCollisionState{ EStaticMeshStateBits::Convex | EStaticMeshStateBits::Triangles };

//# @see #LMeshSceneProjectionInfo::Collision
struct LMeshSceneCollisionInfo final
{
    EPhysicsLayer Layer{ EPhysicsLayer::Detail };
    EPhysicsMotion Motion{ EPhysicsMotion::Kinematic };
    //#
    //# The shape of nodes with a mesh but without collision nodes of their own: #EColliderShape::Triangles,
    //# #EColliderShape::Convex or #EColliderShape::None (they do not collide). The triangles are precise, but
    //# expensive for detailed meshes; modeled collision is better.
    //#
    EColliderShape Fallback{ EColliderShape::Triangles };
};

//#
//# The pbr material that the primitives of a scene are drawn with when they name none that exists and the projection
//# has no override (@see #LMeshSceneProjectionInfo::OverridePbrMaterialInstance). Of the namespace of the file of the
//# mesh; e.g., Plugins/Jgc/Content/Materials/Default.pbr.json for the scenes of Jgc.
//#
inline constexpr LStringView MeshSceneDefaultMaterial{ "Materials/Default" };

struct LMeshSceneProjectionInfo final
{
    //#
    //# Every primitive is drawn with the pbr material that it names (@see LStaticMesh::GetPrimitiveMaterialNames; in
    //# Blender the material of its slot, e.g., "Materials/Window"), looked up in the namespace of the file of its mesh.
    //# Primitives that name none, or one that does not exist (logged), are drawn with the material of their static
    //# mesh component: this one if set, else #OverrideMaterialInstance, else #MeshSceneDefaultMaterial.
    //#
    LPbrMaterialInstanceRef OverridePbrMaterialInstance;
    //# Used if #OverridePbrMaterialInstance is not set.
    LMaterialInstanceRef OverrideMaterialInstance;
    //#
    //# Called for every component that is created for a node. Right after its name, transform, mesh and
    //# materials were set; before its children are projected. Use it to change the materials, etc.
    //# Static mesh components for nodes with a mesh, plain scene components for nodes without one.
    //#
    TFunction<void(ASceneComponent& Comp, LMeshSceneNode const& Node)> OnNodeProjected;
    //#
    //# Whether to make colliders (see #AColliderComponent) for the nodes: One below the component of each node that
    //# has collision nodes (see #GetMeshSceneCollisionShape) or, failing that, a mesh. Empty: No colliders.
    //# Collision nodes are never projected either way.
    //#
    std::optional<LMeshSceneCollisionInfo> Collision;
};

//# The components that a projection created.
struct LMeshSceneProjection final
{
    struct LNode final
    {
        u32 NodeIdx;
        LString Name;
        ASceneComponent* Component;
    };

    //# One per root node of the scene. In order.
    TArray<ASceneComponent*> Roots;
    //# One per projected node, depth-first in scene order.
    TArray<LNode> Nodes;
    //# The colliders that were made. @see #LMeshSceneProjectionInfo::Collision
    TArray<AColliderComponent*> Colliders;

    //# Null if no node with this name was projected.
    NODISCARD ASceneComponent* FindByName(LStringView Name) const noexcept
    {
        auto const It{algo::find(this->Nodes, Name, &LNode::Name)};
        return It == this->Nodes.end() ? nullptr : It->Component;
    }
    //# Null if the node was not projected.
    NODISCARD ASceneComponent* FindByNodeIdx(u32 NodeIdx) const noexcept
    {
        auto const It{algo::find(this->Nodes, NodeIdx, &LNode::NodeIdx)};
        return It == this->Nodes.end() ? nullptr : It->Component;
    }
    //# Every static mesh component that was created.
    NODISCARD ENGINE_API TArray<AStaticMeshComponent*> GetStaticMeshComponents() const noexcept;
};

//#
//# Projects a scene into an existing actor below the given component. Every node becomes a component with the
//# local transform of the node: Nodes with a mesh become static mesh components, nodes without one plain scene
//# components (to keep the transforms of their children). The hierarchy of the scene is kept. Collision nodes are
//# not projected; they become colliders if asked for (see #LMeshSceneProjectionInfo::Collision).
//#
//# Works for living actors as well as inside the callback of a deferred spawn.
//#
//# @param Parent Must be attached to the actor. E.g., its root.
//#
ENGINE_API LMeshSceneProjection ProjectMeshScene(LMeshScene const& Scene, ASceneComponent& Parent, LMeshSceneProjectionInfo const& Info = {});

struct LMeshSceneRigidInfo final
{
    EPhysicsMotion Motion{ EPhysicsMotion::Static };
    EPhysicsLayer Layer{ EPhysicsLayer::Static };
    //# Whether to make one convex hull around all projected meshes. The meshes should be loaded with #EStaticMeshStateBits::Convex.
    bool bMakeConvex{ true };
    f32 ConvexRadius{ Physx::DefaultConvexRadius };
    //# Empty: The body is not added to the simulation. Requires #bMakeConvex.
    std::optional<ESimulationAddingBehavior> AddToSimulation{ ESimulationAddingBehavior::Preserve };
};

//#
//# Spawns a new actor into the world and projects the scene below its root. @see #ProjectMeshScene
//#
//# @param Rigid Set: The root is a rigid component (rigid components can only be roots). Empty: A plain scene
//#              component.
//# @param OutProjection Optional. The created components.
//#
ENGINE_API AActor& SpawnMeshScene(
      LMeshScene const& Scene
    , LWorld& World
    , LWorldTrans const& Transform
    , std::optional<LMeshSceneRigidInfo> const& Rigid = LMeshSceneRigidInfo{}
    , LMeshSceneProjectionInfo const& Info = {}
    , LMeshSceneProjection* OutProjection = nullptr
    );

} /* ~Namespace Jafg */
