// Copyright mzoesch. All rights reserved.

#pragma once

#include "Framework/ActorComponent.h"
#include "Jgc/Framework/GimbalFreeLook.h"
#include "Jgc/Framework/InteractionCursor.h"
#include "VehicleInputComponent.generated.h"

namespace Jafg
{

struct LInputActionValue;
class AGimbalComponent;
class AEyeComponent;

} /* ~Namespace Jafg */

namespace Jgc
{

class AVehicleComponent;
enum struct EVehicleAxis: u8;

//#
//# Translates the input of a local human into the controls of the vehicle of the owning actor. Part of the vehicle,
//# next to its #AVehicleComponent. Active while a local controller possesses the vehicle (see
//# #AVehicleComponent::Enter). Thrust, torque and the dampeners only work while the driver is in control (see
//# #AVehicleComponent::IsDriverInControl), not while the seat turns. Looking around, the views and the cursor always do.
//#
//# Views: The driver looks out of its own head (first person, see #AVehicleComponent::GetDriverEye) or out of the
//# eye of the vehicle (from outside). #ToggleView switches between them.
//#
//# Free look from outside: While the free look action is held, the gimbal above the eye of the vehicle can be
//# changed (see #Jafg::AGimbalComponent and #LGimbalFreeLook).
//#   - Mouse: Turns the view around the vehicle.
//#   - Pan held and mouse: Moves the center that the view turns around (e.g., to have the vehicle on the left).
//#   - Mouse wheel: Changes the distance to the vehicle.
//# Free look in first person: The mouse turns the head of the driver, who stays seated (see
//# #AVehicleComponent::SetDriverLook).
//#
//# Either view stays wherever it was moved to, also while the other one is shown. Only tapping the free look action
//# (see #FreeLookRecenterThreshold and #FreeLookRecenterDuration) centers the shown one again.
//#
//# While the cursor action is held, the mouse moves a cursor instead, and the driver can interact with what is under
//# it (see #LInteractionCursor), as when walking around. The mouse wheel then zooms in on it (e.g., to read a display
//# of the cockpit) instead of changing the distance to the vehicle.
//#
DECLARE_JAFG_CLASS()
class JGC_API AVehicleInputComponent : public Jafg::AActorComponent
{
    GENERATED_CLASS_BODY()

protected:

    DEFAULT_WORLD_CONSTRUCTORS_BODY(AVehicleInputComponent)
    {
        this->bTick = true;
    }

public:

    virtual void OnGarbage(Jafg::EJxxRecordTearDownReason Reason) override;
    virtual void OnPossessionChanged(Jafg::APersonaController* Previous, Jafg::APersonaController* New) override;
    virtual void ParentTick(f32 Dt) override;

    //# @return Whether the context was activated successfully.
    bool ActivateUserInputContext() noexcept;

    //# The vehicle of the owning actor.
    NODISCARD AVehicleComponent* GetVehicle() const noexcept;

    //# Thrust along the axes of the vehicle (+X left, +Y up, +Z forward). See #AVehicleComponent::AddThrustInput.
    void OnVehicleStrafe(Jafg::LInputActionValue const& Value);
    //# Turning: Pitch (nose up), yaw (nose right) and roll (top right). See #AVehicleComponent::AddTurnInput.
    void OnVehicleTurn(Jafg::LInputActionValue const& Value);
    //# @return Whether the driver gets out (see AVehicleComponent::GetOut). Leaving gives the controls back to the driver.
    bool OnVehicleExit();
    //# All dampeners of the vehicle: On if any is off, else off. See #AVehicleComponent::ToggleAllDampeners.
    void ToggleDampeners() noexcept;
    //# The dampener of one axis of the vehicle.
    void ToggleDampener(EVehicleAxis Axis) noexcept;
    //# Switches between the eye of the driver (first person) and the eye of the vehicle.
    void ToggleView() noexcept;
    void OnFreeLookHeld() noexcept { this->FreeLook.OnHeld(); }
    void OnCursorHeld() noexcept { this->Cursor.OnHeld(); }
    //# @return Whether an interaction happened. Interactions may change the active input contexts.
    bool OnInteractPressed() noexcept;
    void OnFreeLookPanHeld() noexcept { this->FreeLook.OnPanHeld(); }
    void OnVehicleLook(Jafg::LInputActionValue const& Value) noexcept;
    //#
    //# The mouse wheel. Positive zooms in: While the cursor is shown, the view on what is under it (see
    //# #LInteractionCursor::OnZoom). Else, while free look is held, closer to the vehicle.
    //#
    void OnVehicleZoom(Jafg::LInputActionValue const& Value) noexcept;

