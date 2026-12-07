// Copyright mzoesch. All rights reserved.

#pragma once

#include "Framework/ActorComponent.h"
#include "Rhi/Skeleton.h"
#include "CharacterAnimationComponent.generated.h"

namespace Jafg
{

class ACharacterMovementComponent;
class ASkeletalMeshComponent;

} /* ~Namespace Jafg */

namespace Jgc
{

//# What a character does, as far as its animations are concerned.
enum struct ECharacterAnimationState: u8
{
    None,
    Idle,
    Walking,
    Running,
    Sprinting,
    CrouchIdle,
    CrouchWalking,
    Jumping,
    Falling,
    Flying,
    Floating,
    Seated,
};

NODISCARD JGC_API LStringView LexToString(ECharacterAnimationState State) noexcept;

//#
//# Animates the body of a character (its #Jafg::ASkeletalMeshComponent) from its #Jafg::ACharacterMovementComponent.
//#
//# Every tick, the state of the movement (mode, speed relative to the ground, crouching, ...) is mapped to a state and
//# the state to a clip, which is crossfaded in. Clips are found by name; every state has a list of names, the first
//# clip that the body has wins. States without any clip show the rest pose. The names follow the convention of
//# Documentation/Animation.md, e.g., "Locomotion_Running".
//#
//# Locomotion clips are played at the rate that matches the speed of the character (@see #RunningClipSpeed), and
//# backwards when the character moves backwards. The head follows the pitch of the view.
//#
//# Purely cosmetic: Reads the movement, never changes it. Except for the head eye while seated (see #bSeatedEye).
//#
DECLARE_JAFG_CLASS()
class JGC_API ACharacterAnimationComponent: public Jafg::AActorComponent
{
    GENERATED_CLASS_BODY()

protected:

    DEFAULT_WORLD_CONSTRUCTORS_BODY(ACharacterAnimationComponent)
    {
        this->bTick = true;
    }

public:

    virtual void OnGarbage(Jafg::EJxxRecordTearDownReason Reason) override;
    virtual void ParentTick(f32 Dt) override;

    NODISCARD FORCEINLINE constexpr ECharacterAnimationState GetState() const noexcept { return this->State; }

    //# Below this speed relative to the ground the character stands. In m/s.
    CLASS_FIELD(EditorEditable)
    f32 IdleSpeed{ 0.3f };
    //#
    //# From this speed on walking turns into running. In m/s.
    //# Keep #Jafg::ACharacterMovementComponent::WalkSpeed below this times (1 - #SpeedHysteresis), or walking after
    //# a sprint stays in the running state.
    //#
    CLASS_FIELD(EditorEditable)
    f32 RunSpeed{ 3.0f };
    //# From this speed on running turns into sprinting. In m/s.
    CLASS_FIELD(EditorEditable)
    f32 SprintSpeed{ 5.5f };
    //# Speeds have to fall this much below a threshold to go back to the slower state. In [0, 1].
    CLASS_FIELD(EditorEditable)
    f32 SpeedHysteresis{ 0.1f };
    //# Upwards speed that counts as a jump when the ground is left. In m/s.
    CLASS_FIELD(EditorEditable)
    f32 JumpSpeed{ 1.0f };

    //# The speeds at which the locomotion clips play at their authored rate, i.e., how fast the planted foot slides
    //# backwards in the clip. In m/s.
    CLASS_FIELD(EditorEditable)
    f32 WalkingClipSpeed{ 1.8f };
    CLASS_FIELD(EditorEditable)
    f32 RunningClipSpeed{ 4.0f };
    CLASS_FIELD(EditorEditable)
    f32 SprintingClipSpeed{ 7.0f };
    CLASS_FIELD(EditorEditable)
    f32 CrouchWalkingClipSpeed{ 0.9f };

    //#
    //# Where jump clips start. In seconds. The movement leaves the ground at once, so the wind-up of a clip that
    //# starts on the ground would play in the air: "Locomotion_IdleJumping" crouches for 0.13 s and has pushed off
    //# by 0.27 s.
    //#
    CLASS_FIELD(EditorEditable)
    f32 JumpingClipStartTime{ 0.2f };
    //# Bounds of the rate that locomotion clips are played at.
    CLASS_FIELD(EditorEditable)
    f32 MinClipRate{ 0.4f };
    CLASS_FIELD(EditorEditable)
    f32 MaxClipRate{ 2.5f };

    //# How long states crossfade. In seconds.
    CLASS_FIELD(EditorEditable)
    f32 BlendTime{ 0.2f };

    //# How much of the pitch of the view the head follows (seated: of the turn of the eye). In [0, 1].
    CLASS_FIELD(EditorEditable)
    f32 HeadPitchFollow{ 0.8f };
    //# The joints that share the pitch of the head, from the neck up. Rigify names by default.
    TArray<LString> HeadJoints{ "DEF-spine.004", "DEF-spine.005", "DEF-spine.006" };
    //#
    //# Whether the head eye of the movement moves with the head while seated: As far as the seated pose moves the
    //# last of #HeadJoints away from where it is when standing (see
    //# #Jafg::ACharacterMovementComponent::SetEyeOffsetOverride). So that the first person view is where the head is.
    //#
    CLASS_FIELD(EditorEditable)
    bool bSeatedEye{ true };

private:

    //# Finds the movement and the body of the owning actor. @return Whether both exist.
    bool ResolveComponents() noexcept;
    NODISCARD ECharacterAnimationState ComputeState(Jafg::ACharacterMovementComponent const& Movement, f32 Speed, f32 UpSpeed) const noexcept;
    //# The speed at which a clip plays at its authored rate. Empty for clips that do not depend on the speed.
    NODISCARD std::optional<f32> GetClipSpeed(LStringView Clip) const noexcept;
    void ApplyHeadPitch(Jafg::ASkeletalMeshComponent& Body, std::span<Jafg::LJointTransform> Pose) const;
    //# @see #bSeatedEye
    void UpdateSeatedEye() noexcept;
    //# Relative to the root. Empty if the body has no head joint or no pose yet.
    NODISCARD std::optional<LVec3F> ComputeSeatedEyeOffset() const noexcept;

    Jafg::ACharacterMovementComponent* Movement{};
    Jafg::ASkeletalMeshComponent* Body{};
    bool bModifierInstalled{};
    //# Whether the eye offset of the movement was set by this component.
    bool bOverridesEye{};

    ECharacterAnimationState State{ ECharacterAnimationState::None };
    //# The clip that was started for #State. Empty: the rest pose.
    LString Clip;
    //# The mode of the movement in the previous tick. To detect jumps.
    bool bWasGrounded{};
};

} /* ~Namespace Jgc */
