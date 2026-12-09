// Copyright mzoesch. All rights reserved.

#pragma once

#include "Framework/ActorComponent.h"
#include "Jgc/Framework/GimbalFreeLook.h"
#include "Jgc/Framework/InteractionCursor.h"
#include "CharacterInputComponent.generated.h"

namespace Jafg
{

class AMovementComponent;
class AEyeComponent;
class AGimbalComponent;
class LLocalLackey;
struct LInputActionValue;

} /* ~Namespace Jafg */

namespace Jgc
{

class WStatusHud;

//#
//# Translates the input of a local human into the intent of the movement component of the owning actor. Active while
//# a local controller possesses the avatar of the actor.
//#
//# While the cursor action is held, the mouse no longer looks around but moves a cursor that is kept inside the
//# view. Clicking an interactable (e.g., a vehicle) under the cursor interacts with it, and the mouse wheel zooms in
//# on it, e.g., to read a display (see #LInteractionCursor).
//#
//# Views: The view action switches between first and third person (see #ToggleView).
//#
//# Free look: While the free look action is held, the third person view orbits around the character instead of the
//# character looking around (the gimbal above its eye, see #GetFreeLookGimbal and #LGimbalFreeLook). As in a vehicle
//# (see #AVehicleInputComponent):
//#   - Mouse: Turns the view around the character.
//#   - Mouse wheel: Changes the distance to the character.
//# The view stays wherever it was moved to, also while in first person. Only tapping the free look action (see
//# #FreeLookRecenterThreshold and #FreeLookRecenterDuration) centers it again. In first person, free look does
//# nothing.
//#
DECLARE_JAFG_CLASS()
class JGC_API ACharacterInputComponent: public Jafg::AActorComponent
{
    GENERATED_CLASS_BODY()

protected:

    DEFAULT_WORLD_CONSTRUCTORS_BODY(ACharacterInputComponent)
    {
        this->bTick = true;
    }

public:

    virtual void OnAttach(Jafg::AActor& InOwner) override;
    virtual void OnGarbage(Jafg::EJxxRecordTearDownReason Reason) override;
    virtual void OnPossessionChanged(Jafg::APersonaController* Previous, Jafg::APersonaController* New) override;
    virtual void ParentTick(f32 Dt) override;

    //# @return Whether the context was activated successfully.
    bool ActivateUserInputContext() noexcept;

    void OnMove(Jafg::LInputActionValue const& Value) noexcept;
    void OnLook(Jafg::LInputActionValue const& Value) noexcept;
    void OnRoll(Jafg::LInputActionValue const& Value) noexcept;
    void OnJumpPressed() noexcept;
    void OnJumpHeld() noexcept { this->bFrameJumpHeld = true; }
    void OnCrouchHeld() noexcept { this->bFrameCrouch = true; }
    void OnSprintHeld() noexcept { this->bFrameSprint = true; }
    void ToggleJetpack() noexcept;
    void ToggleDampeners() noexcept;
    void ToggleMagBoots() noexcept;
    //#
    //# Switches between the head (first person) and the first eye below it (e.g., a third person view on a camera
    //# boom, see #EquipHumanoidBody). Nothing happens if there is no eye below the head.
    //#
    void ToggleView() noexcept;
    //# Call in every frame in which free look is held.
    void OnFreeLookHeld() noexcept { this->FreeLook.OnHeld(); }
    //#
    //# The mouse wheel. Positive zooms in: While the cursor is shown, the view on what is under it (see
    //# #LInteractionCursor::OnZoom). Else, while free look is held, closer to the character.
    //#
    void OnZoom(Jafg::LInputActionValue const& Value) noexcept;
    void OnCursorHeld() noexcept { this->Cursor.OnHeld(); }
    //# @return Whether an interaction happened. Interactions may change the active input contexts.
    bool OnInteractPressed() noexcept;

    NODISCARD Jafg::AMovementComponent* GetMovementComponent() noexcept;
    NODISCARD Jafg::AMovementComponent const* GetMovementComponent() const noexcept;
    //# The gimbal that free look turns: The first one above the third person eye, below the head. Null if none.
    NODISCARD Jafg::AGimbalComponent* GetFreeLookGimbal() noexcept;
    NODISCARD FORCEINLINE constexpr bool IsFreeLooking() const noexcept { return this->FreeLook.IsActive(); }

