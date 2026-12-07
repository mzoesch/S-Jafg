// Copyright mzoesch. All rights reserved.

#pragma once

#include "Framework/ActorComponent.h"
#include "Framework/Actor.h"
#include "Framework/RigidComponent.h"
#include "Jgc/Framework/InteractableComponent.h"
#include "Vehicle.generated.h"

namespace Jafg
{

class AStaticMeshComponent;
class AAvatarComponent;
class AEyeComponent;
class AMeshSceneAnimationComponent;

} /* ~Namespace Jafg */

namespace Jgc
{

enum struct EVehicle
{
    Identity,
    Dynamic3D,
};

//# Where the seat of a vehicle is in turning for someone who gets in or out. @see AVehicleComponent::SeatClip
enum struct EVehicleSeatTurn: u8
{
    None,
    //# The seat turns to where it is got on and off. Then the driver gets on (or off).
    Out,
    //# The driver sits down (or gets up).
    Pause,
    //# The seat turns back.
    Back,
};

//#
//# A vehicle that one driver can drive. Interacting with it gets the instigator in as the driver (see #GetIn).
//#
//# The actor of a vehicle is an avatar of its own: It needs an #Jafg::AAvatarComponent, and usually an
//# #Jafg::AEyeComponent (the view from outside) and an #AVehicleInputComponent (the controls). While seated,
//# the actor of the driver is attached to the vehicle (on its seat, see #SetSeat) and the controller of the driver
//# possesses the vehicle. It keeps looking out of the head of the driver (see #GetDriverEye) until it switches to
//# the eye of the vehicle (see #AVehicleInputComponent::ToggleView).
//#
//# The vehicle is simulated as the convex hull of its mesh. If the actor has colliders for its details (see
//# #Jafg::AColliderComponent, e.g., the interior of a ship), the hull is a #Jafg::EPhysicsLayer::Hull: Large bodies
//# collide with the hull, characters and props with the colliders. Usually the seat is the interaction part (see
//# #SetInteractionPart), so that the vehicle is entered there.
//#
DECLARE_JAFG_CLASS()
class JGC_API AVehicleComponent : public AInteractableComponent
{
    GENERATED_CLASS_BODY()

protected:

    DEFAULT_WORLD_CONSTRUCTORS_BODY(AVehicleComponent)
    {
        this->bTick = true;
        this->bPhysicsTick = true;
    }

public:

    virtual void OnAttach(Jafg::AActor& Owner) override;
    virtual void OnGarbage(Jafg::EJxxRecordTearDownReason Reason) override;
    virtual void ParentTick(f32 Dt) override;
    virtual void ParentPhysicsTick(f32 Dt, bool bFollowup) override;

    virtual bool CanInteract(Jafg::AAvatarComponent const& Instigator) const override;
    //# @see #GetIn
    virtual bool Interact(Jafg::AAvatarComponent& Instigator) override;
    virtual LString GetInteractionText() const override;

    //#
    //# Gets an avatar in: If the vehicle has a #SeatClip, the seat turns toward it first (the avatar waits, frozen),
    //# then it sits down (see #Enter), then the seat turns back with it. Else it enters at once.
    //# @return False if it cannot get in (the seat is taken, someone else is getting in, or no avatar).
    //#
    bool GetIn(Jafg::AAvatarComponent& Avatar);
    //#
    //# Gets the driver out: If the vehicle has a #SeatClip, the seat turns with it first, then it gets up (see #Exit),
    //# then the seat turns back. Else it leaves at once.
    //# @return False if there is no driver or it is already getting out.
    //#
    bool GetOut();
    NODISCARD FORCEINLINE constexpr EVehicleSeatTurn GetSeatTurn() const noexcept { return this->SeatTurn; }
    //#
    //# Whether the driver controls the vehicle (see #AVehicleInputComponent): Seated, with the seat at rest. Not while
    //# the seat still turns to the front after getting in, and no longer from the moment it gets out (see #GetOut).
    //#
    NODISCARD FORCEINLINE bool IsDriverInControl() const noexcept { return this->HasDriver() && this->SeatTurn == EVehicleSeatTurn::None; }

    //#
    //# The clip of the #Jafg::AMeshSceneAnimationComponent of the actor that turns the seat to where it is got on and
    //# off (e.g., "ExitPilotSeat" turns the pilot seat of the SVS26 around). Played forwards before the driver sits
    //# down or gets up, backwards afterwards. Empty (or no such clip): Getting in and out is at once.
    //#
    CLASS_FIELD(EditorEditable)
    LString SeatClip;
    //# How long the seat waits between the driver sitting down (or getting up) and turning back. In seconds.
    CLASS_FIELD(EditorEditable)
    f32 SeatPause{ 0.3f };

