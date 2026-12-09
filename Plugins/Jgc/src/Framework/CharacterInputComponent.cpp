// Copyright mzoesch. All rights reserved.

#include "Jgc/Framework/CharacterInputComponent.h"
#include "Engine/World.h"
#include "Framework/Lackey.h"
#include "Framework/MovementComponent.h"
#include "Framework/PersonaController.h"
#include "User/LocalEgo.h"
#include "User/Input/InputActionValue.h"
#include "User/Input/UserInput.h"
#include "Jgc/User/Frontend/StatusHud.h"
#include "Framework/AvatarComponent.h"
#include "Framework/EyeComponent.h"
#include "Framework/GimbalComponent.h"

void Jgc::ACharacterInputComponent::OnAttach(Jafg::AActor& InOwner)
{
    Super::OnAttach(InOwner);
    (void)this->ActivateUserInputContext();
    /* Already possessed (e.g., emplaced at runtime). */
    if (auto* Lackey{GetLocalLackey(this->GetOwningController())})
    {
        this->ShowHud(Lackey);
    }
}

void Jgc::ACharacterInputComponent::OnGarbage(Jafg::EJxxRecordTearDownReason Reason)
{
    /* Give the mouse back. Otherwise, the cursor would stay confined for whatever comes next. */
    if (this->Cursor.IsActive() && Reason == Jafg::EJxxRecordTearDownReason::Default)
    {
        this->Cursor.Reset(GetLocalLackey(this->GetOwningController()));
    }
    /* Also when the world goes away. The HUD lives in the viewport, which stays. */
    this->ShowHud(nullptr);

    Super::OnGarbage(Reason);
}

void Jgc::ACharacterInputComponent::OnPossessionChanged(Jafg::APersonaController* Previous, Jafg::APersonaController* New)
{
    Super::OnPossessionChanged(Previous, New);

    if (New)
    {
        (void)this->ActivateUserInputContext();
        this->ShowHud(GetLocalLackey(New));
        return;
    }

    this->ShowHud(nullptr);

    /* Whatever possesses next (e.g., a vehicle) owns the input now. Leave nothing behind. */
    this->Cursor.Reset(GetLocalLackey(Previous));
    this->ResetFrameInput();
    this->FreeLook.Reset();
    if (auto* Movement{this->GetMovementComponent()})
    {
        Movement->ClearIntent();
    }
}

void Jgc::ACharacterInputComponent::ParentTick(f32 Dt)
{
    Super::ParentTick(Dt);

    if (!this->GetOwningController())
    {
        this->ResetFrameInput();
        this->FreeLook.Reset();
        return;
    }

    this->Cursor.Update(this->GetCursorUser(), Dt);
    this->UpdateView(Dt);

    if (auto* Movement{this->GetMovementComponent()})
    {
        Movement->SetMoveInput(this->FrameMove);
        Movement->SetJumpHeld(this->bFrameJumpHeld);
        Movement->SetCrouch(this->bFrameCrouch);
        Movement->SetSprint(this->bFrameSprint);
        Movement->SetJetpackEngaged(this->bJetpack);
        Movement->SetDampenersEngaged(this->bDampeners);
        Movement->SetMagBootsEngaged(this->bMagBoots);
    }

    this->ResetFrameInput();
}

bool Jgc::ACharacterInputComponent::ActivateUserInputContext() noexcept
{
    if (auto* Lackey{GetLocalLackey(this->GetOwningController())})
    {
        auto& UserInput{Lackey->GetUserInput()};
        UserInput.DeactivateAllContexts();
        bool const bActivated{UserInput.ActivateContext(Jafg::LUserInputTag::AsTagChecked("Jgc.Character"))};
        UserInput.SetConsumeMouse(!this->Cursor.IsActive());
        UserInput.SetConfineMouse(this->Cursor.IsActive());
        return bActivated;
    }

    return false;
}

bool Jgc::ACharacterInputComponent::OnInteractPressed() noexcept
{
    return this->Cursor.Interact(this->GetCursorUser());
}

std::optional<Jgc::LInteractionTarget> Jgc::ACharacterInputComponent::TraceInteractable() noexcept
{
    return this->Cursor.Trace(this->GetCursorUser());
}

Jgc::LInteractionCursorUser Jgc::ACharacterInputComponent::GetCursorUser() noexcept
{
    return LInteractionCursorUser{
        .Controller = this->GetOwningController(),
        .Instigator = this->GetOwningAvatar(),
        .IgnoredActors = {&this->GetOwningActor(), nullptr},
        .TraceLength = this->InteractionTraceLength,
        };
}

