// Copyright mzoesch. All rights reserved.

#include "Jgc/Framework/Vehicle.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Framework/AvatarComponent.h"
#include "Framework/EyeComponent.h"
#include "Framework/MovementComponent.h"
#include "Framework/CharacterMovementComponent.h"
#include "Framework/PersonaController.h"
#include "Framework/PhysicsBody.h"
#include "Framework/PhysicsSystem.h"
#include "Framework/StaticMeshComponent.h"
#include "Framework/ColliderComponent.h"
#include "Framework/MeshSceneAnimationComponent.h"
#include "Framework/SupremePolicies.h"

namespace
{

//# Whether a collider for the details of a vehicle is below #Comp.
NODISCARD bool HasColliders(Jafg::ASceneComponent const& Comp) noexcept
{
    for (auto const& Child: Comp.GetChildren())
    {
        if (auto const* Collider{Jafg::DynamicCast<Jafg::AColliderComponent>(&*Child)}; Collider && Collider->GetPhysicsLayer() == Jafg::EPhysicsLayer::Detail)
        {
            return true;
        }
        if (::HasColliders(*Child))
        {
            return true;
        }
    }
    return false;
}

} /* ~Namespace <Anonymous> */

void Jgc::AVehicleComponent::OnAttach(Jafg::AActor& Owner)
{
    Super::OnAttach(Owner);
    check(Owner.HasRootComponent() && Owner.GetRootComponent().IsA<Jafg::ARigidComponent>())

    check(this->GetVehicleType() != EVehicle::Identity)
    switch (this->GetVehicleType())
    {
        case EVehicle::Dynamic3D:
        {
            auto& Rigid{this->GetRigidComponent()};
            check(!Rigid.IsAddedToSimulation())
            Rigid.SetPhysicsMotion(Jafg::EPhysicsMotion::Dynamic);
            /* With colliders, characters and props collide with those instead (e.g., to walk inside). */
            Rigid.SetPhysicsLayer(::HasColliders(Rigid) ? Jafg::EPhysicsLayer::Hull : Jafg::EPhysicsLayer::Dynamic);
            Rigid.MakeConvex(this->GetMutableVehicleMesh().GetMutableMesh());
            Rigid.AddToSimulation(Jafg::ESimulationAddingBehavior::Activate);
            /* No drag in space: Only the dampeners (see #Steer) slow the vehicle down. */
            Jafg::LPhysicsBody Body{Rigid.GetRigidObject()};
            Body.SetLinearDamping(0.0f);
            Body.SetAngularDamping(0.0f);

            break;
        }
        default:
        {
            checkNoEntry()
        }
    }
}

void Jgc::AVehicleComponent::OnGarbage(Jafg::EJxxRecordTearDownReason Reason)
{
    if (Reason == Jafg::EJxxRecordTearDownReason::Default)
    {
        if (this->HasDriver())
        {
            this->Exit();
        }
        this->ReleaseBoarding();
    }
    /* Everything else is torn down as well. */
    this->Driver = nullptr;
    this->DrivenAvatar = nullptr;
    this->Boarding = nullptr;
    this->SeatTurn = EVehicleSeatTurn::None;

    Super::OnGarbage(Reason);
}

bool Jgc::AVehicleComponent::CanInteract(Jafg::AAvatarComponent const& Instigator) const
{
    return Super::CanInteract(Instigator) && !this->HasDriver() && !this->GetBoarding() && this->GetOwningAvatar();
}

bool Jgc::AVehicleComponent::Interact(Jafg::AAvatarComponent& Instigator)
{
    return this->GetIn(Instigator);
}

void Jgc::AVehicleComponent::ParentTick(f32 Dt)
{
    Super::ParentTick(Dt);
    this->TickSeatTurn(Dt);
}

bool Jgc::AVehicleComponent::GetIn(Jafg::AAvatarComponent& Avatar)
{
    if (this->HasDriver() || this->GetBoarding() || !this->GetOwningAvatar())
    {
        return false;
    }
    if (!this->GetSeatAnimation())
    {
        return this->Enter(Avatar);
    }

    LOG_VERBOSE(LogJgc, "[{}]: [{}] gets in. Turning the seat out.", this->GetNameAsString(), Avatar.GetOwningActor().GetNameAsString())
    /* Waits where it is until the seat faces it. */
    if (auto* Movement{Avatar.GetOwningActor().GetComponent<Jafg::AMovementComponent>()})
    {
        Movement->ClearIntent();
        Movement->SetFrozen(true);
    }
    this->Boarding = &Avatar;
    this->bSeatTurnGetsOut = false;
    this->SeatTurn = EVehicleSeatTurn::Out;
    this->PlaySeatClip(1.0f);
    return true;
}

