// Copyright mzoesch. All rights reserved.

#include "Jgc/User/Frontend/DisplayShell.h"
#include "Nodes/Button.h"
#include "Nodes/HParent.h"
#include "Nodes/Overlay.h"
#include "Nodes/Region.h"
#include "Nodes/Text.h"
#include "Nodes/TextButton.h"
#include "Nodes/VParent.h"

namespace
{

NODISCARD Jafg::LNodeSize2 Pixels(f32 const X, f32 const Y) noexcept
{
    return Jafg::LNodeSize2{Jafg::ENodeSize::StaticPoints, X, Y};
}

NODISCARD Jafg::LNodeSize1 Pixels(f32 const Value) noexcept
{
    return Jafg::LNodeSize1{Jafg::ENodeSize::StaticPoints, Value};
}


//# Calls #OnClick when the left mouse button is released over the node.
NODISCARD auto OnClicked(TFunction2<void()> OnClick)
{
    return [OnClick = std::make_shared<TFunction2<void()>>(std::move(OnClick))]
        (Jafg::WNode& Self, Jafg::LNodeKeyEventInfo const& Info, Jafg::LKeyEvent const& Event)
    {
        if (Event.Is<Jafg::ERawInputStateBits::Release>(Jafg::ELogicalKey::LeftMouseButton)
            && Info.CursorLocation && Self.AabbTest({.Translation = Info.Translation}, *Info.CursorLocation))
        {
            (*OnClick)();
            return Jafg::LNodeReply::Handled();
        }
        return Jafg::LNodeReply::Unhandled();
    };
}

} /* ~Namespace <Anonymous> */

Jafg::LStylePalette Jgc::DisplayShell::MakePalette(WDisplayShell::LStyle const& Style) noexcept
{
    return Jafg::LStylePalette{
        .Normal=  {.Tint=Style.Button,        .Outline=Style.ButtonOutline, .OutlineThickness=1u, .TextTint=Style.Text},
        .Hover=   {.Tint=0x243142FF_color,    .Outline=Style.Accent,        .OutlineThickness=2u, .TextTint=Style.Text},
        .Press=   {.Tint=0x2C3D52FF_color,    .Outline=Colors::White,       .OutlineThickness=2u, .TextTint=Colors::White},
        .Selected={.Tint=0x0E3F58FF_color,    .Outline=Style.Accent,        .OutlineThickness=2u, .TextTint=Colors::White},
        .Disabled={.Tint=Style.Button,        .Outline=Style.ButtonOutline, .OutlineThickness=1u, .TextTint=Style.DimText},
        };
}

TJxxUnique<Jafg::WNode> Jgc::DisplayShell::CreateButton(Jafg::LViewport& Viewport, WDisplayShell::LStyle const& Style, LVec2F const Size
    , TFunction2<void()> OnClick, Jafg::WButton** Out /* = nullptr */)
{
    Jafg::WButton* Unused{};
    return Jafg::NewNode(Viewport).Class<Jafg::WButton>().SaveTo(Out ? Out : &Unused)
        .MinDesiredSize(::Pixels(Size.x, Size.y))
        .Palette(MakePalette(Style))
        .InAllBrushes<&Jafg::LRegionBrush::Radii>(LVec4F{6.0f})
        .OnKeyEventFocused(::OnClicked(std::move(OnClick)))
        .Unique();
}

TJxxUnique<Jafg::WNode> Jgc::DisplayShell::CreateMenuGlyph(Jafg::LViewport& Viewport, LColor const Tint)
{
    Jafg::WVParent* Glyph{};
    auto Result{Jafg::NewNode(Viewport).Class<Jafg::WVParent>().SaveTo(&Glyph)
        .Anchor(Jafg::EAnchor::CenterCenter)
        .Space(::Pixels(6.0f))
        .Visibility(Jafg::ENodeVisibility::TransitiveHitTestInvisible)
        .Unique()};
    for (u32 Bar{0}; Bar < 3; ++Bar)
    {
        Glyph->AddChild(Jafg::NewNode(Viewport).Class<Jafg::WRegion>()
            .MinDesiredSize(::Pixels(26.0f, 4.0f))
            .Tint(Tint)
            .Radii(LVec4F{2.0f})
            .Unique());
    }
    return Result;
}