    //# The view from outside: The first eye of the actor of the vehicle (not of its driver).
    NODISCARD Jafg::AEyeComponent* GetVehicleEye() const noexcept;
    //# The gimbal that free look turns: The first one above the eye of the vehicle.
    NODISCARD Jafg::AGimbalComponent* GetFreeLookGimbal() const noexcept;
    NODISCARD FORCEINLINE constexpr bool IsFreeLooking() const noexcept { return this->FreeLook.IsActive(); }
    //# Whether the cursor is shown instead of looking around.
    NODISCARD FORCEINLINE constexpr bool IsInCursorMode() const noexcept { return this->Cursor.IsActive(); }
    //# Whether the controller looks out of the head of the driver.
    NODISCARD bool IsInFirstPerson() const noexcept;

    //# Radians per pixel.
    CLASS_FIELD(EditorEditable)
    f32 FreeLookSensitivity{ 0.003f };
    CLASS_FIELD(EditorEditable)
    bool bInvertFreeLookPitch{};
    //# Less mouse movement than this (in pixels) during a free look counts as not moved. Then the view is centered.
    CLASS_FIELD(EditorEditable)
    f32 FreeLookRecenterThreshold{ 3.0f };
    //# Holding free look longer than this (in seconds) never centers the view, even without moving the mouse.
    CLASS_FIELD(EditorEditable)
    f32 FreeLookRecenterDuration{ 0.3f };
    //# Meters per pixel at a zoom of one. Scales with the zoom.
    CLASS_FIELD(EditorEditable)
    f32 FreeLookPanSensitivity{ 0.03f };
    //# The factor of the distance per notch of the mouse wheel.
    CLASS_FIELD(EditorEditable)
    f32 FreeLookZoomStep{ 1.15f };

    //# Looking around in first person. Radians per pixel.
    CLASS_FIELD(EditorEditable)
    f32 DriverLookSensitivity{ 0.0015f };
    //# How far the driver turns its head to either side. In degrees.
    CLASS_FIELD(EditorEditable)
    f32 MaxDriverLookYaw{ 120.0f };
    //# How far the driver looks up or down. In degrees.
    CLASS_FIELD(EditorEditable)
    f32 MaxDriverLookPitch{ 75.0f };
    //# How fast the head turns back to the front after a tap. In 1/s.
    CLASS_FIELD(EditorEditable)
    f32 DriverLookRecenterSpeed{ 6.0f };
    //# How far the cursor traces for interactables. Each interactable limits this further. In meters.
    CLASS_FIELD(EditorEditable)
    f32 InteractionTraceLength{ 100.0f };

private:

    //# Turns the head of the driver by #Change (if any) and moves it back to the front while recentering.
    void UpdateDriverLook(LGimbalFreeLookChange const* Change, f32 Dt) noexcept;
    NODISCARD LInteractionCursorUser GetCursorUser() noexcept;

    LGimbalFreeLook FreeLook;
    LInteractionCursor Cursor;
    //# Where the driver looks. In radians: Yaw (positive turns right), pitch (positive turns up).
    LVec2F DriverLook{ 0.0f };
    bool bDriverLookRecentering{};
};

} /* ~Namespace Jgc */