bool Jgc::AVehicleComponent::GetOut()
{
    if (!this->HasDriver() || (this->SeatTurn != EVehicleSeatTurn::None && this->bSeatTurnGetsOut))
    {
        return false;
    }
    if (!this->GetSeatAnimation())
    {
        this->Exit();
        return true;
    }

    LOG_VERBOSE(LogJgc, "[{}]: [{}] gets out. Turning the seat out.", this->GetNameAsString(), this->Driver->GetOwningActor().GetNameAsString())
    /* From wherever the seat is, e.g., while it still turns back after getting in. */
    this->bSeatTurnGetsOut = true;
    this->SeatTurn = EVehicleSeatTurn::Out;
    this->PlaySeatClip(1.0f);
    return true;
}

Jafg::AMeshSceneAnimationComponent* Jgc::AVehicleComponent::GetSeatAnimation() const noexcept
{
    if (this->SeatClip.empty() || !this->IsOwningActorValid())
    {
        return nullptr;
    }
    auto* Animation{this->GetOwningActor().GetComponent<Jafg::AMeshSceneAnimationComponent>()};
    return Animation && Animation->FindClip(this->SeatClip) ? Animation : nullptr;
}

void Jgc::AVehicleComponent::PlaySeatClip(f32 Direction) const
{
    if (auto* Animation{this->GetSeatAnimation()})
    {
        Animation->Play(this->SeatClip, {.BlendTime = 0.0f, .Rate = Direction, .bLoop = false, .bRestart = false});
    }
}

void Jgc::AVehicleComponent::TickSeatTurn(f32 Dt)
{
    if (this->SeatTurn == EVehicleSeatTurn::None)
    {
        return;
    }

    Jafg::AMeshSceneAnimationComponent* const Animation{this->GetSeatAnimation()};
    Jafg::LAnimationPlayer const* const Player{Animation ? Animation->FindPlayer(this->SeatClip) : nullptr};
    /* Whoever waits gets in or out once the seat faces out. */
    auto const TurnedOut{[this]
    {
        if (this->bSeatTurnGetsOut)
        {
            this->Exit();
        }
        else if (Jafg::AAvatarComponent* const Avatar{this->GetBoarding()})
        {
            this->Boarding = nullptr;
            if (!this->Enter(*Avatar))
            {
                if (auto* Movement{Avatar->GetOwningActor().GetComponent<Jafg::AMovementComponent>()})
                {
                    Movement->SetFrozen(false);
                }
            }
        }
    }};

    if (!Player)
    {
        /* The clip is gone (e.g., the parts were reset in the editor). At once then. */
        if (this->SeatTurn == EVehicleSeatTurn::Out)
        {
            TurnedOut();
        }
        this->SeatTurn = EVehicleSeatTurn::None;
        return;
    }

    switch (this->SeatTurn)
    {
    case EVehicleSeatTurn::Out:
    {
        if (Player->GetCurrentRate() < 0.0f)
        {
            /* It turned back on its own (something blocks it, see AMeshSceneAnimationComponent::BlockedBehavior). */
            LOG_VERBOSE(LogJgc, "[{}]: The seat was blocked. Nobody gets {}.", this->GetNameAsString(), this->bSeatTurnGetsOut ? "out" : "in")
            this->ReleaseBoarding();
            this->SeatTurn = EVehicleSeatTurn::Back;
            return;
        }
        if (Player->HasCurrentClipFinished())
        {
            TurnedOut();
            this->SeatTurn = EVehicleSeatTurn::Pause;
            this->SeatPauseRemaining = this->SeatPause;
        }
        return;
    }
    case EVehicleSeatTurn::Pause:
    {
        this->SeatPauseRemaining -= Dt;
        if (this->SeatPauseRemaining <= 0.0f)
        {
            this->PlaySeatClip(-1.0f);
            this->SeatTurn = EVehicleSeatTurn::Back;
        }
        return;
    }
    case EVehicleSeatTurn::Back:
    {
        if (Player->HasCurrentClipFinished())
        {
            if (Player->GetCurrentRate() > 0.0f)
            {
                /* Blocked on the way back, it turned out again. Back once more. */
                this->PlaySeatClip(-1.0f);
                return;
            }
            this->SeatTurn = EVehicleSeatTurn::None;
        }
        return;
    }
    default:
    {
        return;
    }
    }
}

