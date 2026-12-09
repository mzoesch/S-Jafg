// Copyright mzoesch. All rights reserved.

#include "Jgc/Framework/VehicleInputComponent.h"
#include "Engine/Engine.h"
#include "Framework/PersonaController.h"
#include "User/LocalEgo.h"
#include "User/Input/InputActionValue.h"
#include "User/Input/UserInput.h"
#include "Framework/AvatarComponent.h"
#include "Framework/GimbalComponent.h"
#include "Framework/EyeComponent.h"
#include "Framework/Lackey.h"
#include "Framework/MovementTypes.h"
#include "Jgc/Framework/Vehicle.h"
#include "Jgc/User/Frontend/StatusHud.h"

void Jgc::AVehicleInputComponent::OnGarbage(Jafg::EJxxRecordTearDownReason Reason)
{
    /* Give the mouse back. Otherwise, the cursor would stay confined for whatever comes next. */
    if (this->Cursor.IsActive() && Reason == Jafg::EJxxRecordTearDownReason::Default)
    {
        auto* Ctrl{this->GetOwningController()};
        this->Cursor.Reset(Ctrl ? Ctrl->TryGetOwningLackey<Jafg::ELackey::Local>() : nullptr);
    }
    /* Also when the world goes away. The HUD lives in the viewport, which stays. */
    WStatusHud::Hide(&this->Hud);
    Super::OnGarbage(Reason);
}

void Jgc::AVehicleInputComponent::OnPossessionChanged(Jafg::APersonaController* Previous, Jafg::APersonaController* New)
{
    Super::OnPossessionChanged(Previous, New);

    this->FreeLook.Reset();
    this->Cursor.Reset(Previous ? Previous->TryGetOwningLackey<Jafg::ELackey::Local>() : nullptr);
    /* Every drive starts looking ahead, also out of the head. */
    this->DriverLook = LVec2F{0.0f};
    this->bDriverLookRecentering = false;
    WStatusHud::Hide(&this->Hud);
    if (auto* Lackey{New ? New->TryGetOwningLackey<Jafg::ELackey::Local>() : nullptr})
    {
        WStatusHud& NewHud{WStatusHud::Show(*Lackey, &this->Hud)};
        this->HudSpeedRow = NewHud.AddRow("Speed");
        this->HudDampenersRow = NewHud.AddRow("Dampeners");
        this->UpdateHud();
    }
    if (New)
    {
        /* Every drive starts looking ahead. */
        if (auto* Gimbal{this->GetFreeLookGimbal()})
        {
            Gimbal->Recenter(true);
        }
        (void)this->ActivateUserInputContext();
    }
}

void Jgc::AVehicleInputComponent::ParentTick(f32 Dt)
{
    Super::ParentTick(Dt);

    if (!this->GetOwningController())
    {
        this->FreeLook.Reset();
        return;
    }
    this->UpdateHud();
    this->Cursor.Update(this->GetCursorUser(), Dt);

    /* Out of the head, free look turns the head. From outside, it turns the view around the vehicle. */
    bool const bFirstPerson{this->IsInFirstPerson()};
    LGimbalFreeLookChange Change{this->FreeLook.Consume({
        .Sensitivity = bFirstPerson ? this->DriverLookSensitivity : this->FreeLookSensitivity,
        .bInvertPitch = this->bInvertFreeLookPitch,
        .PanSensitivity = bFirstPerson ? 0.0f : this->FreeLookPanSensitivity,
        /* Heads do not zoom. */
        .ZoomStep = bFirstPerson ? 1.0f : this->FreeLookZoomStep,
        .bZoomOnlyWhileHeld = true,
        .RecenterThreshold = this->FreeLookRecenterThreshold,
        .MaxTapDuration = this->FreeLookRecenterDuration,
        }, Dt)};
    /* The cursor at an edge of the view turns the shown view after it: The head, or the view around the vehicle. */
    LVec2F const EdgeTurn{this->Cursor.GetEdgeTurn()};
    Change.Yaw += EdgeTurn.x;
    Change.Pitch += EdgeTurn.y;
    if (bFirstPerson)
    {
        this->UpdateDriverLook(&Change, Dt);
    }
    else
    {
        if (auto* Gimbal{this->GetFreeLookGimbal()})
        {
            LGimbalFreeLook::ApplyTo(*Gimbal, Change);
        }
        this->UpdateDriverLook(nullptr, Dt);
    }
}

