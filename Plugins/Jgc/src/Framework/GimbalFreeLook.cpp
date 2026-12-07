// Copyright mzoesch. All rights reserved.

#include "Jgc/Framework/GimbalFreeLook.h"
#include "Framework/GimbalComponent.h"

void Jgc::LGimbalFreeLook::Apply(Jafg::AGimbalComponent* Gimbal, LGimbalFreeLookSettings const& Settings, f32 Dt) noexcept
{
    LGimbalFreeLookChange const Change{this->Consume(Settings, Dt)};
    if (Gimbal)
    {
        ApplyTo(*Gimbal, Change);
    }
}

Jgc::LGimbalFreeLookChange Jgc::LGimbalFreeLook::Consume(LGimbalFreeLookSettings const& Settings, f32 Dt) noexcept
{
    LGimbalFreeLookChange Change{};
    bool const bHeld{this->bFrameHeld};
    if (bHeld)
    {
        if (!this->bActive)
        {
            this->bActive = true;
            this->Travel = 0.0f;
            this->HeldTime = 0.0f;
        }
        else
        {
            this->HeldTime += maths::max(Dt, 0.0f);
        }
        if (this->FrameLook != LVec2F{0.0f})
        {
            this->Travel += maths::magnitude(this->FrameLook);
            if (this->bFramePanHeld)
            {
                Change.Pan = this->FrameLook * Settings.PanSensitivity;
            }
            else
            {
                LVec2F const Delta{this->FrameLook * Settings.Sensitivity};
                /* Same as looking around with a character (#ACharacterInputComponent::OnLook). */
                Change.Yaw = Delta.x;
                Change.Pitch = Settings.bInvertPitch ? -Delta.y : Delta.y;
            }
        }
    }
    else if (this->bActive)
    {
        this->bActive = false;
        this->HeldTime += maths::max(Dt, 0.0f);
        /* Only tapped: Back to the center. Holding still for longer is no tap. */
        Change.bRecenter = this->Travel < Settings.RecenterThreshold && this->HeldTime <= Settings.MaxTapDuration;
    }

    if (this->FrameZoom != 0.0f && (bHeld || !Settings.bZoomOnlyWhileHeld))
    {
        /* Changing anything is not a tap. */
        this->Travel += maths::max(Settings.RecenterThreshold, 0.0f);
        Change.Zoom = std::pow(maths::max(Settings.ZoomStep, 1.0f), -this->FrameZoom);
    }

    this->bFrameHeld = false;
    this->bFramePanHeld = false;
    this->FrameLook = LVec2F{0.0f};
    this->FrameZoom = 0.0f;

    return Change;
}

void Jgc::LGimbalFreeLook::ApplyTo(Jafg::AGimbalComponent& Gimbal, LGimbalFreeLookChange const& Change) noexcept
{
    if (Change.Yaw != 0.0f || Change.Pitch != 0.0f)
    {
        Gimbal.AddRotation(Change.Yaw, Change.Pitch);
    }
    if (Change.Pan != LVec2F{0.0f})
    {
        /* What is looked at follows the mouse: Moving it right pans the view left. */
        Gimbal.AddPan(-Change.Pan * Gimbal.GetZoom());
    }
    if (Change.bRecenter)
    {
        Gimbal.Recenter();
    }
    if (Change.Zoom != 1.0f)
    {
        Gimbal.MultiplyZoom(Change.Zoom);
    }
}

void Jgc::LGimbalFreeLook::Reset() noexcept
{
    this->bFrameHeld = false;
    this->bFramePanHeld = false;
    this->FrameLook = LVec2F{0.0f};
    this->FrameZoom = 0.0f;
    this->bActive = false;
    this->Travel = 0.0f;
    this->HeldTime = 0.0f;
}
