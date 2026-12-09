// Copyright mzoesch. All rights reserved.

#pragma once

#include "Framework/GravityTypes.h"

namespace TestGravity
{

NODISCARD inline f32 Distance(LVec3F const& A, LVec3F const& B) noexcept
{
    return maths::magnitude(A - B);
}

//# The six planes of an axis aligned box. Jolt is not initialized while tests run, so no hulls from points.
NODISCARD inline TArray<Jafg::LGravityFace> MakeBoxFaces(LVec3F const& HalfExtent) noexcept
{
    TArray<Jafg::LGravityFace> Faces;
    for (maths::length_t Axis{0}; Axis < 3; ++Axis)
    {
        LVec3F Normal{0.0f};
        Normal[Axis] = 1.0f;
        Faces.emplace_back(Jafg::LGravityFace{.Normal = Normal, .Distance = HalfExtent[Axis]});
        Faces.emplace_back(Jafg::LGravityFace{.Normal = -Normal, .Distance = HalfExtent[Axis]});
    }
    return Faces;
}

} /* ~Namespace TestGravity */

TRIVIAL_TEST_CASE("gravity", BoxWeight)
{
    using namespace Jafg;
    constexpr f32 Epsilon{1.0e-5f};

    LGravityVolume Volume;
    Volume.SetBox(LVec3F{4.0f, 3.0f, 2.0f});
    TEST_LESS(maths::abs(Volume.ComputeWeight(LVec3F{0.0f}) - 1.0f), Epsilon)
    TEST_LESS(maths::abs(Volume.ComputeWeight(LVec3F{3.9f, -2.9f, 1.9f}) - 1.0f), Epsilon)
    TEST_LESS(maths::abs(Volume.ComputeWeight(LVec3F{4.1f, 0.0f, 0.0f})), Epsilon)
    TEST_LESS(maths::abs(Volume.ComputeWeight(LVec3F{0.0f, -3.1f, 0.0f})), Epsilon)
    TEST_LESS(maths::abs(Volume.ComputeBoundingRadius() - maths::magnitude(LVec3F{4.0f, 3.0f, 2.0f})), Epsilon)

    /* Only the top fades: linearly over two meters. */
    Volume.FalloffCurve = EGravityFalloffCurve::Linear;
    TEST_EQUAL(Volume.SetFalloffToward(maths::up_vector<LVec3F>, 2.0f), 1uz)
    TEST_LESS(maths::abs(Volume.ComputeWeight(LVec3F{0.0f, 2.0f, 0.0f}) - 0.5f), Epsilon)
    TEST_LESS(maths::abs(Volume.ComputeWeight(LVec3F{0.0f, 2.5f, 0.0f}) - 0.25f), Epsilon)
    TEST_LESS(maths::abs(Volume.ComputeWeight(LVec3F{0.0f, 0.0f, 0.0f}) - 1.0f), Epsilon)
    /* The bottom is still a hard edge. */
    TEST_LESS(maths::abs(Volume.ComputeWeight(LVec3F{0.0f, -2.99f, 0.0f}) - 1.0f), Epsilon)

    /* Smoothstep at a quarter of the falloff. */
    Volume.FalloffCurve = EGravityFalloffCurve::Smooth;
    TEST_LESS(maths::abs(Volume.ComputeWeight(LVec3F{0.0f, 2.5f, 0.0f}) - 0.15625f), Epsilon)

    /* The face that is closest relative to its falloff decides. */
    Volume.FalloffCurve = EGravityFalloffCurve::Linear;
    Volume.SetFalloff(1.0f);
    TEST_LESS(maths::abs(Volume.ComputeWeight(LVec3F{3.5f, 2.75f, 0.0f}) - 0.25f), Epsilon)

    Volume.bEnabled = false;
    TEST_LESS(maths::abs(Volume.ComputeWeight(LVec3F{0.0f})), Epsilon)
}

TRIVIAL_TEST_CASE("gravity", SphereWeight)
{
    using namespace Jafg;
    constexpr f32 Epsilon{1.0e-5f};

    LGravityVolume Volume;
    Volume.SetSphere(10.0f);
    Volume.FalloffCurve = EGravityFalloffCurve::Linear;
    Volume.SetFalloff(4.0f);
    TEST_LESS(maths::abs(Volume.ComputeWeight(LVec3F{0.0f, 0.0f, 5.0f}) - 1.0f), Epsilon)
    TEST_LESS(maths::abs(Volume.ComputeWeight(LVec3F{0.0f, 8.0f, 0.0f}) - 0.5f), Epsilon)
    TEST_LESS(maths::abs(Volume.ComputeWeight(LVec3F{10.5f, 0.0f, 0.0f})), Epsilon)
    TEST_LESS(maths::abs(Volume.ComputeBoundingRadius() - 10.0f), Epsilon)
    /* Spheres have no faces to pick. */
    TEST_EQUAL(Volume.SetFalloffToward(maths::up_vector<LVec3F>, 1.0f), 0uz)
}

