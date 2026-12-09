// Copyright mzoesch. All rights reserved.

#include "Framework/GravityComponent.h"
#include "Framework/Actor.h"
#include "Framework/Editor.h"
#include "Framework/PersonaController.h"
#include "Framework/DebugDrawerComponent.h"
#include "Framework/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Nodes/Node.h"
#include "Rhi/StaticMesh.h"

namespace
{

//# The transform of #Child relative to #Parent. Both in world space.
NODISCARD LWorldTrans MakeRelative(LWorldTrans const& Parent, LWorldTrans const& Child) noexcept
{
    LWorldQuat const InverseRotation{maths::inverse(Parent.r)};
    return LWorldTrans{
        .t = (InverseRotation * (Child.t - Parent.t)) / Parent.s,
        .r = InverseRotation * Child.r,
        .s = Child.s / Parent.s,
        };
}

} /* ~Namespace <Anonymous> */

#if JAFG_WITH_EDITOR
template<>
Jafg::Detail::LNodeFactoryBase Jafg::GetEditorNode<Jafg::LGravityVolume>(TEditorNodeCreateInfo<LGravityVolume> const& Info) noexcept
{
    LGravityVolume const Defaults{};
    return
          GetEditorNode<bool>(ProjectEditorNodeCreateInfo<&LGravityVolume::bEnabled>(Info, {
            .RecordName = "Enabled",
            .RecordTooltip = "Disabled volumes do nothing.",
            }, Defaults.bEnabled))
        + GetEditorNode<EGravityBlend>(ProjectEditorNodeCreateInfo<&LGravityVolume::Blend>(Info, {
            .RecordName = "Blend",
            .RecordTooltip = "Override replaces the gravity of lower priorities (and of the world), blending into it within the falloffs. Additive adds to it.",
            }, Defaults.Blend))
        + GetEditorNode<i32>(ProjectEditorNodeCreateInfo<&LGravityVolume::Priority>(Info, {
            .RecordName = "Priority",
            .RecordTooltip = "Higher priorities are applied on top of lower ones. Overlapping overrides of the same priority are averaged.",
            }, Defaults.Priority))
        + GetEditorNode<EGravityShape>(ProjectEditorNodeCreateInfo<&LGravityVolume::Shape>(Info, {
            .RecordName = "Shape",
            .RecordTooltip = "Box and sphere are around the origin of the component. Convex hulls are made in code (SetConvex).",
            }, Defaults.Shape))
        + GetEditorNode<LVec3F>(ProjectEditorNodeCreateInfo<&LGravityVolume::HalfExtent>(Info, {
            .RecordName = "Half Extent",
            .RecordTooltip = "Box: Half of its size along each axis of the component.",
            }, Defaults.HalfExtent))
        + GetEditorNode<f32>(ProjectEditorNodeCreateInfo<&LGravityVolume::Radius>(Info, {
            .RecordName = "Radius",
            .RecordTooltip = "Sphere: Its radius.",
            .Min = 0.0,
            }, Defaults.Radius))
        + GetEditorNode<EGravityFalloffCurve>(ProjectEditorNodeCreateInfo<&LGravityVolume::FalloffCurve>(Info, {
            .RecordName = "Falloff Curve",
            .RecordTooltip = "How the gravity fades out towards a face within its falloff.",
            }, Defaults.FalloffCurve))
        + GetEditorNode<LVec3F>(ProjectEditorNodeCreateInfo<&LGravityVolume::BoxFalloffPositive>(Info, {
            .RecordName = "Falloff +X +Y +Z",
            .RecordTooltip = "Box: How far from the faces at +X, +Y and +Z the gravity fades out towards them. Zero is a hard edge.",
            }, Defaults.BoxFalloffPositive))
        + GetEditorNode<LVec3F>(ProjectEditorNodeCreateInfo<&LGravityVolume::BoxFalloffNegative>(Info, {
            .RecordName = "Falloff -X -Y -Z",
            .RecordTooltip = "Box: How far from the faces at -X, -Y and -Z the gravity fades out towards them. Zero is a hard edge.",
            }, Defaults.BoxFalloffNegative))
        + GetEditorNode<f32>(ProjectEditorNodeCreateInfo<&LGravityVolume::SphereFalloff>(Info, {
            .RecordName = "Sphere Falloff",
            .RecordTooltip = "Sphere: How far from its surface the gravity fades out towards it. Zero is a hard edge.",
            .Min = 0.0,
            }, Defaults.SphereFalloff))
        + GetEditorNode<EGravityField>(ProjectEditorNodeCreateInfo<&LGravityVolume::Field>(Info, {
            .RecordName = "Field",
            .RecordTooltip = "Directional pulls along the direction everywhere. Spherical pulls towards the origin of the component (a planet).",
            }, Defaults.Field))
        + GetEditorNode<f32>(ProjectEditorNodeCreateInfo<&LGravityVolume::Strength>(Info, {
            .RecordName = "Strength",
            .RecordTooltip = "In m/s^2 at full weight. Negative strengths of spherical fields push away from the center.",
            }, Defaults.Strength))
        + GetEditorNode<LVec3F>(ProjectEditorNodeCreateInfo<&LGravityVolume::Direction>(Info, {
            .RecordName = "Direction",
            .RecordTooltip = "Directional: Where things fall, in the space of the component. Zero is weightless.",
            }, Defaults.Direction))
        + GetEditorNode<f32>(ProjectEditorNodeCreateInfo<&LGravityVolume::SurfaceRadius>(Info, {
            .RecordName = "Surface Radius",
            .RecordTooltip = "Spherical: Where the strength is reached (the surface of the planet). Below it the gravity drops linearly to zero at the center. Zero: the same strength everywhere.",
            .Min = 0.0,
            }, Defaults.SurfaceRadius))
        + GetEditorNode<EGravityAltitudeFalloff>(ProjectEditorNodeCreateInfo<&LGravityVolume::AltitudeFalloff>(Info, {
            .RecordName = "Altitude Falloff",
            .RecordTooltip = "Spherical: How the strength changes above the surface radius. Inverse square is Newtonian.",
            }, Defaults.AltitudeFalloff))
        ;
}
#endif /* JAFG_WITH_EDITOR */

