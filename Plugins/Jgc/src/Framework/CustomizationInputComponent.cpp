// Copyright mzoesch. All rights reserved.

#include "Jgc/Framework/CustomizationInputComponent.h"
#include "Framework/AvatarComponent.h"
#include "Framework/EyeComponent.h"
#include "Framework/GimbalComponent.h"
#include "Framework/Lackey.h"
#include "Framework/PersonaController.h"
#include "Framework/SkeletalMeshComponent.h"
#include "Framework/Surface.h"
#include "User/Input/InputActionValue.h"
#include "User/Input/UserInput.h"
#include "Jgc/Framework/CameraBoomComponent.h"
#include "Jgc/Framework/CustomizationStation.h"
#include "Jgc/Framework/Humanoid.h"
#include "Jgc/Framework/HumanoidHairPreviews.h"
#include "Jgc/User/Frontend/CustomizationPanel.h"

void Jgc::ACustomizationInputComponent::OnGarbage(Jafg::EJxxRecordTearDownReason Reason)
{
    /* Also when the world goes away. The panel lives in the world viewport, which stays. */
    this->ClosePanel();
    Super::OnGarbage(Reason);
}

void Jgc::ACustomizationInputComponent::OnPossessionChanged(Jafg::APersonaController* Previous, Jafg::APersonaController* New)
{
    Super::OnPossessionChanged(Previous, New);

    this->Orbit.Reset();
    this->LastCursorLocation.reset();
    this->ClosePanel();
    /* Every visit starts with the whole occupant, and the station is left as it was placed. */
    this->Tab = ECustomizationTab::Dna;
    this->ResetFocus();

    if (New)
    {
        /* Every visit starts in front of the occupant. */
        if (auto* Gimbal{this->GetOrbitGimbal()})
        {
            Gimbal->Recenter(true);
        }
        this->AimEye();
        (void)this->ActivateUserInputContext();
        if (auto* Lackey{New->TryGetOwningLackey<Jafg::ELackey::Local>()})
        {
            this->OpenPanel(*Lackey);
        }
        return;
    }

    /* Taken away while customizing (e.g., something else was possessed). Nothing was applied. */
    if (auto* Station{this->GetStation()}; Station && Station->HasOccupant())
    {
        Station->Leave(false);
    }
}

void Jgc::ACustomizationInputComponent::ParentTick(f32 Dt)
{
    Super::ParentTick(Dt);

    if (!this->GetOwningController())
    {
        this->Orbit.Reset();
        this->LastCursorLocation.reset();
        return;
    }

    /* E.g., the occupant was destroyed. There is nothing left to change. */
    if (auto* Station{this->GetStation()}; !Station || !Station->HasOccupant())
    {
        this->ClosePanel();
    }
    /* The view may have been resized. */
    this->AimEye();
    this->UpdateFocus(Dt);
    this->UpdateHairPictures(Dt);

    /*
     * The surface only reports the motion of the mouse while the cursor is hidden (#Jafg::LSurfaceBase::Poll). Here
     * it is always shown, so the cursor is dragged instead. Up is positive, as for the motion of a hidden cursor.
     */
    std::optional<LVec2F> const Cursor{this->GetCursorLocation()};
    if (Cursor && this->LastCursorLocation)
    {
        this->Orbit.OnLook(LVec2F{Cursor->x - this->LastCursorLocation->x, this->LastCursorLocation->y - Cursor->y});
    }
    this->LastCursorLocation = Cursor;

    this->Orbit.Apply(this->GetOrbitGimbal(), {
        .Sensitivity = this->OrbitSensitivity,
        /* The eye looks back at the pivot. Turning the gimbal up turns its view down. */
        .bInvertPitch = !this->bInvertOrbitPitch,
        .PanSensitivity = 0.0f,
        .ZoomStep = this->OrbitZoomStep,
        .bZoomOnlyWhileHeld = false,
        .RecenterThreshold = 0.0f,
        }, Dt);
}

bool Jgc::ACustomizationInputComponent::ActivateUserInputContext() noexcept
{
    if (auto* Ctrl{this->GetOwningController()})
    {
        if (auto* Lackey{Ctrl->TryGetOwningLackey<Jafg::ELackey::Local>()})
        {
            auto& UserInput{Lackey->GetUserInput()};
            UserInput.DeactivateAllContexts();
            bool const bActivated{UserInput.ActivateContext(Jafg::LUserInputTag::AsTagChecked("Jgc.Customization"))};
            /* The cursor is always shown, for the panel. */
            UserInput.SetConsumeMouse(false);
            UserInput.SetConfineMouse(false);
            return bActivated;
        }
    }

    return false;
}

