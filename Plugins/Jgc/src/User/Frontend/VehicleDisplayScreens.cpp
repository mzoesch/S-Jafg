// Copyright mzoesch. All rights reserved.

#include "Jgc/User/Frontend/VehicleDisplayScreens.h"
#include "Framework/Actor.h"
#include "Framework/RigidComponent.h"
#include "Nodes/Button.h"
#include "Nodes/Overlay.h"
#include "Nodes/Region.h"
#include "Nodes/Spacer.h"
#include "Nodes/Text.h"
#include "Nodes/VParent.h"
#include "Jgc/Framework/Vehicle.h"

static_assert(std::to_underlying(Jgc::EVehicleAxis::Count) == 6uz, "The screens keep an array of six for the axes.");

namespace
{

NODISCARD Jafg::LNodeSize2 Pixels(f32 const X, f32 const Y) noexcept
{
    return Jafg::LNodeSize2{Jafg::ENodeSize::StaticPoints, X, Y};
}

//# For values that are bad news (e.g., the vehicle cannot hover) and for dampeners that are only partly engaged.
constexpr LColor Warning{ 0xFBBF24FF_color };

//# The tag of a dampener on the right of a row, and the space between it and the value.
constexpr f32 BadgeWidth{ 62.0f };
constexpr f32 BadgeHeight{ 22.0f };
constexpr f32 BadgeGap{ 10.0f };

//# A column at the top of the screen, as wide as the screen.
NODISCARD TJxxUnique<Jafg::WNode> CreateColumn(Jafg::LViewport& Viewport, Jafg::WVParent** Out, f32 const Space = 2.0f)
{
    return Jafg::NewNode(Viewport).Class<Jafg::WVParent>().SaveTo(Out)
        .Anchor(Jafg::EAnchor::HFill)
        .Space(Jafg::LNodeSize1{Jafg::ENodeSize::StaticPoints, Space})
        .Unique();
}

//# The name of a part of a screen, e.g., "LINEAR".
NODISCARD TJxxUnique<Jafg::WNode> CreateSection(Jafg::LViewport& Viewport, Jgc::WDisplayShell::LStyle const& Style, LString Name)
{
    return Jgc::DisplayShell::CreateText(Viewport, std::move(Name), Style.SmallTextSize, Style.Accent);
}

NODISCARD TJxxUnique<Jafg::WNode> CreateGap(Jafg::LViewport& Viewport, f32 const Height)
{
    return Jafg::NewNode(Viewport).Class<Jafg::WSpacer>()
        .MinDesiredSize(Jafg::LNodeSize2{Jafg::ENodeSize::StaticPoints, 0.0f, Height})
        .Unique();
}

//# The width of what a screen shows: The display without the margins of the shell.
NODISCARD f32 GetContentWidth(Jafg::LViewport const& Viewport, Jgc::WDisplayShell::LStyle const& Style) noexcept
{
    return maths::max(static_cast<f32>(Viewport.GetExtent().width) - 2.0f * Style.Margin, 1.0f);
}

//# Sets the content only if it changed, so that the text is not shaped again.
void SetText(Jafg::WText* Text, LString Content) noexcept
{
    if (Text && Text->GetContent() != Content)
    {
        Text->SetContent(std::move(Content));
    }
}

void SetTint(Jafg::WText* Text, LColor const& Tint) noexcept
{
    if (Text)
    {
        Text->TextBrush.Tint = Tint;
    }
}

//# With a sign and one decimal, and without a "-0.0" for values that round to zero.
NODISCARD LString FormatSigned(f32 const Value, LStringView const Unit) noexcept
{
    f32 const Shown{maths::abs(Value) < 0.05f ? 0.0f : Value};
    return Unit.empty() ? algo::sprintf("{:+.1f}", Shown) : algo::sprintf("{:+.1f} {}", Shown, Unit);
}

//# As #FormatSigned, with two decimals.
NODISCARD LString FormatSigned2(f32 const Value) noexcept
{
    f32 const Shown{maths::abs(Value) < 0.005f ? 0.0f : Value};
    return algo::sprintf("{:+.2f}", Shown);
}

//# Forward, right and up from a vector in the frame of a vehicle (forward is +Z, up is +Y, right is -X).
NODISCARD std::array<f32, 3> ToForwardRightUp(LVec3F const& Local) noexcept
{
    return {Local.z, -Local.x, Local.y};
}

//# A vector of the world in the frame of the vehicle. Zero if it is not simulated.
NODISCARD LVec3F ToVehicleFrame(Jgc::AVehicleComponent const& Vehicle, LVec3F const& World) noexcept
{
    Jafg::ARigidComponent const& Rigid{Vehicle.GetRigidComponent()};
    if (!Rigid.IsAddedToSimulation())
    {
        return LVec3F{0.0f};
    }
    return LVec3F{maths::inverse(Rigid.GetWorldTransformSlow().r) * LWorldVec3{World}};
}

//#
//# A row of a screen with the tag of a dampener on its right: The label on the left, then the value, right-aligned
//# before the tag.
//#
NODISCARD TJxxUnique<Jafg::WNode> CreateBadgedRow(Jafg::LViewport& Viewport, Jgc::WDisplayShell::LStyle const& Style
    , LString Label, Jafg::WText** OutValue, Jgc::VehicleDisplayScreens::LDampenerBadge& OutBadge)
{
    Jafg::WOverlay* Row{};
    auto Result{Jafg::NewNode(Viewport).Class<Jafg::WOverlay>().SaveTo(&Row)
        .Anchor(Jafg::EAnchor::HFill)
        .MinDesiredSize(::Pixels(0.0f, Style.TextSize * 1.35f))
        .Unique()};
    Jafg::WText* LabelText{};
    Row->AddChild(Jgc::DisplayShell::CreateText(Viewport, std::move(Label), Style.TextSize, Style.DimText, Jafg::ETextHAlign::Left, &LabelText));
    LabelText->Anchor = Jafg::EAnchor::Fill;
    Jafg::WText* Value{};
    Row->AddChild(Jgc::DisplayShell::CreateText(Viewport, "", Style.TextSize, Style.Text, Jafg::ETextHAlign::Right, &Value));
    Value->TextBrush.Padding = Jafg::LPadding{Jafg::ENodeSize::StaticPoints, 0.0f, 0.0f, BadgeWidth + BadgeGap, 0.0f};
    *OutValue = Value;

    Row->AddChild(Jafg::NewNode(Viewport).Class<Jafg::WRegion>().SaveTo(&OutBadge.Region)
        .Anchor(Jafg::EAnchor::CenterRight)
        .MinDesiredSize(::Pixels(BadgeWidth, BadgeHeight))
        .Radii(LVec4F{BadgeHeight * 0.5f})
        .OutlineThickness(1.5f)
        [
            Jafg::NewNode(Viewport).Class<Jafg::WText>().SaveTo(&OutBadge.Text)
                .Anchor(Jafg::EAnchor::Fill)
                .TextAlign(Jafg::ETextHAlign::Center)
                .TextAlign(Jafg::ETextVAlign::Center)
                .TextScale(Jafg::LNodeSize1{Jafg::ENodeSize::StaticPoints, 13.0f})
                .Content("DAMP")
        ]
        .Unique());
    OutBadge.Set(Style, false);
    return Result;
}

//#
//# A row of a table: A label on the left and three cells, each right-aligned at the end of its column.
//# @param Ends Where each column ends, from the left of the row. In pixels.
//#
NODISCARD TJxxUnique<Jafg::WNode> CreateTableRow(Jafg::LViewport& Viewport, Jgc::WDisplayShell::LStyle const& Style, LString Label
    , std::array<LStringView, 3> const& Cells, f32 const Size, LColor const& Tint, std::array<f32, 3> const& Ends, f32 const Width
    , std::array<Jafg::WText*, 3>* Out = nullptr)
{
    Jafg::WOverlay* Row{};
    auto Result{Jafg::NewNode(Viewport).Class<Jafg::WOverlay>().SaveTo(&Row)
        .Anchor(Jafg::EAnchor::HFill)
        .MinDesiredSize(::Pixels(0.0f, Size * 1.35f))
        .Unique()};
    if (!Label.empty())
    {
        Jafg::WText* LabelText{};
        Row->AddChild(Jgc::DisplayShell::CreateText(Viewport, std::move(Label), Size, Style.DimText, Jafg::ETextHAlign::Left, &LabelText));
        LabelText->Anchor = Jafg::EAnchor::Fill;
    }
    for (std::size_t Idx{0}; Idx < Cells.size(); ++Idx)
    {
        Jafg::WText* Cell{};
        Row->AddChild(Jgc::DisplayShell::CreateText(Viewport, LString{Cells[Idx]}, Size, Tint, Jafg::ETextHAlign::Right, &Cell));
        Cell->TextBrush.Padding = Jafg::LPadding{Jafg::ENodeSize::StaticPoints, 0.0f, 0.0f, maths::max(Width - Ends[Idx], 0.0f), 0.0f};
        if (Out)
        {
            (*Out)[Idx] = Cell;
        }
    }
    return Result;
}

//#
//# A screen for a system that vehicles do not have yet: Its sections and rows, all without values, and a note why.
//# @param Sections Each a name and the labels of its rows.
//#
NODISCARD TJxxUnique<Jafg::WNode> CreatePlaceholder(Jgc::LDisplayScreenContext const& Context
    , std::initializer_list<std::pair<LStringView, std::initializer_list<LStringView>>> const Sections, LStringView const Note)
{
    Jafg::LViewport& Viewport{Context.Display.GetViewport()};
    Jgc::WDisplayShell::LStyle const& Style{Context.Shell.GetStyle()};

    Jafg::WVParent* Column{};
    auto Result{::CreateColumn(Viewport, &Column)};
    bool bFirst{true};
    for (auto const& [Name, Rows]: Sections)
    {
        if (!std::exchange(bFirst, false))
        {
            Column->AddChild(::CreateGap(Viewport, 12.0f));
        }
        Column->AddChild(::CreateSection(Viewport, Style, LString{Name}));
        for (LStringView const Row: Rows)
        {
            Column->AddChild(Jgc::DisplayShell::CreateRow(Viewport, Style, LString{Row}, "--"));
        }
    }
    Column->AddChild(::CreateGap(Viewport, 18.0f));
    Column->AddChild(Jgc::DisplayShell::CreateText(Viewport, LString{Note}, Style.SmallTextSize, Style.DimText));
    return Result;
}

} /* ~Namespace <Anonymous> */

