// Copyright mzoesch. All rights reserved.

#include "Framework/ColliderComponent.h"
#include "Framework/Actor.h"
#include "Framework/RigidComponent.h"
#include "Framework/StaticMeshComponent.h"
#include "Rhi/StaticMesh.h"
#include "PhysicsForeignCore.h"

#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>

namespace
{

FORCEINLINE JPH::RVec3 ToJoltR(LWorldVec3 const& V) noexcept { return JPH::RVec3{V.x, V.y, V.z}; }
FORCEINLINE JPH::Quat ToJolt(LWorldQuat const& Q) noexcept { return JPH::Quat{Q.x, Q.y, Q.z, Q.w}; }
FORCEINLINE LWorldVec3 FromJoltR(JPH::RVec3Arg V) noexcept { return LWorldVec3{V.GetX(), V.GetY(), V.GetZ()}; }
FORCEINLINE LWorldQuat FromJolt(JPH::QuatArg Q) noexcept { return LWorldQuat{Q.GetX(), Q.GetY(), Q.GetZ(), Q.GetW()}; }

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

//# A point of a piece in the space of the collider, scaled by the world scale of the collider.
NODISCARD FORCEINLINE JPH::Float3 TransformPoint(LWorldTrans const& Piece, LWorldReal ColliderScale, LVec3F const& Point) noexcept
{
    LWorldVec3 const P{(Piece.r * (Piece.s * LWorldVec3{Point}) + Piece.t) * ColliderScale};
    return JPH::Float3{static_cast<f32>(P.x), static_cast<f32>(P.y), static_cast<f32>(P.z)};
}

//# @see Jafg::Detail::CharacterBodyUserDataTag
NODISCARD u64 MakeBodyUserData(Jafg::AColliderComponent& Comp) noexcept
{
    u64 const Result{reinterpret_cast<u64>(static_cast<Jafg::AActorComponent*>(&Comp))};
    check((Result & Jafg::Detail::CharacterBodyUserDataTag) == 0)
    return Result;
}

NODISCARD LWorldReal GetUniformWorldScale(Jafg::AColliderComponent const& Comp) noexcept
{
    LWorldVec3 const Scale{Comp.GetWorldScaleSlow()};
    if (maths::abs(Scale.x - Scale.y) > 1.0e-4f || maths::abs(Scale.x - Scale.z) > 1.0e-4f)
    {
        LOG_WARNING(LogPhysics, "[{}]: Colliders need a uniform world scale, but it is [{}, {}, {}]. Using the first one."
            , Comp.GetNameAsString(), Scale.x, Scale.y, Scale.z
            )
    }
    return Scale.x;
}

//# Creates the body at the current world transform of the collider and adds it to the simulation.
NODISCARD Jafg::LPhysicsBody CreateBody(Jafg::AColliderComponent& Comp, JPH::RefConst<JPH::Shape> const& Shape)
{
    LWorldTrans const World{Comp.GetWorldTransformSlow()};
    JPH::BodyCreationSettings Settings{
          Shape
        , ::ToJoltR(World.t)
        , ::ToJolt(maths::normalize(World.r))
        , static_cast<JPH::EMotionType>(Comp.GetPhysicsMotion())
        , std::to_underlying(Comp.GetPhysicsLayer())
        };
    Settings.mUserData = ::MakeBodyUserData(Comp);
    if (Comp.GetPhysicsMotion() != Jafg::EPhysicsMotion::Static)
    {
        /* Kinematic bodies are never pushed, but need a mass. Triangles cannot compute one. */
        Settings.mOverrideMassProperties = JPH::EOverrideMassProperties::MassAndInertiaProvided;
        Settings.mMassPropertiesOverride.SetMassAndInertiaOfSolidBox(JPH::Vec3::sReplicate(1.0f), 1000.0f);
    }

    JPH::BodyInterface& Interface{Comp.GetParentPhysicsSystem()->GetBodyInterfaceNoLock()};
    JPH::Body* const Body{Interface.CreateBody(Settings)};
    if (!Body)
    {
        LOG_FATAL(LogPhysics, "[{}]: Out of bodies.", Comp.GetNameAsString())
    }
    Interface.AddBody(Body->GetID(), JPH::EActivation::DontActivate);
    return Jafg::LPhysicsBody::FromNative(Body);
}

} /* ~Namespace <Anonymous> */