TJxxUnique<Jafg::WNode> Jgc::DisplayShell::CreatePowerGlyph(Jafg::LViewport& Viewport, f32 const Size, LColor const Tint)
{
    f32 const Stroke{maths::max(maths::round(Size * 0.11f), 1.0f)};
    Jafg::WOverlay* Glyph{};
    auto Result{Jafg::NewNode(Viewport).Class<Jafg::WOverlay>().SaveTo(&Glyph)
        .Anchor(Jafg::EAnchor::CenterCenter)
        .MinDesiredSize(::Pixels(Size, Size))
        .Visibility(Jafg::ENodeVisibility::TransitiveHitTestInvisible)
        .Unique()};
    Glyph->AddChild(Jafg::NewNode(Viewport).Class<Jafg::WRegion>()
        .Anchor(Jafg::EAnchor::Fill)
        .Tint(0x00000000_color)
        .OutlineTint(Tint)
        .OutlineThickness(Stroke)
        .Radii(LVec4F{Size * 0.5f})
        .Unique());
    Glyph->AddChild(Jafg::NewNode(Viewport).Class<Jafg::WRegion>()
        .Anchor(Jafg::EAnchor::CenterCenter)
        .MinDesiredSize(::Pixels(Stroke, maths::round(Size * 0.5f)))
        .Tint(Tint)
        .Radii(LVec4F{Stroke * 0.5f})
        .Unique());
    return Result;
}

void Jgc::WDisplayShell::Construct()
{
    Super::Construct();
    this->SetShouldTick(true);
}

void Jgc::WDisplayShell::Tick(f32 Dt)
{
    /* Before the children tick: It may replace some of them. */
    this->ApplyPending();
    Super::Tick(Dt);
}

Jgc::WDisplayShell& Jgc::WDisplayShell::Open(ADisplayComponent& Display, LInfo Info)
{
    WDisplayShell& Result{*Jafg::ConstructWidget(Jafg::TNodeStaticInit<WDisplayShell>{Display.GetViewport()})};
    Result.Info = std::move(Info);
    Result.Display = &Display;
    for (std::size_t Idx{0}; Idx < Result.Info.Screens.size(); ++Idx)
    {
        if (Result.Info.Screens[Idx].Id == Result.Info.Screen)
        {
            Result.Screen = Idx;
            break;
        }
    }

    LStyle const& Style{Result.Info.Style};
    Jafg::LViewport& Viewport{Display.GetViewport()};

    /* Below the bar: The screen, or the menu. */
    Result.AddChild(Jafg::NewNode(Viewport).Class<Jafg::WOverlay>().SaveTo(&Result.ScreenHost)
        .Anchor(Jafg::EAnchor::Fill)
        .Padding(Jafg::LPadding{Jafg::ENodeSize::StaticPoints, Style.Margin, Style.BarHeight + Style.Margin, Style.Margin, Style.Margin})
        .Unique());
    Result.ScreenHost->AddChild(Jafg::NewNode(Viewport).Class<Jafg::WVParent>().SaveTo(&Result.MenuList)
        .Anchor(Jafg::EAnchor::HFill)
        .Space(::Pixels(Style.EntrySpace))
        .Unique());

    /* The bar: Menu, title and power. */
    Jafg::WRegion* Bar{};
    Result.AddChild(Jafg::NewNode(Viewport).Class<Jafg::WRegion>().SaveTo(&Bar)
        .Anchor(Jafg::EAnchor::HFill)
        .MinDesiredSize(::Pixels(0.0f, Style.BarHeight))
        .Tint(Style.Bar)
        .Padding(Jafg::LPadding{Jafg::ENodeSize::StaticPoints, Style.Margin, 0.0f, Style.Margin, 0.0f})
        .Unique());
    f32 const TitleInset{Style.ButtonSize + Style.Margin};
    Bar->AddChild(Jafg::NewNode(Viewport).Class<Jafg::WText>().SaveTo(&Result.TitleText)
        .Anchor(Jafg::EAnchor::Fill)
        .Padding(Jafg::LPadding{Jafg::ENodeSize::StaticPoints, TitleInset, 0.0f, TitleInset, 0.0f})
        .TextAlign(Jafg::ETextHAlign::Center)
        .TextAlign(Jafg::ETextVAlign::Center)
        .TextScale(::Pixels(Style.TitleTextSize))
        .TextTint(Style.Text)
        .TextCutoff(Jafg::ETextCutoff::TribbleDot)
        .Unique());
    Bar->AddChild(Result.CreateButton(LVec2F{Style.ButtonSize}, [&Result]() { Result.SetMenuOpen(!Result.bMenuOpen); }, &Result.MenuButton));
    Result.MenuButton->Anchor = Jafg::EAnchor::CenterLeft;
    /* Selected while the menu is open. */
    Result.MenuButton->SetSelectable(true);
    Result.MenuButton->AddChild(DisplayShell::CreateMenuGlyph(Viewport, Style.Text));
    Jafg::WButton* PowerButton{};
    Bar->AddChild(Result.CreateButton(LVec2F{Style.ButtonSize}, [&Result]() { Result.Pending.bPowerOff = true; }, &PowerButton));
    PowerButton->Anchor = Jafg::EAnchor::CenterRight;
    PowerButton->AddChild(DisplayShell::CreatePowerGlyph(Viewport, 28.0f, Style.Text));
    /* A thin line in the accent color below the bar. */
    Result.AddChild(Jafg::NewNode(Viewport).Class<Jafg::WRegion>()
        .Anchor(Jafg::EAnchor::HFill)
        .Padding(Jafg::LPadding{Jafg::ENodeSize::StaticPoints, 0.0f, Style.BarHeight, 0.0f, 0.0f})
        .MinDesiredSize(::Pixels(0.0f, Style.BarHeight + 2.0f))
        .Tint(0x00000000_color)
        [
            Jafg::NewNode(Viewport).Class<Jafg::WRegion>()
                .Anchor(Jafg::EAnchor::HFill)
                .MinDesiredSize(::Pixels(0.0f, 2.0f))
                .Tint(Style.Accent)
        ]
        .Unique());

    Result.RebuildScreen();
    Result.ShowState();
    Display.MarkDirty();
    return Result;
}