Jgc::AVehicleComponent* Jgc::VehicleDisplayScreens::LVehicleLookup::Get(ADisplayComponent* const Display) noexcept
{
    if (!this->bLooked && Display && Display->IsOwningActorValid())
    {
        this->bLooked = true;
        this->Vehicle = Display->GetOwningActor().GetComponent<AVehicleComponent>();
        if (!this->Vehicle)
        {
            LOG_WARNING(LogJgc, "[{}]: The display does not belong to a vehicle. Its screen shows nothing.", Display->GetNameAsString())
        }
    }
    return this->Vehicle;
}

void Jgc::VehicleDisplayScreens::LDampenerBadge::Set(WDisplayShell::LStyle const& Style, bool const bEngaged) noexcept
{
    if (this->Region)
    {
        this->Region->Brush.Tint = bEngaged ? 0x0E3F58FF_color : 0x00000000_color;
        this->Region->Brush.OutlineTint = bEngaged ? Style.Accent : Style.ButtonOutline;
    }
    ::SetTint(this->Text, bEngaged ? Style.Accent : Style.DimText);
}

/*
 * Velocity.
 */

void Jgc::WVelocityDisplayScreen::Construct()
{
    Super::Construct();
    this->SetShouldTick(true);
}

void Jgc::WVelocityDisplayScreen::Tick(f32 Dt)
{
    Super::Tick(Dt);
    this->Refresh();
}

