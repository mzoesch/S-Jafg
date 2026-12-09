// Copyright mzoesch. All rights reserved.

#include "Framework/EyeComponent.h"
#include "Engine/Engine.h"
#include "Framework/PhysicsSystem.h"
#include "Framework/RigidComponent.h"

namespace
{

//# The spring is integrated in steps of at most this length. Keeps stiff springs stable at low frame rates.
inline constexpr f32 MaxSpringStep{ 1.0f / 240.0f };
//# How fast the estimated target velocity follows the measured one. In seconds.
inline constexpr f32 TargetVelocitySmoothing{ 0.08f };

NODISCARD LWorldQuat RotationFromBasis(LVec3F const& Front, LVec3F const& Up) noexcept
{
    LVec3F const Z{maths::normalize(Front)};
    LVec3F Y{Up - Z * maths::dot(Up, Z)};
    f32 const Length{maths::magnitude(Y)};
    Y = Length > 1.0e-6f ? Y / Length : (std::abs(Z.y) < 0.99f ? maths::up_vector<LVec3F> : maths::forward_vector<LVec3F>);
    Y = maths::normalize(Y - Z * maths::dot(Y, Z));
    return maths::normalize(glm::quat_cast(LMat3F{maths::cross(Y, Z), Y, Z}));
}

} /* ~Namespace <Anonymous> */

void Jafg::StepEyeSpring(
      LEyeSpringState& State
    , LEyeSpringSettings const& Settings
    , LWorldQuat const& TargetRotation
    , LVec3F const& TargetVelocity
    , f32 Dt
    ) noexcept
{
    if (Dt <= 0.0f)
    {
        return;
    }

    f32 const Omega{2.0f * maths::pi_f * maths::max(Settings.Frequency, 1.0e-3f)};
    f32 const Zeta{maths::max(Settings.DampingRatio, 0.0f)};
    auto const Steps{static_cast<i32>(std::ceil(Dt / ::MaxSpringStep))};
    f32 const Step{Dt / static_cast<f32>(Steps)};

    /*
     * Integrated relative to the target, so that the numbers stay small and the spring is as precise far away from the
     * origin as close to it. A change of the target velocity since the last frame (an acceleration) shows up as
     * relative velocity.
     */
    LVec3F Offset{State.Offset};
    LVec3F Relative{State.Velocity - TargetVelocity};
    for (i32 Idx{0}; Idx < Steps; ++Idx)
    {
        Relative += (-Omega * Omega * Offset - 2.0f * Zeta * Omega * Relative) * Step;
        Offset += Relative * Step;
    }

    /* Keep the eye inside the ellipsoid around the target. In the space of the target. */
    LVec3F const Max{maths::max(Settings.MaxOffset, LVec3F{1.0e-3f})};
    LVec3F const Local{maths::inverse(TargetRotation) * Offset};
    LVec3F const Scaled{Local / Max};
    if (f32 const Extent{maths::magnitude(Scaled)}; Extent > 1.0f)
    {
        Offset = TargetRotation * (Local / Extent);

        /* Do not keep pushing outwards. Otherwise, the eye sticks to the border after the acceleration ended. */
        LVec3F const Normal{maths::normalize(TargetRotation * (Scaled / Max))};
        if (f32 const Outwards{maths::dot(Relative, Normal)}; Outwards > 0.0f)
        {
            Relative -= Normal * Outwards;
        }
    }

    State.Offset = Offset;
    State.Velocity = TargetVelocity + Relative;
}

void Jafg::StepEyeRotationLag(LWorldQuat& Lag, LVec3F const& AngularVelocity, f32 Speed, f32 MaxAngle, f32 Dt) noexcept
{
    if (Dt <= 0.0f)
    {
        return;
    }

    /* The target turned by this. The presentation does not: Presentation = Lag * Target stays the same. */
    if (f32 const Rate{maths::magnitude(AngularVelocity)}; Rate > 1.0e-6f)
    {
        LWorldQuat const Turn{maths::angle_axis(Rate * Dt, AngularVelocity / Rate)};
        Lag = maths::normalize(Lag * maths::inverse(Turn));
    }

    /* Catch up. */
    Lag = maths::normalize(glm::slerp(Lag, maths::identity<LWorldQuat>, 1.0f - std::exp(-maths::max(Speed, 0.0f) * Dt)));

    f32 const Angle{2.0f * std::acos(maths::clamp(std::abs(Lag.w), 0.0f, 1.0f))};
    if (Angle > MaxAngle && Angle > 0.0f)
    {
        Lag = maths::normalize(glm::slerp(maths::identity<LWorldQuat>, Lag, maths::max(MaxAngle, 0.0f) / Angle));
    }
}

