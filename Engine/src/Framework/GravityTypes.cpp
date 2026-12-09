// Copyright mzoesch. All rights reserved.

#include "Framework/GravityTypes.h"
#include "PhysicsForeignCore.h"

namespace
{

//# Whether two normalized normals point the same way.
NODISCARD FORCEINLINE bool AreParallel(LVec3F const& A, LVec3F const& B) noexcept
{
    return maths::dot(A, B) > 1.0f - 1.0e-5f;
}

//# How close points and planes have to be to count as touching, relative to the size of the volume.
NODISCARD f32 ComputeTolerance(std::span<Jafg::LGravityFace const> Faces) noexcept
{
    f32 Size{1.0f};
    for (Jafg::LGravityFace const& Face: Faces)
    {
        Size = maths::max(Size, maths::abs(Face.Distance));
    }
    return Size * 1.0e-4f;
}

//# Adds a face unless there is one in the same plane already.
void AddUniqueFace(TArray<Jafg::LGravityFace>& Faces, Jafg::LGravityFace const& Face, f32 Tolerance)
{
    for (Jafg::LGravityFace const& Other: Faces)
    {
        if (::AreParallel(Other.Normal, Face.Normal) && maths::abs(Other.Distance - Face.Distance) <= Tolerance)
        {
            return;
        }
    }
    Faces.emplace_back(Face);
}

//#
//# Whether the faces leave a direction open in which the volume never ends. The directions in which a volume that
//# is bounded by planes is open form a cone, whose edges are along the intersections of two planes.
//#
NODISCARD bool IsUnbounded(std::span<Jafg::LGravityFace const> Faces) noexcept
{
    for (std::size_t I{0}; I < Faces.size(); ++I)
    {
        for (std::size_t J{I + 1}; J < Faces.size(); ++J)
        {
            LVec3F const Cross{maths::cross(Faces[I].Normal, Faces[J].Normal)};
            f32 const Length{maths::magnitude(Cross)};
            if (Length < 1.0e-5f)
            {
                continue;
            }
            for (LVec3F const& Direction: {Cross / Length, -Cross / Length})
            {
                bool bOpen{true};
                for (Jafg::LGravityFace const& Face: Faces)
                {
                    if (maths::dot(Face.Normal, Direction) > 1.0e-5f)
                    {
                        bOpen = false;
                        break;
                    }
                }
                if (bOpen)
                {
                    return true;
                }
            }
        }
    }
    return false;
}

} /* ~Namespace <Anonymous> */

bool Jafg::LGravityVolume::SetConvex(std::span<LVec3F const> Points, f32 Falloff /* = 0.0f */)
{
    if (Points.size() < 4uz)
    {
        return false;
    }

    JPH::ConvexHullBuilder::Positions Positions;
    Positions.reserve(Points.size());
    for (LVec3F const& Point: Points)
    {
        Positions.emplace_back(Point.x, Point.y, Point.z);
    }

    JPH::ConvexHullBuilder Builder{Positions};
    char const* Error{};
    /* The same tolerance as the convex hulls of static meshes. */
    JPH::ConvexHullBuilder::EResult const Result{Builder.Initialize(1024, 1.0e-3f, Error)};
    if (Result != JPH::ConvexHullBuilder::EResult::Success && Result != JPH::ConvexHullBuilder::EResult::MaxVerticesReached)
    {
        return false;
    }

    TArray<LGravityFace> NewFaces;
    TArray<LVec3F> NewCorners;
    TArray<std::pair<u32, u32>> NewEdges;
    std::unordered_map<int, u32> CornerOfPosition;
    auto CornerOf{[&](int Position) -> u32
    {
        auto const [It, bNew]{CornerOfPosition.try_emplace(Position, static_cast<u32>(NewCorners.size()))};
        if (bNew)
        {
            NewCorners.emplace_back(Points[static_cast<std::size_t>(Position)]);
        }
        return It->second;
    }};

    constexpr f32 Tolerance{1.0e-4f};
    for (JPH::ConvexHullBuilder::Face const* Face: Builder.GetFaces())
    {
        if (Face->mRemoved || Face->mNormal.IsNearZero())
        {
            continue;
        }
        JPH::Vec3 const Normal{Face->mNormal.Normalized()};
        ::AddUniqueFace(NewFaces, LGravityFace{
            .Normal = LVec3F{Normal.GetX(), Normal.GetY(), Normal.GetZ()},
            .Distance = Normal.Dot(Face->mCentroid),
            .Falloff = maths::max(Falloff, 0.0f),
            }, Tolerance);

        /* Every edge once (its twin on the other face runs the other way), and none between coplanar faces. */
        JPH::ConvexHullBuilder::Edge const* Edge{Face->mFirstEdge};
        do
        {
            int const Start{Edge->mStartIdx};
            int const End{Edge->mNextEdge->mStartIdx};
            u32 const StartCorner{CornerOf(Start)};
            bool bCoplanar{};
            if (Edge->mNeighbourEdge && Edge->mNeighbourEdge->mFace && !Edge->mNeighbourEdge->mFace->mNormal.IsNearZero())
            {
                bCoplanar = Edge->mNeighbourEdge->mFace->mNormal.Normalized().Dot(Normal) > 1.0f - 1.0e-5f;
            }
            if (Start < End && !bCoplanar)
            {
                NewEdges.emplace_back(StartCorner, CornerOf(End));
            }
            Edge = Edge->mNextEdge;
        }
        while (Edge != Face->mFirstEdge);
    }

    if (NewFaces.size() < 4uz)
    {
        return false;
    }

    this->Shape = EGravityShape::Convex;
    this->Faces = std::move(NewFaces);
    this->Corners = std::move(NewCorners);
    this->Edges = std::move(NewEdges);
    return true;
}