TJxxUnique<Jafg::WNode> Jgc::WVelocityDisplayScreen::Create(LDisplayScreenContext const& Context)
{
    Jafg::LViewport& Viewport{Context.Display.GetViewport()};
    WDisplayShell::LStyle const& Style{Context.Shell.GetStyle()};

    WVelocityDisplayScreen* Screen{};
    auto Result{Jafg::NewNode(Viewport).Class<WVelocityDisplayScreen>().SaveTo(&Screen)
        .Anchor(Jafg::EAnchor::Fill)
        .Unique()};
    Screen->SetShouldTick(true);
    Screen->Display = &Context.Display;
    Screen->Style = Style;

    auto const Badge{[Screen](EVehicleAxis const Axis) -> VehicleDisplayScreens::LDampenerBadge& { return Screen->Badges[std::to_underlying(Axis)]; }};

    Jafg::WVParent* Column{};
    Screen->AddChild(::CreateColumn(Viewport, &Column));

    Column->AddChild(::CreateSection(Viewport, Style, "LINEAR"));
    Column->AddChild(DisplayShell::CreateText(Viewport, "", Style.LargeTextSize, Style.Text, Jafg::ETextHAlign::Left, &Screen->Speed));
    Column->AddChild(::CreateBadgedRow(Viewport, Style, "Forward", &Screen->Forward, Badge(EVehicleAxis::Z)));
    Column->AddChild(::CreateBadgedRow(Viewport, Style, "Right", &Screen->Right, Badge(EVehicleAxis::X)));
    Column->AddChild(::CreateBadgedRow(Viewport, Style, "Up", &Screen->Up, Badge(EVehicleAxis::Y)));

    Column->AddChild(::CreateGap(Viewport, 10.0f));
    Column->AddChild(::CreateSection(Viewport, Style, "ANGULAR"));
    Column->AddChild(DisplayShell::CreateText(Viewport, "", Style.LargeTextSize * 0.8f, Style.Text, Jafg::ETextHAlign::Left, &Screen->TurnRate));
    Column->AddChild(::CreateBadgedRow(Viewport, Style, "Pitch", &Screen->Pitch, Badge(EVehicleAxis::Pitch)));
    Column->AddChild(::CreateBadgedRow(Viewport, Style, "Yaw", &Screen->Yaw, Badge(EVehicleAxis::Yaw)));
    Column->AddChild(::CreateBadgedRow(Viewport, Style, "Roll", &Screen->Roll, Badge(EVehicleAxis::Roll)));

    Screen->Refresh();
    return Result;
}