LWorldEye Jafg::AEyeComponent::GetEye() const noexcept
{
    if (!this->bHasPresentation)
    {
        return this->GetTargetEye();
    }
    LWorldTrans const Target{this->GetWorldTransformSlow()};
    return this->MakeEye(Target.t + LWorldVec3{this->Spring.Offset}, this->RotationLag * maths::normalize(Target.r));
}

LWorldEye Jafg::AEyeComponent::GetTargetEye() const noexcept
{
    LWorldTrans const World{this->GetWorldTransformSlow()};
    return this->MakeEye(World.t, World.r);
}

LWorldEye Jafg::AEyeComponent::MakeEye(LWorldVec3 const& Translation, LWorldQuat const& Rotation) const noexcept
{
    LWorldQuat const Normalized{maths::normalize(Rotation)};
    return {
        .vert_fov = this->VertFov,
        .near_frustum = this->NearFrustum,
        .far_frustum = this->FarFrustum,
        .translation = Translation,
        .front = Normalized * maths::forward_vector<LWorldVec3>,
        .up = Normalized * maths::up_vector<LWorldVec3>,
        };
}

void Jafg::AEyeComponent::UpdatePresentation(f32 Dt)
{
    u64 const Frame{this->GetEngine().FrameCount};
    if (this->LastPresentedFrame == Frame)
    {
        return;
    }
    this->LastPresentedFrame = Frame;

    if (!this->IsSprung() && !this->IsRotationLagging())
    {
        this->bHasPresentation = false;
        return;
    }

    LWorldTrans const Target{this->GetWorldTransformSlow()};
    LWorldQuat const TargetRotation{maths::normalize(Target.r)};
    if (!this->bHasPresentation)
    {
        this->SnapPresentation();
        return;
    }
    if (Dt <= 0.0f)
    {
        return;
    }

    LTargetMotion const Motion{this->ComputeTargetMotion(Target, Dt)};

    if (this->IsSprung())
    {
        Jafg::StepEyeSpring(this->Spring, {
            .Frequency = this->SpringFrequency,
            .DampingRatio = this->SpringDampingRatio,
            .MaxOffset = {this->SpringMaxLateral, this->SpringMaxVertical, this->SpringMaxLongitudinal},
            }, TargetRotation, Motion.Linear, Dt);
    }
    else
    {
        this->Spring = {.Offset = LVec3F{0.0f}, .Velocity = Motion.Linear};
    }

    if (this->IsRotationLagging())
    {
        Jafg::StepEyeRotationLag(this->RotationLag, Motion.Angular, this->RotationLagSpeed
            , maths::radians(maths::clamp(this->MaxRotationLag, 0.0f, 180.0f)), Dt);
    }
    else
    {
        this->RotationLag = maths::identity<LWorldQuat>;
    }
}

void Jafg::AEyeComponent::SnapPresentation() noexcept
{
    if (!this->IsSprung() && !this->IsRotationLagging())
    {
        this->bHasPresentation = false;
        return;
    }

    LWorldTrans const Target{this->GetWorldTransformSlow()};
    this->LastTargetTranslation = Target.t;
    this->LastTargetRotation = maths::normalize(Target.r);
    this->EstimatedTargetVelocity = LVec3F{0.0f};
    this->RotationLag = maths::identity<LWorldQuat>;
    /* Moves with the target from the start. Otherwise, it would fall behind a moving target right away. */
    this->Spring = {.Offset = LVec3F{0.0f}, .Velocity = this->ComputeTargetMotion(Target, 0.0f).Linear};
    this->bHasPresentation = true;
}

