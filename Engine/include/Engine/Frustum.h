// Copyright mzoesch. All rights reserved.

#pragma once

namespace Jafg
{

//#
//# The volume that an eye sees in world space. Bounded by six planes, the near and the far plane of the eye included.
//# It matches what the world draws for an eye (#maths::look_at and #maths::perspective).
//#
struct LFrustum final
{
    //# Left, right, bottom and top as seen through the eye.
    enum EPlane : u8
    {
        Left, Right, Bottom, Top, Near, Far,

        PlaneCount,
    };

    static constexpr std::size_t CornerCount{8};
    static constexpr std::size_t EdgeCount{12};

    //# Where the eye was. The four side planes meet here.
    LWorldVec3 Origin;
    //# The normal of every plane is normalized and points into the frustum.
    std::array<LWorldPlane3, PlaneCount> Planes;
    //#
    //# Bit 0 is set for the right (else left), bit 1 for the top (else bottom) and bit 2 for the far (else near) corners.
    //# E.g., #Corners[0b101] is the bottom right corner of the far plane.
    //#
    std::array<LWorldVec3, CornerCount> Corners;

    //# @param Aspect Width divided by height of the target that the eye is drawn into.
    NODISCARD static LFrustum FromEye(LWorldEye const& Eye, f32 Aspect) noexcept
    {
        check(Aspect > 0.0f)
        check(Eye.near_frustum > 0.0_r && Eye.far_frustum > Eye.near_frustum)

        //# The same basis as #maths::look_at.
        LWorldVec3 const ViewFront{maths::normalize(Eye.front)};
        LWorldVec3 const ViewRight{maths::normalize(maths::cross(ViewFront, Eye.up))};
        LWorldVec3 const ViewUp{maths::cross(ViewRight, ViewFront)};

        LWorldReal const TanHalfHeight{static_cast<LWorldReal>(maths::tan(Eye.vert_fov * 0.5_r))};
        LWorldReal const TanHalfWidth{TanHalfHeight * static_cast<LWorldReal>(Aspect)};

        LFrustum Frustum;
        Frustum.Origin = Eye.translation;

        for (std::size_t Idx{0}; Idx < CornerCount; ++Idx)
        {
            LWorldReal const Depth{(Idx & 0b100) ? Eye.far_frustum : Eye.near_frustum};
            LWorldReal const X{(Idx & 0b001) ? 1.0_r : -1.0_r};
            LWorldReal const Y{(Idx & 0b010) ? 1.0_r : -1.0_r};
            Frustum.Corners[Idx] = Eye.translation
                + ViewFront * Depth
                + ViewRight * (X * Depth * TanHalfWidth)
                + ViewUp * (Y * Depth * TanHalfHeight);
        }

        Frustum.Planes[Left]   = {.origin = Eye.translation, .normal = maths::normalize(ViewFront * TanHalfWidth + ViewRight)};
        Frustum.Planes[Right]  = {.origin = Eye.translation, .normal = maths::normalize(ViewFront * TanHalfWidth - ViewRight)};
        Frustum.Planes[Bottom] = {.origin = Eye.translation, .normal = maths::normalize(ViewFront * TanHalfHeight + ViewUp)};
        Frustum.Planes[Top]    = {.origin = Eye.translation, .normal = maths::normalize(ViewFront * TanHalfHeight - ViewUp)};
        Frustum.Planes[Near]   = {.origin = Eye.translation + ViewFront * Eye.near_frustum, .normal = ViewFront};
        Frustum.Planes[Far]    = {.origin = Eye.translation + ViewFront * Eye.far_frustum, .normal = -ViewFront};

        return Frustum;
    }

    //# The edges of the near plane, then the ones of the far plane and then the ones that connect both.
    NODISCARD constexpr std::array<LWorldLine3, EdgeCount> GetEdges() const noexcept
    {
        auto const& C{this->Corners};
        return {{
            {C[0b000], C[0b001]}, {C[0b001], C[0b011]}, {C[0b011], C[0b010]}, {C[0b010], C[0b000]},
            {C[0b100], C[0b101]}, {C[0b101], C[0b111]}, {C[0b111], C[0b110]}, {C[0b110], C[0b100]},
            {C[0b000], C[0b100]}, {C[0b001], C[0b101]}, {C[0b010], C[0b110]}, {C[0b011], C[0b111]},
            }};
    }
};

//#
//# Six planes that bound what a pass can see, to skip everything outside of them before it is recorded.
//# A plane is (normal, distance) with the normal pointing inside: A point p is inside it if dot(normal, p) + distance
//# is not negative.
//#
struct LCullVolume final
{
    std::array<LVec4F, LFrustum::PlaneCount> Planes;

    //#
    //# The volume of a clip space transform (projection times view) with the depth range of the device, [0,1]. Works
    //# for perspective and orthographic projections, flipped or not.
    //#
    NODISCARD static LCullVolume FromViewProj(LMat4F const& ViewProj) noexcept
    {
        /* Gribb and Hartmann: -w <= x <= w, -w <= y <= w, 0 <= z <= w. The rows of the column major matrix. */
        auto Row{[&ViewProj](maths::length_t Idx)
        {
            return LVec4F{ViewProj[0][Idx], ViewProj[1][Idx], ViewProj[2][Idx], ViewProj[3][Idx]};
        }};
        LVec4F const X{Row(0)}, Y{Row(1)}, Z{Row(2)}, W{Row(3)};

        LCullVolume Volume;
        Volume.Planes[LFrustum::Left]   = W + X;
        Volume.Planes[LFrustum::Right]  = W - X;
        Volume.Planes[LFrustum::Bottom] = W + Y;
        Volume.Planes[LFrustum::Top]    = W - Y;
        Volume.Planes[LFrustum::Near]   = Z;
        Volume.Planes[LFrustum::Far]    = W - Z;
        for (LVec4F& Plane: Volume.Planes)
        {
            f32 const Length{maths::magnitude(LVec3F{Plane})};
            check(Length > 0.0f)
            Plane /= Length;
        }
        return Volume;
    }

    NODISCARD static LCullVolume FromFrustum(LFrustum const& Frustum) noexcept
    {
        LCullVolume Volume;
        for (std::size_t Idx{0}; Idx < LFrustum::PlaneCount; ++Idx)
        {
            LWorldPlane3 const& Plane{Frustum.Planes[Idx]};
            Volume.Planes[Idx] = LVec4F{LVec3F{Plane.normal}, static_cast<f32>(-maths::dot(Plane.normal, Plane.origin))};
        }
        return Volume;
    }

    //#
    //# Whether the bounds might be inside. Conservative: Bounds that are outside of the volume but near its edges (and
    //# not entirely outside of a single plane) are kept.
    //#
    NODISCARD bool Intersects(LWorldAabb3 const& Bounds) const noexcept
    {
        check(!Bounds.empty())
        for (LVec4F const& Plane: this->Planes)
        {
            /* The corner of the bounds that is the farthest along the normal of the plane. */
            LVec3F const Farthest{
                Plane.x >= 0.0f ? Bounds.max.x : Bounds.min.x,
                Plane.y >= 0.0f ? Bounds.max.y : Bounds.min.y,
                Plane.z >= 0.0f ? Bounds.max.z : Bounds.min.z,
                };
            if (Plane.x * Farthest.x + Plane.y * Farthest.y + Plane.z * Farthest.z + Plane.w < 0.0f)
            {
                return false;
            }
        }
        return true;
    }
};

} /* ~Namespace Jafg */