TRIVIAL_TEST_CASE("gravity", ConvexFaces)
{
    using namespace Jafg;
    using TestGravity::MakeBoxFaces;
    constexpr f32 Epsilon{1.0e-4f};

    /* A box of planes is a box. */
    LGravityVolume Volume;
    TEST_TRUE(Volume.SetConvexFaces(MakeBoxFaces(LVec3F{1.0f, 2.0f, 3.0f})))
    TEST_TRUE(Volume.Shape == EGravityShape::Convex)
    TEST_EQUAL(Volume.Faces.size(), 6uz)
    TEST_EQUAL(Volume.Corners.size(), 8uz)
    TEST_EQUAL(Volume.Edges.size(), 12uz)
    TEST_LESS(maths::abs(Volume.ComputeBoundingRadius() - maths::magnitude(LVec3F{1.0f, 2.0f, 3.0f})), Epsilon)
    TEST_LESS(maths::abs(Volume.ComputeWeight(LVec3F{0.9f, -1.9f, 2.9f}) - 1.0f), Epsilon)
    TEST_LESS(maths::abs(Volume.ComputeWeight(LVec3F{1.1f, 0.0f, 0.0f})), Epsilon)

    /* Duplicates and unnormalized normals. */
    TArray<LGravityFace> Faces{MakeBoxFaces(LVec3F{1.0f})};
    Faces.emplace_back(LGravityFace{.Normal = LVec3F{0.0f, 2.0f, 0.0f}, .Distance = 2.0f});
    TEST_TRUE(Volume.SetConvexFaces(Faces))
    TEST_EQUAL(Volume.Faces.size(), 6uz)

    /* A slab with a slanted end (a ramp): the top is cut at 45 degrees towards +Z. */
    Faces = MakeBoxFaces(LVec3F{1.0f});
    Faces.emplace_back(LGravityFace{.Normal = maths::normalize(LVec3F{0.0f, 1.0f, 1.0f}), .Distance = 0.0f, .Falloff = 0.5f});
    TEST_TRUE(Volume.SetConvexFaces(Faces))
    TEST_EQUAL(Volume.Faces.size(), 7uz)
    TEST_LESS(maths::abs(Volume.ComputeWeight(LVec3F{0.0f, 0.5f, 0.5f})), Epsilon)
    TEST_LESS(maths::abs(Volume.ComputeWeight(LVec3F{0.0f, -0.9f, -0.9f}) - 1.0f), Epsilon)
    /* The top of the box is cut off entirely by the slant at z > 0 ... */
    TEST_LESS(maths::abs(Volume.ComputeWeight(LVec3F{0.0f, 0.9f, 0.5f})), Epsilon)
    /* ... and the falloff fades towards the slant only. */
    TEST_EQUAL(Volume.SetFalloffToward(maths::normalize(LVec3F{0.0f, 1.0f, 1.0f}), 0.5f), 1uz)
    TEST_LESS(maths::abs(Volume.ComputeWeight(LVec3F{0.0f, 0.0f, -0.25f * maths::sqrt(2.0f)}) - 0.5f), Epsilon)
    TEST_LESS(maths::abs(Volume.ComputeWeight(LVec3F{0.0f, -0.5f, -0.5f}) - 1.0f), Epsilon)

    /* Without the bottom it never ends. Nothing changes. */
    Faces = MakeBoxFaces(LVec3F{1.0f});
    Faces.erase(Faces.begin() + 3);
    TEST_FALSE(Volume.SetConvexFaces(Faces))
    TEST_EQUAL(Volume.Faces.size(), 7uz)
}