Jafg::AAvatarComponent* Jgc::AVehicleComponent::GetBoarding() const noexcept
{
    return this->Boarding && Jafg::IsValidFast(this->GetOuter(), this->Boarding) ? this->Boarding : nullptr;
}

void Jgc::AVehicleComponent::ReleaseBoarding() noexcept
{
    if (Jafg::AAvatarComponent* const Avatar{this->GetBoarding()})
    {
        if (auto* Movement{Avatar->GetOwningActor().GetComponent<Jafg::AMovementComponent>()})
        {
            Movement->SetFrozen(false);
        }
    }
    this->Boarding = nullptr;
}

f32 Jgc::AVehicleComponent::GetSpeed() const noexcept
{
    auto const& Rigid{this->GetRigidComponent()};
    return Rigid.IsAddedToSimulation() ? maths::magnitude(Rigid.GetRigidObject().GetLinearVelocity()) : 0.0f;
}

LString Jgc::AVehicleComponent::GetInteractionText() const
{
    return "Enter";
}

Jafg::AAvatarComponent* Jgc::AVehicleComponent::GetDriver() const noexcept
{
    return this->Driver && Jafg::IsValidFast(this->GetOuter(), this->Driver) ? this->Driver : nullptr;
}

bool Jgc::AVehicleComponent::Enter(Jafg::AAvatarComponent& NewDriver)
{
    if (this->HasDriver())
    {
        LOG_VERBOSE(LogJgc, "[{}]: [{}] cannot enter. The seat is taken by [{}]."
            , this->GetNameAsString(), NewDriver.GetOwningActor().GetNameAsString(), this->Driver->GetOwningActor().GetNameAsString()
            )
        return false;
    }

    Jafg::AAvatarComponent* const VehicleAvatar{this->GetOwningAvatar()};
    if (!VehicleAvatar)
    {
        LOG_WARNING(LogJgc, "[{}]: Cannot be entered. [{}] has no [{}]."
            , this->GetNameAsString(), this->GetOwningActor().GetNameAsString(), algo::type_name<Jafg::AAvatarComponent>()
            )
        return false;
    }

    auto& DriverActor{NewDriver.GetOwningActor()};
    /* Where it leaves again. */
    LWorldTrans const Root{this->GetRigidComponent().GetWorldTransformSlow()};
    LWorldTrans const Entry{DriverActor.GetRootComponent().GetWorldTransformSlow()};
    LWorldQuat const InverseRootRotation{maths::inverse(Root.r)};
    Jafg::ASceneComponent* const DriverSeat{this->GetSeat()};
    if (!DriverActor.AttachTo(DriverSeat ? *DriverSeat : this->GetRigidComponent()))
    {
        return false;
    }

    LOG_VERBOSE(LogJgc, "[{}]: [{}] enters.", this->GetNameAsString(), DriverActor.GetNameAsString())
    this->Driver = &NewDriver;
    this->DrivenAvatar = VehicleAvatar;
    this->DriverEntry = LWorldTrans{
        .t = (InverseRootRotation * (Entry.t - Root.t)) / Root.s,
        .r = InverseRootRotation * Entry.r,
        .s = Entry.s,
        };

    auto* Movement{DriverActor.GetComponent<Jafg::AMovementComponent>()};
    if (Movement)
    {
        Movement->ClearIntent();
        Movement->SetFrozen(true);
    }
    if (DriverSeat)
    {
        LWorldTrans const SeatWorld{DriverSeat->GetWorldTransformSlow()};
        LWorldVec3 const Location{SeatWorld.t + SeatWorld.r * (SeatWorld.s * this->SeatTranslation)};
        LWorldQuat const Rotation{maths::normalize(SeatWorld.r * this->SeatRotation)};
        if (Movement)
        {
            Movement->Teleport(Location, Rotation);
        }
        else
        {
            DriverActor.GetRootComponent().SetWorldTranslationByTeleport(Location);
            DriverActor.GetRootComponent().SetWorldRotatorByTeleport(Rotation);
        }
    }

    /* The driver hands its controls over to the vehicle. */
    if (auto* Ctrl{NewDriver.GetController()})
    {
        Ctrl->Possess(VehicleAvatar);
    }
    /* Keeps looking out of its head. */
    VehicleAvatar->SetEye(this->GetDriverEye());

    return true;
}

