// Copyright mzoesch. All rights reserved.

#pragma once

#include "Minimal.afx"

//#
//# Gravity volumes: Regions of a world with a gravity of their own (#AGravityComponent). Everything in here is plain
//# data and pure functions, so that it can be evaluated and tested without a world.
//#
//# A volume has a shape (where it is) and a field (what the gravity is in it). Both are in the space of the component
//# that owns it: They move, turn and scale with it. Strengths do not scale.
//#
#if PREPROCESSOR_EXCLUDE_FF
#endif /* PREPROCESSOR_EXCLUDE_FF */

namespace Jafg
{

//# Where a gravity volume is.
SERDE_DECLARE_TRIVIAL_ENUM(EGravityShape, u8,
    //#
    //# An axis aligned box around the origin of the component (#LGravityVolume::HalfExtent). Axis aligned in the
    //# space of the component, so it turns with the component in the world.
    //#
    Box,
    //# A sphere around the origin of the component (#LGravityVolume::Radius).
    Sphere,
    //# A convex hull (#LGravityVolume::Faces), e.g., around the points of a mesh (#LGravityVolume::SetConvex).
    Convex
    )

//# What the gravity of a volume is.
SERDE_DECLARE_TRIVIAL_ENUM(EGravityField, u8,
    //# The same everywhere: #LGravityVolume::Direction (e.g., the deck of a ship or a room on a station).
    Directional,
    //#
    //# Towards the origin of the component, like a planet or an asteroid. A negative strength pushes away from it
    //# (e.g., the inside of a hollow, spinning station).
    //#
    Spherical
    )

//# How the strength of a spherical field changes above its surface (#LGravityVolume::SurfaceRadius).
SERDE_DECLARE_TRIVIAL_ENUM(EGravityAltitudeFalloff, u8,
    //# The same strength at any altitude.
    Constant,
    //# Newtonian: It drops with the square of the distance to the center (a quarter at twice the surface radius).
    InverseSquare
    )

//# How the gravity fades out towards a face of a volume within its falloff.
SERDE_DECLARE_TRIVIAL_ENUM(EGravityFalloffCurve, u8,
    //# Proportional to the distance to the face.
    Linear,
    //# Smoothstep: Starts and ends gently, so that there is no kink at either end of the falloff.
    Smooth
    )

//# How a volume combines with the gravity of the volumes of lower priorities and with the gravity of the world.
SERDE_DECLARE_TRIVIAL_ENUM(EGravityBlend, u8,
    //#
    //# Replaces it. Where the falloff fades the volume out, it blends into what is below (e.g., the deck of a ship
    //# into the space around it). Volumes of the same priority that overlap are averaged by their weights.
    //#
    Override,
    //# Adds to it (e.g., a tractor beam or a gust).
    Additive
    )

//#
//# A face of a convex gravity volume: a plane and its outward normal. Inside is behind all faces.
//# In the space of the component.
//#
struct LGravityFace final
{
    //# Outward and normalized.
    LVec3F Normal{ maths::up_vector<LVec3F> };
    //# Of the plane from the origin along #Normal.
    f32 Distance{};
    //# How far from this face the gravity fades out towards it. Zero is a hard edge.
    f32 Falloff{};

    //# How far a point is behind this face. Negative in front of it (outside).
    NODISCARD FORCEINLINE constexpr f32 GetDepth(LVec3F const& Local) const noexcept
    {
        return this->Distance - maths::dot(this->Normal, Local);
    }
};

//#
//# A region with a gravity of its own. Plain data; owned by an #AGravityComponent in a world.
//#
//# Sizes and distances are in the space of the component (meters for a component without a scale), strengths in m/s^2.
//# The scale of the component should be uniform: The field turns with the component but is not stretched.
//#
//# Falloffs make the edges soft. Without falloffs the gravity jumps at the faces of the volume. Within the falloff of
//# a face the weight of the volume fades from one (at the falloff distance) to zero (at the face). Where the
//# falloffs of several faces overlap, the face that is closest relative to its falloff decides.
//#
struct LGravityVolume final
{
    //# ---------- Blending ----------

    //# Disabled volumes do nothing (e.g., the generator of a ship is turned off).
    bool bEnabled{ true };
    //# @see EGravityBlend
    EGravityBlend Blend{ EGravityBlend::Override };
    //# Higher priorities are applied after (on top of) lower ones (e.g., a room inside of a ship inside of the gravity of a planet).
    i32 Priority{ 0 };

    //# ---------- Shape ----------

    EGravityShape Shape{ EGravityShape::Box };
    //# Box: Half of its size along each axis.
    LVec3F HalfExtent{ 5.0f };
    //# Sphere.
    f32 Radius{ 5.0f };
    //# Convex: The faces of the hull. Set with #SetConvex or #SetConvexFaces, which keep #Corners and #Edges up to date.
    TArray<LGravityFace> Faces;
    //# Convex: The corners of the hull. For bounds and for drawing.
    TArray<LVec3F> Corners;
    //# Convex: The edges of the hull, as indices into #Corners. For drawing.
    TArray<std::pair<u32, u32>> Edges;

    //# ---------- Falloff at the faces ----------

    EGravityFalloffCurve FalloffCurve{ EGravityFalloffCurve::Smooth };
    //# Box: The falloffs at the faces at +X, +Y and +Z.
    LVec3F BoxFalloffPositive{ 0.0f };
    //# Box: The falloffs at the faces at -X, -Y and -Z.
    LVec3F BoxFalloffNegative{ 0.0f };
    //# Sphere: The falloff at its surface.
    f32 SphereFalloff{ 0.0f };