Jafg::LLocalLackey* Jgc::ACharacterInputComponent::GetLocalLackey(Jafg::APersonaController* Ctrl) noexcept
{
    return Ctrl ? Ctrl->TryGetOwningLackey<Jafg::ELackey::Local>() : nullptr;
}

void Jgc::ACharacterInputComponent::ResetFrameInput() noexcept
{
    this->FrameMove = LVec3F{0.0f};
    this->FrameLook = LVec2F{0.0f};
    this->bFrameJumpHeld = false;
    this->bFrameCrouch = false;
    this->bFrameSprint = false;
}

void Jgc::ACharacterInputComponent::OnMove(Jafg::LInputActionValue const& Value) noexcept
{
    this->FrameMove += Value.GetAxis3DValue();
}

void Jgc::ACharacterInputComponent::OnLook(Jafg::LInputActionValue const& Value) noexcept
{
    /* Committed in #UpdateView. Still before the movement is simulated and presented in this frame. */
    this->FrameLook += Value.GetAxis2DValue();
}

void Jgc::ACharacterInputComponent::OnZoom(Jafg::LInputActionValue const& Value) noexcept
{
    /* While the cursor is shown, the view zooms in on it. */
    if (this->Cursor.TakesZoom())
    {
        this->Cursor.OnZoom(Value.GetAxis1DValue());
        return;
    }
    this->FreeLook.OnZoom(Value.GetAxis1DValue());
}

void Jgc::ACharacterInputComponent::UpdateView(f32 Dt) noexcept
{
    auto* Avatar{this->GetOwningAvatar()};
    LViews const Views{this->FindViews()};
    Jafg::AGimbalComponent* const Gimbal{FindFreeLookGimbal(Views)};

    /* Free look only orbits the view from behind. In first person, it does nothing. */
    if (!Avatar || !Views.Behind || !Gimbal || Avatar->GetEye() != Views.Behind)
    {
        this->FreeLook.Reset();
    }

    /* In cursor mode, the mouse moves the cursor. At an edge of the view, the view follows it. */
    if (LVec2F const Turn{this->Cursor.GetEdgeTurn()}; Turn != LVec2F{0.0f})
    {
        if (auto* Movement{this->GetMovementComponent()})
        {
            Movement->AddLookInput(LVec3F{Turn.x, Turn.y, 0.0f});
        }
    }
    LVec2F const Look{this->Cursor.IsActive() ? LVec2F{0.0f} : this->FrameLook};
    if (this->FreeLook.IsHeld())
    {
        this->FreeLook.OnLook(Look);
    }
    else if (Look != LVec2F{0.0f})
    {
        if (auto* Movement{this->GetMovementComponent()})
        {
            LVec2F const Delta{Look * this->LookSensitivity};
            Movement->AddLookInput(LVec3F{Delta.x, this->bInvertPitch ? -Delta.y : Delta.y, 0.0f});
        }
    }

    this->FreeLook.Apply(Gimbal, {
        .Sensitivity = this->FreeLookSensitivity,
        /* Same as looking around (the eye looks forward, as the head does). */
        .bInvertPitch = this->bInvertPitch,
        .PanSensitivity = 0.0f,
        .ZoomStep = this->FreeLookZoomStep,
        .bZoomOnlyWhileHeld = true,
        .RecenterThreshold = this->FreeLookRecenterThreshold,
        .MaxTapDuration = this->FreeLookRecenterDuration,
        }, Dt);
}

void Jgc::ACharacterInputComponent::OnRoll(Jafg::LInputActionValue const& Value) noexcept
{
    if (auto* Movement{this->GetMovementComponent()})
    {
        f32 const Dt{static_cast<f32>(this->GetWorld().GetDeltaTime())};
        Movement->AddLookInput(LVec3F{0.0f, 0.0f, Value.GetAxis1DValue() * this->RollRate * Dt});
    }
}

void Jgc::ACharacterInputComponent::OnJumpPressed() noexcept
{
    this->bFrameJumpHeld = true;
    if (auto* Movement{this->GetMovementComponent()})
    {
        Movement->Jump();
    }
}

void Jgc::ACharacterInputComponent::ToggleJetpack() noexcept
{
    this->bJetpack = !this->bJetpack;
    this->UpdateHud();
    LOG_VERBOSE(LogJgcInput, "[{}]: Jetpack {}."
        , this->GetNameAsString()
        , this->bJetpack ? "engaged" : "disengaged"
        )
}