    NODISCARD FORCEINLINE constexpr bool IsJetpackEngaged() const noexcept { return this->bJetpack; }
    NODISCARD FORCEINLINE constexpr bool AreDampenersEngaged() const noexcept { return this->bDampeners; }
    NODISCARD FORCEINLINE constexpr bool AreMagBootsEngaged() const noexcept { return this->bMagBoots; }
    //# Whether the cursor is shown instead of looking around.
    NODISCARD FORCEINLINE constexpr bool IsInCursorMode() const noexcept { return this->Cursor.IsActive(); }

    //# The interactable under the cursor. Empty outside of cursor mode or if nothing interactable is there.
    NODISCARD std::optional<LInteractionTarget> TraceInteractable() noexcept;

    //# Sensitivity in radians per pixel.
    CLASS_FIELD(EditorEditable)
    f32 LookSensitivity{ 0.0015f };
    //# In radians per second.
    CLASS_FIELD(EditorEditable)
    f32 RollRate{ maths::half_pi_f };
    CLASS_FIELD(EditorEditable)
    bool bInvertPitch{};
    //# How far the cursor traces for interactables. Each interactable limits this further. In meters.
    CLASS_FIELD(EditorEditable)
    f32 InteractionTraceLength{ 100.0f };
    //# Radians per pixel. Pitch is inverted with #bInvertPitch.
    CLASS_FIELD(EditorEditable)
    f32 FreeLookSensitivity{ 0.003f };
    //# Less mouse movement than this (in pixels) during a free look counts as not moved. Then the view is centered.
    CLASS_FIELD(EditorEditable)
    f32 FreeLookRecenterThreshold{ 3.0f };
    //# Holding free look longer than this (in seconds) never centers the view, even without moving the mouse.
    CLASS_FIELD(EditorEditable)
    f32 FreeLookRecenterDuration{ 0.3f };
    //# The factor of the distance per notch of the mouse wheel.
    CLASS_FIELD(EditorEditable)
    f32 FreeLookZoomStep{ 1.15f };

private:

    //# The lackey of the controller, if it is a local one.
    NODISCARD static Jafg::LLocalLackey* GetLocalLackey(Jafg::APersonaController* Ctrl) noexcept;
    NODISCARD LInteractionCursorUser GetCursorUser() noexcept;
    //# The eyes of the views of #ToggleView. Head is the first eye directly below the root (as the movement sees it).
    struct LViews final
    {
        Jafg::AEyeComponent* Head{};
        //# The first eye below the head. Null if there is none.
        Jafg::AEyeComponent* Behind{};
    };
    NODISCARD LViews FindViews() noexcept;
    NODISCARD static Jafg::AGimbalComponent* FindFreeLookGimbal(LViews const& Views) noexcept;
    //# Sends the look input of this frame to the movement or to free look, and applies free look.
    void UpdateView(f32 Dt) noexcept;
    //# Shows the HUD in the viewport of #Lackey. Null removes it.
    void ShowHud(Jafg::LLocalLackey* Lackey) noexcept;
    void UpdateHud() noexcept;
    void ResetFrameInput() noexcept;

    //#
    //# Collected while the input is dispatched. Committed and reset once per frame. Looking is committed late, too,
    //# as free look is dispatched after it (holding is dispatched after pressing).
    //#
    LVec3F FrameMove{ 0.0f };
    //# In pixels.
    LVec2F FrameLook{ 0.0f };
    bool bFrameJumpHeld{};
    bool bFrameCrouch{};
    bool bFrameSprint{};

    LInteractionCursor Cursor;
    LGimbalFreeLook FreeLook;

    //# Shows the jetpack, the dampeners and the magnetic boots. Lives in a viewport, not in the world (see #WStatusHud).
    WStatusHud* Hud{};
    std::size_t HudJetpackRow{};
    std::size_t HudDampenersRow{};
    std::size_t HudMagBootsRow{};

    bool bJetpack{};
    bool bDampeners{ true };
    bool bMagBoots{ true };
};

} /* ~Namespace Jgc */