void Jafg::AColliderComponent::OnGarbage(EJxxRecordTearDownReason Reason)
{
    Super::OnGarbage(Reason);
    this->ClearShape();
}

void Jafg::AColliderComponent::ParentPhysicsTick(f32 Dt, bool bFollowup)
{
    Super::ParentPhysicsTick(Dt, bFollowup);

    if (!this->Body.IsValid() || this->Motion != EPhysicsMotion::Kinematic || Dt <= 0.0f)
    {
        return;
    }

    JPH::BodyInterface& Interface{this->GetParentPhysicsSystem()->GetBodyInterfaceNoLock()};
    JPH::BodyID const Id{this->Body->GetID()};
    LWorldTrans const Target{this->ComputeTargetTransform(Dt)};
    LWorldQuat const TargetRotation{maths::normalize(Target.r)};

    JPH::RVec3 Position;
    JPH::Quat Rotation;
    Interface.GetPositionAndRotation(Id, Position, Rotation);
    LWorldReal const Distance{maths::magnitude(Target.t - ::FromJoltR(Position))};
    f32 const Turn{maths::abs(::ToJolt(TargetRotation).Dot(Rotation))};

    if (Distance > static_cast<LWorldReal>(this->TeleportDistance))
    {
        Interface.SetPositionAndRotation(Id, ::ToJoltR(Target.t), ::ToJolt(TargetRotation), JPH::EActivation::DontActivate);
        Interface.SetLinearAndAngularVelocity(Id, JPH::Vec3::sZero(), JPH::Vec3::sZero());
        return;
    }

    /* Resting colliders fall asleep. Moving them once more brings them to a halt first. */
    if (Distance < static_cast<LWorldReal>(1.0e-5) && Turn > 1.0f - 1.0e-7f && !Interface.IsActive(Id))
    {
        return;
    }

    Interface.MoveKinematic(Id, ::ToJoltR(Target.t), ::ToJolt(TargetRotation), Dt);
}

LWorldTrans Jafg::AColliderComponent::ComputeTargetTransform(f32 Dt) const
{
    check(this->IsOwningActorValid())

    ASceneComponent const& Root{this->GetOwningActor().GetRootComponent()};
    if (&Root == this)
    {
        return this->GetWorldTransformSlow();
    }

    /* Relative to the root. Independent of where the root is. */
    LWorldTrans Relative{this->GetLocalTransform()};
    for (ASceneComponent const* It{this->GetParent()}; It && It != &Root; It = It->GetParent())
    {
        Relative = ApplyParentTransform(It->GetLocalTransform(), Relative);
    }

    LWorldTrans RootWorld{Root.GetWorldTransformSlow()};

    /*
     * A simulated root moves in the step after this tick. Its component is only updated after all steps of a frame,
     * so the body is asked. Where it will be is extrapolated from its current velocities, the way that the
     * simulation integrates them. Forces of this step and collisions are missed, which is about a few millimeters.
     */
    if (auto const* Rigid{DynamicCast<ARigidComponent>(&Root)}; Rigid && Rigid->IsAddedToSimulation())
    {
        JPH::BodyInterface const& Interface{Rigid->GetParentPhysicsSystem()->GetBodyInterfaceNoLock()};
        JPH::BodyID const Id{Rigid->GetRigidObject()->GetID()};
        if (Interface.GetMotionType(Id) != JPH::EMotionType::Static)
        {
            JPH::RVec3 Position;
            JPH::Quat Rotation;
            Interface.GetPositionAndRotation(Id, Position, Rotation);
            JPH::RVec3 const CenterOfMass{Interface.GetCenterOfMassPosition(Id)};
            JPH::Vec3 LinearVelocity;
            JPH::Vec3 AngularVelocity;
            Interface.GetLinearAndAngularVelocity(Id, LinearVelocity, AngularVelocity);

            JPH::Quat NextRotation{Rotation};
            if (f32 const Angle{AngularVelocity.Length() * Dt}; Angle > 1.0e-7f)
            {
                NextRotation = (JPH::Quat::sRotation(AngularVelocity.Normalized(), Angle) * Rotation).Normalized();
            }
            JPH::RVec3 const NextCenterOfMass{CenterOfMass + LinearVelocity * Dt};
            JPH::RVec3 const NextPosition{NextCenterOfMass + NextRotation * (Rotation.Conjugated() * JPH::Vec3{Position - CenterOfMass})};

            RootWorld.t = ::FromJoltR(NextPosition);
            RootWorld.r = ::FromJolt(NextRotation);
        }
    }

    return ApplyParentTransform(RootWorld, Relative);
}