void Jafg::AGravityComponent::OnAttach(AActor& InOwner)
{
    Super::OnAttach(InOwner);

    check(!this->bRegistered)
    check(!algo::contains(this->GetWorld().GravityComponents, this))
    this->GetWorld().GravityComponents.emplace_back(this);
    this->bRegistered = true;

    /* Something to click in the editor. The volume itself would catch every click inside of it. */
    constexpr LWorldReal HalfSize{0.25f};
    this->Aabb = LWorldAabb3{.min=LWorldVec3{-HalfSize}, .max=LWorldVec3{HalfSize}};
}

void Jafg::AGravityComponent::OnGarbage(EJxxRecordTearDownReason Reason)
{
    Super::OnGarbage(Reason);

    if (this->bRegistered)
    {
        algo::erase_exactly_once_checked(&this->GetWorld().GravityComponents, this);
        this->bRegistered = false;
    }
}

bool Jafg::AGravityComponent::SetConvex(LStaticMesh& Mesh, LWorldTrans const& Transform /* = maths::identity<LWorldTrans> */, f32 Falloff /* = 0.0f */)
{
    if (!Mesh.HasConvex())
    {
        LOG_WARNING(LogPhysics, "[{}]: Mesh has no convex hull. Consider loading the mesh with [EStaticMeshStateBits::Convex]."
            , Mesh.GetPath()
            )
        Mesh.ReloadConvex();
        check(Mesh.HasConvex())
    }

    TArray<LVec3F> Points;
    Points.reserve(Mesh.GetConvexHull().size());
    for (LVec3F const& Point: Mesh.GetConvexHull())
    {
        Points.emplace_back(LVec3F{Transform.r * (Transform.s * LWorldVec3{Point}) + Transform.t});
    }

    if (!this->Volume.SetConvex(Points, Falloff))
    {
        LOG_WARNING(LogPhysics, "[{}]: The convex hull of mesh [{}] spans no volume. Keeping the current shape."
            , this->GetNameAsString(), Mesh.GetPath()
            )
        return false;
    }
    return true;
}

bool Jafg::AGravityComponent::SetConvex(AStaticMeshComponent& Mesh, f32 Falloff /* = 0.0f */)
{
    return this->SetConvex(Mesh.GetMutableMesh(), ::MakeRelative(this->GetWorldTransformSlow(), Mesh.GetWorldTransformSlow()), Falloff);
}