void Jgc::WVelocityDisplayScreen::Refresh() noexcept
{
    AVehicleComponent const* const Vehicle{this->Vehicle.Get(this->Display)};

    LVec3F Linear{0.0f};
    LVec3F Angular{0.0f};
    if (Vehicle)
    {
        if (Jafg::ARigidComponent const& Rigid{Vehicle->GetRigidComponent()}; Rigid.IsAddedToSimulation())
        {
            Linear = ::ToVehicleFrame(*Vehicle, LVec3F{Rigid.GetRigidObject().GetLinearVelocity()});
            Angular = ::ToVehicleFrame(*Vehicle, LVec3F{Rigid.GetRigidObject().GetAngularVelocity()});
        }
    }

    auto const [Forward, Right, Up]{::ToForwardRightUp(Linear)};
    ::SetText(this->Speed, algo::sprintf("{:.1f} m/s", maths::magnitude(Linear)));
    ::SetText(this->Forward, ::FormatSigned(Forward, "m/s"));
    ::SetText(this->Right, ::FormatSigned(Right, "m/s"));
    ::SetText(this->Up, ::FormatSigned(Up, "m/s"));

    /* About +X the nose goes down, about +Y it goes left, about +Z the top goes right. */
    LVec3F const Degrees{maths::degrees(Angular)};
    ::SetText(this->TurnRate, algo::sprintf("{:.1f} °/s", maths::magnitude(Degrees)));
    ::SetText(this->Pitch, ::FormatSigned(-Degrees.x, "°/s"));
    ::SetText(this->Yaw, ::FormatSigned(-Degrees.y, "°/s"));
    ::SetText(this->Roll, ::FormatSigned(Degrees.z, "°/s"));

    for (EVehicleAxis const Axis: VehicleAxis::All)
    {
        this->Badges[std::to_underlying(Axis)].Set(this->Style, Vehicle && Vehicle->IsDampenerEngaged(Axis));
    }
}

