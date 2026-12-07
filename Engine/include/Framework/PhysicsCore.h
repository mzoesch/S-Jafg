// Copyright mzoesch. All rights reserved.

#pragma once

namespace Jafg
{

namespace Detail
{

struct LPhysicsSubsystem;

} /* ~Namespace Detail */

SERDE_DECLARE_TRIVIAL_ENUM(EPhysicsMotion, u8,
    //# Non-movable.
    Static,
    //# Movable using velocities only, does not respond to forces.
    Kinematic,
    //# Responds to forces as a normal physics object.
    Dynamic
    )

SERDE_DECLARE_TRIVIAL_ENUM(EPhysicsMotionQuality, u8,
    //# Update the body in discrete steps. Body will tunnel through thin objects if its velocity is high enough.
    //# This is the cheapest way of simulating a body.
    Discrete,

    //# Update the body using linear casting. When stepping the body, its collision shape is cast from
    //# start to destination using the starting rotation. The body will not be able to tunnel through thin
    //# objects at high velocity, but tunneling is still possible if the body is long and thin and has high
    //# angular velocity. Time is stolen from the object (which means it will move up to the first collision
    //# and will not bounce off the surface until the next integration step). This will make the body appear
    //# to go slower when it collides with high velocity. In order to not get stuck, the body is always
    //# allowed to move by a fraction of it's inner radius, which may eventually lead it to pass through geometry.
    //#
    //# Note that if you're using a collision listener, you can receive contact added/persisted notifications of contacts
    //# that may in the end not happen. This happens between bodies that are using casting: If bodies A and B collide at t1
    //# and B and C collide at t2 where t2 < t1 and A and C don't collide. In this case you may receive an incorrect contact
    //# point added callback between A and B (which will be removed the next frame).
    LinearCast
    )

#ifndef JAFG_PHYSICS_LAYER_BITS
    #error "JAFG_PHYSICS_LAYER_BITS is not defined."
#elif JAFG_PHYSICS_LAYER_BITS == 16
    typedef u16 PhysicsLayerValueType;
#elif JAFG_PHYSICS_LAYER_BITS == 32
    typedef u32 PhysicsLayerValueType;
#else /* JAFG_PHYSICS_LAYER_BITS != 16 && JAFG_PHYSICS_LAYER_BITS != 32 */
    #error "JAFG_PHYSICS_LAYER_BITS is invalid."
#endif /* JAFG_PHYSICS_LAYER_BITS != 16 && JAFG_PHYSICS_LAYER_BITS != 32 */
//#
//# Determines which other bodies a body collides with (see #ShouldPhysicsLayersCollide).
//#
//# Large moving bodies with an inside (e.g., ships) collide twice: Their coarse #Hull (a convex hull) is simulated
//# against everything large, while their precise #Detail colliders (decks, walls, ramps; see #AColliderComponent)
//# follow the hull and are only seen by characters and props. So characters can walk into a ship, while asteroids
//# still bounce off its hull. Large bodies without an inside are just #Dynamic.
//#
//#                Static  Dynamic  Hull  Detail  Character  Prop
//#     Static       -       x       x      -        x        x
//#     Dynamic      x       x       x      -        x        x
//#     Hull         x       x       x      -        -        -
//#     Detail       -       -       -      -        x        x
//#     Character    x       x       -      x        -        x
//#     Prop         x       x       -      x        x        x
//#
SERDE_DECLARE_TRIVIAL_ENUM(EPhysicsLayer, PhysicsLayerValueType,
    //# Bodies that do not move (e.g., the ground, stations).
    Static,
    //# Moving bodies that collide with everything (e.g., asteroids, crates).
    Dynamic,
    //# The coarse shape of a large moving body that has #Detail colliders (e.g., the convex hull of a ship).
    Hull,
    //# Precise shapes that follow a body or a part of it (e.g., the decks and ramps of a ship). Usually kinematic.
    Detail,
    //# Characters: The queries of virtual characters and their inner bodies.
    Character,
    //# Small moving bodies that are carried around (e.g., a dropped gun). They collide with details, not hulls.
    Prop,
    Count
    )

//# The trees of the broad phase. Every layer lives in one (see #GetPhysicsBroadPhaseOf).
SERDE_DECLARE_TRIVIAL_ENUM(EPhysicsBroadPhase, u8,
    //# #EPhysicsLayer::Static.
    Static,
    //# #EPhysicsLayer::Dynamic, #EPhysicsLayer::Hull, #EPhysicsLayer::Character and #EPhysicsLayer::Prop.
    Dynamic,
    //# #EPhysicsLayer::Detail. Only characters and props look into this tree.
    Detail,
    Count
    )

namespace Detail
{

NODISCARD constexpr u32 PhysicsLayerBit(EPhysicsLayer Layer) noexcept { return 1u << std::to_underlying(Layer); }

//# The layers that a layer collides with, as bits of #PhysicsLayerBit.
NODISCARD constexpr u32 GetPhysicsLayerCollisionMask(EPhysicsLayer Layer) noexcept
{
    constexpr u32 Static{PhysicsLayerBit(EPhysicsLayer::Static)};
    constexpr u32 Dynamic{PhysicsLayerBit(EPhysicsLayer::Dynamic)};
    constexpr u32 Hull{PhysicsLayerBit(EPhysicsLayer::Hull)};
    constexpr u32 Details{PhysicsLayerBit(EPhysicsLayer::Detail)};
    constexpr u32 Character{PhysicsLayerBit(EPhysicsLayer::Character)};
    constexpr u32 Prop{PhysicsLayerBit(EPhysicsLayer::Prop)};
    switch (Layer)
    {
    case EPhysicsLayer::Static:    return Dynamic | Hull | Character | Prop;
    case EPhysicsLayer::Dynamic:   return Static | Dynamic | Hull | Character | Prop;
    case EPhysicsLayer::Hull:      return Static | Dynamic | Hull;
    case EPhysicsLayer::Detail:    return Character | Prop;
    /* Characters collide with each other through their virtual characters, not through bodies. */
    case EPhysicsLayer::Character: return Static | Dynamic | Details | Prop;
    case EPhysicsLayer::Prop:      return Static | Dynamic | Details | Character | Prop;
    default:                       return 0u;
    }
}

} /* ~Namespace Detail */

//# Whether bodies of these layers collide with each other. Symmetric. @see #EPhysicsLayer
NODISCARD constexpr bool ShouldPhysicsLayersCollide(EPhysicsLayer A, EPhysicsLayer B) noexcept
{
    return !!(Detail::GetPhysicsLayerCollisionMask(A) & Detail::PhysicsLayerBit(B));
}

//# The broad phase tree that bodies of a layer live in.
NODISCARD constexpr EPhysicsBroadPhase GetPhysicsBroadPhaseOf(EPhysicsLayer Layer) noexcept
{
    switch (Layer)
    {
    case EPhysicsLayer::Static: return EPhysicsBroadPhase::Static;
    case EPhysicsLayer::Detail: return EPhysicsBroadPhase::Detail;
    default:                    return EPhysicsBroadPhase::Dynamic;
    }
}

//# Whether bodies of a layer may collide with any body in a broad phase tree.
NODISCARD constexpr bool ShouldPhysicsLayerCollideWithBroadPhase(EPhysicsLayer Layer, EPhysicsBroadPhase BroadPhase) noexcept
{
    for (auto Other{std::to_underlying(EPhysicsLayer::Static)}; Other < std::to_underlying(EPhysicsLayer::Count); ++Other)
    {
        if (GetPhysicsBroadPhaseOf(static_cast<EPhysicsLayer>(Other)) == BroadPhase && ShouldPhysicsLayersCollide(Layer, static_cast<EPhysicsLayer>(Other)))
        {
            return true;
        }
    }
    return false;
}

namespace Detail
{

//# Compile-time checks of the matrix above.
consteval bool _check_PhysicsLayerMatrix() noexcept
{
    for (auto A{std::to_underlying(EPhysicsLayer::Static)}; A < std::to_underlying(EPhysicsLayer::Count); ++A)
    {
        for (auto B{std::to_underlying(EPhysicsLayer::Static)}; B < std::to_underlying(EPhysicsLayer::Count); ++B)
        {
            if (ShouldPhysicsLayersCollide(static_cast<EPhysicsLayer>(A), static_cast<EPhysicsLayer>(B))
                != ShouldPhysicsLayersCollide(static_cast<EPhysicsLayer>(B), static_cast<EPhysicsLayer>(A)))
            {
                return false;
            }
        }
    }
    return true;
}
static_assert(_check_PhysicsLayerMatrix(), "The physics layer matrix must be symmetric.");
static_assert(!ShouldPhysicsLayersCollide(EPhysicsLayer::Hull, EPhysicsLayer::Character));
static_assert(!ShouldPhysicsLayersCollide(EPhysicsLayer::Detail, EPhysicsLayer::Dynamic));
static_assert(ShouldPhysicsLayerCollideWithBroadPhase(EPhysicsLayer::Character, EPhysicsBroadPhase::Detail));
static_assert(!ShouldPhysicsLayerCollideWithBroadPhase(EPhysicsLayer::Dynamic, EPhysicsBroadPhase::Detail));
static_assert(!ShouldPhysicsLayerCollideWithBroadPhase(EPhysicsLayer::Static, EPhysicsBroadPhase::Static));

} /* ~Namespace Detail */

namespace Physx
{

//# Objects closes than this distance are considered to be colliding.
inline constexpr f32 DefaultCollisionTolerance{ maths::not_so_small_number_f };
//#
//# A factor that determines the accuracy of the penetration depth calculation. If the change of the
//# squared distance is less than tolerance*current_penetration_depth^2 the algorithm will terminate.
//# Stop when there's less than 1% change
//#
inline constexpr f32 DefaultPenetrationTolerance{ maths::not_so_small_number_f };
//# How much padding to add around objects
constexpr float DefaultConvexRadius{ 0.05f };

#if !JAFG_IN_SHIPPING
enum struct ESoftBodyConstraintColor
{
    //# Draw different types of constraints in different colors.
    ConstraintType,
    //# Draw constraints in the same group in the same color, non-parallel group will be red.
    ConstraintGroup,
    //# Draw constraints in the same group in the same color, non-parallel group will be red, and order within each group will be indicated with gradient.
    ConstraintOrder,
};
SERDE_ENUM(ESoftBodyConstraintColor, ConstraintType, ConstraintGroup, ConstraintOrder)

enum struct EShapeColor
{
    //# Random color per instance.
    Instance,
    //# Convex = green, scaled = yellow, compound = orange, mesh = red.
    ShapeType,
    //# Static = grey, keyframed = green, dynamic = random color per instance.
    MotionType,
    //# Static = grey, keyframed = green, dynamic = yellow, sleeping = red.
    Sleep,
    //# Static = grey, active = random color per island, sleeping = light grey.
    Island,
    //# Color as defined by the PhysicsMaterial of the shape.
    Material,
};
SERDE_ENUM(EShapeColor, Instance, ShapeType, MotionType, Sleep, Island, Material)
#endif /* !JAFG_IN_SHIPPING */

} /* ~Namespace Physx */

} /* ~Namespace Jafg */

JAFG_PREF_OF(Jafg::Physx::ESoftBodyConstraintColor)
JAFG_PREF_OF(Jafg::Physx::EShapeColor)
