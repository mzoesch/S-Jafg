// Copyright mzoesch. All rights reserved.

#include "Jgc/User/Frontend/CustomizationPanel.h"
#include "Framework/WorldCapture.h"
#include "Nodes/Box.h"
#include "Nodes/Button.h"
#include "Nodes/HParent.h"
#include "Nodes/ScrollRegion.h"
#include "Nodes/Spacer.h"
#include "Nodes/TabOverlay.h"
#include "Nodes/Text.h"
#include "Nodes/TextButton.h"
#include "Nodes/UserWidget.h"
#include "Nodes/VParent.h"
#include "Nodes/VRegion.h"
#include "Nodes/WorldCaptureImage.h"
#include "User/UserPreferences.h"
#include "Widgets/Input_Slider.h"

namespace
{

//# The padding of the content of the panel.
constexpr f32 PanelPadding{ 10.0f };
//# Each part of the body (see #LHumanoidShapeParameter::Group) has a column of at least this width.
constexpr f32 ColumnWidth{ 170.0f };
constexpr f32 ColumnSpace{ 16.0f };
//# Between the rows of a tab.
constexpr f32 RowSpace{ 18.0f };
//# Rows with fewer columns are padded to as many, so that the columns of every tab are as wide.
constexpr std::size_t ColumnsPerRow{ 4 };
//# Between the tab selectors and the content of a tab.
constexpr f32 TabContentPadding{ 10.0f };
//# Below the content of a tab, so that its end is not at the very edge when it is scrolled down.
constexpr f32 TabContentBottomPadding{ 12.0f };
//# The size of a picture of a hair, and how much room one takes in its row (with its button and the space between).
constexpr f32 HairPictureSize{ 128.0f };
constexpr f32 HairPictureRoom{ 144.0f };
//# What is left and right of the pictures in the panel, at most.
constexpr f32 HairPicturesMargin{ 80.0f };
constexpr std::size_t MinHairPicturesPerRow{ 3 };
//# Between the content and the right edge of the scroll region, where the scroll bar is.
constexpr f32 ScrollBarGutter{ 12.0f };

//# The name of a value of a column.
NODISCARD TJxxUnique<Jafg::WNode> CreateValueName(Jafg::LViewport& Viewport, LStringView Name)
{
    return Jafg::NewNode(Viewport).Class<Jafg::WText>()
        .Anchor(Jafg::EAnchor::HFill)
        .Padding(Jafg::LPadding{Jafg::ENodeSize::Points, 0.0f, 4.0f, 0.0f, 0.0f})
        .Content(LString{Name})
        .Unique();
}

//# A column of values below a title. @see #ColumnWidth
NODISCARD TJxxUnique<Jafg::WNode> CreateColumn(Jafg::LViewport& Viewport, LStringView Title, Jafg::WVParent** Out)
{
    return Jafg::NewNode(Viewport).Class<Jafg::WVParent>().SaveTo(Out)
        .Anchor(Jafg::EAnchor::HFill)
        .MinDesiredSize(Jafg::LNodeSize2{Jafg::ENodeSize::StaticPoints, ColumnWidth, 0.0f})
        .Space(2_pt)
    [
        Jafg::NewNode(Viewport).Class<Jafg::WText>()
            .Anchor(Jafg::EAnchor::HFill)
            .TextScale(Jafg::ETextScale::SubHeader)
            .Content(LString{Title})
    ].Unique();
}

//# A slider of a value in [Min, Max] that shows the value times #Scale in whole steps (e.g., 100 for percent).
NODISCARD TJxxUnique<Jafg::WNode> CreateScaledSlider(Jafg::LViewport& Viewport, f32 Value, f32 Min, f32 Max, f64 Scale
    , TCopyableFunction<void(f32 Value)> OnChanged, Jafg::WInput_Slider** Out = nullptr)
{
    /* Written right away. */
    Jafg::WInput_Slider* Unused{};
    return Jafg::NewNode(Viewport).Class<Jafg::WInput_Slider>().SaveTo(Out ? Out : &Unused)
        .Anchor(Jafg::EAnchor::HFill)
        .Value(std::round(static_cast<f64>(Value) * Scale))
        .Step(1.0)
        .Minimum(std::round(static_cast<f64>(Min) * Scale))
        .Maximum(std::round(static_cast<f64>(Max) * Scale))
        .OnValueChanged([OnChanged=std::move(OnChanged), Scale](f64 Scaled)
        {
            OnChanged(static_cast<f32>(Scaled / Scale));
        })
        .Unique();
}

//#
//# A slider of a value in [Min, Max] that shows DisplayMin at Min and DisplayMax at Max (linearly between, in whole
//# steps), e.g., years for an age.
//#
NODISCARD TJxxUnique<Jafg::WNode> CreateMappedSlider(Jafg::LViewport& Viewport, f32 Value, f32 Min, f32 Max
    , f32 DisplayMin, f32 DisplayMax, TCopyableFunction<void(f32 Value)> OnChanged)
{
    f64 const Scale{static_cast<f64>(DisplayMax - DisplayMin) / std::max(static_cast<f64>(Max - Min), 1.0e-9)};
    auto const Shown{[=](f32 const V) { return std::round(static_cast<f64>(DisplayMin) + static_cast<f64>(V - Min) * Scale); }};
    Jafg::WInput_Slider* Unused{};
    return Jafg::NewNode(Viewport).Class<Jafg::WInput_Slider>().SaveTo(&Unused)
        .Anchor(Jafg::EAnchor::HFill)
        .Value(Shown(Value))
        .Step(1.0)
        .Minimum(Shown(Min))
        .Maximum(Shown(Max))
        .OnValueChanged([OnChanged=std::move(OnChanged), Scale, Min, DisplayMin](f64 Displayed)
        {
            OnChanged(static_cast<f32>(static_cast<f64>(Min) + (Displayed - static_cast<f64>(DisplayMin)) / Scale));
        })
        .Unique();
}

//# A slider in percent of a value in [Min, Max].
NODISCARD TJxxUnique<Jafg::WNode> CreatePercentSlider(Jafg::LViewport& Viewport, f32 Value, f32 Min, f32 Max
    , TCopyableFunction<void(f32 Value)> OnChanged, Jafg::WInput_Slider** Out = nullptr)
{
    return ::CreateScaledSlider(Viewport, Value, Min, Max, 100.0, std::move(OnChanged), Out);
}

//# A color (sRGB, each channel in [0,1]) as it is drawn by widgets.
NODISCARD LColor ToWidgetColor(LVec3F const& Srgb) noexcept
{
    auto const Channel{[](f32 const C) { return static_cast<u8>(std::lround(maths::clamp(C, 0.0f, 1.0f) * 255.0f)); }};
    return LColor{Channel(Srgb.x), Channel(Srgb.y), Channel(Srgb.z)};
}

//# The widgets that show a color. @see #AddColor
struct LColorWidgets final
{
    Jafg::WBox* Preview{};
    Jafg::WInput_Slider* Hue{};
    Jafg::WInput_Slider* Saturation{};
    Jafg::WInput_Slider* Brightness{};
};

//# Between the swatches of the colors to pick from, which fill the width of the column.
constexpr f32 SwatchSpace{ 4.0f };
constexpr f32 SwatchHeight{ 18.0f };
constexpr std::size_t SwatchesPerRow{ 6 };
//# In a column that is as wide as two others.
constexpr std::size_t SwatchesPerWideRow{ 15 };
//# The boxes that a color ramp is drawn with.
constexpr std::size_t RampBoxes{ 96 };

//#
//# Adds a color to #Column: The color above colors to pick from (#Presets), then its hue (in degrees), its saturation
//# and its brightness (in percent). Picking a color moves the sliders.
//#
//# @param GetColor Returns a reference to something with a Hue, a Saturation and a Brightness (e.g., #Jgc::LHumanoidEye).
//# @return Shows the color that GetColor returns now, e.g., after it refers to another one. Does not call #Changed.
//#
template<typename TGetColor>
TCopyableFunction<void()> AddColor(Jafg::LViewport& Viewport, Jafg::WVParent& Column, LStringView const Name, std::span<Jgc::LHumanoidColorPreset const> const Presets
    , TGetColor const GetColor, TCopyableFunction<void()> const& Changed, std::size_t const SwatchesInRow = SwatchesPerRow)
{
    typedef std::remove_reference_t<std::invoke_result_t<TGetColor const&>> LValue;

    /* Lives as long as the panel, as do the callbacks that share it. */
    auto Widgets{std::make_shared<LColorWidgets>()};
    auto const GetDisplayed{[GetColor]
    {
        LValue const& Color{GetColor()};
        return ::ToWidgetColor(Jgc::GetHumanoidDisplayColor(Color.Hue, Color.Saturation, Color.Brightness));
    }};
    auto const ShowColor{[Widgets, GetDisplayed]
    {
        if (Widgets->Preview)
        {
            Widgets->Preview->Brush.Tint = GetDisplayed();
        }
    }};

    /* Everything, also the values as the sliders show them, without calling them back. */
    auto const ShowAll{[Widgets, GetColor, ShowColor]
    {
        LValue const& Color{GetColor()};
        Widgets->Hue->SetValue(static_cast<f64>(Color.Hue) * 360.0);
        Widgets->Saturation->SetValue(static_cast<f64>(Color.Saturation) * 100.0);
        Widgets->Brightness->SetValue(static_cast<f64>(Color.Brightness) * 100.0);
        ShowColor();
    }};

    Column.AddChild(::CreateValueName(Viewport, Name));
    Column.AddChild(Jafg::NewNode(Viewport).Class<Jafg::WBox>().SaveTo(&Widgets->Preview)
        .Anchor(Jafg::EAnchor::HFill)
        .MinDesiredSize(Jafg::LNodeSize2{Jafg::ENodeSize::StaticPoints, 0.0f, SwatchHeight + 4.0f})
        .Tint(GetDisplayed())
        .OutlineTint(0x5F5F5FFF_color)
        .OutlineThickness(1.0f)
        .Unique());

    /* The colors to pick from, in rows that fill the width. */
    Jafg::WHParent* Row{};
    std::size_t InRow{SwatchesInRow};
    for (Jgc::LHumanoidColorPreset const& Preset: Presets)
    {
        if (InRow == SwatchesInRow)
        {
            Column.AddChild(Jafg::NewNode(Viewport).Class<Jafg::WHParent>().SaveTo(&Row)
                .Anchor(Jafg::EAnchor::HFill)
                .Padding(Jafg::LPadding{Jafg::ENodeSize::StaticPoints, 0.0f, SwatchSpace, 0.0f, 0.0f})
                .Space(Jafg::LNodeSize1{Jafg::ENodeSize::StaticPoints, SwatchSpace})
                .Unique());
            check(Row)
            InRow = 0;
        }
        ++InRow;

        LColor const Color{::ToWidgetColor(Jgc::GetHumanoidDisplayColor(Preset.Hue, Preset.Saturation, Preset.Brightness))};
        Jafg::LStylePalette const Palette{
            .Normal=  {.Tint=Color, .Outline=0x5F5F5FFF_color, .OutlineThickness=1u, .TextTint=Color},
            .Hover=   {.Tint=Color, .Outline=Colors::White,    .OutlineThickness=2u, .TextTint=Color},
            .Press=   {.Tint=Color, .Outline=Colors::White,    .OutlineThickness=2u, .TextTint=Color},
            .Selected={.Tint=Color, .Outline=Colors::White,    .OutlineThickness=2u, .TextTint=Color},
            .Disabled={.Tint=Color, .Outline=0x5F5F5FFF_color, .OutlineThickness=1u, .TextTint=Color},
            };
        Row->AddChild(Jafg::NewNode(Viewport).Class<Jafg::WButton>()
            .Anchor(Jafg::EAnchor::HFill)
            .MinDesiredSize(Jafg::LNodeSize2{Jafg::ENodeSize::StaticPoints, 0.0f, SwatchHeight})
            .Palette(Palette)
            .Tooltip(LString{Preset.Name})
            .OnKeyEventFocused([GetColor, ShowAll, Changed, Preset](Jafg::WNode& Self, Jafg::LNodeKeyEventInfo const& Info, Jafg::LKeyEvent const& Event)
            {
                if (Event.Is<Jafg::ERawInputStateBits::Release>(Jafg::ELogicalKey::LeftMouseButton)
                    && Info.CursorLocation && Self.AabbTest({.Translation = Info.Translation}, *Info.CursorLocation))
                {
                    LValue& Picked{GetColor()};
                    Picked.Hue = Preset.Hue;
                    Picked.Saturation = Preset.Saturation;
                    Picked.Brightness = Preset.Brightness;
                    ShowAll();
                    Changed();
                    return Jafg::LNodeReply::Handled();
                }
                return Jafg::LNodeReply::Unhandled();
            })
            .Unique());
    }
    /* The last row keeps the width of the swatches of the others. */
    for (; Row && InRow < SwatchesInRow; ++InRow)
    {
        Row->AddChild(Jafg::NewNode(Viewport).Class<Jafg::WSpacer>()
            .Anchor(Jafg::EAnchor::HFill)
            .Unique());
    }

    /* The sliders. Each changes one value of the color and shows the new one. */
    auto const OnValue{[GetColor, ShowColor, Changed](f32 LValue::* const Value)
    {
        return [GetColor, ShowColor, Changed, Value](f32 const NewValue)
        {
            GetColor().*Value = NewValue;
            ShowColor();
            Changed();
        };
    }};
    LValue const& Current{GetColor()};
    Column.AddChild(::CreateValueName(Viewport, "Hue"));
    Column.AddChild(::CreateScaledSlider(Viewport, Current.Hue, 0.0f, 1.0f, 360.0, OnValue(&LValue::Hue), &Widgets->Hue));
    Column.AddChild(::CreateValueName(Viewport, "Saturation"));
    Column.AddChild(::CreatePercentSlider(Viewport, Current.Saturation, 0.0f, 1.0f, OnValue(&LValue::Saturation), &Widgets->Saturation));
    Column.AddChild(::CreateValueName(Viewport, "Brightness"));
    Column.AddChild(::CreatePercentSlider(Viewport, Current.Brightness, 0.0f, 1.0f, OnValue(&LValue::Brightness), &Widgets->Brightness));
    check(Widgets->Hue && Widgets->Saturation && Widgets->Brightness)
    return ShowAll;
}

//# Adds a column for an eye to #Columns: The color of its iris (@see #AddColor) and its glow (in percent).
void AddEyeColumn(Jafg::LViewport& Viewport, Jafg::WHParent& Columns, Jgc::EHumanoidEye const Eye
    , std::shared_ptr<Jgc::LCustomizationPanelInfo> const& State, TCopyableFunction<void()> const& Changed)
{
    Jafg::WVParent* Column{};
    Columns.AddChild(::CreateColumn(Viewport, Jgc::GetHumanoidEyeName(Eye), &Column));
    check(Column)

    auto const GetEye{[State, Eye]() -> Jgc::LHumanoidEye& { return State->Appearance->GetEye(Eye); }};
    (void)::AddColor(Viewport, *Column, "Iris", Jgc::GetHumanoidEyeColorPresets(), GetEye, Changed);
    Column->AddChild(::CreateValueName(Viewport, "Glow"));
    Column->AddChild(::CreatePercentSlider(Viewport, GetEye().Glow, 0.0f, 1.0f, [GetEye, Changed](f32 const NewValue)
    {
        GetEye().Glow = NewValue;
        Changed();
    }));
}

//# The widgets that show the color ramp of a hair color. @see #AddHairColorColumn
struct LRampWidgets final
{
    std::array<Jafg::WBox*, RampBoxes> Boxes{};
    //# One per stop that a ramp can have: The root, those between (shown as far as there are any) and the tip.
    std::array<Jafg::WTextButton*, Jgc::LHumanoidHairColor::MaxStops> Stops{};
    Jafg::WTextButton* Add{};
    Jafg::WTextButton* Remove{};
    //# Names the selected stop.
    Jafg::WText* StopTitle{};
    Jafg::WInput_Slider* Position{};
    //# Shows the color of the selected stop. Must not own these widgets.
    TCopyableFunction<void()> ShowStopColor;
};

//# The width of the buttons that add and remove stops of a color ramp.
constexpr f32 RampToolWidth{ 32.0f };

//# A small button of a color ramp. A stop (#bStop) is selectable and shares the width of its row, others have a fixed width.
NODISCARD TJxxUnique<Jafg::WNode> CreateRampButton(Jafg::LViewport& Viewport, LString Content, LString Tooltip, bool const bStop
    , TCopyableFunction<void()> OnClick, Jafg::WTextButton** Out, bool const bPrimary = false)
{
    auto& Prefs{Jafg::GetSingleton<Jafg::JUserPreferences>()};
    return Jafg::NewNode(Viewport).Class<Jafg::WTextButton>().SaveTo(Out)
        .Anchor(bStop ? Jafg::EAnchor::HFill : Jafg::EAnchor::TopLeft)
        .MinDesiredSize(Jafg::LNodeSize2{Jafg::ENodeSize::StaticPoints, bStop ? 0.0f : RampToolWidth, 0.0f})
        .Content(std::move(Content))
        .Tooltip(std::move(Tooltip))
        .Palette(bPrimary ? *Prefs.PrimaryPaletteSolid : *Prefs.SecondaryPaletteSolid)
        .InAllBrushes<&Jafg::LBoxBrush::Padding>({5_pt, 1})
        .Selectable(bStop)
        .OnKeyEventFocused([OnClick=std::move(OnClick)](Jafg::WNode& Self, Jafg::LNodeKeyEventInfo const& Info, Jafg::LKeyEvent const& Event)
        {
            if (Event.Is<Jafg::ERawInputStateBits::Release>(Jafg::ELogicalKey::LeftMouseButton)
                && Info.CursorLocation && Self.AabbTest({.Translation = Info.Translation}, *Info.CursorLocation))
            {
                OnClick();
                return Jafg::LNodeReply::Handled();
            }
            return Jafg::LNodeReply::Unhandled();
        })
        .Unique();
}

//# A framed part of a column with a title. Values go into #OutContent.
NODISCARD TJxxUnique<Jafg::WNode> CreateFrame(Jafg::LViewport& Viewport, LStringView const Title, Jafg::WVParent** OutContent, Jafg::WText** OutTitle)
{
    auto& Prefs{Jafg::GetSingleton<Jafg::JUserPreferences>()};
    return Jafg::NewNode(Viewport).Class<Jafg::WRegion>()
        .Anchor(Jafg::EAnchor::HFill)
        .Tint(*Prefs.BackgroundColor)
        .OutlineTint(0x3A3F47FF_color)
        .OutlineThickness(1.0f)
    [
        Jafg::NewNode(Viewport).Class<Jafg::WVParent>().SaveTo(OutContent)
            .Anchor(Jafg::EAnchor::HFill)
            .Padding(Jafg::LPadding{Jafg::ENodeSize::StaticPoints, 8.0f, 6.0f, 8.0f, 10.0f})
            .Space(2_pt)
        [
            Jafg::NewNode(Viewport).Class<Jafg::WText>().SaveTo(OutTitle)
                .Anchor(Jafg::EAnchor::HFill)
                .TextScale(Jafg::ETextScale::SubHeader)
                .Content(LString{Title})
        ]
    ].Unique();
}

//#
//# Adds a wide column for a color of the hair to #Columns: Its color ramp from the root to the tip and the stops of the
//# ramp to add, select and remove them. Below, two frames tell apart what each stop has for itself (its position and its
//# color, @see #AddColor) and what all of them share (metalness, roughness and glow, in percent).
//#
void AddHairColorColumn(Jafg::LViewport& Viewport, Jafg::WHParent& Columns, LStringView const Title, Jgc::EHumanoidHairColor const Which
    , std::shared_ptr<Jgc::LCustomizationPanelInfo> const& State, TCopyableFunction<void()> const& Changed)
{
    constexpr std::size_t TipButton{Jgc::LHumanoidHairColor::MaxStops - 1};

    Jafg::WVParent* Column{};
    Columns.AddChild(::CreateColumn(Viewport, Title, &Column));
    check(Column)
    /* As wide as two columns, whatever buttons of the ramp are shown. */
    Column->MinDesiredSize = Jafg::LNodeSize2{Jafg::ENodeSize::StaticPoints, 2.0f * ColumnWidth + ColumnSpace, 0.0f};

    /* They live as long as the panel, as do the callbacks that share them. The selected one is a button of the stops. */
    auto Widgets{std::make_shared<LRampWidgets>()};
    auto Selected{std::make_shared<std::size_t>(0)};
    auto const GetColor{[State, Which]() -> Jgc::LHumanoidHairColor& { return State->Appearance->GetHairColor(Which); }};
    auto const GetStop{[GetColor, Selected]() -> Jgc::LHumanoidHairStop&
    {
        TArray<Jgc::LHumanoidHairStop>& Ramp{GetColor().Ramp};
        return *Selected == TipButton ? Ramp.back() : Ramp[*Selected];
    }};

    auto const ShowRamp{[Widgets, GetColor]
    {
        for (auto Idx{0uz}; Idx < RampBoxes; ++Idx)
        {
            f32 const Position{(static_cast<f32>(Idx) + 0.5f) / static_cast<f32>(RampBoxes)};
            Widgets->Boxes[Idx]->Brush.Tint = ::ToWidgetColor(Jgc::GetHumanoidHairRampDisplayColor(GetColor(), Position));
        }
    }};
    auto const ShowStops{[Widgets, Selected, GetColor, GetStop]
    {
        std::size_t const Count{GetColor().Ramp.size()};
        auto const Show{[](Jafg::WNode& Node, bool const bShown)
        {
            Node.SetVisibility(bShown ? Jafg::ENodeVisibility::Visible : Jafg::ENodeVisibility::Collapsed);
        }};
        for (auto Idx{0uz}; Idx < Widgets->Stops.size(); ++Idx)
        {
            Widgets->Stops[Idx]->SetSelected(Idx == *Selected);
            Show(*Widgets->Stops[Idx], Idx == TipButton || Idx + 1 < Count);
        }
        Widgets->Add->SetEnabled(Count < Jgc::LHumanoidHairColor::MaxStops);
        /* The root and the tip stay. */
        Widgets->Remove->SetEnabled(*Selected != 0 && *Selected != TipButton);
        Widgets->StopTitle->SetContent(*Selected == 0 ? LString{"Only this stop: Root"}
            : *Selected == TipButton ? LString{"Only this stop: Tip"} : algo::sprintf("Only this stop: {}", *Selected + 1));
        Widgets->Position->SetValue(static_cast<f64>(GetStop().Position) * 100.0);
        Widgets->ShowStopColor();
    }};
    auto const RampChanged{[ShowRamp, Changed]
    {
        ShowRamp();
        Changed();
    }};

    Column->AddChild(::CreateValueName(Viewport, "Root to tip"));
    Jafg::WHParent* Bar{};
    Column->AddChild(Jafg::NewNode(Viewport).Class<Jafg::WHParent>().SaveTo(&Bar)
        .Anchor(Jafg::EAnchor::HFill)
        .Unique());
    check(Bar)
    for (Jafg::WBox*& Box: Widgets->Boxes)
    {
        Bar->AddChild(Jafg::NewNode(Viewport).Class<Jafg::WBox>().SaveTo(&Box)
            .Anchor(Jafg::EAnchor::HFill)
            .MinDesiredSize(Jafg::LNodeSize2{Jafg::ENodeSize::StaticPoints, 0.0f, SwatchHeight + 4.0f})
            .Unique());
        check(Box)
    }

    /* The button to add a stop, then the panel with the stops and the button to remove the selected one. */
    Jafg::WHParent* Tools{};
    Column->AddChild(Jafg::NewNode(Viewport).Class<Jafg::WHParent>().SaveTo(&Tools)
        .Anchor(Jafg::EAnchor::HFill)
        .Padding(Jafg::LPadding{Jafg::ENodeSize::StaticPoints, 0.0f, SwatchSpace, 0.0f, SwatchSpace})
        .Space(Jafg::LNodeSize1{Jafg::ENodeSize::StaticPoints, 2.0f * SwatchSpace})
        .Unique());
    check(Tools)
    Tools->AddChild(::CreateRampButton(Viewport, "+", "Add a stop before the tip.", false, [Selected, ShowStops, GetColor, RampChanged]
    {
        Jgc::LHumanoidHairColor& Color{GetColor()};
        if (Color.Ramp.size() >= Jgc::LHumanoidHairColor::MaxStops)
        {
            return;
        }
        Jgc::AddHumanoidHairStop(Color);
        *Selected = Color.Ramp.size() - 2;
        ShowStops();
        RampChanged();
    }, &Widgets->Add, true));
    Jafg::WHParent* Stops{};
    Tools->AddChild(Jafg::NewNode(Viewport).Class<Jafg::WRegion>()
        .Anchor(Jafg::EAnchor::HFill)
        .Tint(*Jafg::GetSingleton<Jafg::JUserPreferences>().BackgroundColor)
        .OutlineTint(0x3A3F47FF_color)
        .OutlineThickness(1.0f)
        [
            Jafg::NewNode(Viewport).Class<Jafg::WHParent>().SaveTo(&Stops)
                .Anchor(Jafg::EAnchor::HFill)
                .Space(Jafg::LNodeSize1{Jafg::ENodeSize::StaticPoints, SwatchSpace})
        ].Unique());
    check(Stops)
    for (auto Idx{0uz}; Idx < Widgets->Stops.size(); ++Idx)
    {
        LString Content{Idx == 0 ? LString{"Root"} : Idx == TipButton ? LString{"Tip"} : algo::sprintf("{}", Idx + 1)};
        Stops->AddChild(::CreateRampButton(Viewport, std::move(Content), "Change this stop.", true, [Selected, ShowStops, Idx]
        {
            *Selected = Idx;
            ShowStops();
        }, &Widgets->Stops[Idx]));
    }
    Stops->AddChild(::CreateRampButton(Viewport, "-", "Remove the selected stop (not the root or the tip).", false, [Selected, ShowStops, GetColor, RampChanged]
    {
        TArray<Jgc::LHumanoidHairStop>& Ramp{GetColor().Ramp};
        if (*Selected == 0 || *Selected + 1 >= Ramp.size())
        {
            return;
        }
        Ramp.erase(Ramp.begin() + static_cast<std::ptrdiff_t>(*Selected));
        --*Selected;
        ShowStops();
        RampChanged();
    }, &Widgets->Remove));

    Jafg::WVParent* StopFrame{};
    Column->AddChild(::CreateFrame(Viewport, "Only this stop", &StopFrame, &Widgets->StopTitle));
    check(StopFrame && Widgets->StopTitle)
    StopFrame->AddChild(::CreateValueName(Viewport, "Position"));
    StopFrame->AddChild(::CreatePercentSlider(Viewport, GetStop().Position, 0.0f, 1.0f, [GetStop, RampChanged](f32 const NewValue)
    {
        GetStop().Position = NewValue;
        RampChanged();
    }, &Widgets->Position));
    Widgets->ShowStopColor = ::AddColor(Viewport, *StopFrame, "Color", Jgc::GetHumanoidHairColorPresets(), GetStop, RampChanged, SwatchesPerWideRow);

    Column->AddChild(Jafg::NewNode(Viewport).Class<Jafg::WSpacer>()
        .MinDesiredSize(Jafg::LNodeSize2{Jafg::ENodeSize::StaticPoints, 0.0f, 2.0f * SwatchSpace})
        .Unique());
    Jafg::WVParent* SharedFrame{};
    Jafg::WText* SharedTitle{};
    Column->AddChild(::CreateFrame(Viewport, "Shared by all stops", &SharedFrame, &SharedTitle));
    check(SharedFrame)

    /* How the ramp is interpolated. One of the buttons is selected. They live as long as the panel, as do their callbacks. */
    SharedFrame->AddChild(::CreateValueName(Viewport, "Interpolation"));
    Jafg::WHParent* ModeRow{};
    SharedFrame->AddChild(Jafg::NewNode(Viewport).Class<Jafg::WHParent>().SaveTo(&ModeRow)
        .Anchor(Jafg::EAnchor::HFill)
        .Space(Jafg::LNodeSize1{Jafg::ENodeSize::StaticPoints, SwatchSpace})
        .Unique());
    check(ModeRow)
    auto Modes{std::make_shared<std::array<Jafg::WTextButton*, Jgc::HumanoidHairRampModes.size()>>()};
    auto const ShowMode{[Modes, GetColor]
    {
        for (auto Idx{0uz}; Idx < Modes->size(); ++Idx)
        {
            (*Modes)[Idx]->SetSelected(Jgc::HumanoidHairRampModes[Idx] == GetColor().RampMode);
        }
    }};
    for (auto Idx{0uz}; Idx < Modes->size(); ++Idx)
    {
        Jgc::EHumanoidHairRampMode const Mode{Jgc::HumanoidHairRampModes[Idx]};
        ModeRow->AddChild(::CreateRampButton(Viewport, LString{Jgc::GetHumanoidHairRampModeName(Mode)}, "How the colors between the stops are interpolated.", true
            , [GetColor, ShowMode, RampChanged, Mode]
        {
            GetColor().RampMode = Mode;
            ShowMode();
            RampChanged();
        }, &(*Modes)[Idx]));
    }
    ShowMode();

    for (auto const& [Name, Value]: {
        std::pair{LStringView{"Metallic"},  &Jgc::LHumanoidHairColor::Metalness},
        std::pair{LStringView{"Roughness"}, &Jgc::LHumanoidHairColor::Roughness},
        std::pair{LStringView{"Glow"},      &Jgc::LHumanoidHairColor::Glow},
        })
    {
        SharedFrame->AddChild(::CreateValueName(Viewport, Name));
        SharedFrame->AddChild(::CreatePercentSlider(Viewport, GetColor().*Value, 0.0f, 1.0f, [GetColor, Changed, Value](f32 const NewValue)
        {
            GetColor().*Value = NewValue;
            Changed();
        }));
    }

    check(Widgets->Add && Widgets->Remove && Widgets->Position && algo::all_of(Widgets->Stops, [](auto const* Button) { return Button != nullptr; }))
    ShowRamp();
    ShowStops();
}

//# Pads a row with empty columns up to #ColumnsPerRow, so that its columns are as wide as those of every other tab.
void PadColumns(Jafg::LViewport& Viewport, Jafg::WHParent& Row)
{
    while (Row.GetChildren().size() < ColumnsPerRow)
    {
        Row.AddChild(Jafg::NewNode(Viewport).Class<Jafg::WSpacer>()
            .Anchor(Jafg::EAnchor::HFill)
            .MinDesiredSize(Jafg::LNodeSize2{Jafg::ENodeSize::StaticPoints, ColumnWidth, 0.0f})
            .Unique());
    }
}

//# Bald (empty) and then every hair of #Hairs, in this order: The order of the pictures of the hairs.
NODISCARD TArray<LString> WithBald(std::span<LString const> const Hairs)
{
    TArray<LString> Result{LString{}};
    Result.insert(Result.end(), Hairs.begin(), Hairs.end());
    return Result;
}

//#
//# Adds a button per hair (bald first, then #Hairs) to #Column. The button of the current hair is selected. Selecting
//# another one deselects it.
//#
void AddHairButtons(Jafg::LViewport& Viewport, Jafg::WVParent& Column, std::span<LString const> const Hairs, LString const& Current
    , TCopyableFunction<void(LString const& Hair)> OnSelected)
{
    auto& Prefs{Jafg::GetSingleton<Jafg::JUserPreferences>()};
    Column.AddChild(::CreateValueName(Viewport, "Style"));
    /* Every button of the group. They live as long as the panel, as do their callbacks. */
    auto Group{std::make_shared<TArray<Jafg::WTextButton*>>()};
    for (LString const& Hair: ::WithBald(Hairs))
    {
        Jafg::WTextButton* Button{};
        Column.AddChild(Jafg::NewNode(Viewport).Class<Jafg::WTextButton>().SaveTo(&Button)
            .Anchor(Jafg::EAnchor::HFill)
            .Content(Jgc::GetHumanoidHairDisplayName(Hair))
            .Palette(*Prefs.SecondaryPaletteSolid)
            .InAllBrushes<&Jafg::LBoxBrush::Padding>({5_pt, 1})
            .Selectable(true)
            .Selected(Hair == Current)
            .OnKeyEventFocused([Group, Hair, OnSelected](Jafg::WNode& Self, Jafg::LNodeKeyEventInfo const& Info, Jafg::LKeyEvent const& Event)
            {
                if (Event.Is<Jafg::ERawInputStateBits::Release>(Jafg::ELogicalKey::LeftMouseButton)
                    && Info.CursorLocation && Self.AabbTest({.Translation = Info.Translation}, *Info.CursorLocation))
                {
                    for (Jafg::WTextButton* const Other: *Group)
                    {
                        Other->SetSelected(Other == &Self);
                    }
                    OnSelected(Hair);
                    return Jafg::LNodeReply::Handled();
                }
                return Jafg::LNodeReply::Unhandled();
            })
            .Unique());
        check(Button)
        Group->push_back(Button);
    }
}

//#
//# Adds a picture of every hair (bald first, then #Hairs) to #Column to pick it from, in rows of #PerRow,
//# each with its name below. Tile i of #Pictures shows the hair i of that order. The picture of the current hair is
//# selected. Selecting another one deselects it.
//#
void AddHairPictures(Jafg::LViewport& Viewport, Jafg::WVParent& Column, std::shared_ptr<Jafg::LWorldCapture const> const& Pictures
    , std::span<LString const> const Hairs, LString const& Current, std::size_t const PerRow, TCopyableFunction<void(LString const& Hair)> OnSelected)
{
    auto& Prefs{Jafg::GetSingleton<Jafg::JUserPreferences>()};
    Column.AddChild(::CreateValueName(Viewport, "Style"));

    LColor const Background{0x1A1D22FF_color};
    /* The selected picture is outlined in the primary color, as selected buttons are filled with it. */
    LColor const Primary{(*Prefs.PrimaryPaletteSolid).Selected.Tint};
    Jafg::LStylePalette const Palette{
        .Normal=  {.Tint=Background, .Outline=0x3A3F47FF_color, .OutlineThickness=1u, .TextTint=Colors::White},
        .Hover=   {.Tint=Background, .Outline=0xA0A6B0FF_color, .OutlineThickness=2u, .TextTint=Colors::White},
        .Press=   {.Tint=Background, .Outline=Colors::White,    .OutlineThickness=2u, .TextTint=Colors::White},
        .Selected={.Tint=Background, .Outline=Primary,          .OutlineThickness=2u, .TextTint=Colors::White},
        .Disabled={.Tint=Background, .Outline=0x3A3F47FF_color, .OutlineThickness=1u, .TextTint=Colors::White},
        };

    /* Every picture of the group. They live as long as the panel, as do their callbacks. */
    auto Group{std::make_shared<TArray<Jafg::WButton*>>()};
    Jafg::WHParent* Row{};
    std::size_t InRow{PerRow};
    TArray<LString> const All{::WithBald(Hairs)};
    for (auto Tile{0uz}; Tile < All.size(); ++Tile)
    {
        LString const& Hair{All[Tile]};
        if (InRow == PerRow)
        {
            Column.AddChild(Jafg::NewNode(Viewport).Class<Jafg::WHParent>().SaveTo(&Row)
                .Padding(Jafg::LPadding{Jafg::ENodeSize::StaticPoints, 0.0f, SwatchSpace, 0.0f, 0.0f})
                .Space(Jafg::LNodeSize1{Jafg::ENodeSize::StaticPoints, SwatchSpace * 2.0f})
                .Unique());
            check(Row)
            InRow = 0;
        }
        ++InRow;

        Jafg::WButton* Button{};
        Row->AddChild(Jafg::NewNode(Viewport).Class<Jafg::WButton>().SaveTo(&Button)
            .Palette(Palette)
            .Selectable(true)
            .Selected(Hair == Current)
            .OnKeyEventFocused([Group, Hair, OnSelected](Jafg::WNode& Self, Jafg::LNodeKeyEventInfo const& Info, Jafg::LKeyEvent const& Event)
            {
                if (Event.Is<Jafg::ERawInputStateBits::Release>(Jafg::ELogicalKey::LeftMouseButton)
                    && Info.CursorLocation && Self.AabbTest({.Translation = Info.Translation}, *Info.CursorLocation))
                {
                    for (Jafg::WButton* const Other: *Group)
                    {
                        Other->SetSelected(Other == &Self);
                    }
                    OnSelected(Hair);
                    return Jafg::LNodeReply::Handled();
                }
                return Jafg::LNodeReply::Unhandled();
            })
        [
            Jafg::NewNode(Viewport).Class<Jafg::WVParent>()
                .Padding(Jafg::LPadding{Jafg::ENodeSize::StaticPoints, 3.0f, 3.0f, 3.0f, 3.0f})
                .Space(2_pt)
            [
                Jafg::NewNode(Viewport).Class<Jafg::WWorldCaptureImage>()
                    .MinDesiredSize(Jafg::LNodeSize2{Jafg::ENodeSize::StaticPoints, HairPictureSize, HairPictureSize})
                    .Capture(Pictures, static_cast<u32>(Tile))
                    .Tint(0x0B0C0FFF_color)
                + Jafg::NewNode(Viewport).Class<Jafg::WText>()
                    .Anchor(Jafg::EAnchor::HFill)
                    .TextAlign(Jafg::ETextHAlign::Center)
                    .Content(Jgc::GetHumanoidHairDisplayName(Hair))
            ]
        ].Unique());
        check(Button)
        Group->push_back(Button);
    }
}

//# A tab of the panel, whose content scrolls. @param OutContent Gets the rows of the tab.
NODISCARD Jafg::LTabCreateInfo CreateTab(Jafg::LViewport& Viewport, Jgc::ECustomizationTab const Tab
    , Jafg::WUserWidget** OutPage, Jafg::WVParent** OutContent)
{
    auto Page{Jafg::NewNode(Viewport).Class<Jafg::WUserWidget>()};
    std::move(Page).SaveTo(OutPage)
        .Anchor(Jafg::EAnchor::Fill)
    [
        /*
         * It does not grow with its content, so that its content scrolls instead of making the panel taller than the
         * viewport. The content keeps away from the right edge, where the scroll bar is drawn over it.
         */
        Jafg::NewNode(Viewport).Class<Jafg::WScrollRegion>()
            .Anchor(Jafg::EAnchor::Fill)
            .SkipBrushDraw(true)
        [
            Jafg::NewNode(Viewport).Class<Jafg::WVParent>().SaveTo(OutContent)
                .Anchor(Jafg::EAnchor::HFill)
                .Padding(Jafg::LPadding{Jafg::ENodeSize::StaticPoints, 0.0f, TabContentPadding, ScrollBarGutter, TabContentBottomPadding})
                .Space(Jafg::LNodeSize1{Jafg::ENodeSize::StaticPoints, RowSpace})
        ]
    ];
    return Jafg::LTabCreateInfo{
        .Selector = Jafg::LTabSelectorCreateInfo{.DisplayName = LString{Jgc::GetCustomizationTabName(Tab)}},
        .Panel = std::move(Page),
        };
}

//# A row of columns in a tab. Pad it when it is full (@see #PadColumns).
NODISCARD Jafg::WHParent& AddRow(Jafg::LViewport& Viewport, Jafg::WVParent& Content)
{
    Jafg::WHParent* Row{};
    Content.AddChild(Jafg::NewNode(Viewport).Class<Jafg::WHParent>().SaveTo(&Row)
        .Anchor(Jafg::EAnchor::HFill)
        .Space(Jafg::LNodeSize1{Jafg::ENodeSize::StaticPoints, ColumnSpace})
        .Unique());
    check(Row)
    return *Row;
}

//# A button at the bottom of the panel.
NODISCARD TJxxUnique<Jafg::WNode> CreateButton(Jafg::LViewport& Viewport, LString Content, TCopyableFunction<void()> OnClick, Jafg::WUserWidget* Panel)
{
    auto& Prefs{Jafg::GetSingleton<Jafg::JUserPreferences>()};
    return Jafg::NewNode(Viewport).Class<Jafg::WTextButton>()
        .Content(std::move(Content))
        .Palette(*Prefs.SecondaryPaletteSolid)
        .InAllTextBrushes<&Jafg::LTextBrush::TextScale>(Jafg::ETextScale::SubHeader)
        .InAllBrushes<&Jafg::LBoxBrush::Padding>({5_pt, 2})
        .OnKeyEventFocused([OnClick=std::move(OnClick), Panel](Jafg::WNode& Self, Jafg::LNodeKeyEventInfo const& Info, Jafg::LKeyEvent const& Event)
        {
            if (Event.Is<Jafg::ERawInputStateBits::Release>(Jafg::ELogicalKey::LeftMouseButton)
                && Info.CursorLocation && Self.AabbTest({.Translation = Info.Translation}, *Info.CursorLocation))
            {
                if (OnClick)
                {
                    OnClick();
                }
                /* Nobody closed it. */
                if (!Panel->_IsGarbage())
                {
                    Panel->MarkAsGarbage_v2();
                }
                return Jafg::LNodeReply::Handled();
            }
            return Jafg::LNodeReply::Unhandled();
        })
        .Unique();
}

} /* ~Namespace <Anonymous> */