/*
 * Acceleration.
 */

void Jgc::WAccelerationDisplayScreen::Construct()
{
    Super::Construct();
    this->SetShouldTick(true);
}

void Jgc::WAccelerationDisplayScreen::Tick(f32 Dt)
{
    Super::Tick(Dt);
    this->Refresh();
}

TJxxUnique<Jafg::WNode> Jgc::WAccelerationDisplayScreen::Create(LDisplayScreenContext const& Context)
{
    Jafg::LViewport& Viewport{Context.Display.GetViewport()};
    WDisplayShell::LStyle const& Style{Context.Shell.GetStyle()};

    WAccelerationDisplayScreen* Screen{};
    auto Result{Jafg::NewNode(Viewport).Class<WAccelerationDisplayScreen>().SaveTo(&Screen)
        .Anchor(Jafg::EAnchor::Fill)
        .Unique()};
    Screen->SetShouldTick(true);
    Screen->Display = &Context.Display;

    f32 const Width{::GetContentWidth(Viewport, Style)};
    std::array<f32, 3> const Ends{Width * 0.53f, Width * 0.765f, Width};

    Jafg::WVParent* Column{};
    Screen->AddChild(::CreateColumn(Viewport, &Column));

    /* The g-force, with its recent peak on the right. */
    Jafg::WOverlay* Header{};
    Column->AddChild(Jafg::NewNode(Viewport).Class<Jafg::WOverlay>().SaveTo(&Header)
        .Anchor(Jafg::EAnchor::HFill)
        .MinDesiredSize(::Pixels(0.0f, Style.SmallTextSize * 1.35f))
        .Unique());
    Header->AddChild(::CreateSection(Viewport, Style, "G-FORCE"));
    Header->AddChild(DisplayShell::CreateText(Viewport, "", Style.SmallTextSize, Style.DimText, Jafg::ETextHAlign::Right, &Screen->PeakGForce));
    Column->AddChild(DisplayShell::CreateText(Viewport, "", Style.LargeTextSize, Style.Text, Jafg::ETextHAlign::Left, &Screen->GForce));

    Column->AddChild(::CreateGap(Viewport, 6.0f));
    Column->AddChild(::CreateTableRow(Viewport, Style, "", {"GRAVITY", "ACCEL", "G-FORCE"}, Style.SmallTextSize, Style.Accent, Ends, Width));
    Column->AddChild(::CreateTableRow(Viewport, Style, "", {"m/s²", "m/s²", "g"}, Style.SmallTextSize, Style.DimText, Ends, Width));
    constexpr std::array<LStringView, 4> Rows{"Forward", "Right", "Up", "Total"};
    for (std::size_t Row{0}; Row < Rows.size(); ++Row)
    {
        Column->AddChild(::CreateTableRow(Viewport, Style, LString{Rows[Row]}, {"", "", ""}, Style.TextSize, Style.Text, Ends, Width, &Screen->Table[Row]));
    }

    Column->AddChild(::CreateGap(Viewport, 10.0f));
    Column->AddChild(DisplayShell::CreateRow(Viewport, Style, "Angular", "", &Screen->AngularAcceleration));
    Column->AddChild(DisplayShell::CreateRow(Viewport, Style, "Thrust / weight", "", &Screen->ThrustToWeight));

    Screen->Refresh();
    return Result;
}