Jgc::ACustomizationStationComponent* Jgc::ACustomizationInputComponent::GetStation() const noexcept
{
    return this->GetOwningActor().GetComponent<ACustomizationStationComponent>();
}

Jafg::AGimbalComponent* Jgc::ACustomizationInputComponent::GetOrbitGimbal() const noexcept
{
    if (auto* Avatar{this->GetOwningAvatar()})
    {
        if (auto* Eye{Avatar->GetEye()})
        {
            return Jafg::AGimbalComponent::FindAbove(*Eye);
        }
    }
    return nullptr;
}

void Jgc::ACustomizationInputComponent::OnOrbitHeld() noexcept
{
    /* Pressing on the panel is not meant for the view. Once orbiting, the panel does not stop it. */
    if (this->Orbit.IsActive() || !this->IsCursorOverPanel())
    {
        this->Orbit.OnHeld();
    }
}

void Jgc::ACustomizationInputComponent::OnOrbitZoom(Jafg::LInputActionValue const& Value) noexcept
{
    if (!this->IsCursorOverPanel())
    {
        this->Orbit.OnZoom(Value.GetAxis1DValue());
    }
}

void Jgc::ACustomizationInputComponent::Apply()
{
    if (auto* Station{this->GetStation()})
    {
        Station->Leave(true);
    }
}

void Jgc::ACustomizationInputComponent::Discard()
{
    if (auto* Station{this->GetStation()})
    {
        Station->Leave(false);
    }
}

bool Jgc::ACustomizationInputComponent::IsPanelOpen() const noexcept
{
    return this->Panel.IsValidSlow();
}

void Jgc::ACustomizationInputComponent::AimEye() noexcept
{
    auto* Ctrl{this->GetOwningController()};
    auto* Lackey{Ctrl ? Ctrl->TryGetOwningLackey<Jafg::ELackey::Local>() : nullptr};
    auto* Avatar{this->GetOwningAvatar()};
    auto* Eye{Avatar ? Avatar->GetEye() : nullptr};
    if (!Lackey || !Eye)
    {
        return;
    }
    LVec2F const Extent{Lackey->GetWorldViewExtent()};
    if (Extent.x < 1.0f || Extent.y < 1.0f)
    {
        return;
    }

    /*
     * The pivot is straight ahead of the eye. Turned by an angle, it is seen at tan(angle) / tan(half the horizontal
     * field of view) from the center to the edge of the view. Turning left (positive around up) moves it right.
     */
    f32 const HalfWidth{std::tan(Eye->VertFov * 0.5f) * Extent.x / Extent.y};
    f32 const FromCenter{2.0f * maths::clamp(this->OccupantViewX, 0.5f, 1.0f) - 1.0f};
    LWorldQuat const Rotation{maths::angle_axis(std::atan(FromCenter * HalfWidth), maths::up_vector<LVec3F>)};
    if (Eye->GetLocalRotator() != Rotation)
    {
        Eye->SetLocalRotatorByTeleport(Rotation);
    }
}