    //# ---------- Field ----------

    EGravityField Field{ EGravityField::Directional };
    //# At full weight. In m/s^2. Directional fields pull along #Direction, spherical ones towards the center.
    f32 Strength{ 9.81f };
    //# Directional: Where things fall. Normalized when evaluated; zero is weightless.
    LVec3F Direction{ maths::down_vector<LVec3F> };
    //#
    //# Spherical: The radius of the surface of the planet, where the strength is reached. Below it, the gravity
    //# drops linearly to zero at the center (as inside of a solid planet). Above it, see #AltitudeFalloff.
    //# Zero: The strength is the same everywhere (and zero exactly at the center).
    //#
    f32 SurfaceRadius{ 0.0f };
    //# Spherical: How the strength changes above #SurfaceRadius.
    EGravityAltitudeFalloff AltitudeFalloff{ EGravityAltitudeFalloff::Constant };

    //# ---------- Setup ----------

    void SetBox(LVec3F const& InHalfExtent) noexcept
    {
        this->Shape = EGravityShape::Box;
        this->HalfExtent = maths::abs(InHalfExtent);
    }
    void SetSphere(f32 InRadius) noexcept
    {
        this->Shape = EGravityShape::Sphere;
        this->Radius = maths::abs(InRadius);
    }
    //#
    //# A convex hull around points (e.g., the vertices of a mesh). Coplanar faces are merged.
    //# @param Falloff Of every face. @see #SetFalloffToward to change only some.
    //# @return Whether there is a hull. Fewer than four points or points in a plane span no volume.
    //#
    ENGINE_API bool SetConvex(std::span<LVec3F const> Points, f32 Falloff = 0.0f);
    //#
    //# A convex volume that is bounded by planes (e.g., a slab with a slanted end). Every plane bounds it; planes
    //# that cannot be reached are kept but do nothing. The corners are found by intersecting the planes, so keep
    //# them few (up to a few dozens).
    //# @return Whether the planes enclose a volume.
    //#
    ENGINE_API bool SetConvexFaces(std::span<LGravityFace const> InFaces);

    void SetDirectional(LVec3F const& InDirection, f32 InStrength = 9.81f) noexcept
    {
        this->Field = EGravityField::Directional;
        this->Direction = InDirection;
        this->Strength = InStrength;
    }
    void SetSpherical(f32 InStrength, f32 InSurfaceRadius = 0.0f, EGravityAltitudeFalloff InFalloff = EGravityAltitudeFalloff::Constant) noexcept
    {
        this->Field = EGravityField::Spherical;
        this->Strength = InStrength;
        this->SurfaceRadius = maths::max(InSurfaceRadius, 0.0f);
        this->AltitudeFalloff = InFalloff;
    }

    //# The falloff of every face of the current shape.
    ENGINE_API void SetFalloff(f32 Distance) noexcept;
    //#
    //# The falloff of the faces of the current shape (box or convex) whose outward normals are within #MaxAngle
    //# (radians) of #Towards. E.g., fade out the gravity of the deck of a ship towards its open ramp.
    //# @return How many faces were changed.
    //#
    ENGINE_API std::size_t SetFalloffToward(LVec3F const& Towards, f32 Distance, f32 MaxAngle = 0.1f) noexcept;

    //# ---------- Evaluation (in the space of the component) ----------

    //#
    //# How much of this volume is at a point: Zero outside (or disabled), one inside, and in between within the
    //# falloffs of the faces.
    //#
    NODISCARD ENGINE_API f32 ComputeWeight(LVec3F const& Local) const noexcept;
    //# The gravity of the field at a point, at full weight. Regardless of the shape.
    NODISCARD ENGINE_API LVec3F ComputeField(LVec3F const& Local) const noexcept;
    //# The distance from the origin to the farthest point of the shape.
    NODISCARD ENGINE_API f32 ComputeBoundingRadius() const noexcept;
};

//# What one volume contributes to the gravity at a point. @see Gravity::Blend
struct LGravityContribution final
{
    i32 Priority{};
    EGravityBlend Blend{ EGravityBlend::Override };
    //# In (0, 1]. @see LGravityVolume::ComputeWeight
    f32 Weight{};
    //# At full weight. @see LGravityVolume::ComputeField
    LVec3F Gravity{};
};

namespace Gravity
{

//# The weight within the falloff of a face at #Depth behind it. One without a falloff.
NODISCARD FORCEINLINE f32 ComputeFalloffWeight(f32 Depth, f32 Falloff, EGravityFalloffCurve Curve) noexcept
{
    if (Falloff <= 0.0f)
    {
        return 1.0f;
    }
    f32 const T{maths::clamp(Depth / Falloff, 0.0f, 1.0f)};
    return Curve == EGravityFalloffCurve::Smooth ? T * T * (3.0f - 2.0f * T) : T;
}

//#
//# Combines the contributions of the volumes at a point with the gravity there is without them (#Base, the gravity of
//# the world). Priorities are applied from the lowest to the highest. Within one priority:
//#   - Overrides with a total weight W blend #Base (what is below) towards their weighted average, by min(W, 1).
//#     Where several overlap fully, they are averaged.
//#   - Additives add their weighted gravity on top.
//# The result does not depend on the order of #Contributions (which this sorts).
//#
NODISCARD ENGINE_API LVec3F Blend(LVec3F const& Base, std::span<LGravityContribution> Contributions) noexcept;

} /* ~Namespace Gravity */

} /* ~Namespace Jafg */
