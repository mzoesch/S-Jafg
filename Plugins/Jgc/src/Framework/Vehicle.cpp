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

void Jgc::AVehicleComponent::ParentPhysicsTick(f32 Dt, bool bFollowup)
{
    Super::ParentPhysicsTick(Dt, bFollowup);

    /* Without dampeners the vehicle keeps drifting and turning. */
    if (auto Rigid{this->GetRigidComponent().GetRigidObject()}; this->bDampeners && Rigid.IsActive())
    {
        if (this->bLastUserThrust < this->GetEngine().FrameCount)
        {
            constexpr f32 Deceleration = 100.0f;

            LVec3F Direction{Rigid.GetLinearVelocity()};
            f32 V1{maths::squared_magnitude(Direction)};
            if (V1 > 0.0f)
            {
                f32 V2{maths::max(0.0f, V1 - Deceleration * Dt)};
                Rigid.SetLinearVelocity(Direction * (V2/V1));
            }
        }

        if (this->bLastUserTorque < this->GetEngine().FrameCount)
        {
            constexpr f32 Deceleration = 0.01f;

            LVec3F Direction{Rigid.GetAngularVelocity()};
            f32 V1{maths::squared_magnitude(Direction)};
            if (V1 > 0.0f)
            {
                f32 V2{maths::max(0.0f, V1 - Deceleration * Dt)};
                Rigid.SetAngularVelocity(Direction * (V2/V1));
            }
        }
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

void Jgc::AVehicleComponent::AddThrust(LVec3F const& Thrust, bool bUserInput)
{
    auto& Rigid{this->GetRigidComponent()};
    Rigid.GetParentPhysicsSystem().GetBodyInterfaceNoLock().AddLocalForce(Rigid.GetRigidObject().GetID(), Thrust);
    check(Rigid.GetRigidObject().IsActive())
    if (bUserInput)
    {
        this->bLastUserThrust = this->GetEngine().FrameCount;
    }
}

void Jgc::AVehicleComponent::AddTorque(LVec3F const& Torque, bool bUserInput)
{
    auto& Rigid{this->GetRigidComponent()};
    Rigid.GetParentPhysicsSystem().GetBodyInterfaceNoLock().AddLocalTorque(Rigid.GetRigidObject().GetID(), Torque);
    check(Rigid.GetRigidObject().IsActive())
    if (bUserInput)
    {
        this->bLastUserTorque = this->GetEngine().FrameCount;
    }
}