LStringView Jgc::GetCustomizationTabName(ECustomizationTab const Tab) noexcept
{
    switch (Tab)
    {
    case ECustomizationTab::Dna:  return "DNA";
    case ECustomizationTab::Head: return "Head";
    case ECustomizationTab::Eyes: return "Eyes";
    case ECustomizationTab::Hair: return "Hair";
    case ECustomizationTab::Body: return "Body";
    }
    std::unreachable();
}

Jafg::WUserWidget& Jgc::OpenCustomizationPanel(Jafg::LViewport& Viewport, LCustomizationPanelInfo Info)
{
    auto& Prefs{Jafg::GetSingleton<Jafg::JUserPreferences>()};
    /* Shared by every slider and button. Lives as long as the panel. */
    auto State{std::make_shared<LCustomizationPanelInfo>(std::move(Info))};
    bool const bAppearance{State->Appearance.has_value()};

    Jafg::WUserWidget& Panel{*Jafg::ConstructWidget(Jafg::TNodeStaticInit<Jafg::WUserWidget>{Viewport})};
    /* From the top left: As wide as wanted, as high as the viewport. */
    Panel.Anchor = Jafg::LAnchor{0.0f, 0.0f, maths::clamp(State->Width, 0.0f, 1.0f), 1.0f};

    /* A page per tab. Tabs about the appearance only with one. */
    struct LPage final
    {
        ECustomizationTab Tab;
        Jafg::WUserWidget* Page{};
        Jafg::WVParent* Content{};
    };
    auto Pages{std::make_shared<TArray<LPage>>()};
    TArray<Jafg::LTabCreateInfo> Tabs;
    for (ECustomizationTab const Tab: CustomizationTabs)
    {
        if (bAppearance || Tab == ECustomizationTab::Head || Tab == ECustomizationTab::Body)
        {
            Pages->push_back(LPage{.Tab = Tab});
        }
    }
    /* Not while the pages are added: Each saves where its page is. */
    Tabs.reserve(Pages->size());
    for (LPage& Page: *Pages)
    {
        Tabs.push_back(::CreateTab(Viewport, Page.Tab, &Page.Page, &Page.Content));
    }
    auto const FindContent{[&Pages](ECustomizationTab const Tab) -> Jafg::WVParent*
    {
        auto It{algo::find(*Pages, Tab, &LPage::Tab)};
        return It != Pages->end() ? It->Content : nullptr;
    }};

    Jafg::WTabOverlay* Overlay{};
    Jafg::WHParent* Buttons{};
    Panel.AddChild(Jafg::NewNode(Viewport).Class<Jafg::WVRegion>()
        .Anchor(Jafg::EAnchor::Fill)
        /*
         * Clicks on the panel are not meant for the world behind it (e.g., the input contexts of the station). Gets
         * every press on the panel that nothing in it (e.g., a slider) has used.
         */
        .Visibility(Jafg::ENodeVisibility::Visible)
        .OnKeyEventUnfocused([](Jafg::WNode& Self, Jafg::LNodeKeyEventInfo const& Info, Jafg::LKeyEvent const& Event)
        {
            if ((   Event.Is<Jafg::ERawInputStateBits::Press>(Jafg::ELogicalKey::LeftMouseButton)
                 || Event.Is<Jafg::ERawInputStateBits::Press>(Jafg::ELogicalKey::RightMouseButton))
                && Self.AabbTest(Info))
            {
                return Jafg::LNodeReply::Handled();
            }
            return Jafg::LNodeReply::Unhandled();
        })
        .Tint(*Prefs.ForegroundColor)
        .Padding({Jafg::LNodeSize1{Jafg::ENodeSize::Points, PanelPadding}, 8})
        .Space(4_pt)
    [
        Jafg::NewNode(Viewport).Class<Jafg::WText>()
            .Anchor(Jafg::EAnchor::HFill)
            .TextScale(Jafg::ETextScale::Header)
            .Padding(Jafg::LPadding{Jafg::ENodeSize::Points, 0.0f, 0.0f, 0.0f, 4.0f})
            .Content("Character Customization")
        /* Takes the height that the title and the buttons leave. Its tabs only select; they never move or close. */
        + Jafg::NewNode(Viewport).Class<Jafg::WTabOverlay>().SaveTo(&Overlay)
            .Anchor(Jafg::EAnchor::Fill)
            .FixedTabs(true)
            .OnSelectedTabChanged([State, Pages](Jafg::WTabOverlay&, Jafg::WTabOverlay::Tab const& Selected)
            {
                auto It{algo::find(*Pages, Selected.second, &LPage::Page)};
                if (It != Pages->end() && State->OnTabChanged)
                {
                    State->OnTabChanged(It->Tab);
                }
            })
        + Jafg::NewNode(Viewport).Class<Jafg::WHParent>().SaveTo(&Buttons)
            .Anchor(Jafg::EAnchor::HFill)
            .Padding(Jafg::LPadding{Jafg::ENodeSize::Points, 0.0f, 8.0f, 0.0f, 0.0f})
            .Space(8_pt)
        [
            Jafg::NewNode(Viewport).Class<Jafg::WSpacer>()
                .Anchor(Jafg::EAnchor::Fill)
        ]
    ].Unique());
    check(Overlay && Buttons)
    for (Jafg::LTabCreateInfo& Tab: Tabs)
    {
        (void)Overlay->RegisterTab(std::move(Tab));
    }
    check(algo::all_of(*Pages, [](LPage const& Page) { return Page.Page && Page.Content; }))

    /* The shape: The head in its tab, everything else in the body tab. A column per part, a name above a slider per value. */
    {
        Jafg::WHParent* HeadRow{};
        Jafg::WHParent* BodyRow{};
        Jafg::WVParent* Column{};
        LStringView Group;
        for (LHumanoidShapeParameter const& Parameter: GetHumanoidShapeParameters())
        {
            if (!Column || Parameter.Group != Group)
            {
                Group = Parameter.Group;
                bool const bHead{Group == "Head"};
                Jafg::WHParent*& Row{bHead ? HeadRow : BodyRow};
                if (!Row)
                {
                    Row = &::AddRow(Viewport, *FindContent(bHead ? ECustomizationTab::Head : ECustomizationTab::Body));
                }
                Row->AddChild(::CreateColumn(Viewport, Group, &Column));
                check(Column)
            }

            Column->AddChild(::CreateValueName(Viewport, Parameter.DisplayName));
            Column->AddChild(::CreatePercentSlider(Viewport, State->Shape.*Parameter.Value, Parameter.Min, Parameter.Max
                , [State, Value=Parameter.Value](f32 const NewValue)
                {
                    State->Shape.*Value = NewValue;
                    if (State->OnChanged)
                    {
                        State->OnChanged(State->Shape);
                    }
                }));
        }
        for (Jafg::WHParent* const Row: {HeadRow, BodyRow})
        {
            if (Row)
            {
                ::PadColumns(Viewport, *Row);
            }
        }
    }

    /* The skin in the DNA tab, the hair and its look in the hair tab, and the eyes in theirs. */
    if (bAppearance)
    {
        auto const Changed{[State]
        {
            if (State->OnAppearanceChanged)
            {
                State->OnAppearanceChanged(*State->Appearance);
            }
        }};

        Jafg::WHParent& DnaRow{::AddRow(Viewport, *FindContent(ECustomizationTab::Dna))};

        /* The hairs first, across the whole width: As pictures, else as buttons. */
        Jafg::WVParent* StyleColumn{};
        ::AddRow(Viewport, *FindContent(ECustomizationTab::Hair)).AddChild(Jafg::NewNode(Viewport).Class<Jafg::WVParent>().SaveTo(&StyleColumn)
            .Anchor(Jafg::EAnchor::HFill)
            .Space(2_pt)
            [
                Jafg::NewNode(Viewport).Class<Jafg::WText>()
                    .Anchor(Jafg::EAnchor::HFill)
                    .TextScale(Jafg::ETextScale::SubHeader)
                    .Content("Hair")
            ].Unique());
        check(StyleColumn)
        auto const OnHair{[State, Changed](LString const& Hair)
        {
            State->Appearance->Hair = Hair;
            Changed();
        }};
        if (State->HairPictures)
        {
            /* As many in a row as fit while the panel is opened. */
            f32 const Width{static_cast<f32>(Viewport.GetExtent().width) * maths::clamp(State->Width, 0.0f, 1.0f) - HairPicturesMargin};
            std::size_t const PerRow{std::max(static_cast<std::size_t>(maths::max(Width, 0.0f) / HairPictureRoom), MinHairPicturesPerRow)};
            ::AddHairPictures(Viewport, *StyleColumn, State->HairPictures, State->Hairs, State->Appearance->Hair, PerRow, OnHair);
        }
        else
        {
            ::AddHairButtons(Viewport, *StyleColumn, State->Hairs, State->Appearance->Hair, OnHair);
        }

        /* The random factor below. */
        Jafg::WHParent& HairRow{::AddRow(Viewport, *FindContent(ECustomizationTab::Hair))};
        Jafg::WVParent* Column{};
        LStringView Group;
        for (LHumanoidAppearanceParameter const& Parameter: GetHumanoidAppearanceParameters())
        {
            if (!Column || Parameter.Group != Group)
            {
                Group = Parameter.Group;
                (IsHumanoidSkinGroup(Group) ? DnaRow : HairRow).AddChild(::CreateColumn(Viewport, Group, &Column));
                check(Column)
            }

            Column->AddChild(::CreateValueName(Viewport, Parameter.DisplayName));
            Column->AddChild(::CreateMappedSlider(Viewport, *State->Appearance.*Parameter.Value, Parameter.Min, Parameter.Max
                , Parameter.DisplayMin, Parameter.DisplayMax
                , [State, Changed, Value=Parameter.Value](f32 const NewValue)
                {
                    *State->Appearance.*Value = NewValue;
                    Changed();
                }));
        }

        /* The colors of the hair below, each as wide as two columns. */
        Jafg::WHParent& HairColorRow{::AddRow(Viewport, *FindContent(ECustomizationTab::Hair))};
        ::AddHairColorColumn(Viewport, HairColorRow, "Main color", EHumanoidHairColor::Main, State, Changed);
        ::AddHairColorColumn(Viewport, HairColorRow, "Random color", EHumanoidHairColor::Random, State, Changed);

        Jafg::WHParent& EyeRow{::AddRow(Viewport, *FindContent(ECustomizationTab::Eyes))};
        for (EHumanoidEye const Eye: HumanoidEyes)
        {
            ::AddEyeColumn(Viewport, EyeRow, Eye, State, Changed);
        }

        ::PadColumns(Viewport, DnaRow);
        ::PadColumns(Viewport, EyeRow);
    }

    Buttons->AddChild(::CreateButton(Viewport, "Discard", [State]{ if (State->OnDiscard) { State->OnDiscard(); } }, &Panel));
    Buttons->AddChild(::CreateButton(Viewport, "Apply", [State]{ if (State->OnApply) { State->OnApply(); } }, &Panel));

    return Panel;
}