void Jgc::WDisplayShell::ShowScreen(LStringView const Id)
{
    for (std::size_t Idx{0}; Idx < this->Info.Screens.size(); ++Idx)
    {
        if (this->Info.Screens[Idx].Id == Id)
        {
            this->Pending.Screen = Idx;
            this->Pending.bMenuOpen = false;
            if (this->Display)
            {
                this->Display->MarkDirty();
            }
            return;
        }
    }
    LOG_WARNING(LogJgc, "[{}]: There is no screen [{}].", this->GetNameAsString(), Id)
}

Jgc::LDisplayScreen const* Jgc::WDisplayShell::GetScreen() const noexcept
{
    return this->Screen < this->Info.Screens.size() ? &this->Info.Screens[this->Screen] : nullptr;
}

void Jgc::WDisplayShell::SetMenuOpen(bool const bOpen)
{
    this->Pending.bMenuOpen = bOpen;
    if (this->Display)
    {
        this->Display->MarkDirty();
    }
}

void Jgc::WDisplayShell::ApplyPending()
{
    LPending const Applied{std::exchange(this->Pending, {})};
    bool bChanged{};

    if (Applied.bPowerOff && this->Display)
    {
        /* It shows the screen when it is turned on again. */
        this->bMenuOpen = false;
        this->Display->SetOn(false);
        bChanged = true;
    }
    if (Applied.Screen && *Applied.Screen != this->Screen && *Applied.Screen < this->Info.Screens.size())
    {
        this->Screen = *Applied.Screen;
        this->RebuildScreen();
        bChanged = true;
    }
    if (Applied.bMenuOpen && *Applied.bMenuOpen != this->bMenuOpen)
    {
        this->bMenuOpen = *Applied.bMenuOpen;
        if (this->bMenuOpen)
        {
            /* Open on the page of the current screen. */
            this->Page = this->Screen / maths::max(this->GetEntriesPerPage(), 1uz);
        }
        bChanged = true;
    }
    if (Applied.Page && *Applied.Page != this->Page)
    {
        this->Page = *Applied.Page;
        bChanged = true;
    }

    if (bChanged)
    {
        if (this->bMenuOpen)
        {
            this->RebuildMenu();
        }
        this->ShowState();
        if (this->Display)
        {
            this->Display->MarkDirty();
        }
    }
}