void Jgc::AVehicleComponent::SetSeat(Jafg::ASceneComponent* InSeat, LWorldVec3 const& Translation, LWorldQuat const& Rotation) noexcept
{
    check(!InSeat || !this->IsOwningActorValid() || &InSeat->GetOwningActor() == &this->GetOwningActor())
    this->Seat = InSeat;
    this->SeatTranslation = Translation;
    this->SeatRotation = Rotation;
}

Jafg::ASceneComponent* Jgc::AVehicleComponent::GetSeat() const noexcept
{
    return this->Seat && Jafg::IsValidFast(this->GetOuter(), this->Seat) ? this->Seat : nullptr;
}

void Jgc::AVehicleComponent::SetDriverLook(LWorldQuat const& Rotation) noexcept
{
    if (Jafg::AAvatarComponent const* const Avatar{this->GetDriver()})
    {
        if (auto* Character{Avatar->GetOwningActor().GetComponent<Jafg::ACharacterMovementComponent>()})
        {
            Character->SetEyeRotationOverride(Rotation);
        }
    }
}

Jafg::AEyeComponent* Jgc::AVehicleComponent::GetDriverEye() const noexcept
{
    Jafg::AAvatarComponent const* const Avatar{this->GetDriver()};
    if (!Avatar)
    {
        return nullptr;
    }
    Jafg::AEyeComponent* FirstPerson{};
    Avatar->ForEachEye([&FirstPerson](Jafg::AEyeComponent& Eye)
    {
        if (!FirstPerson && Eye.bFirstPerson)
        {
            FirstPerson = &Eye;
        }
    });
    return FirstPerson ? FirstPerson : Avatar->GetEye();
}

void Jgc::AVehicleComponent::Exit()
{
    Jafg::AAvatarComponent* const OldDriver{this->GetDriver()};
    this->Driver = nullptr;
    if (!OldDriver)
    {
        return;
    }

    auto& DriverActor{OldDriver->GetOwningActor()};
    LOG_VERBOSE(LogJgc, "[{}]: [{}] exits.", this->GetNameAsString(), DriverActor.GetNameAsString())

    /* Back where it entered, relative to this vehicle (it may have moved since). */
    LWorldTrans const Root{this->GetRigidComponent().GetWorldTransformSlow()};
    LWorldVec3 const Location{Root.t + Root.r * (Root.s * this->DriverEntry.t)};
    LWorldQuat const Rotation{maths::normalize(Root.r * this->DriverEntry.r)};
    DriverActor.Detach(Jafg::EAttachmentRule::KeepWorld);

    if (auto* Character{DriverActor.GetComponent<Jafg::ACharacterMovementComponent>()})
    {
        Character->SetEyeRotationOverride({});
    }
    if (auto* Movement{DriverActor.GetComponent<Jafg::AMovementComponent>()})
    {
        Movement->SetFrozen(false);
        Movement->Teleport(Location, Rotation);
        if (auto const& Rigid{this->GetRigidComponent()}; Rigid.IsAddedToSimulation())
        {
            Movement->SetVelocity(const_cast<Jafg::ARigidComponent&>(Rigid).GetParentPhysicsSystem().GetBodyInterfaceNoLock()
                .GetPointVelocity(Rigid.GetRigidObject().GetID(), Location));
        }
    }
    else
    {
        DriverActor.GetRootComponent().SetWorldTranslationByTeleport(Location);
        DriverActor.GetRootComponent().SetWorldRotatorByTeleport(Rotation);
    }

    Jafg::AAvatarComponent* const VehicleAvatar{std::exchange(this->DrivenAvatar, nullptr)};
    if (VehicleAvatar && Jafg::IsValidFast(this->GetOuter(), VehicleAvatar))
    {
        /* The eye of the driver is not part of this vehicle anymore. */
        VehicleAvatar->SetEye(nullptr);
        if (auto* Ctrl{VehicleAvatar->GetController()})
        {
            Ctrl->Possess(OldDriver);
        }
    }
}