void Jafg::AColliderComponent::SetPhysicsLayer(EPhysicsLayer InLayer)
{
    check(!this->Body.IsValid() && "Make the shape again after changing the layer.")
    this->Layer = InLayer;
}

void Jafg::AColliderComponent::SetPhysicsMotion(EPhysicsMotion InMotion)
{
    check(!this->Body.IsValid() && "Make the shape again after changing the motion.")
    check(InMotion != EPhysicsMotion::Dynamic && "Colliders are not simulated. Use a rigid component.")
    this->Motion = InMotion;
}

void Jafg::AColliderComponent::MakeShape(std::span<LColliderPiece const> Pieces, f32 ConvexRadius /* = Physx::DefaultConvexRadius */)
{
    STAT_FUNCTION()
    check(Tasks::IsOnMasterThread())

    LWorldReal const Scale{::GetUniformWorldScale(*this)};

    struct LSubShape final
    {
        JPH::RefConst<JPH::Shape> Shape;
        JPH::Vec3 Position{JPH::Vec3::sZero()};
        JPH::Quat Rotation{JPH::Quat::sIdentity()};
    };
    TArray<LSubShape> SubShapes;
    /* The shape of all pieces that were made, if they are the same. */
    std::optional<EColliderShape> Made;
    auto const AddSubShape{[&](EColliderShape Kind, LSubShape&& SubShape)
    {
        Made = !Made || *Made == Kind ? Kind : EColliderShape::Compound;
        SubShapes.push_back(std::move(SubShape));
    }};
    /* Boxes and spheres keep their transform. The points of meshes are moved to where they belong. */
    auto const ToSubShape{[Scale](LWorldTrans const& Transform, JPH::RefConst<JPH::Shape> Shape)
    {
        LWorldVec3 const Position{Transform.t * Scale};
        return LSubShape{
            .Shape = std::move(Shape),
            .Position = JPH::Vec3{static_cast<f32>(Position.x), static_cast<f32>(Position.y), static_cast<f32>(Position.z)},
            .Rotation = ::ToJolt(maths::normalize(Transform.r)),
            };
    }};

    /* The triangles of all triangle pieces go into one mesh. */
    JPH::VertexList Vertices;
    JPH::IndexedTriangleList Triangles;

    for (LColliderPiece const& Piece: Pieces)
    {
        switch (Piece.Shape)
        {
        case EColliderShape::Triangles:
        {
            check(Piece.Mesh)
            LStaticMesh& Mesh{*Piece.Mesh};
            if (!Mesh.HasTraceGeometry())
            {
                LOG_WARNING(LogPhysics, "[{}]: Mesh has no triangles on the host. Consider loading it with [EStaticMeshStateBits::Triangles]."
                    , Mesh.GetSource()
                    )
                Mesh.BringToState(EStaticMeshStateBits::Triangles);
            }

            auto const Base{static_cast<JPH::uint32>(Vertices.size())};
            Vertices.reserve(Vertices.size() + Mesh.GetTracePositions().size());
            for (LVec3F const& Position: Mesh.GetTracePositions())
            {
                Vertices.push_back(::TransformPoint(Piece.Transform, Scale, Position));
            }
            TArray<u32> const& Indices{Mesh.GetTraceIndices()};
            Triangles.reserve(Triangles.size() + Indices.size() / 3);
            for (std::size_t Idx{0}; Idx + 2 < Indices.size(); Idx += 3)
            {
                Triangles.emplace_back(Base + Indices[Idx + 0], Base + Indices[Idx + 1], Base + Indices[Idx + 2]);
            }
            break;
        }

        case EColliderShape::Convex:
        {
            check(Piece.Mesh)
            LStaticMesh& Mesh{*Piece.Mesh};
            if (!Mesh.HasConvex())
            {
                LOG_WARNING(LogPhysics, "[{}]: Mesh has no convex hull. Consider loading the mesh with [EStaticMeshStateBits::Convex]."
                    , Mesh.GetSource()
                    )
                Mesh.ReloadConvex();
                check(Mesh.HasConvex())
            }

            JPH::Array<JPH::Vec3> Points;
            Points.reserve(Mesh.GetConvexHull().size());
            for (LVec3F const& Point: Mesh.GetConvexHull())
            {
                Points.emplace_back(JPH::Vec3{::TransformPoint(Piece.Transform, Scale, Point)});
            }

            JPH::ConvexHullShapeSettings const Settings{Points, ConvexRadius};
            JPH::ShapeSettings::ShapeResult const Result{Settings.Create()};
            if (Result.HasError())
            {
                /* E.g., a flat piece. */
                LOG_ERROR(LogPhysics, "[{}]: Failed to make a convex hull of [{}]. Skipping it: {}."
                    , this->GetNameAsString(), Mesh.GetSource(), Result.GetError().c_str()
                    )
                break;
            }
            AddSubShape(EColliderShape::Convex, LSubShape{.Shape = Result.Get()});
            break;
        }

        case EColliderShape::Box:
        {
            LVec3F const HalfExtent{Piece.HalfExtent * maths::abs(LVec3F{Piece.Transform.s}) * static_cast<f32>(Scale)};
            if (HalfExtent.x <= 0.0f || HalfExtent.y <= 0.0f || HalfExtent.z <= 0.0f)
            {
                LOG_ERROR(LogPhysics, "[{}]: A box must have a size, but its half extent is [{}, {}, {}]. Skipping it."
                    , this->GetNameAsString(), HalfExtent.x, HalfExtent.y, HalfExtent.z
                    )
                break;
            }
            /* The convex radius is clamped to the smallest half extent. */
            JPH::BoxShapeSettings const Settings{JPH::Vec3{HalfExtent.x, HalfExtent.y, HalfExtent.z}, ConvexRadius};
            AddSubShape(EColliderShape::Box, ToSubShape(Piece.Transform, Settings.Create().Get()));
            break;
        }

        case EColliderShape::Sphere:
        {
            LVec3F const PieceScale{maths::abs(LVec3F{Piece.Transform.s})};
            f32 const MaxScale{maths::max(PieceScale.x, maths::max(PieceScale.y, PieceScale.z))};
            if (MaxScale - maths::min(PieceScale.x, maths::min(PieceScale.y, PieceScale.z)) > 1.0e-4f * MaxScale)
            {
                LOG_WARNING(LogPhysics, "[{}]: Spheres need a uniform scale, but it is [{}, {}, {}]. Using the largest one."
                    , this->GetNameAsString(), PieceScale.x, PieceScale.y, PieceScale.z
                    )
            }
            f32 const Radius{Piece.Radius * MaxScale * static_cast<f32>(Scale)};
            if (Radius <= 0.0f)
            {
                LOG_ERROR(LogPhysics, "[{}]: A sphere must have a size, but its radius is [{}]. Skipping it.", this->GetNameAsString(), Radius)
                break;
            }
            AddSubShape(EColliderShape::Sphere, ToSubShape(Piece.Transform, new JPH::SphereShape{Radius}));
            break;
        }

        default:
            checkNoEntry()
        }
    }

    if (!Triangles.empty())
    {
        std::size_t const TriangleCount{Triangles.size()};
        JPH::MeshShapeSettings const Settings{std::move(Vertices), std::move(Triangles)};
        if (JPH::ShapeSettings::ShapeResult const Result{Settings.Create()}; Result.HasError())
        {
            LOG_ERROR(LogPhysics, "[{}]: Failed to make a triangle mesh of [{}] triangles. Skipping it: {}."
                , this->GetNameAsString(), TriangleCount, Result.GetError().c_str()
                )
        }
        else
        {
            AddSubShape(EColliderShape::Triangles, LSubShape{.Shape = Result.Get()});
        }
    }

    if (SubShapes.empty())
    {
        LOG_WARNING(LogPhysics, "[{}]: No shape among [{}] pieces. The collider has no shape.", this->GetNameAsString(), Pieces.size())
        this->ClearShape();
        return;
    }

    JPH::RefConst<JPH::Shape> Shape;
    if (SubShapes.size() == 1)
    {
        LSubShape const& Only{SubShapes.front()};
        if (Only.Position.IsNearZero() && Only.Rotation.IsClose(JPH::Quat::sIdentity()))
        {
            Shape = Only.Shape;
        }
        else
        {
            Shape = JPH::RotatedTranslatedShapeSettings{Only.Position, Only.Rotation, Only.Shape.GetPtr()}.Create().Get();
        }
    }
    else
    {
        JPH::StaticCompoundShapeSettings Compound;
        for (LSubShape const& SubShape: SubShapes)
        {
            Compound.AddShape(SubShape.Position, SubShape.Rotation, SubShape.Shape);
        }
        JPH::ShapeSettings::ShapeResult const Result{Compound.Create()};
        if (Result.HasError())
        {
            LOG_ERROR(LogPhysics, "[{}]: Failed to compound [{}] shapes: {}."
                , this->GetNameAsString(), SubShapes.size(), Result.GetError().c_str()
                )
            this->ClearShape();
            return;
        }
        Shape = Result.Get();
    }

    LOG_VERBOSE(LogPhysics, "[{}]: Made [{}] shapes from [{}] pieces.", this->GetNameAsString(), SubShapes.size(), Pieces.size())
    this->ClearShape();
    this->SetBody(::CreateBody(*this, Shape), *Made);
}