void Jgc::ACustomizationInputComponent::OpenPanel(Jafg::LLocalLackey& Lackey)
{
    auto* Station{this->GetStation()};
    auto* Shape{Station ? Station->GetOccupantShape() : nullptr};
    if (!Shape)
    {
        LOG_WARNING(LogJgcInput, "[{}]: Possessed without an occupant to customize.", this->GetNameAsString())
        return;
    }

    /* UI of the game. Like the world, it stays inside of the world view, as in a game without the editor. */
    Jafg::LViewport* const WorldViewport{Lackey.GetWorldViewport()};
    if (!WorldViewport)
    {
        LOG_WARNING(LogJgcInput, "[{}]: Possessed by a lackey that does not show a world.", this->GetNameAsString())
        return;
    }

    auto* const Appearance{Station->GetOccupantAppearance()};

    /* The hairs of its hair file, and pictures of them on a copy of the occupant, with its body and its materials. */
    TArray<LString> HairNames;
    std::shared_ptr<Jafg::LWorldCapture const> HairPictures;
    if (Appearance)
    {
        if (LHumanoidHairsRef const Hairs{Appearance->GetHairs()})
        {
            for (LHumanoidHairs::LHair const& Hair: Hairs->Hairs)
            {
                HairNames.push_back(Hair.Name);
            }
        }
        Jafg::ASkeletalMeshComponent const* const Body{Appearance->GetBody()};
        LString const Mesh{Body && Body->GetMesh() ? Body->GetMesh()->Path : LString{}};
        LHumanoidBodyInfo Info;
        if (!Mesh.empty())
        {
            Info.Mesh = Mesh;
        }
        Info.PbrMaterial = Appearance->SkinMaterial;
        Info.HairMaterial = Appearance->HairMaterial;
        Info.EyeMaterial = Appearance->EyeMaterial;
        Info.LeftEyePrimitive = Appearance->EyePrimitives[static_cast<std::size_t>(EHumanoidEye::Left)];
        Info.RightEyePrimitive = Appearance->EyePrimitives[static_cast<std::size_t>(EHumanoidEye::Right)];
        Info.HairFile = Appearance->HairFile;
        this->HairPreviews = std::make_shared<LHumanoidHairPreviews>(this->GetWorld(), Info);
        HairPictures = this->HairPreviews->GetPictures(Lackey.Viewport.GetSurface());
    }

    Jafg::WUserWidget& NewPanel{OpenCustomizationPanel(*WorldViewport, {
        .Shape = Shape->GetShape(),
        /* The part of the view left of the band that the occupant is shown in the center of. */
        .Width = 2.0f * maths::clamp(this->OccupantViewX, 0.5f, 1.0f) - 1.0f,
        .OnChanged = [this](LHumanoidShape const& Changed)
        {
            if (auto* Station{this->GetStation()})
            {
                if (auto* Occupant{Station->GetOccupantShape()})
                {
                    Occupant->SetShape(Changed);
                }
            }
        },
        .Appearance = Appearance ? std::optional{Appearance->GetAppearance()} : std::nullopt,
        .OnAppearanceChanged = [this](LHumanoidAppearance const& Changed)
        {
            if (auto* Station{this->GetStation()})
            {
                if (auto* Occupant{Station->GetOccupantAppearance()})
                {
                    Occupant->SetAppearance(Changed);
                }
            }
        },
        .Hairs = HairNames,
        .HairPictures = std::move(HairPictures),
        .OnTabChanged = [this](ECustomizationTab const NewTab)
        {
            this->Tab = NewTab;
        },
        .OnApply = [this]{ this->Apply(); },
        .OnDiscard = [this]{ this->Discard(); },
        })};
    this->Panel = &NewPanel;
}

void Jgc::ACustomizationInputComponent::ClosePanel() noexcept
{
    if (this->Panel.IsValidSlow())
    {
        this->Panel->MarkAsGarbage_v2();
    }
    this->Panel.Reset();
    /* The pictures belong to the panel. */
    this->HairPreviews.reset();
    this->PicturedLook.reset();
    this->SeenLook.reset();
    this->SeenLookAge = 0.0f;
}

Jgc::ACameraBoomComponent* Jgc::ACustomizationInputComponent::GetBoom() const noexcept
{
    auto* Avatar{this->GetOwningAvatar()};
    for (Jafg::ASceneComponent* It{Avatar ? Avatar->GetEye() : nullptr}; It; It = It->GetParent())
    {
        if (auto* Boom{It->As<ACameraBoomComponent>()})
        {
            return Boom;
        }
    }
    return nullptr;
}