LStringView Jgc::VehicleAxis::GetDisplayName(EVehicleAxis const Axis) noexcept
{
    switch (Axis)
    {
    case EVehicleAxis::X:       return "Left / Right";
    case EVehicleAxis::Y:       return "Up / Down";
    case EVehicleAxis::Z:       return "Forward / Back";
    case EVehicleAxis::Pitch:   return "Pitch";
    case EVehicleAxis::Yaw:     return "Yaw";
    case EVehicleAxis::Roll:    return "Roll";
    default:                    return "Unknown";
    }
}

void Jgc::AVehicleComponent::AddThrustInput(LVec3F const& Thrust) noexcept
{
    if (std::size_t const Frame{this->GetEngine().FrameCount}; this->InputFrame != Frame)
    {
        this->InputFrame = Frame;
        this->ThrustInput = LVec3F{0.0f};
        this->TurnInput = LVec3F{0.0f};
    }
    this->ThrustInput += Thrust;
}

void Jgc::AVehicleComponent::AddTurnInput(LVec3F const& Turn) noexcept
{
    if (std::size_t const Frame{this->GetEngine().FrameCount}; this->InputFrame != Frame)
    {
        this->InputFrame = Frame;
        this->ThrustInput = LVec3F{0.0f};
        this->TurnInput = LVec3F{0.0f};
    }
    this->TurnInput += Turn;
}

LVec3F Jgc::AVehicleComponent::GetThrustInput() const noexcept
{
    if (this->InputFrame != this->GetEngine().FrameCount)
    {
        return LVec3F{0.0f};
    }
    return LVec3F{maths::clamp(this->ThrustInput.x, -1.0f, 1.0f), maths::clamp(this->ThrustInput.y, -1.0f, 1.0f), maths::clamp(this->ThrustInput.z, -1.0f, 1.0f)};
}

LVec3F Jgc::AVehicleComponent::GetTurnInput() const noexcept
{
    if (this->InputFrame != this->GetEngine().FrameCount)
    {
        return LVec3F{0.0f};
    }
    return LVec3F{maths::clamp(this->TurnInput.x, -1.0f, 1.0f), maths::clamp(this->TurnInput.y, -1.0f, 1.0f), maths::clamp(this->TurnInput.z, -1.0f, 1.0f)};
}

void Jgc::AVehicleComponent::SetDampenerEngaged(EVehicleAxis const Axis, bool const bEngaged)
{
    u8 const Bit{GetDampenerBit(Axis)};
    this->SetDampeners(bEngaged ? static_cast<u8>(this->Dampeners | Bit) : static_cast<u8>(this->Dampeners & ~Bit));
}

void Jgc::AVehicleComponent::SetAllDampenersEngaged(bool const bEngaged)
{
    this->SetDampeners(bEngaged ? AllDampeners : u8{0});
}

void Jgc::AVehicleComponent::ToggleAllDampeners()
{
    this->SetAllDampenersEngaged(!this->AreAllDampenersEngaged());
}

void Jgc::AVehicleComponent::SetDampeners(u8 const NewDampeners)
{
    if (this->Dampeners == NewDampeners)
    {
        return;
    }
    this->Dampeners = NewDampeners;
    LOG_VERBOSE(LogJgc, "[{}]: Inertial dampeners engaged: [{}/{}] (mask {:#04x})."
        , this->GetNameAsString(), this->GetEngagedDampenerCount(), VehicleAxis::All.size(), this->Dampeners)

    /*
     * A vehicle that its dampeners held still may have fallen asleep. Without the dampener (e.g., of the up axis), it
     * has to fall again.
     */
    if (this->IsOwningActorValid())
    {
        if (auto& Rigid{this->GetRigidComponent()}; Rigid.IsAddedToSimulation())
        {
            Rigid.GetParentPhysicsSystem().GetBodyInterfaceNoLock().ActivateBody(Rigid.GetRigidObject().GetID());
        }
    }
    this->OnDampenersChanged.Broadcast();
}

f32 Jgc::AVehicleComponent::GetThrust(EVehicleAxis const Axis, bool const bPositive) const noexcept
{
    f32 Result{};
    switch (Axis)
    {
    case EVehicleAxis::X:       Result = this->LateralThrust; break;
    case EVehicleAxis::Y:       Result = bPositive ? this->UpThrust : this->DownThrust; break;
    case EVehicleAxis::Z:       Result = bPositive ? this->ForwardThrust : this->BackwardThrust; break;
    case EVehicleAxis::Pitch:   Result = maths::radians(this->PitchAcceleration); break;
    case EVehicleAxis::Yaw:     Result = maths::radians(this->YawAcceleration); break;
    case EVehicleAxis::Roll:    Result = maths::radians(this->RollAcceleration); break;
    default:                    break;
    }
    return maths::max(Result, 0.0f);
}