void Jgc::AVehicleInputComponent::UpdateDriverLook(LGimbalFreeLookChange const* Change, f32 Dt) noexcept
{
    auto* Vehicle{this->GetVehicle()};
    if (!Vehicle || !Vehicle->HasDriver())
    {
        return;
    }

    if (Change)
    {
        if (Change->Yaw != 0.0f || Change->Pitch != 0.0f)
        {
            this->bDriverLookRecentering = false;
            f32 const MaxYaw{maths::radians(maths::clamp(this->MaxDriverLookYaw, 0.0f, 180.0f))};
            f32 const MaxPitch{maths::radians(maths::clamp(this->MaxDriverLookPitch, 0.0f, 89.9f))};
            this->DriverLook = LVec2F{
                maths::clamp(this->DriverLook.x + Change->Yaw, -MaxYaw, MaxYaw),
                maths::clamp(this->DriverLook.y + Change->Pitch, -MaxPitch, MaxPitch),
                };
        }
        if (Change->bRecenter)
        {
            this->bDriverLookRecentering = this->DriverLook != LVec2F{0.0f};
        }
    }
    if (this->bDriverLookRecentering && Dt > 0.0f)
    {
        this->DriverLook *= std::exp(-maths::max(this->DriverLookRecenterSpeed, 0.0f) * Dt);
        if (maths::magnitude(this->DriverLook) < 1.0e-4f)
        {
            this->DriverLook = LVec2F{0.0f};
            this->bDriverLookRecentering = false;
        }
    }

    /* As the character looks around (yaw around up, then pitch around right). */
    Vehicle->SetDriverLook(Jafg::Movement::LookDeltaToRotation(LVec3F{this->DriverLook.x, this->DriverLook.y, 0.0f}));
}

bool Jgc::AVehicleInputComponent::IsInFirstPerson() const noexcept
{
    auto* Avatar{this->GetOwningAvatar()};
    auto* Vehicle{this->GetVehicle()};
    Jafg::AEyeComponent const* const DriverEye{Vehicle ? Vehicle->GetDriverEye() : nullptr};
    return Avatar && DriverEye && Avatar->GetEye() == DriverEye;
}

bool Jgc::AVehicleInputComponent::OnInteractPressed() noexcept
{
    return this->Cursor.Interact(this->GetCursorUser());
}

Jgc::LInteractionCursorUser Jgc::AVehicleInputComponent::GetCursorUser() noexcept
{
    auto* Vehicle{this->GetVehicle()};
    Jafg::AAvatarComponent* const Driver{Vehicle ? Vehicle->GetDriver() : nullptr};
    return LInteractionCursorUser{
        .Controller = this->GetOwningController(),
        /* The driver presses the buttons, and is not in the way. */
        .Instigator = Driver ? Driver : this->GetOwningAvatar(),
        .IgnoredActors = {Driver ? &Driver->GetOwningActor() : nullptr, nullptr},
        .TraceLength = this->InteractionTraceLength,
        };
}

void Jgc::AVehicleInputComponent::ToggleView() noexcept
{
    auto* Avatar{this->GetOwningAvatar()};
    auto* Vehicle{this->GetVehicle()};
    if (!Avatar || !Vehicle)
    {
        return;
    }
    Jafg::AEyeComponent* const DriverEye{Vehicle->GetDriverEye()};
    Jafg::AEyeComponent* const VehicleEye{this->GetVehicleEye()};
    if (!DriverEye || !VehicleEye)
    {
        LOG_VERBOSE(LogJgcInput, "[{}]: There is no other view to switch to.", this->GetNameAsString())
        return;
    }

    bool const bToVehicle{Avatar->GetEye() != VehicleEye};
    Avatar->SetEye(bToVehicle ? VehicleEye : DriverEye);
    LOG_VERBOSE(LogJgcInput, "[{}]: View switched to [{}].", this->GetNameAsString(), bToVehicle ? "vehicle" : "driver")
}

Jafg::AEyeComponent* Jgc::AVehicleInputComponent::GetVehicleEye() const noexcept
{
    auto const& Actor{this->GetOwningActor()};
    return Actor.HasRootComponent() ? Jafg::AEyeComponent::FindFirstEyeIn(Actor.GetRootComponent()) : nullptr;
}