bool Jafg::LGravityVolume::SetConvexFaces(std::span<LGravityFace const> InFaces)
{
    TArray<LGravityFace> NewFaces;
    NewFaces.reserve(InFaces.size());
    for (LGravityFace Face: InFaces)
    {
        f32 const Length{maths::magnitude(Face.Normal)};
        if (!(Length > 1.0e-6f))
        {
            continue;
        }
        Face.Normal /= Length;
        Face.Distance /= Length;
        Face.Falloff = maths::max(Face.Falloff, 0.0f);
        NewFaces.emplace_back(Face);
    }
    {
        f32 const Tolerance{::ComputeTolerance(NewFaces)};
        TArray<LGravityFace> UniqueFaces;
        UniqueFaces.reserve(NewFaces.size());
        for (LGravityFace const& Face: NewFaces)
        {
            ::AddUniqueFace(UniqueFaces, Face, Tolerance);
        }
        NewFaces = std::move(UniqueFaces);
    }
    if (NewFaces.size() < 4uz || ::IsUnbounded(NewFaces))
    {
        return false;
    }

    f32 const Tolerance{::ComputeTolerance(NewFaces)};

    /* The corners are where three planes meet inside of all others. */
    TArray<LVec3F> NewCorners;
    for (std::size_t I{0}; I < NewFaces.size(); ++I)
    {
        for (std::size_t J{I + 1}; J < NewFaces.size(); ++J)
        {
            for (std::size_t K{J + 1}; K < NewFaces.size(); ++K)
            {
                LGravityFace const& A{NewFaces[I]};
                LGravityFace const& B{NewFaces[J]};
                LGravityFace const& C{NewFaces[K]};
                LVec3F const BxC{maths::cross(B.Normal, C.Normal)};
                f32 const Determinant{maths::dot(A.Normal, BxC)};
                if (maths::abs(Determinant) < 1.0e-6f)
                {
                    continue;
                }
                LVec3F const Corner{
                    (BxC * A.Distance + maths::cross(C.Normal, A.Normal) * B.Distance + maths::cross(A.Normal, B.Normal) * C.Distance)
                    / Determinant
                    };
                bool const bInside{std::ranges::all_of(NewFaces, [&](LGravityFace const& Face)
                {
                    return Face.GetDepth(Corner) >= -Tolerance;
                })};
                bool const bKnown{std::ranges::any_of(NewCorners, [&](LVec3F const& Other)
                {
                    return maths::magnitude(Other - Corner) <= Tolerance;
                })};
                if (bInside && !bKnown)
                {
                    NewCorners.emplace_back(Corner);
                }
            }
        }
    }
    if (NewCorners.size() < 4uz)
    {
        return false;
    }

    /* An edge is where two faces meet: between the two corners on both that are farthest apart. */
    TArray<std::pair<u32, u32>> NewEdges;
    for (std::size_t I{0}; I < NewFaces.size(); ++I)
    {
        for (std::size_t J{I + 1}; J < NewFaces.size(); ++J)
        {
            if (::AreParallel(NewFaces[I].Normal, NewFaces[J].Normal) || ::AreParallel(NewFaces[I].Normal, -NewFaces[J].Normal))
            {
                continue;
            }
            TArray<u32> OnBoth;
            for (u32 Corner{0}; Corner < static_cast<u32>(NewCorners.size()); ++Corner)
            {
                if (maths::abs(NewFaces[I].GetDepth(NewCorners[Corner])) <= Tolerance
                    && maths::abs(NewFaces[J].GetDepth(NewCorners[Corner])) <= Tolerance)
                {
                    OnBoth.emplace_back(Corner);
                }
            }
            std::pair<u32, u32> Farthest{};
            f32 FarthestDistance{0.0f};
            for (std::size_t P{0}; P < OnBoth.size(); ++P)
            {
                for (std::size_t Q{P + 1}; Q < OnBoth.size(); ++Q)
                {
                    f32 const Distance{maths::magnitude(NewCorners[OnBoth[P]] - NewCorners[OnBoth[Q]])};
                    if (Distance > FarthestDistance)
                    {
                        FarthestDistance = Distance;
                        Farthest = {OnBoth[P], OnBoth[Q]};
                    }
                }
            }
            if (FarthestDistance > Tolerance)
            {
                NewEdges.emplace_back(Farthest);
            }
        }
    }

    this->Shape = EGravityShape::Convex;
    this->Faces = std::move(NewFaces);
    this->Corners = std::move(NewCorners);
    this->Edges = std::move(NewEdges);
    return true;
}