std::optional<Jafg::LGravityContribution> Jafg::AGravityComponent::ComputeContribution(LWorldVec3 const& Location) const noexcept
{
    if (!this->Volume.bEnabled)
    {
        return {};
    }

    LWorldTrans const Transform{this->GetWorldTransformSlow()};
    LVec3F const Scale{maths::abs(Transform.s)};
    f32 const MinScale{maths::min(Scale.x, maths::min(Scale.y, Scale.z))};
    f32 const MaxScale{maths::max(Scale.x, maths::max(Scale.y, Scale.z))};
    if (!(MinScale > 1.0e-6f))
    {
        return {};
    }

    /* Cheap rejection by the bounding sphere first. */
    LWorldVec3 const Delta{Location - Transform.t};
    LWorldReal const Bound{static_cast<LWorldReal>(this->Volume.ComputeBoundingRadius() * MaxScale)};
    if (maths::squared_magnitude(Delta) > Bound * Bound)
    {
        return {};
    }

    LVec3F const Local{LVec3F{maths::inverse(Transform.r) * LVec3F{Delta}} / LVec3F{Transform.s}};
    f32 const Weight{this->Volume.ComputeWeight(Local)};
    if (!(Weight > 0.0f))
    {
        return {};
    }

    return LGravityContribution{
        .Priority = this->Volume.Priority,
        .Blend = this->Volume.Blend,
        .Weight = Weight,
        .Gravity = LVec3F{Transform.r * this->Volume.ComputeField(Local)},
        };
}

LVec3F Jafg::AGravityComponent::ComputeGravityAt(LWorld const& World, LWorldVec3 const& Location, LVec3F const& Base, AActor const* Subject /* = nullptr */) noexcept
{
    TArray<LGravityContribution> Contributions;
    for (AGravityComponent const* Comp: World.GetGravityComponents())
    {
        if (Subject && &Comp->GetOwningActor() == Subject)
        {
            continue;
        }
        if (std::optional<LGravityContribution> const Contribution{Comp->ComputeContribution(Location)})
        {
            Contributions.emplace_back(*Contribution);
        }
    }
    if (Contributions.empty())
    {
        return Base;
    }
    return Gravity::Blend(Base, Contributions);
}