TRIVIAL_TEST_CASE("gravity", Fields)
{
    using namespace Jafg;
    using TestGravity::Distance;
    constexpr f32 Epsilon{1.0e-4f};

    LGravityVolume Volume;
    Volume.SetDirectional(LVec3F{0.0f, -2.0f, 0.0f}, 9.81f);
    TEST_LESS(Distance(Volume.ComputeField(LVec3F{3.0f}), LVec3F{0.0f, -9.81f, 0.0f}), Epsilon)
    Volume.Direction = LVec3F{0.0f};
    TEST_LESS(maths::magnitude(Volume.ComputeField(LVec3F{3.0f})), Epsilon)

    /* A planet with a surface at 10 m: Newtonian above it, linear below it. */
    Volume.SetSpherical(8.0f, 10.0f, EGravityAltitudeFalloff::InverseSquare);
    TEST_LESS(Distance(Volume.ComputeField(LVec3F{10.0f, 0.0f, 0.0f}), LVec3F{-8.0f, 0.0f, 0.0f}), Epsilon)
    TEST_LESS(Distance(Volume.ComputeField(LVec3F{0.0f, 20.0f, 0.0f}), LVec3F{0.0f, -2.0f, 0.0f}), Epsilon)
    TEST_LESS(Distance(Volume.ComputeField(LVec3F{0.0f, 0.0f, -5.0f}), LVec3F{0.0f, 0.0f, 4.0f}), Epsilon)
    TEST_LESS(maths::magnitude(Volume.ComputeField(LVec3F{0.0f})), Epsilon)

    Volume.AltitudeFalloff = EGravityAltitudeFalloff::Constant;
    TEST_LESS(Distance(Volume.ComputeField(LVec3F{0.0f, 40.0f, 0.0f}), LVec3F{0.0f, -8.0f, 0.0f}), Epsilon)

    /* Negative strengths push outwards (e.g., inside of a spinning station). */
    Volume.SetSpherical(-5.0f);
    TEST_LESS(Distance(Volume.ComputeField(LVec3F{0.0f, 0.0f, 3.0f}), LVec3F{0.0f, 0.0f, 5.0f}), Epsilon)
}

TRIVIAL_TEST_CASE("gravity", Blending)
{
    using namespace Jafg;
    using TestGravity::Distance;
    constexpr f32 Epsilon{1.0e-4f};
    LVec3F const Base{0.0f, -10.0f, 0.0f};
    LVec3F const X{4.0f, 0.0f, 0.0f};
    LVec3F const Z{0.0f, 0.0f, 2.0f};

    TEST_LESS(Distance(Gravity::Blend(Base, {}), Base), Epsilon)

    /* Overrides replace what is below, and blend into it by their weights. */
    {
        std::array Contributions{LGravityContribution{.Weight = 1.0f, .Gravity = X}};
        TEST_LESS(Distance(Gravity::Blend(Base, Contributions), X), Epsilon)
    }
    {
        std::array Contributions{LGravityContribution{.Weight = 0.25f, .Gravity = X}};
        TEST_LESS(Distance(Gravity::Blend(Base, Contributions), Base * 0.75f + X * 0.25f), Epsilon)
    }
    /* A zero-g room. */
    {
        std::array Contributions{LGravityContribution{.Weight = 1.0f, .Gravity = LVec3F{0.0f}}};
        TEST_LESS(maths::magnitude(Gravity::Blend(Base, Contributions)), Epsilon)
    }
    /* Overlapping overrides of the same priority are averaged ... */
    {
        std::array Contributions{
            LGravityContribution{.Weight = 1.0f, .Gravity = X},
            LGravityContribution{.Weight = 1.0f, .Gravity = Z},
            };
        TEST_LESS(Distance(Gravity::Blend(Base, Contributions), (X + Z) * 0.5f), Epsilon)
    }
    /* ... and do not leave anything of what is below while they add up to one. */
    {
        std::array Contributions{
            LGravityContribution{.Weight = 0.5f, .Gravity = X},
            LGravityContribution{.Weight = 0.5f, .Gravity = Z},
            };
        TEST_LESS(Distance(Gravity::Blend(Base, Contributions), (X + Z) * 0.5f), Epsilon)
    }
    /* Additives add. */
    {
        std::array Contributions{LGravityContribution{.Blend = EGravityBlend::Additive, .Weight = 0.5f, .Gravity = X}};
        TEST_LESS(Distance(Gravity::Blend(Base, Contributions), Base + X * 0.5f), Epsilon)
    }
    /* Higher priorities go on top, regardless of the order. */
    {
        std::array Contributions{
            LGravityContribution{.Priority = 1, .Weight = 1.0f, .Gravity = Z},
            LGravityContribution{.Priority = 0, .Blend = EGravityBlend::Additive, .Weight = 1.0f, .Gravity = X},
            };
        TEST_LESS(Distance(Gravity::Blend(Base, Contributions), Z), Epsilon)
    }
    {
        std::array Contributions{
            LGravityContribution{.Priority = 1, .Blend = EGravityBlend::Additive, .Weight = 1.0f, .Gravity = X},
            LGravityContribution{.Priority = 0, .Weight = 1.0f, .Gravity = Z},
            };
        TEST_LESS(Distance(Gravity::Blend(Base, Contributions), Z + X), Epsilon)
    }
}
