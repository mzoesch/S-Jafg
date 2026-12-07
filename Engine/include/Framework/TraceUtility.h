// Copyright mzoesch. All rights reserved.

#pragma once

namespace Jafg
{

class AActor;
class AActorComponent;

struct LHitResult final
{
    //# Hit actor.
    AActor& Actor;
    //# Hit component. The one that owns the hit body (e.g., a #ARigidComponent or an #AColliderComponent).
    AActorComponent& Component;
    //# Hit location in world space.
    LWorldVec3 GlobalWorldLocation;
    //# Optional hit surface normal.
    std::optional<LWorldVec3> SurfaceNormal;
};

//#
//# What a trace hits (see #LWorld::LineTraceByChannel). The layers of bodies map to channels:
//#  - #EPhysicsLayer::Static: Static.
//#  - #EPhysicsLayer::Dynamic, #EPhysicsLayer::Detail and #EPhysicsLayer::Prop: Dynamic.
//#  - #EPhysicsLayer::Character (bodies of characters): Pawn.
//#  - #EPhysicsLayer::Hull: Hull. A hull only stands in for the details of its body. E.g., a trace for what the
//#    player looks at should hit the seat inside a ship, not the convex hull around it.
//#
enum struct ECollisionChannelBits
{
    Invalid  = 0x0 << 0,
    Static   = 0x1 << 1,
    Dynamic  = 0x1 << 2,
    //# Bodies of characters (see #ACharacterMovementComponent).
    Pawn     = 0x1 << 3,
    //# The coarse hulls of bodies that have details (see #EPhysicsLayer::Hull).
    Hull     = 0x1 << 4,
};
ENUM_STRUCT_FLAGS(ECollisionChannelBits, ECollisionChannels)

struct LCollisionQueryParams final
{
    //# Only report the closest hit.
    bool bSingleHit:1{};
    //# Sort all hits by their distance to the beginning of the trace. Closest first unless #bSortDescending.
    bool bSortByDistance:1{};
    bool bSortDescending:1{};
    //# Bodies of these actors are never hit (e.g., the actor that traces).
    TArray<AActor const*> IgnoredActors;
};

} /* ~Namespace Jafg */