void Jgc::WAccelerationDisplayScreen::Refresh() noexcept
{
    AVehicleComponent const* const Vehicle{this->Vehicle.Get(this->Display)};

    LVec3F Gravity{0.0f};
    LVec3F Acceleration{0.0f};
    LVec3F GForce{0.0f};
    f32 Angular{};
    f32 Peak{};
    f32 ThrustToWeight{std::numeric_limits<f32>::infinity()};
    if (Vehicle)
    {
        Gravity = ::ToVehicleFrame(*Vehicle, Vehicle->GetGravity());
        Acceleration = ::ToVehicleFrame(*Vehicle, Vehicle->GetAcceleration());
        GForce = ::ToVehicleFrame(*Vehicle, Vehicle->GetProperAcceleration()) / AVehicleComponent::StandardGravity;
        Angular = maths::degrees(maths::magnitude(Vehicle->GetAngularAcceleration()));
        Peak = Vehicle->GetPeakGForce();
        ThrustToWeight = Vehicle->GetThrustToWeight();
    }

    ::SetText(this->GForce, algo::sprintf("{:.2f} g", maths::magnitude(GForce)));
    ::SetText(this->PeakGForce, algo::sprintf("Peak {:.2f} g", Peak));

    std::array<std::array<f32, 3>, 3> const Columns{::ToForwardRightUp(Gravity), ::ToForwardRightUp(Acceleration), ::ToForwardRightUp(GForce)};
    for (std::size_t Row{0}; Row < 3uz; ++Row)
    {
        ::SetText(this->Table[Row][0], ::FormatSigned2(Columns[0][Row]));
        ::SetText(this->Table[Row][1], ::FormatSigned(Columns[1][Row], ""));
        ::SetText(this->Table[Row][2], ::FormatSigned2(Columns[2][Row]));
    }
    ::SetText(this->Table[3][0], algo::sprintf("{:.2f}", maths::magnitude(Gravity)));
    ::SetText(this->Table[3][1], algo::sprintf("{:.1f}", maths::magnitude(Acceleration)));
    ::SetText(this->Table[3][2], algo::sprintf("{:.2f}", maths::magnitude(GForce)));

    ::SetText(this->AngularAcceleration, algo::sprintf("{:.1f} °/s²", Angular));
    /* Without gravity, there is no weight. Below one, the vehicle cannot hover. */
    bool const bWeightless{!std::isfinite(ThrustToWeight)};
    ::SetText(this->ThrustToWeight, bWeightless ? LString{"No gravity"} : algo::sprintf("{:.2f}", ThrustToWeight));
    ::SetTint(this->ThrustToWeight, !bWeightless && ThrustToWeight < 1.0f ? ::Warning : Colors::White);
}

/*
 * Dampeners.
 */

void Jgc::WDampenerDisplayScreen::Construct()
{
    Super::Construct();
    this->SetShouldTick(true);
}

void Jgc::WDampenerDisplayScreen::Tick(f32 Dt)
{
    Super::Tick(Dt);
    this->Refresh();
}

