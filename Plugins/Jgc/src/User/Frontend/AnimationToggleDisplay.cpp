// Copyright mzoesch. All rights reserved.

#include "Jgc/User/Frontend/AnimationToggleDisplay.h"
#include "Framework/MeshSceneAnimationComponent.h"
#include "Nodes/Spacer.h"
#include "Nodes/Text.h"
#include "Nodes/TextButton.h"
#include "Nodes/VParent.h"
#include "User/UserPreferences.h"
#include "Jgc/Framework/AnimationToggleComponent.h"
#include "Jgc/Framework/DisplayComponent.h"

void Jgc::WAnimationToggleDisplay::Construct()
{
    Super::Construct();

    this->SetShouldTick(true);
    this->Padding = 12_pt;

    /* The title and the button below it, in the middle of the screen and nearly as wide. */
    auto& Prefs{Jafg::GetSingleton<Jafg::JUserPreferences>()};
    f32 const Width{maths::max(static_cast<f32>(this->GetViewport().GetExtent().width) - 2.0f * 12.0f, 0.0f)};
    Jafg::WVParent* Column{};
    Jafg::BeginStyling(*this).StaticRoot<Jafg::WVParent>().SaveTo(&Column)
        .Anchor(Jafg::EAnchor::CenterCenter)
        .MinDesiredSize(Jafg::LNodeSize2{Jafg::ENodeSize::StaticPoints, Width, 0.0f})
        ;
    check(Column)

    Column->AddChild(Jafg::NewNode(this->GetViewport()).Class<Jafg::WText>().SaveTo(&this->TitleText)
        .Anchor(Jafg::EAnchor::HFill)
        .TextAlign(Jafg::ETextHAlign::Center)
        .TextScale(Jafg::ETextScale::Header)
        .Unique());
    Column->AddChild(Jafg::NewNode(this->GetViewport()).Class<Jafg::WSpacer>()
        .MinDesiredSize(Jafg::LNodeSize2{Jafg::ENodeSize::StaticPoints, 0.0f, 24.0f})
        .Unique());
    Column->AddChild(Jafg::NewNode(this->GetViewport()).Class<Jafg::WTextButton>().SaveTo(&this->Button)
        .Anchor(Jafg::EAnchor::HFill)
        .Palette(*Prefs.PrimaryPaletteSolid)
        .InAllTextBrushes<&Jafg::LTextBrush::TextScale>(Jafg::ETextScale::SubHeader)
        .InAllTextBrushes<&Jafg::LTextBrush::TextHAlign>(Jafg::ETextHAlign::Center)
        .InAllBrushes<&Jafg::LBoxBrush::Padding>({8_pt, 2})
        .OnKeyEventFocused([this](Jafg::WNode& Self, Jafg::LNodeKeyEventInfo const& Info, Jafg::LKeyEvent const& Event)
        {
            if (Event.Is<Jafg::ERawInputStateBits::Release>(Jafg::ELogicalKey::LeftMouseButton)
                && Info.CursorLocation && Self.AabbTest({.Translation = Info.Translation}, *Info.CursorLocation))
            {
                this->Toggle();
                return Jafg::LNodeReply::Handled();
            }
            return Jafg::LNodeReply::Unhandled();
        })
        .Unique());
    check(this->TitleText && this->Button)
}

void Jgc::WAnimationToggleDisplay::Tick(f32 Dt)
{
    Super::Tick(Dt);
    this->Refresh();
}

Jgc::WAnimationToggleDisplay& Jgc::WAnimationToggleDisplay::Open(ADisplayComponent& Display, LInfo Info)
{
    check(Info.Animation)
    WAnimationToggleDisplay& Result{*Jafg::ConstructWidget(Jafg::TNodeStaticInit<WAnimationToggleDisplay>{Display.GetViewport()})};
    Result.Info = std::move(Info);
    Result.Refresh();

    /* The button says what it does: Whenever the clip changes (also without the button), the screen is drawn again. */
    Display.MarkDirtyOn(Result.Info.Animation->OnPlaybackChanged);
    Display.MarkDirty();
    return Result;
}

void Jgc::WAnimationToggleDisplay::Refresh() noexcept
{
    if (!this->Info.Animation || !this->TitleText || !this->Button)
    {
        return;
    }

    if (this->TitleText->GetContent() != this->Info.Title)
    {
        this->TitleText->SetContent(this->Info.Title);
    }
    LString const& Text{AnimationToggle::IsOn(*this->Info.Animation, this->Info.Clip) ? this->Info.OffText : this->Info.OnText};
    if (this->Button->GetContent() != Text)
    {
        this->Button->SetContent(Text);
    }
}

void Jgc::WAnimationToggleDisplay::Toggle() noexcept
{
    if (!this->Info.Animation)
    {
        return;
    }
    LOG_VERBOSE(LogJgc, "[{}]: Toggling [{}].", this->GetNameAsString(), this->Info.Clip)
    (void)AnimationToggle::Toggle(*this->Info.Animation, this->Info.Clip, this->Info.Rate);
}