void Jgc::AVehicleInputComponent::OnVehicleLook(Jafg::LInputActionValue const& Value) noexcept
{
    /* In cursor mode, the mouse moves the cursor. */
    if (!this->Cursor.IsActive())
    {
        this->FreeLook.OnLook(Value.GetAxis2DValue());
    }
}

void Jgc::AVehicleInputComponent::OnVehicleZoom(Jafg::LInputActionValue const& Value) noexcept
{
    /* While the cursor is shown, the view zooms in on it (e.g., on a display of the cockpit). */
    if (this->Cursor.TakesZoom())
    {
        this->Cursor.OnZoom(Value.GetAxis1DValue());
        return;
    }
    this->FreeLook.OnZoom(Value.GetAxis1DValue());
}

Jafg::AGimbalComponent* Jgc::AVehicleInputComponent::GetFreeLookGimbal() const noexcept
{
    if (auto* Eye{this->GetVehicleEye()})
    {
        return Jafg::AGimbalComponent::FindAbove(*Eye);
    }
    return nullptr;
}

bool Jgc::AVehicleInputComponent::ActivateUserInputContext() noexcept
{
    if (auto* Ctrl{this->GetOwningController()})
    {
        if (auto* Lackey{Ctrl->TryGetOwningLackey<Jafg::ELackey::Local>()})
        {
            auto& UserInput{Lackey->GetUserInput()};
            UserInput.DeactivateAllContexts();
            bool const bActivated{UserInput.ActivateContext(Jafg::LUserInputTag::AsTagChecked("Jgc.Vehicle"))};
            UserInput.SetConfineMouse(this->Cursor.IsActive());
            UserInput.SetConsumeMouse(!this->Cursor.IsActive());
            return bActivated;
        }
    }

    return false;
}

Jgc::AVehicleComponent* Jgc::AVehicleInputComponent::GetVehicle() const noexcept
{
    return this->GetOwningActor().GetComponent<AVehicleComponent>();
}

void Jgc::AVehicleInputComponent::OnVehicleStrafe(Jafg::LInputActionValue const& Value)
{
    if (auto* Vehicle{this->GetVehicle()}; Vehicle && Vehicle->IsDriverInControl())
    {
        auto VelocityMultiplier{10_r};
        Vehicle->AddThrust(
            Value.GetAxis3DValue() * static_cast<f32>(this->GetWorld().GetDeltaTime()) * VelocityMultiplier * 90'000'000.0f
            , true
            );
    }
}

void Jgc::AVehicleInputComponent::OnVehicleTorque(Jafg::LInputActionValue const& Value)
{
    if (auto* Vehicle{this->GetVehicle()}; Vehicle && Vehicle->IsDriverInControl())
    {
        auto TorqueMultiplier{10_r};
        Vehicle->AddTorque(
            Value.GetAxis3DValue() * static_cast<f32>(this->GetWorld().GetDeltaTime()) * TorqueMultiplier * 20'000'000.0f
            , true
            );
    }
}

void Jgc::AVehicleInputComponent::ToggleDampeners() noexcept
{
    if (auto* Vehicle{this->GetVehicle()}; Vehicle && Vehicle->IsDriverInControl())
    {
        Vehicle->SetDampenersEngaged(!Vehicle->AreDampenersEngaged());
        LOG_VERBOSE(LogJgcInput, "[{}]: Inertial dampeners of the vehicle {}."
            , this->GetNameAsString(), Vehicle->AreDampenersEngaged() ? "engaged" : "disengaged"
            )
        this->UpdateHud();
    }
}

void Jgc::AVehicleInputComponent::UpdateHud() noexcept
{
    auto* Vehicle{this->GetVehicle()};
    if (!this->Hud || this->Hud->_IsGarbage() || !Vehicle)
    {
        return;
    }
    this->Hud->SetRow(this->HudSpeedRow, algo::sprintf("{:.1f} m/s", Vehicle->GetSpeed()), Colors::White);
    this->Hud->SetToggle(this->HudDampenersRow, Vehicle->AreDampenersEngaged());
}

bool Jgc::AVehicleInputComponent::OnVehicleExit()
{
    /* The seat turns out first, if it turns (see AVehicleComponent::SeatClip). */
    auto* Vehicle{this->GetVehicle()};
    return Vehicle && Vehicle->GetOut();
}