TJxxUnique<Jafg::WNode> Jgc::WDampenerDisplayScreen::Create(LDisplayScreenContext const& Context)
{
    Jafg::LViewport& Viewport{Context.Display.GetViewport()};
    WDisplayShell::LStyle const& Style{Context.Shell.GetStyle()};

    WDampenerDisplayScreen* Screen{};
    auto Result{Jafg::NewNode(Viewport).Class<WDampenerDisplayScreen>().SaveTo(&Screen)
        .Anchor(Jafg::EAnchor::Fill)
        .Unique()};
    Screen->SetShouldTick(true);
    Screen->Display = &Context.Display;
    Screen->Style = Style;

    f32 const Width{::GetContentWidth(Viewport, Style)};
    constexpr f32 Space{12.0f};
    constexpr f32 ButtonHeight{54.0f};
    f32 const Half{(Width - Space) * 0.5f};

    Jafg::WVParent* Column{};
    Screen->AddChild(::CreateColumn(Viewport, &Column, 8.0f));
    Column->AddChild(Screen->CreateToggle(LVec2F{Width, ButtonHeight}, std::nullopt, "All dampeners"));
    Column->AddChild(::CreateGap(Viewport, 4.0f));

    /* Linear on the left, angular on the right. In the order of the velocity screen. */
    Jafg::WOverlay* Header{};
    Column->AddChild(Jafg::NewNode(Viewport).Class<Jafg::WOverlay>().SaveTo(&Header)
        .Anchor(Jafg::EAnchor::HFill)
        .MinDesiredSize(::Pixels(0.0f, Style.SmallTextSize * 1.35f))
        .Unique());
    Header->AddChild(::CreateSection(Viewport, Style, "LINEAR"));
    Jafg::WText* AngularHeader{};
    Header->AddChild(DisplayShell::CreateText(Viewport, "ANGULAR", Style.SmallTextSize, Style.Accent, Jafg::ETextHAlign::Left, &AngularHeader));
    AngularHeader->TextBrush.Padding = Jafg::LPadding{Jafg::ENodeSize::StaticPoints, Half + Space, 0.0f, 0.0f, 0.0f};

    for (auto const [Linear, Angular]: std::initializer_list<std::pair<EVehicleAxis, EVehicleAxis>>{
        {EVehicleAxis::Z, EVehicleAxis::Pitch},
        {EVehicleAxis::X, EVehicleAxis::Yaw},
        {EVehicleAxis::Y, EVehicleAxis::Roll},
        })
    {
        Jafg::WOverlay* Row{};
        Column->AddChild(Jafg::NewNode(Viewport).Class<Jafg::WOverlay>().SaveTo(&Row)
            .Anchor(Jafg::EAnchor::HFill)
            .MinDesiredSize(::Pixels(0.0f, ButtonHeight))
            .Unique());
        Row->AddChild(Screen->CreateToggle(LVec2F{Half, ButtonHeight}, Linear, LString{VehicleAxis::GetDisplayName(Linear)}));
        Screen->Axes[std::to_underlying(Linear)].Button->Anchor = Jafg::EAnchor::CenterLeft;
        Row->AddChild(Screen->CreateToggle(LVec2F{Half, ButtonHeight}, Angular, LString{VehicleAxis::GetDisplayName(Angular)}));
        Screen->Axes[std::to_underlying(Angular)].Button->Anchor = Jafg::EAnchor::CenterRight;
    }

    Screen->Refresh();
    return Result;
}

TJxxUnique<Jafg::WNode> Jgc::WDampenerDisplayScreen::CreateToggle(LVec2F const Size, std::optional<EVehicleAxis> const Axis, LString Label)
{
    Jafg::LViewport& Viewport{this->GetViewport()};
    LToggle& Toggle{Axis ? this->Axes[std::to_underlying(*Axis)] : this->All};

    auto Result{DisplayShell::CreateButton(Viewport, this->Style, Size, [this, Axis]() { this->OnToggleClicked(Axis); }, &Toggle.Button)};
    /* Selected while engaged. */
    Toggle.Button->SetSelectable(true);

    constexpr f32 Inset{14.0f};
    Jafg::WText* LabelText{};
    Toggle.Button->AddChild(DisplayShell::CreateText(Viewport, std::move(Label), Style.SmallTextSize, Style.Text, Jafg::ETextHAlign::Left, &LabelText));
    LabelText->Anchor = Jafg::EAnchor::Fill;
    LabelText->TextBrush.Padding = Jafg::LPadding{Jafg::ENodeSize::StaticPoints, Inset, 0.0f, 0.0f, 0.0f};
    Toggle.Button->AddChild(DisplayShell::CreateText(Viewport, "", Style.SmallTextSize, Style.DimText, Jafg::ETextHAlign::Right, &Toggle.State));
    Toggle.State->TextBrush.Padding = Jafg::LPadding{Jafg::ENodeSize::StaticPoints, 0.0f, 0.0f, Inset, 0.0f};
    return Result;
}

void Jgc::WDampenerDisplayScreen::OnToggleClicked(std::optional<EVehicleAxis> const Axis)
{
    AVehicleComponent* const Vehicle{this->Vehicle.Get(this->Display)};
    if (!Vehicle)
    {
        return;
    }
    if (Axis)
    {
        Vehicle->ToggleDampener(*Axis);
    }
    else
    {
        Vehicle->ToggleAllDampeners();
    }
    this->Refresh();
    if (this->Display)
    {
        this->Display->MarkDirty();
    }
}

