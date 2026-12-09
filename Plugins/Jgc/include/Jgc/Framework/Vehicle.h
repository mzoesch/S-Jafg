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
//# An axis that the thrusters of a vehicle push along (linear) or turn around (angular). In the frame of the vehicle:
//# +X is left, +Y is up and +Z is forward. Each axis has its own inertial dampener (see
//# #AVehicleComponent::SetDampenerEngaged).
//#
enum struct EVehicleAxis: u8
{
    //# Left (+) and right (-).
    X,
    //# Up (+) and down (-).
    Y,
    //# Forward (+) and backward (-).
    Z,
    //# Around X: The nose up and down.
    Pitch,
    //# Around Y: The nose left and right.
    Yaw,
    //# Around Z: The top left and right.
    Roll,

    Count,
};

namespace VehicleAxis
{

inline constexpr std::array<EVehicleAxis, 6> All{EVehicleAxis::X, EVehicleAxis::Y, EVehicleAxis::Z, EVehicleAxis::Pitch, EVehicleAxis::Yaw, EVehicleAxis::Roll};

NODISCARD FORCEINLINE constexpr bool IsLinear(EVehicleAxis const Axis) noexcept { return Axis <= EVehicleAxis::Z; }
//# The component of a vector in the frame of the vehicle (0 for X and Pitch, 1 for Y and Yaw, 2 for Z and Roll).
NODISCARD FORCEINLINE constexpr std::size_t GetComponent(EVehicleAxis const Axis) noexcept { return std::to_underlying(Axis) % 3uz; }
//# For people, e.g., "Left / Right" or "Pitch".
NODISCARD JGC_API LStringView GetDisplayName(EVehicleAxis Axis) noexcept;

} /* ~Namespace VehicleAxis */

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
//# Flight: Thrusters push the vehicle along its three axes and turn it around them (see #EVehicleAxis). Each gives an
//# acceleration (e.g., #ForwardThrust), whatever the mass of the vehicle. The driver asks for thrust in every frame (see
//# #AddThrustInput and #AddTurnInput); every physics tick turns that into a change of velocity. An axis that the driver
//# does not push along has its inertial dampener (if engaged) stop the vehicle along it: Its thrusters cancel the
//# velocity along that axis, and the gravity too, so that the vehicle holds still (e.g., hovers above a planet) as far
//# as the thrusters can. While a dampener of an angular axis is engaged, turning holds a rate (e.g., #MaxPitchRate)
//# instead of speeding up forever. Without dampeners, the vehicle keeps drifting and turning.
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

    //#
    //# Asks for thrust in this frame, in the frame of the vehicle (+X left, +Y up, +Z forward). Each component in
    //# [-1, 1]: The share of the thrusters that push that way. Adds up within a frame (e.g., one call per key) and is
    //# forgotten in the next one. Every physics tick of this frame applies it.
    //#
    void AddThrustInput(LVec3F const& Thrust) noexcept;
    //# As #AddThrustInput, for turning: Pitch (nose up), yaw (nose right) and roll (top right), each in [-1, 1].
    void AddTurnInput(LVec3F const& Turn) noexcept;
    //# What #AddThrustInput asked for in this frame, clamped. Zero in a frame without input.
    NODISCARD LVec3F GetThrustInput() const noexcept;
    //# What #AddTurnInput asked for in this frame, clamped. Zero in a frame without input.
    NODISCARD LVec3F GetTurnInput() const noexcept;

    //#
    //# The inertial dampener of an axis: While the driver does not push along (or turn around) it, the thrusters stop
    //# the vehicle along it, against gravity too. All are engaged by default.
    //#
    NODISCARD FORCEINLINE constexpr bool IsDampenerEngaged(EVehicleAxis Axis) const noexcept { return !!(this->Dampeners & GetDampenerBit(Axis)); }
    void SetDampenerEngaged(EVehicleAxis Axis, bool bEngaged);
    FORCEINLINE void ToggleDampener(EVehicleAxis Axis) { this->SetDampenerEngaged(Axis, !this->IsDampenerEngaged(Axis)); }
    NODISCARD FORCEINLINE constexpr bool AreAllDampenersEngaged() const noexcept { return this->Dampeners == AllDampeners; }
    NODISCARD FORCEINLINE constexpr bool IsAnyDampenerEngaged() const noexcept { return this->Dampeners != 0u; }
    NODISCARD FORCEINLINE constexpr u32 GetEngagedDampenerCount() const noexcept { return static_cast<u32>(std::popcount(this->Dampeners)); }
    void SetAllDampenersEngaged(bool bEngaged);
    //# Engages every dampener if any is disengaged. Disengages all if all are engaged.
    void ToggleAllDampeners();
    //# When a dampener was engaged or disengaged.
    MULTI_EVENT_DECL_VERBOSE(AVehicleComponent, OnDampenersChanged)

    //# Thrusters. The acceleration that each gives the vehicle, whatever its mass. In m/s^2.
    CLASS_FIELD(EditorEditable)
    f32 ForwardThrust{ 40.0f };
    CLASS_FIELD(EditorEditable)
    f32 BackwardThrust{ 25.0f };
    //# To the left and to the right each.
    CLASS_FIELD(EditorEditable)
    f32 LateralThrust{ 25.0f };
    //# Hovering in gravity needs more than its strength (9.81 m/s^2 on earth).
    CLASS_FIELD(EditorEditable)
    f32 UpThrust{ 30.0f };
    CLASS_FIELD(EditorEditable)
    f32 DownThrust{ 25.0f };
    //# How fast the vehicle starts and stops turning. In degrees per second squared.
    CLASS_FIELD(EditorEditable)
    f32 PitchAcceleration{ 120.0f };
    CLASS_FIELD(EditorEditable)
    f32 YawAcceleration{ 120.0f };
    CLASS_FIELD(EditorEditable)
    f32 RollAcceleration{ 180.0f };
    //# While the dampener of the axis is engaged, turning holds this rate. Without it, turning speeds up. In degrees per second.
    CLASS_FIELD(EditorEditable)
    f32 MaxPitchRate{ 60.0f };
    CLASS_FIELD(EditorEditable)
    f32 MaxYawRate{ 60.0f };
    CLASS_FIELD(EditorEditable)
    f32 MaxRollRate{ 90.0f };

    //# The acceleration that the thrusters of an axis give toward its positive (or negative) side. In m/s^2 (linear) or rad/s^2.
    NODISCARD f32 GetThrust(EVehicleAxis Axis, bool bPositive) const noexcept;

    //# In meters per second.
    NODISCARD f32 GetSpeed() const noexcept;

    //# Standard gravity, what 1 g is. In m/s^2.
    static constexpr f32 StandardGravity{ 9.80665f };
    //#
    //# What pulls the vehicle (see #Jafg::ASupremePolicies::GetGravityAt, times its gravity factor), as of the last
    //# physics tick. In world space, in m/s^2.
    //#
    NODISCARD FORCEINLINE constexpr LVec3F const& GetGravity() const noexcept { return this->Gravity; }
    //# How fast the velocity changes, smoothed over about #AccelerationSmoothing. In world space, in m/s^2.
    NODISCARD FORCEINLINE constexpr LVec3F const& GetAcceleration() const noexcept { return this->Acceleration; }
    //#
    //# The acceleration without gravity: What pushes the vehicle (thrusters, collisions) and what the crew feels (what
    //# an accelerometer shows). Zero in free fall, one g upward while hovering on earth. In world space, in m/s^2.
    //#
    NODISCARD FORCEINLINE constexpr LVec3F const& GetProperAcceleration() const noexcept { return this->ProperAcceleration; }
    //# The g-force on the vehicle: #GetProperAcceleration in g.
    NODISCARD f32 GetGForce() const noexcept { return maths::magnitude(this->ProperAcceleration) / StandardGravity; }
    //# The highest #GetGForce within about the last #PeakGForceHoldTime.
    NODISCARD FORCEINLINE constexpr f32 GetPeakGForce() const noexcept { return this->PeakGForce; }
    //# How fast the angular velocity changes, smoothed as #GetAcceleration. In world space, in rad/s^2.
    NODISCARD FORCEINLINE constexpr LVec3F const& GetAngularAcceleration() const noexcept { return this->AngularAcceleration; }
    //#
    //# How much of the thrusters of an axis worked in the last physics tick: In [-1, 1], negative for the ones of the
    //# negative side (e.g., right for X).
    //#
    NODISCARD FORCEINLINE constexpr f32 GetThrustOutput(EVehicleAxis Axis) const noexcept { return this->ThrustOutput[std::to_underlying(Axis)]; }
    //# The thrust upward over the weight (#UpThrust over the strength of gravity). Infinite without gravity.
    NODISCARD f32 GetThrustToWeight() const noexcept;

    //# The time over which #GetAcceleration and friends are smoothed. In seconds.
    static constexpr f32 AccelerationSmoothing{ 0.15f };
    //# How long #GetPeakGForce holds a peak. In seconds.
    static constexpr f32 PeakGForceHoldTime{ 3.0f };