Jafg::AEyeComponent::LTargetMotion Jafg::AEyeComponent::ComputeTargetMotion(LWorldTrans const& Target, f32 Dt) noexcept
{
    LWorldQuat const Rotation{maths::normalize(Target.r)};
    LWorldVec3 const PreviousTranslation{std::exchange(this->LastTargetTranslation, Target.t)};
    LWorldQuat const PreviousRotation{std::exchange(this->LastTargetRotation, Rotation)};

    /*
     * Simulated bodies only move in physics steps, which are usually not in sync with the frames. Their velocity is
     * exact, while differences of their transform between frames jump. They also do not contain moves that are not
     * physical (e.g., a gimbal that is turned), which the presentation follows rigidly.
     */
    ASceneComponent* Top{this};
    while (ASceneComponent* Parent{Top->GetTransformParent()})
    {
        Top = Parent;
    }
    if (auto* Rigid{Top->As<ARigidComponent>()}; Rigid && Rigid->IsAddedToSimulation())
    {
        auto Interface{Rigid->GetParentPhysicsSystem().GetBodyInterfaceNoLock()};
        auto const Id{Rigid->GetRigidObject().GetID()};
        return {.Linear = Interface.GetPointVelocity(Id, Target.t), .Angular = Interface.GetAngularVelocity(Id)};
    }

    if (Dt <= 0.0f)
    {
        return {.Linear = this->EstimatedTargetVelocity, .Angular = LVec3F{0.0f}};
    }

    LVec3F const Measured{LVec3F{Target.t - PreviousTranslation} / Dt};
    this->EstimatedTargetVelocity += (Measured - this->EstimatedTargetVelocity) * (1.0f - std::exp(-Dt / ::TargetVelocitySmoothing));

    /* The turn of this frame as an angular velocity. */
    LVec3F Angular{0.0f};
    LWorldQuat Turn{maths::normalize(Rotation * maths::inverse(PreviousRotation))};
    if (Turn.w < 0.0f)
    {
        Turn = -Turn;
    }
    if (f32 const Angle{2.0f * std::acos(maths::clamp(Turn.w, 0.0f, 1.0f))}; Angle > 1.0e-6f)
    {
        LVec3F const Axis{maths::normalize(LVec3F{Turn.x, Turn.y, Turn.z})};
        Angular = Axis * (Angle / Dt);
    }

    return {.Linear = this->EstimatedTargetVelocity, .Angular = Angular};
}

void Jafg::AEyeComponent::_AddViewer(APersonaController& Viewer)
{
    if (this->ViewerCount++ == 0)
    {
        /* Nobody advanced the presentation while nobody looked. */
        this->SnapPresentation();
        this->OnViewStarted(Viewer);
    }
}

void Jafg::AEyeComponent::_RemoveViewer(APersonaController& Viewer)
{
    check(this->ViewerCount > 0)
    if (--this->ViewerCount == 0)
    {
        this->OnViewEnded(Viewer);
    }
}

LWorldEye Jafg::AEyeComponent::BlendEyes(LWorldEye const& From, LWorldEye const& To, f32 Alpha) noexcept
{
    f32 const T{maths::clamp(Alpha, 0.0f, 1.0f)};
    LWorldQuat const Rotation{glm::slerp(
          ::RotationFromBasis(LVec3F{From.front}, LVec3F{From.up})
        , ::RotationFromBasis(LVec3F{To.front}, LVec3F{To.up})
        , T
        )};
    return {
        .vert_fov = From.vert_fov + (To.vert_fov - From.vert_fov) * T,
        .near_frustum = From.near_frustum + (To.near_frustum - From.near_frustum) * T,
        .far_frustum = From.far_frustum + (To.far_frustum - From.far_frustum) * T,
        .translation = From.translation + (To.translation - From.translation) * static_cast<LWorldReal>(T),
        .front = Rotation * maths::forward_vector<LWorldVec3>,
        .up = Rotation * maths::up_vector<LWorldVec3>,
        };
}

LWorldQuat Jafg::AEyeComponent::RotationOf(LWorldEye const& Eye) noexcept
{
    return ::RotationFromBasis(LVec3F{Eye.front}, LVec3F{Eye.up});
}

LWorldEye Jafg::AEyeComponent::ZoomEye(LWorldEye const& Eye, LViewZoom const& Zoom) noexcept
{
    if (Zoom.IsIdentity())
    {
        return Eye;
    }

    LWorldVec3 const Front{maths::normalize(Eye.front)};
    /* Right on the screen, as the view matrix makes it (#maths::look_at). */
    LWorldVec3 const Right{maths::normalize(maths::cross(Front, Eye.up))};
    LWorldVec3 const Up{maths::cross(Right, Front)};
    LWorldReal const TanHalf{maths::tan(Eye.vert_fov * 0.5_r)};

    LWorldEye Result{Eye};
    Result.front = maths::normalize(Front
        + Right * (static_cast<LWorldReal>(Zoom.Center.x) * TanHalf)
        + Up * (static_cast<LWorldReal>(Zoom.Center.y) * TanHalf));
    /* The up of the eye, without the part along the new front. */
    Result.up = maths::normalize(Up - Result.front * maths::dot(Up, Result.front));
    Result.vert_fov = 2.0_r * maths::atan(TanHalf / static_cast<LWorldReal>(maths::max(Zoom.Magnification, 1.0f)));
    return Result;
}

Jafg::AEyeComponent* Jafg::AEyeComponent::FindFirstEyeIn(ASceneComponent const& Root) noexcept
{
    if (auto* Eye{const_cast<ASceneComponent&>(Root).As<AEyeComponent>()})
    {
        return Eye;
    }
    for (auto const& Child: Root.GetChildren())
    {
        if (auto* Eye{FindFirstEyeIn(*Child)})
        {
            return Eye;
        }
    }
    return nullptr;
}