void Jafg::LGravityVolume::SetFalloff(f32 Distance) noexcept
{
    Distance = maths::max(Distance, 0.0f);
    switch (this->Shape)
    {
        case EGravityShape::Box:
        {
            this->BoxFalloffPositive = LVec3F{Distance};
            this->BoxFalloffNegative = LVec3F{Distance};
            break;
        }
        case EGravityShape::Sphere:
        {
            this->SphereFalloff = Distance;
            break;
        }
        case EGravityShape::Convex:
        {
            for (LGravityFace& Face: this->Faces)
            {
                Face.Falloff = Distance;
            }
            break;
        }
    }
}

std::size_t Jafg::LGravityVolume::SetFalloffToward(LVec3F const& Towards, f32 Distance, f32 MaxAngle /* = 0.1f */) noexcept
{
    f32 const Length{maths::magnitude(Towards)};
    if (!(Length > 0.0f))
    {
        return 0uz;
    }
    LVec3F const Direction{Towards / Length};
    f32 const MinCosine{maths::cos(maths::clamp(MaxAngle, 0.0f, maths::pi_f))};
    Distance = maths::max(Distance, 0.0f);

    std::size_t Count{0uz};
    switch (this->Shape)
    {
        case EGravityShape::Box:
        {
            for (maths::length_t Axis{0}; Axis < 3; ++Axis)
            {
                if (Direction[Axis] >= MinCosine)
                {
                    this->BoxFalloffPositive[Axis] = Distance;
                    ++Count;
                }
                if (-Direction[Axis] >= MinCosine)
                {
                    this->BoxFalloffNegative[Axis] = Distance;
                    ++Count;
                }
            }
            break;
        }
        case EGravityShape::Sphere:
        {
            break;
        }
        case EGravityShape::Convex:
        {
            for (LGravityFace& Face: this->Faces)
            {
                if (maths::dot(Face.Normal, Direction) >= MinCosine)
                {
                    Face.Falloff = Distance;
                    ++Count;
                }
            }
            break;
        }
    }
    return Count;
}