private:

    static constexpr u8 AllDampeners{ (1u << std::to_underlying(EVehicleAxis::Count)) - 1u };
    NODISCARD static FORCEINLINE constexpr u8 GetDampenerBit(EVehicleAxis Axis) noexcept { return static_cast<u8>(1u << std::to_underlying(Axis)); }
    void SetDampeners(u8 NewDampeners);

    //# Updates the measured accelerations from the velocities at the start of this physics tick. Before #Gravity changes.
    void Measure(LVec3F const& Velocity, LVec3F const& AngularVelocity, f32 Dt) noexcept;
    //# Fires the thrusters for the input and the dampeners. @return Whether the vehicle was pushed.
    bool Steer(Jafg::LPhysicsBody const& Body, LVec3F const& Velocity, LVec3F const& AngularVelocity, f32 Dt);
    //# The rate that turning holds while the dampener of #Axis is engaged. In rad/s.
    NODISCARD f32 GetMaxTurnRate(EVehicleAxis Axis) const noexcept;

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

    //# Of the frame of #ThrustInput and #TurnInput. Input of older frames is forgotten.
    std::size_t InputFrame{ static_cast<std::size_t>(-1) };
    LVec3F ThrustInput{ 0.0f };
    LVec3F TurnInput{ 0.0f };
    //# A bit for each engaged dampener (see #GetDampenerBit).
    u8 Dampeners{ AllDampeners };

    //# See #GetThrustOutput.
    std::array<f32, std::to_underlying(EVehicleAxis::Count)> ThrustOutput{};
    LVec3F Gravity{ 0.0f };
    LVec3F Acceleration{ 0.0f };
    LVec3F ProperAcceleration{ 0.0f };
    LVec3F AngularAcceleration{ 0.0f };
    f32 PeakGForce{};
    //# The time since the peak of #PeakGForce. In seconds.
    f32 PeakGForceAge{};
    //# The velocities at the start of the last physics tick, if it was measured.
    std::optional<std::pair<LVec3F, LVec3F>> LastVelocities;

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