void Jgc::WDisplayShell::RebuildScreen()
{
    if (!this->ScreenHost || !this->Display)
    {
        return;
    }
    /* The menu stays, everything else is the old screen. */
    TArray<Jafg::WNode*> Old;
    for (auto const& Child: this->ScreenHost->GetChildren())
    {
        if (Child.get() != this->MenuList)
        {
            Old.push_back(Child.get());
        }
    }
    for (Jafg::WNode* Child: Old)
    {
        this->ScreenHost->RemoveChild(*Child);
    }

    LDisplayScreen const* const Current{this->GetScreen()};
    if (!Current || !Current->Create)
    {
        return;
    }
    if (TJxxUnique<Jafg::WNode> Content{Current->Create(LDisplayScreenContext{.Display = *this->Display, .Shell = *this})})
    {
        this->ScreenHost->AddChildAt(0, std::move(Content));
    }
    this->Display->Refresh = Current->Refresh;
}

void Jgc::WDisplayShell::RebuildMenu()
{
    if (!this->MenuList)
    {
        return;
    }
    this->MenuList->RemoveChildren();

    LStyle const& Style{this->Info.Style};
    Jafg::LViewport& Viewport{this->GetViewport()};
    std::size_t const PerPage{maths::max(this->GetEntriesPerPage(), 1uz)};
    std::size_t const Pages{this->GetPageCount()};
    this->Page = maths::min(this->Page, Pages - 1uz);

    for (std::size_t Idx{this->Page * PerPage}; Idx < maths::min((this->Page + 1uz) * PerPage, this->Info.Screens.size()); ++Idx)
    {
        Jafg::WTextButton* Entry{};
        this->MenuList->AddChild(Jafg::NewNode(Viewport).Class<Jafg::WTextButton>().SaveTo(&Entry)
            .Anchor(Jafg::EAnchor::HFill)
            .MinDesiredSize(::Pixels(0.0f, Style.EntryHeight))
            .Palette(DisplayShell::MakePalette(Style))
            .InAllTextBrushes<&Jafg::LTextBrush::TextScale>(::Pixels(Style.EntryTextSize))
            .InAllTextBrushes<&Jafg::LTextBrush::TextVAlign>(Jafg::ETextVAlign::Center)
            .InAllBrushes<&Jafg::LBoxBrush::Padding>({::Pixels(14.0f), 0.0f})
            .Selectable(true)
            .Selected(Idx == this->Screen)
            .Content(this->Info.Screens[Idx].Title)
            .OnKeyEventFocused(::OnClicked([this, Idx]() { this->ShowScreen(this->Info.Screens[Idx].Id); }))
            .Unique());
    }

    if (Pages > 1uz)
    {
        Jafg::WOverlay* Pager{};
        this->MenuList->AddChild(Jafg::NewNode(Viewport).Class<Jafg::WOverlay>().SaveTo(&Pager)
            .Anchor(Jafg::EAnchor::HFill)
            .MinDesiredSize(::Pixels(0.0f, Style.EntryHeight))
            .Unique());
        Pager->AddChild(DisplayShell::CreateText(Viewport, algo::sprintf("{} / {}", this->Page + 1uz, Pages)
            , Style.EntryTextSize, Style.DimText, Jafg::ETextHAlign::Center));
        Jafg::WButton* Previous{};
        Pager->AddChild(this->CreateButton(LVec2F{Style.EntryHeight * 2.0f, Style.EntryHeight}
            , [this]() { this->Pending.Page = this->Page == 0uz ? this->GetPageCount() - 1uz : this->Page - 1uz; if (this->Display) { this->Display->MarkDirty(); } }
            , &Previous));
        Previous->Anchor = Jafg::EAnchor::CenterLeft;
        Previous->AddChild(DisplayShell::CreateText(Viewport, "<", Style.EntryTextSize, Style.Text, Jafg::ETextHAlign::Center));
        Jafg::WButton* Next{};
        Pager->AddChild(this->CreateButton(LVec2F{Style.EntryHeight * 2.0f, Style.EntryHeight}
            , [this]() { this->Pending.Page = (this->Page + 1uz) % this->GetPageCount(); if (this->Display) { this->Display->MarkDirty(); } }
            , &Next));
        Next->Anchor = Jafg::EAnchor::CenterRight;
        Next->AddChild(DisplayShell::CreateText(Viewport, ">", Style.EntryTextSize, Style.Text, Jafg::ETextHAlign::Center));
    }
}