f32 Jafg::LGravityVolume::ComputeWeight(LVec3F const& Local) const noexcept
{
    if (!this->bEnabled)
    {
        return 0.0f;
    }

    f32 Weight{1.0f};
    switch (this->Shape)
    {
        case EGravityShape::Box:
        {
            for (maths::length_t Axis{0}; Axis < 3; ++Axis)
            {
                f32 const Positive{this->HalfExtent[Axis] - Local[Axis]};
                f32 const Negative{this->HalfExtent[Axis] + Local[Axis]};
                if (Positive < 0.0f || Negative < 0.0f)
                {
                    return 0.0f;
                }
                Weight = maths::min(Weight, Gravity::ComputeFalloffWeight(Positive, this->BoxFalloffPositive[Axis], this->FalloffCurve));
                Weight = maths::min(Weight, Gravity::ComputeFalloffWeight(Negative, this->BoxFalloffNegative[Axis], this->FalloffCurve));
            }
            break;
        }
        case EGravityShape::Sphere:
        {
            f32 const Depth{this->Radius - maths::magnitude(Local)};
            if (Depth < 0.0f)
            {
                return 0.0f;
            }
            Weight = Gravity::ComputeFalloffWeight(Depth, this->SphereFalloff, this->FalloffCurve);
            break;
        }
        case EGravityShape::Convex:
        {
            if (this->Faces.empty())
            {
                return 0.0f;
            }
            for (LGravityFace const& Face: this->Faces)
            {
                f32 const Depth{Face.GetDepth(Local)};
                if (Depth < 0.0f)
                {
                    return 0.0f;
                }
                Weight = maths::min(Weight, Gravity::ComputeFalloffWeight(Depth, Face.Falloff, this->FalloffCurve));
            }
            break;
        }
    }
    return Weight;
}

LVec3F Jafg::LGravityVolume::ComputeField(LVec3F const& Local) const noexcept
{
    switch (this->Field)
    {
        case EGravityField::Directional:
        {
            f32 const Length{maths::magnitude(this->Direction)};
            if (!(Length > 1.0e-6f))
            {
                return LVec3F{0.0f};
            }
            return this->Direction * (this->Strength / Length);
        }
        case EGravityField::Spherical:
        {
            f32 const Distance{maths::magnitude(Local)};
            if (!(Distance > 1.0e-6f))
            {
                return LVec3F{0.0f};
            }
            f32 Scale{1.0f};
            if (this->SurfaceRadius > 0.0f)
            {
                if (Distance < this->SurfaceRadius)
                {
                    Scale = Distance / this->SurfaceRadius;
                }
                else if (this->AltitudeFalloff == EGravityAltitudeFalloff::InverseSquare)
                {
                    Scale = maths::squared(this->SurfaceRadius / Distance);
                }
            }
            return Local * (-this->Strength * Scale / Distance);
        }
    }
    std::unreachable();
}

f32 Jafg::LGravityVolume::ComputeBoundingRadius() const noexcept
{
    switch (this->Shape)
    {
        case EGravityShape::Box:
        {
            return maths::magnitude(this->HalfExtent);
        }
        case EGravityShape::Sphere:
        {
            return this->Radius;
        }
        case EGravityShape::Convex:
        {
            f32 Result{0.0f};
            for (LVec3F const& Corner: this->Corners)
            {
                Result = maths::max(Result, maths::magnitude(Corner));
            }
            return Result;
        }
    }
    std::unreachable();
}

LVec3F Jafg::Gravity::Blend(LVec3F const& Base, std::span<LGravityContribution> Contributions) noexcept
{
    std::ranges::sort(Contributions, {}, &LGravityContribution::Priority);

    LVec3F Result{Base};
    for (std::size_t Begin{0uz}; Begin < Contributions.size();)
    {
        i32 const Priority{Contributions[Begin].Priority};
        LVec3F OverrideSum{0.0f};
        f32 OverrideWeight{0.0f};
        LVec3F AdditiveSum{0.0f};

        std::size_t End{Begin};
        for (; End < Contributions.size() && Contributions[End].Priority == Priority; ++End)
        {
            LGravityContribution const& Contribution{Contributions[End]};
            f32 const Weight{maths::clamp(Contribution.Weight, 0.0f, 1.0f)};
            if (Contribution.Blend == EGravityBlend::Override)
            {
                OverrideSum += Contribution.Gravity * Weight;
                OverrideWeight += Weight;
            }
            else
            {
                AdditiveSum += Contribution.Gravity * Weight;
            }
        }

        if (OverrideWeight > 1.0f)
        {
            Result = OverrideSum / OverrideWeight;
        }
        else
        {
            Result = Result * (1.0f - OverrideWeight) + OverrideSum;
        }
        Result += AdditiveSum;

        Begin = End;
    }
    return Result;
}