    NODISCARD FORCEINLINE bool HasDriver() const noexcept { return !!this->GetDriver(); }
    //# The avatar of the driver. It is not possessed while driving; its controller possesses this vehicle.
    NODISCARD Jafg::AAvatarComponent* GetDriver() const noexcept;
    //#
    //# Seat an avatar as the driver: Its movement is frozen, its actor is attached to the seat of this vehicle (or
    //# where it is, if there is no seat), and its controller possesses the avatar of this vehicle instead. The
    //# avatar of this vehicle looks out of the eye of the driver (see #GetDriverEye).
    //# @return False if the seat is taken or this vehicle has no avatar.
    //#
    bool Enter(Jafg::AAvatarComponent& NewDriver);
    //#
    //# Let the driver leave. It is detached where it entered (relative to this vehicle), keeps the velocity of this
    //# vehicle, and its controller possesses it again.
    //#
    void Exit();

    //#
    //# Where the driver sits: Its root is attached to #InSeat (a component of this actor, e.g., a chair), at
    //# #Translation and #Rotation relative to it (e.g., the feet in front of the chair). Null: The driver is attached
    //# where it stands.
    //#
    void SetSeat(Jafg::ASceneComponent* InSeat, LWorldVec3 const& Translation = maths::zero_vector<LWorldVec3>, LWorldQuat const& Rotation = maths::identity<LWorldQuat>) noexcept;
    NODISCARD Jafg::ASceneComponent* GetSeat() const noexcept;
    //#
    //# The eye that the driver looks out of while seated (first person): The first eye of its actor that is
    //# #Jafg::AEyeComponent::bFirstPerson, else the eye of its avatar. Null without a driver.
    //#
    NODISCARD Jafg::AEyeComponent* GetDriverEye() const noexcept;
    //#
    //# Where the seated driver looks, relative to where it sits (e.g., around the cockpit). Turns its head eye (see
    //# #Jafg::ACharacterMovementComponent::SetEyeRotationOverride). Identity: Straight ahead. Forgotten on #Exit.
    //#
    void SetDriverLook(LWorldQuat const& Rotation) noexcept;

    NODISCARD FORCEINLINE constexpr EVehicle GetVehicleType() const noexcept { return this->Vehicle; }
    //# Can only be set if this component has not yet been initialized.
    FORCEINLINE constexpr void SetVehicleType(EVehicle Type) noexcept
    {
        check(!this->IsOwningActorValid())
        check(this->Vehicle == EVehicle::Identity)
        this->Vehicle = Type;
    }

    NODISCARD Jafg::AStaticMeshComponent const& GetVehicleMesh() const;
    NODISCARD Jafg::AStaticMeshComponent& GetMutableVehicleMesh();

    //# The rigid component that this vehicle manipulates.
    NODISCARD Jafg::ARigidComponent& GetRigidComponent() noexcept
    {
        return this->GetOwningActor().GetRootComponent<Jafg::ARigidComponent>();
    }
    NODISCARD Jafg::ARigidComponent const& GetRigidComponent() const noexcept
    {
        return this->GetOwningActor().GetRootComponent<Jafg::ARigidComponent>();
    }

    void AddThrust(LVec3F const& Thrust, bool bUserInput);
    void AddTorque(LVec3F const& Torque, bool bUserInput);

    //# Inertial dampeners brake the vehicle while it is not thrusting or turning.
    NODISCARD FORCEINLINE constexpr bool AreDampenersEngaged() const noexcept { return this->bDampeners; }
    FORCEINLINE constexpr void SetDampenersEngaged(bool bEngaged) noexcept { this->bDampeners = bEngaged; }
    //# In meters per second.
    NODISCARD f32 GetSpeed() const noexcept;

private:

    //# The animation component that plays #SeatClip. Null if there is no seat clip.
    NODISCARD Jafg::AMeshSceneAnimationComponent* GetSeatAnimation() const noexcept;
    //# Plays #SeatClip forwards (1) or backwards (-1), turning around where it is.
    void PlaySeatClip(f32 Direction) const;
    //# Advances the turn of the seat (see #EVehicleSeatTurn).
    void TickSeatTurn(f32 Dt);
    //# The avatar that waits for the seat to get in. Null if none.
    NODISCARD Jafg::AAvatarComponent* GetBoarding() const noexcept;
    //# Lets the avatar that waits to get in go again.
    void ReleaseBoarding() noexcept;

    EVehicle Vehicle{ EVehicle::Identity };
    std::size_t bLastUserThrust{};
    std::size_t bLastUserTorque{};

    bool bDampeners{ true };
    Jafg::AAvatarComponent* Driver{};
    //# Where the driver entered, relative to the root of this vehicle. Where it leaves.
    LWorldTrans DriverEntry{ maths::identity<LWorldTrans> };

    Jafg::ASceneComponent* Seat{};
    LWorldVec3 SeatTranslation{ maths::zero_vector<LWorldVec3> };
    LWorldQuat SeatRotation{ maths::identity<LWorldQuat> };
    //# The avatar of this vehicle while driven. Kept, because the actor no longer finds it while it is torn down.
    Jafg::AAvatarComponent* DrivenAvatar{};

    EVehicleSeatTurn SeatTurn{ EVehicleSeatTurn::None };
    //# Whether the seat turns for the driver to get out. Else for #Boarding to get in.
    bool bSeatTurnGetsOut{};
    //# Waits for the seat to get in, frozen.
    Jafg::AAvatarComponent* Boarding{};
    //# The time left of #SeatPause.
    f32 SeatPauseRemaining{};
};

} /* ~Namespace Jgc */