void Jgc::ACharacterInputComponent::ToggleDampeners() noexcept
{
    this->bDampeners = !this->bDampeners;
    this->UpdateHud();
    LOG_VERBOSE(LogJgcInput, "[{}]: Inertial dampeners {}."
        , this->GetNameAsString()
        , this->bDampeners ? "engaged" : "disengaged"
        )
}

void Jgc::ACharacterInputComponent::ToggleMagBoots() noexcept
{
    this->bMagBoots = !this->bMagBoots;
    this->UpdateHud();
    LOG_VERBOSE(LogJgcInput, "[{}]: Magnetic boots {}."
        , this->GetNameAsString()
        , this->bMagBoots ? "engaged" : "disengaged"
        )
}

void Jgc::ACharacterInputComponent::ToggleView() noexcept
{
    auto* Avatar{this->GetOwningAvatar()};
    LViews const Views{this->FindViews()};
    if (!Avatar || !Views.Head)
    {
        return;
    }
    if (!Views.Behind)
    {
        LOG_VERBOSE(LogJgcInput, "[{}]: There is no eye below the head to switch to.", this->GetNameAsString())
        return;
    }

    /* The view from behind stays wherever free look moved it to. */
    bool const bToBehind{Avatar->GetEye() != Views.Behind};
    Avatar->SetEye(bToBehind ? Views.Behind : Views.Head);
    LOG_VERBOSE(LogJgcInput, "[{}]: View switched to [{}].", this->GetNameAsString(), bToBehind ? "third person" : "first person")
}

Jgc::ACharacterInputComponent::LViews Jgc::ACharacterInputComponent::FindViews() noexcept
{
    LViews Views{};
    if (!this->GetOwningActor().HasRootComponent())
    {
        return Views;
    }

    /* The head is the first eye directly below the root (as the movement sees it). */
    for (auto const& Child: this->GetOwningActor().GetRootComponent().GetChildren())
    {
        if ((Views.Head = Child->As<Jafg::AEyeComponent>()))
        {
            break;
        }
    }
    if (!Views.Head)
    {
        return Views;
    }

    Jafg::AEyeComponent::ForEachEyeIn(*Views.Head, [&Views](Jafg::AEyeComponent& Eye)
    {
        if (!Views.Behind && &Eye != Views.Head)
        {
            Views.Behind = &Eye;
        }
    });
    return Views;
}

Jafg::AGimbalComponent* Jgc::ACharacterInputComponent::GetFreeLookGimbal() noexcept
{
    return FindFreeLookGimbal(this->FindViews());
}

Jafg::AGimbalComponent* Jgc::ACharacterInputComponent::FindFreeLookGimbal(LViews const& Views) noexcept
{
    /* Only below the head: A gimbal above it would turn the character itself. */
    for (Jafg::ASceneComponent* It{Views.Behind}; It && It != Views.Head; It = It->GetParent())
    {
        if (auto* Gimbal{It->As<Jafg::AGimbalComponent>()})
        {
            return Gimbal;
        }
    }
    return nullptr;
}

Jafg::AMovementComponent* Jgc::ACharacterInputComponent::GetMovementComponent() noexcept
{
    return this->GetOwningActor().GetComponent<Jafg::AMovementComponent>();
}

Jafg::AMovementComponent const* Jgc::ACharacterInputComponent::GetMovementComponent() const noexcept
{
    return this->GetOwningActor().GetComponent<Jafg::AMovementComponent>();
}

void Jgc::ACharacterInputComponent::ShowHud(Jafg::LLocalLackey* Lackey) noexcept
{
    if (!Lackey)
    {
        WStatusHud::Hide(&this->Hud);
        return;
    }

    WStatusHud& NewHud{WStatusHud::Show(*Lackey, &this->Hud)};
    this->HudJetpackRow = NewHud.AddRow("Jetpack");
    this->HudDampenersRow = NewHud.AddRow("Dampeners");
    this->HudMagBootsRow = NewHud.AddRow("Mag boots");
    this->UpdateHud();
}

void Jgc::ACharacterInputComponent::UpdateHud() noexcept
{
    if (this->Hud && !this->Hud->_IsGarbage())
    {
        this->Hud->SetToggle(this->HudJetpackRow, this->bJetpack);
        this->Hud->SetToggle(this->HudDampenersRow, this->bDampeners);
        this->Hud->SetToggle(this->HudMagBootsRow, this->bMagBoots);
    }
}