#if JAFG_WITH_EDITOR
void Jafg::AGravityComponent::SelectedTick(WEditorWorldViewer& Viewer, f32 Dt)
{
    Super::SelectedTick(Viewer, Dt);

    APersonaController* Pc{Viewer.GetOwnedPersonaController()};
    ADebugDrawerComponent* DebugDrawer{Pc ? Pc->GetComponent<ADebugDrawerComponent>() : nullptr};
    if (!DebugDrawer)
    {
        return;
    }

    LGravityVolume const& V{this->Volume};
    LWorldTrans const Transform{this->GetWorldTransformSlow()};
    auto ToWorld{[&Transform](LVec3F const& Local) -> LWorldVec3
    {
        return Transform.r * (Transform.s * LWorldVec3{Local}) + Transform.t;
    }};

    /* The shape. Where the falloffs end (full weight inside) a little darker. */
    LColor const ShapeTint{V.bEnabled ? Colors::Cyan : Colors::Gray};
    LColor const InnerTint{V.bEnabled ? Colors::DarkCyan : Colors::Gray};
    auto AddLine{[&](LVec3F const& Begin, LVec3F const& End, LColor const& Tint)
    {
        DebugDrawer->AddLine({.Tint=Tint, .Value={.begin=ToWorld(Begin), .end=ToWorld(End)}});
    }};
    auto AddBox{[&](LVec3F const& Min, LVec3F const& Max, LColor const& Tint)
    {
        auto Corner{[&](u32 Bits) -> LVec3F
        {
            return LVec3F{(Bits & 1u) ? Max.x : Min.x, (Bits & 2u) ? Max.y : Min.y, (Bits & 4u) ? Max.z : Min.z};
        }};
        for (u32 Bits{0}; Bits < 8u; ++Bits)
        {
            for (u32 Axis: {1u, 2u, 4u})
            {
                if (!(Bits & Axis))
                {
                    AddLine(Corner(Bits), Corner(Bits | Axis), Tint);
                }
            }
        }
    }};

    LVec3F BoundsMin{0.0f};
    LVec3F BoundsMax{0.0f};
    switch (V.Shape)
    {
        case EGravityShape::Box:
        {
            BoundsMin = -V.HalfExtent;
            BoundsMax = V.HalfExtent;
            AddBox(BoundsMin, BoundsMax, ShapeTint);
            if (!maths::eq_zero(V.BoxFalloffPositive) || !maths::eq_zero(V.BoxFalloffNegative))
            {
                LVec3F const InnerMin{-V.HalfExtent + V.BoxFalloffNegative};
                LVec3F const InnerMax{V.HalfExtent - V.BoxFalloffPositive};
                if (InnerMin.x < InnerMax.x && InnerMin.y < InnerMax.y && InnerMin.z < InnerMax.z)
                {
                    AddBox(InnerMin, InnerMax, InnerTint);
                }
            }
            break;
        }
        case EGravityShape::Sphere:
        {
            f32 const MaxScale{maths::max(maths::abs(Transform.s.x), maths::max(maths::abs(Transform.s.y), maths::abs(Transform.s.z)))};
            BoundsMin = LVec3F{-V.Radius};
            BoundsMax = LVec3F{V.Radius};
            DebugDrawer->AddSphere({.Tint=ShapeTint, .Center=Transform.t, .Radius=V.Radius * MaxScale});
            if (V.SphereFalloff > 0.0f && V.SphereFalloff < V.Radius)
            {
                DebugDrawer->AddSphere({.Tint=InnerTint, .Center=Transform.t, .Radius=(V.Radius - V.SphereFalloff) * MaxScale});
            }
            break;
        }
        case EGravityShape::Convex:
        {
            for (auto const& [Begin, End]: V.Edges)
            {
                if (Begin < V.Corners.size() && End < V.Corners.size())
                {
                    AddLine(V.Corners[Begin], V.Corners[End], ShapeTint);
                }
            }
            if (!V.Corners.empty())
            {
                BoundsMin = V.Corners.front();
                BoundsMax = V.Corners.front();
                for (LVec3F const& Corner: V.Corners)
                {
                    BoundsMin = maths::min(BoundsMin, Corner);
                    BoundsMax = maths::max(BoundsMax, Corner);
                }
            }
            break;
        }
    }

    /* The field: An arrow per cell of a grid through the bounds, as long as the weighted gravity is strong. */
    f32 const Strength{maths::abs(V.Strength)};
    if (!V.bEnabled || !(Strength > 0.0f))
    {
        return;
    }
    constexpr u32 Cells{5};
    LVec3F const Size{BoundsMax - BoundsMin};
    f32 const CellSize{maths::max(Size.x, maths::max(Size.y, Size.z)) / static_cast<f32>(Cells)};
    LColor const ArrowTint{V.Blend == EGravityBlend::Override ? Colors::Yellow : Colors::Orange};
    for (u32 X{0}; X < Cells; ++X)
    {
        for (u32 Y{0}; Y < Cells; ++Y)
        {
            for (u32 Z{0}; Z < Cells; ++Z)
            {
                LVec3F const Local{BoundsMin + Size * (LVec3F{static_cast<f32>(X), static_cast<f32>(Y), static_cast<f32>(Z)} + 0.5f) / static_cast<f32>(Cells)};
                f32 const Weight{V.ComputeWeight(Local)};
                if (!(Weight > 0.0f))
                {
                    continue;
                }
                LVec3F const Field{Transform.r * (V.ComputeField(Local) * Weight)};
                f32 const Magnitude{maths::magnitude(Field)};
                if (!(Magnitude > 1.0e-4f))
                {
                    continue;
                }
                f32 const MaxScale{maths::max(maths::abs(Transform.s.x), maths::max(maths::abs(Transform.s.y), maths::abs(Transform.s.z)))};
                DebugDrawer->AddRay({
                    .Tint=ArrowTint,
                    .Value={
                        .origin = ToWorld(Local),
                        .direction = LWorldVec3{Field / Magnitude},
                        .magnitude = static_cast<LWorldReal>(CellSize * MaxScale * 0.8f * maths::min(Magnitude / Strength, 1.0f)),
                        },
                    });
            }
        }
    }
}
#endif /* JAFG_WITH_EDITOR */