f32 Jgc::AVehicleComponent::GetThrustToWeight() const noexcept
{
    f32 const Weight{maths::magnitude(this->Gravity)};
    return Weight > 1.0e-3f ? maths::max(this->UpThrust, 0.0f) / Weight : std::numeric_limits<f32>::infinity();
}

void Jgc::AVehicleComponent::ParentPhysicsTick(f32 Dt, bool bFollowup)
{
    Super::ParentPhysicsTick(Dt, bFollowup);

    auto& Rigid{this->GetRigidComponent()};
    if (!Rigid.IsAddedToSimulation() || !(Dt > 0.0f))
    {
        return;
    }

    Jafg::LPhysicsBody const Body{Rigid.GetRigidObject()};
    LVec3F const Velocity{Body.GetLinearVelocity()};
    LVec3F const AngularVelocity{Body.GetAngularVelocity()};

    /* What pulls it in this step: The gravity of the world and of the volumes around it (see LWorld::ApplyNonUniformGravity). */
    LVec3F NewGravity{0.0f};
    if (auto const* Policies{this->GetWorld().GetSupremePolicies()})
    {
        NewGravity = Policies->GetGravityAt(Body.GetCenterOfMassPosition(), &this->GetOwningActor())
            * Rigid.GetParentPhysicsSystem().GetBodyInterfaceNoLock().GetGravityFactor(Body.GetID());
    }

    this->Measure(Velocity, AngularVelocity, Dt);
    this->Gravity = NewGravity;
    (void)this->Steer(Body, Velocity, AngularVelocity, Dt);
}

void Jgc::AVehicleComponent::Measure(LVec3F const& Velocity, LVec3F const& AngularVelocity, f32 const Dt) noexcept
{
    if (this->LastVelocities)
    {
        /* Over the last step. Gravity is still the one of that step. */
        LVec3F const Linear{(Velocity - this->LastVelocities->first) / Dt};
        LVec3F const Angular{(AngularVelocity - this->LastVelocities->second) / Dt};
        f32 const Blend{1.0f - std::exp(-Dt / AccelerationSmoothing)};
        this->Acceleration += (Linear - this->Acceleration) * Blend;
        this->ProperAcceleration += ((Linear - this->Gravity) - this->ProperAcceleration) * Blend;
        this->AngularAcceleration += (Angular - this->AngularAcceleration) * Blend;
    }
    this->LastVelocities = std::pair{Velocity, AngularVelocity};

    this->PeakGForceAge += Dt;
    if (f32 const GForce{this->GetGForce()}; GForce >= this->PeakGForce || this->PeakGForceAge > PeakGForceHoldTime)
    {
        this->PeakGForce = GForce;
        this->PeakGForceAge = 0.0f;
    }
}