void Jafg::AColliderComponent::MakeTriangles(AStaticMeshComponent& Mesh)
{
    check(Mesh.IsMeshValid())
    LColliderPiece const Piece{
        .Shape = EColliderShape::Triangles,
        .Mesh = &Mesh.GetMutableMesh(),
        .Transform = ::MakeRelative(this->GetWorldTransformSlow(), Mesh.GetWorldTransformSlow()),
        };
    this->MakeShape(std::span{&Piece, 1});
}

void Jafg::AColliderComponent::MakeConvex(AStaticMeshComponent& Mesh, f32 ConvexRadius /* = Physx::DefaultConvexRadius */)
{
    check(Mesh.IsMeshValid())
    LColliderPiece const Piece{
        .Shape = EColliderShape::Convex,
        .Mesh = &Mesh.GetMutableMesh(),
        .Transform = ::MakeRelative(this->GetWorldTransformSlow(), Mesh.GetWorldTransformSlow()),
        };
    this->MakeShape(std::span{&Piece, 1}, ConvexRadius);
}

void Jafg::AColliderComponent::ClearShape()
{
    if (this->Body.IsValid())
    {
        JPH::BodyInterface& Interface{this->GetParentPhysicsSystem()->GetBodyInterfaceNoLock()};
        JPH::BodyID const Id{this->Body->GetID()};
        if (Interface.IsAdded(Id))
        {
            Interface.RemoveBody(Id);
        }
        Interface.DestroyBody(Id);
    }
    this->SetBody(nullptr, EColliderShape::None);
}

void Jafg::AColliderComponent::SetBody(LPhysicsBody NewBody, EColliderShape NewShape) noexcept
{
    this->Body = std::move(NewBody);
    this->Shape = NewShape;
}