void Jgc::ACustomizationInputComponent::UpdateFocus(f32 const Dt) noexcept
{
    auto* Gimbal{this->GetOrbitGimbal()};
    auto* Boom{this->GetBoom()};
    if (!Gimbal || !Boom)
    {
        return;
    }
    if (!this->BodyPivot || !this->BodyArmLength)
    {
        this->BodyPivot = Gimbal->GetPivot();
        this->BodyArmLength = Boom->ArmLength;
    }

    LWorldVec3 Pivot{*this->BodyPivot};
    f32 Arm{*this->BodyArmLength};
    if (IsHeadCustomizationTab(this->Tab))
    {
        auto* Station{this->GetStation()};
        auto* Shape{Station ? Station->GetOccupantShape() : nullptr};
        Jafg::ASkeletalMeshComponent const* const Body{Shape ? Shape->GetBody() : nullptr};
        std::optional<LWorldVec3> const Head{Body ? FindHumanoidHeadCenter(*Body) : std::nullopt};
        Jafg::ASceneComponent const* const Parent{Gimbal->GetParent()};
        if (Head && Parent)
        {
            /* The pivot is relative to the parent of the gimbal. */
            LWorldTrans const Space{Parent->GetWorldTransformSlow()};
            Pivot = LWorldVec3{maths::inverse(Space.r) * LVec3F{*Head - Space.t}} / Space.s;
            Arm = this->HeadViewDistance;
        }
    }

    /* Smoothly, and the rest of the way at once once it is close. */
    f32 const Blend{Dt > 0.0f ? 1.0f - std::exp(-maths::max(this->FocusSpeed, 0.0f) * Dt) : 1.0f};
    LWorldVec3 const Current{Gimbal->GetPivot()};
    LWorldVec3 Next{Current + (Pivot - Current) * static_cast<LWorldReal>(Blend)};
    f32 NextArm{Boom->ArmLength + (Arm - Boom->ArmLength) * Blend};
    if (maths::distance(Next, Pivot) < 1.0e-4_r)
    {
        Next = Pivot;
    }
    if (maths::abs(NextArm - Arm) < 1.0e-4f)
    {
        NextArm = Arm;
    }
    if (Next != Current)
    {
        Gimbal->SetPivot(Next);
    }
    Boom->ArmLength = NextArm;
}

void Jgc::ACustomizationInputComponent::ResetFocus() noexcept
{
    if (auto* Gimbal{this->GetOrbitGimbal()}; Gimbal && this->BodyPivot)
    {
        Gimbal->SetPivot(*this->BodyPivot);
    }
    if (auto* Boom{this->GetBoom()}; Boom && this->BodyArmLength)
    {
        Boom->ArmLength = *this->BodyArmLength;
    }
}

void Jgc::ACustomizationInputComponent::UpdateHairPictures(f32 const Dt)
{
    if (!this->HairPreviews || this->Tab != ECustomizationTab::Hair)
    {
        return;
    }
    auto* Station{this->GetStation()};
    auto* Shape{Station ? Station->GetOccupantShape() : nullptr};
    auto* Appearance{Station ? Station->GetOccupantAppearance() : nullptr};
    if (!Shape || !Appearance)
    {
        return;
    }

    LPicturedLook Look{.Shape = Shape->GetShape(), .Appearance = Appearance->GetAppearance()};
    Look.Appearance.Hair.clear();
    if (this->PicturedLook == Look)
    {
        return;
    }

    /* Once the look stays as it is for a moment (e.g., a slider is no longer dragged). The first pictures at once. */
    if (this->SeenLook != Look)
    {
        this->SeenLook = Look;
        this->SeenLookAge = 0.0f;
    }
    else
    {
        this->SeenLookAge += Dt;
    }
    if (this->PicturedLook && this->SeenLookAge < this->HairPicturesDelay)
    {
        return;
    }

    this->HairPreviews->Capture(Shape->GetShape(), Appearance->GetAppearance());
    this->PicturedLook = std::move(Look);
}

std::optional<LVec2F> Jgc::ACustomizationInputComponent::GetCursorLocation() const noexcept
{
    auto* Ctrl{this->GetOwningController()};
    auto* Lackey{Ctrl ? Ctrl->TryGetOwningLackey<Jafg::ELackey::Local>() : nullptr};
    if (!Lackey)
    {
        return {};
    }
    /* Every viewport of the lackey is on the same surface. */
    auto const& Surface{Lackey->Viewport.GetSurface()};
    return Surface.HasMouseLocationForOrtho() ? std::optional<LVec2F>{Surface.GetMouseLocationValue()} : std::nullopt;
}

bool Jgc::ACustomizationInputComponent::IsCursorOverPanel() const noexcept
{
    if (!this->Panel.IsValidSlow())
    {
        return false;
    }

    Jafg::WUserWidget const& Widget{*this->Panel};
    /* In the world viewport. Empty where something of the editor is over the world view. */
    std::optional<LVec2F> const Cursor{Widget.GetViewport().GetCursorLocation()};
    return Cursor && Widget.AabbTest({.Translation = Widget.GetTranslationFromMostOuter()}, *Cursor);
}
