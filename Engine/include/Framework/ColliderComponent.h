// Copyright mzoesch. All rights reserved.

#pragma once

#include "Framework/SceneComponent.h"
#include "Framework/PhysicsBody.h"
#include "ColliderComponent.generated.h"

namespace Jafg
{

struct LStaticMesh;
class AStaticMeshComponent;

SERDE_DECLARE_TRIVIAL_ENUM(EColliderShape, u8,
    //# No shape and no body.
    None,
    //# The triangles of meshes. Precise for any mesh, also for hollow and concave ones; the most expensive shape.
    Triangles,
    //# One convex hull per mesh. Cheap and smooth, but fills hollow and concave meshes.
    Convex,
    //# A box. The cheapest shape together with spheres.
    Box,
    //# A sphere.
    Sphere,
    //# Pieces of different shapes (only for #AColliderComponent::GetShape).
    Compound
    )

//#
//# One shape that a collider is made of: Triangles or the convex hull of a mesh, a box or a sphere. Every shape is
//# where #Transform puts it, scaled by it (and by the world scale of the collider).
//#
struct LColliderPiece final
{
    //# Triangles, convex, box or sphere.
    EColliderShape Shape{ EColliderShape::Convex };
    //# Triangles and convex: The mesh.
    LStaticMesh* Mesh{};
    //# Relative to the collider. Boxes and spheres are centered on it.
    LWorldTrans Transform{ maths::identity<LWorldTrans> };
    //# Box: Half of its size along the axes of #Transform.
    LVec3F HalfExtent{};
    //# Sphere. The scale of #Transform must be uniform (the largest one is used).
    f32 Radius{};
};

//#
//# A precise collision shape that follows this component wherever it is in the hierarchy of its actor (e.g., the deck,
//# the seat or an animated ramp of a ship). Unlike an #ARigidComponent, it is not simulated: Its body is kinematic and
//# moved to the world transform of this component in every physics tick. So it pushes and carries characters and props
//# (with the right velocity, e.g., a closing ramp lifts whoever stands on it), but nothing pushes it.
//#
//# If the root of the actor is simulated (e.g., the hull of a ship), the collider moves to where the simulation will
//# have moved the root by the end of the step. So it does not lag behind fast bodies.
//#
//# The default layer is #EPhysicsLayer::Detail: Only characters and props collide with colliders, so the root of the
//# actor should be a #EPhysicsLayer::Hull. Ray traces hit colliders in the dynamic channel.
//#
//# The actor must physics tick (see #AActor::SetCanEverPhysicsTick), or the collider stays where it was made.
//#
DECLARE_JAFG_CLASS()
class ENGINE_API AColliderComponent : public ASceneComponent
{
    GENERATED_CLASS_BODY()

protected:

    DEFAULT_WORLD_CONSTRUCTORS_BODY(AColliderComponent)
    {
        this->bPhysicsTick = true;
    }

public:

    virtual void OnGarbage(EJxxRecordTearDownReason Reason) override;
    virtual void ParentPhysicsTick(f32 Dt, bool bFollowup) override;
    //# Colliders are never clicked in the editor. The meshes that they are made of are.
    NODISCARD virtual std::optional<LWorldReal> TraceNonPhysical(LWorldMagRay3 const& Ray) const override { return {}; }

    //# Before the shape is made.
    void SetPhysicsLayer(EPhysicsLayer InLayer);
    NODISCARD FORCEINLINE constexpr EPhysicsLayer GetPhysicsLayer() const noexcept { return this->Layer; }
    //# Before the shape is made. Static or kinematic. Static colliders never follow this component.
    void SetPhysicsMotion(EPhysicsMotion InMotion);
    NODISCARD FORCEINLINE constexpr EPhysicsMotion GetPhysicsMotion() const noexcept { return this->Motion; }

    //#
    //# (Re)makes the body from pieces of any shape. Several pieces are compounded; the triangles of all triangle
    //# pieces go into one mesh. The world scale of this component is baked into the shape and must be uniform.
    //# Triangle pieces need the triangles of their meshes on the host (#EStaticMeshStateBits::Triangles; loaded from
    //# the file again otherwise), convex pieces their convex hulls (#EStaticMeshStateBits::Convex; built otherwise).
    //# @param ConvexRadius Of convex hulls and boxes. Rounds their edges, so that they slide well.
    //#
    void MakeShape(std::span<LColliderPiece const> Pieces, f32 ConvexRadius = Physx::DefaultConvexRadius);
    //# The mesh of a component, where it is relative to this collider.
    void MakeTriangles(AStaticMeshComponent& Mesh);
    void MakeConvex(AStaticMeshComponent& Mesh, f32 ConvexRadius = Physx::DefaultConvexRadius);
    //# Removes the body.
    void ClearShape();

    NODISCARD FORCEINLINE constexpr EColliderShape GetShape() const noexcept { return this->Shape; }
    NODISCARD FORCEINLINE constexpr bool HasBody() const noexcept { return this->Body.IsValid(); }
    NODISCARD FORCEINLINE constexpr LPhysicsBody GetBody() const noexcept { return this->Body; }

    //# The world transform that the body is moved to in the next physics tick of #Dt seconds.
    NODISCARD LWorldTrans ComputeTargetTransform(f32 Dt) const;

    //#
    //# Moves within one physics tick that are longer than this are teleports instead (e.g., when the actor was moved
    //# by hand). Teleports do not push or carry anything. In meters.
    //#
    CLASS_FIELD(EditorEditable)
    f32 TeleportDistance{ 5.0f };

private:

    void SetBody(LPhysicsBody NewBody, EColliderShape NewShape) noexcept;

    CLASS_FIELD(EditorVisible)
    EPhysicsLayer Layer{ EPhysicsLayer::Detail };
    CLASS_FIELD(EditorVisible)
    EPhysicsMotion Motion{ EPhysicsMotion::Kinematic };
    CLASS_FIELD(EditorVisible)
    EColliderShape Shape{ EColliderShape::None };

    LPhysicsBody Body;
};

} /* ~Namespace Jafg */