void Jgc::WDampenerDisplayScreen::Refresh() noexcept
{
    AVehicleComponent const* const Vehicle{this->Vehicle.Get(this->Display)};
    auto const Show{[](LToggle const& Toggle, bool const bEngaged, LString State, LColor const& Tint)
    {
        if (Toggle.Button)
        {
            Toggle.Button->SetSelected(bEngaged);
        }
        ::SetText(Toggle.State, std::move(State));
        ::SetTint(Toggle.State, Tint);
    }};

    for (EVehicleAxis const Axis: VehicleAxis::All)
    {
        bool const bEngaged{Vehicle && Vehicle->IsDampenerEngaged(Axis)};
        Show(this->Axes[std::to_underlying(Axis)], bEngaged, Vehicle ? LString{bEngaged ? "ON" : "OFF"} : LString{"--"}, bEngaged ? this->Style.Accent : this->Style.DimText);
    }

    if (!Vehicle)
    {
        Show(this->All, false, "--", this->Style.DimText);
    }
    else if (Vehicle->AreAllDampenersEngaged())
    {
        Show(this->All, true, "ON", this->Style.Accent);
    }
    else if (!Vehicle->IsAnyDampenerEngaged())
    {
        Show(this->All, false, "OFF", this->Style.DimText);
    }
    else
    {
        Show(this->All, false, algo::sprintf("{} / {}", Vehicle->GetEngagedDampenerCount(), VehicleAxis::All.size()), ::Warning);
    }
}

/*
 * The list.
 */

Jgc::LDisplayScreen Jgc::VehicleDisplayScreens::Velocity()
{
    return {
        .Id = "Velocity",
        .Title = "Velocity",
        /* Up close about ten times a second, farther away less often. */
        .Refresh = EDisplayRefresh::Periodic,
        .Create = &WVelocityDisplayScreen::Create,
        };
}

Jgc::LDisplayScreen Jgc::VehicleDisplayScreens::Acceleration()
{
    return {
        .Id = "Acceleration",
        .Title = "Acceleration",
        .Refresh = EDisplayRefresh::Periodic,
        .Create = &WAccelerationDisplayScreen::Create,
        };
}

Jgc::LDisplayScreen Jgc::VehicleDisplayScreens::Dampeners()
{
    return {
        .Id = "Dampeners",
        .Title = "Dampeners",
        /* Drawn when they change (the vehicle marks its displays dirty, see AVehicleComponent::OnDampenersChanged). */
        .Refresh = EDisplayRefresh::OnDemand,
        .Create = &WDampenerDisplayScreen::Create,
        };
}

Jgc::LDisplayScreen Jgc::VehicleDisplayScreens::Power()
{
    return {
        .Id = "Power",
        .Title = "Power",
        .Create = [](LDisplayScreenContext const& Context)
        {
            return ::CreatePlaceholder(Context, {
                {"REACTOR", {"Output", "Temperature"}},
                {"BATTERY", {"Charge", "Draw"}},
                }, "No reactor installed.");
        },
        };
}

Jgc::LDisplayScreen Jgc::VehicleDisplayScreens::Fuel()
{
    return {
        .Id = "Fuel",
        .Title = "Fuel",
        .Create = [](LDisplayScreenContext const& Context)
        {
            return ::CreatePlaceholder(Context, {
                {"TANKS", {"Hydrogen", "Quantum"}},
                {"CONSUMPTION", {"Burn rate", "Range"}},
                }, "No fuel tanks installed.");
        },
        };
}

Jgc::LDisplayScreen Jgc::VehicleDisplayScreens::Shields()
{
    return {
        .Id = "Shields",
        .Title = "Shields",
        .Create = [](LDisplayScreenContext const& Context)
        {
            return ::CreatePlaceholder(Context, {
                {"FACES", {"Front", "Rear", "Left", "Right"}},
                {"GENERATOR", {"Recharge"}},
                }, "No shield generator installed.");
        },
        };
}

TArray<Jgc::LDisplayScreen> Jgc::VehicleDisplayScreens::All()
{
    TArray<LDisplayScreen> Result;
    Result.emplace_back(Velocity());
    Result.emplace_back(Acceleration());
    Result.emplace_back(Dampeners());
    Result.emplace_back(Power());
    Result.emplace_back(Fuel());
    Result.emplace_back(Shields());
    return Result;
}