bool Jgc::AVehicleComponent::Steer(Jafg::LPhysicsBody const& Body, LVec3F const& Velocity, LVec3F const& AngularVelocity, f32 const Dt)
{
    bool const bInControl{this->IsDriverInControl()};
    LVec3F const Thrust{bInControl ? this->GetThrustInput() : LVec3F{0.0f}};
    LVec3F const Turn{bInControl ? this->GetTurnInput() : LVec3F{0.0f}};
    /* Around the axes of the vehicle: The nose goes up around -X, right around -Y, and the top goes right around +Z. */
    LVec3F const TurnAround{-Turn.x, -Turn.y, Turn.z};

    this->ThrustOutput.fill(0.0f);
    /* A sleeping vehicle rests (e.g., landed, or held still by its dampeners). Only the driver wakes it up. */
    if (!Body.IsActive() && Thrust == LVec3F{0.0f} && Turn == LVec3F{0.0f})
    {
        return false;
    }

    /* Everything along and around the axes of the vehicle. */
    LWorldQuat const Rotation{Body.GetRotation()};
    LWorldQuat const Inverse{maths::inverse(Rotation)};
    LVec3F const LocalVelocity{Inverse * LWorldVec3{Velocity}};
    LVec3F const LocalAngularVelocity{Inverse * LWorldVec3{AngularVelocity}};
    LVec3F const LocalGravity{Inverse * LWorldVec3{this->Gravity}};

    LVec3F LinearChange{0.0f};
    LVec3F AngularChange{0.0f};
    for (EVehicleAxis const Axis: VehicleAxis::All)
    {
        std::size_t const Component{VehicleAxis::GetComponent(Axis)};
        bool const bLinear{VehicleAxis::IsLinear(Axis)};
        f32 const Input{bLinear ? Thrust[static_cast<i32>(Component)] : TurnAround[static_cast<i32>(Component)]};
        f32 const Current{bLinear ? LocalVelocity[static_cast<i32>(Component)] : LocalAngularVelocity[static_cast<i32>(Component)]};
        f32 const Positive{this->GetThrust(Axis, true)};
        f32 const Negative{this->GetThrust(Axis, false)};
        bool const bDamped{this->IsDampenerEngaged(Axis)};

        /* The acceleration that is asked for, before the thrusters limit it. */
        f32 Wanted{0.0f};
        if (Input != 0.0f)
        {
            if (!bLinear && bDamped)
            {
                /* The dampener holds the rate that the input asks for, instead of turning faster and faster. */
                Wanted = (Input * this->GetMaxTurnRate(Axis) - Current) / Dt;
            }
            else
            {
                Wanted = Input * (Input > 0.0f ? Positive : Negative);
            }
        }
        else if (bDamped)
        {
            /* Stop along the axis: Cancel the velocity, and what gravity adds to it in this step. */
            Wanted = -(Current / Dt + (bLinear ? LocalGravity[static_cast<i32>(Component)] : 0.0f));
        }

        f32 const Applied{maths::clamp(Wanted, -Negative, Positive)};
        f32 const Capacity{Applied >= 0.0f ? Positive : Negative};
        this->ThrustOutput[std::to_underlying(Axis)] = Capacity > 0.0f ? Applied / Capacity : 0.0f;
        (bLinear ? LinearChange : AngularChange)[static_cast<i32>(Component)] = Applied * Dt;
    }

    if (LinearChange == LVec3F{0.0f} && AngularChange == LVec3F{0.0f})
    {
        return false;
    }
    auto& Rigid{this->GetRigidComponent()};
    Rigid.GetParentPhysicsSystem().GetBodyInterfaceNoLock().AddLinearAndAngularVelocity(Body.GetID()
        , LVec3F{Rotation * LWorldVec3{LinearChange}}
        , LVec3F{Rotation * LWorldVec3{AngularChange}}
        );
    return true;
}

f32 Jgc::AVehicleComponent::GetMaxTurnRate(EVehicleAxis const Axis) const noexcept
{
    switch (Axis)
    {
    case EVehicleAxis::Pitch:   return maths::radians(maths::max(this->MaxPitchRate, 0.0f));
    case EVehicleAxis::Yaw:     return maths::radians(maths::max(this->MaxYawRate, 0.0f));
    case EVehicleAxis::Roll:    return maths::radians(maths::max(this->MaxRollRate, 0.0f));
    default:                    return 0.0f;
    }
}

Jafg::AStaticMeshComponent const& Jgc::AVehicleComponent::GetVehicleMesh() const
{
    check(std::accumulate(
          this->GetOwningActor().GetRootComponent().GetChildren().begin()
        , this->GetOwningActor().GetRootComponent().GetChildren().end()
        , 0u
        , [](std::size_t Count, auto const& Comp)
    {
        return Count + (Comp->template IsA<Jafg::AStaticMeshComponent>() ? 1u : 0u);
    }) == 1u)
    return this->GetOwningActor().GetRootComponent().GetComponentChecked<Jafg::AStaticMeshComponent>();
}

Jafg::AStaticMeshComponent& Jgc::AVehicleComponent::GetMutableVehicleMesh()
{
    check(std::accumulate(
          this->GetOwningActor().GetRootComponent().GetChildren().begin()
        , this->GetOwningActor().GetRootComponent().GetChildren().end()
        , 0u
        , [](std::size_t Count, auto const& Comp)
    {
        return Count + (Comp->template IsA<Jafg::AStaticMeshComponent>() ? 1u : 0u);
    }) == 1u)
    return this->GetOwningActor().GetRootComponent().GetComponentChecked<Jafg::AStaticMeshComponent>();
}