void Jgc::WDisplayShell::ShowState()
{
    if (!this->ScreenHost || !this->MenuList || !this->TitleText || !this->MenuButton)
    {
        return;
    }
    for (auto const& Child: this->ScreenHost->GetChildren())
    {
        bool const bShown{(Child.get() == this->MenuList) == this->bMenuOpen};
        Child->SetVisibility(bShown ? Jafg::ENodeVisibility::Visible : Jafg::ENodeVisibility::Collapsed);
    }
    this->MenuButton->SetSelected(this->bMenuOpen);

    LDisplayScreen const* const Current{this->GetScreen()};
    LString Title{this->bMenuOpen ? LString{"Screens"} : Current ? Current->Title : LString{}};
    if (this->TitleText->GetContent() != Title)
    {
        this->TitleText->SetContent(std::move(Title));
    }
}

std::size_t Jgc::WDisplayShell::GetEntriesPerPage() const noexcept
{
    LStyle const& Style{this->Info.Style};
    f32 const Height{static_cast<f32>(this->GetViewport().GetExtent().height) - Style.BarHeight - 2.0f * Style.Margin};
    f32 const Row{Style.EntryHeight + Style.EntrySpace};
    auto const Fits{[&](f32 const Space) { return static_cast<std::size_t>(maths::max((Space + Style.EntrySpace) / Row, 0.0f)); }};
    std::size_t const All{Fits(Height)};
    /* Leave room for the buttons that turn the pages. */
    return this->Info.Screens.size() <= All ? All : maths::max(Fits(Height - Row), 1uz);
}

std::size_t Jgc::WDisplayShell::GetPageCount() const noexcept
{
    std::size_t const PerPage{maths::max(this->GetEntriesPerPage(), 1uz)};
    return maths::max((this->Info.Screens.size() + PerPage - 1uz) / PerPage, 1uz);
}

TJxxUnique<Jafg::WNode> Jgc::WDisplayShell::CreateButton(LVec2F const Size, TFunction2<void()> OnClick, Jafg::WButton** Out)
{
    return DisplayShell::CreateButton(this->GetViewport(), this->Info.Style, Size, std::move(OnClick), Out);
}

TJxxUnique<Jafg::WNode> Jgc::DisplayShell::CreateText(Jafg::LViewport& Viewport, LString Content, f32 const Size, LColor const Tint
    , Jafg::ETextHAlign const Align /* = Left */, Jafg::WText** Out /* = nullptr */)
{
    Jafg::WText* Unused{};
    return Jafg::NewNode(Viewport).Class<Jafg::WText>().SaveTo(Out ? Out : &Unused)
        .Anchor(Align == Jafg::ETextHAlign::Left ? Jafg::EAnchor::HFill : Jafg::EAnchor::Fill)
        .TextAlign(Align)
        .TextAlign(Jafg::ETextVAlign::Center)
        .TextScale(::Pixels(Size))
        .TextTint(Tint)
        .Content(std::move(Content))
        .Unique();
}

TJxxUnique<Jafg::WNode> Jgc::DisplayShell::CreateRow(Jafg::LViewport& Viewport, WDisplayShell::LStyle const& Style
    , LString Label, LString Value, Jafg::WText** OutValue /* = nullptr */)
{
    Jafg::WOverlay* Row{};
    auto Result{Jafg::NewNode(Viewport).Class<Jafg::WOverlay>().SaveTo(&Row)
        .Anchor(Jafg::EAnchor::HFill)
        .MinDesiredSize(::Pixels(0.0f, Style.TextSize * 1.35f))
        .Unique()};
    /* Both fill the row and are centered in it, so that they share a line whatever their glyphs. */
    Jafg::WText* LabelText{};
    Row->AddChild(CreateText(Viewport, std::move(Label), Style.TextSize, Style.DimText, Jafg::ETextHAlign::Left, &LabelText));
    LabelText->Anchor = Jafg::EAnchor::Fill;
    Row->AddChild(CreateText(Viewport, std::move(Value), Style.TextSize, Style.Text, Jafg::ETextHAlign::Right, OutValue));
    return Result;
}
