// Copyright mzoesch. All rights reserved.

#include "Jgc/User/Frontend/VehicleDisplayScreens.h"
#include "Framework/Actor.h"
#include "Framework/RigidComponent.h"
#include "Nodes/Spacer.h"
#include "Nodes/Text.h"
#include "Nodes/VParent.h"
#include "Jgc/Framework/Vehicle.h"

namespace
{

//# A column at the top of the screen, as wide as the screen.
NODISCARD TJxxUnique<Jafg::WNode> CreateColumn(Jafg::LViewport& Viewport, Jafg::WVParent** Out)
{
    return Jafg::NewNode(Viewport).Class<Jafg::WVParent>().SaveTo(Out)
        .Anchor(Jafg::EAnchor::HFill)
        .Space(Jafg::LNodeSize1{Jafg::ENodeSize::StaticPoints, 2.0f})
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

//# Sets the content only if it changed, so that the text is not shaped again.
void SetText(Jafg::WText* Text, LString Content) noexcept
{
    if (Text && Text->GetContent() != Content)
    {
        Text->SetContent(std::move(Content));
    }
}

//# With a sign, and without a "-0.0" for values that round to zero.
NODISCARD LString FormatSigned(f32 const Value, LStringView const Unit) noexcept
{
    f32 const Shown{maths::abs(Value) < 0.05f ? 0.0f : Value};
    return algo::sprintf("{:+.1f} {}", Shown, Unit);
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

    Jafg::WVParent* Column{};
    Screen->AddChild(::CreateColumn(Viewport, &Column));

    Column->AddChild(::CreateSection(Viewport, Style, "LINEAR"));
    Column->AddChild(DisplayShell::CreateText(Viewport, "", Style.LargeTextSize, Style.Text, Jafg::ETextHAlign::Left, &Screen->Speed));
    Column->AddChild(DisplayShell::CreateRow(Viewport, Style, "Forward", "", &Screen->Forward));
    Column->AddChild(DisplayShell::CreateRow(Viewport, Style, "Right", "", &Screen->Right));
    Column->AddChild(DisplayShell::CreateRow(Viewport, Style, "Up", "", &Screen->Up));

    Column->AddChild(::CreateGap(Viewport, 10.0f));
    Column->AddChild(::CreateSection(Viewport, Style, "ANGULAR"));
    Column->AddChild(DisplayShell::CreateText(Viewport, "", Style.LargeTextSize * 0.8f, Style.Text, Jafg::ETextHAlign::Left, &Screen->TurnRate));
    Column->AddChild(DisplayShell::CreateRow(Viewport, Style, "Pitch", "", &Screen->Pitch));
    Column->AddChild(DisplayShell::CreateRow(Viewport, Style, "Yaw", "", &Screen->Yaw));
    Column->AddChild(DisplayShell::CreateRow(Viewport, Style, "Roll", "", &Screen->Roll));

    Screen->Refresh();
    return Result;
}

void Jgc::WVelocityDisplayScreen::Refresh() noexcept
{
    if (!this->bLookedForVehicle && this->Display && this->Display->IsOwningActorValid())
    {
        this->bLookedForVehicle = true;
        this->Vehicle = this->Display->GetOwningActor().GetComponent<AVehicleComponent>();
        if (!this->Vehicle)
        {
            LOG_WARNING(LogJgc, "[{}]: The display does not belong to a vehicle. No velocity to show.", this->Display->GetNameAsString())
        }
    }

    LVec3F Linear{0.0f};
    LVec3F Angular{0.0f};
    if (this->Vehicle)
    {
        Jafg::ARigidComponent const& Rigid{this->Vehicle->GetRigidComponent()};
        if (Rigid.IsAddedToSimulation())
        {
            /* Into the frame of the vehicle: Forward is +Z, up is +Y and right is -X (as strafing to the right). */
            LWorldQuat const Inverse{maths::inverse(Rigid.GetWorldTransformSlow().r)};
            Linear = LVec3F{Inverse * LWorldVec3{Rigid.GetRigidObject().GetLinearVelocity()}};
            Angular = LVec3F{Inverse * LWorldVec3{Rigid.GetRigidObject().GetAngularVelocity()}};
        }
    }

    ::SetText(this->Speed, algo::sprintf("{:.1f} m/s", maths::magnitude(Linear)));
    ::SetText(this->Forward, ::FormatSigned(Linear.z, "m/s"));
    ::SetText(this->Right, ::FormatSigned(-Linear.x, "m/s"));
    ::SetText(this->Up, ::FormatSigned(Linear.y, "m/s"));

    /* About +X the nose goes down, about +Y it goes left, about +Z the top goes right. */
    LVec3F const Degrees{maths::degrees(Angular)};
    ::SetText(this->TurnRate, algo::sprintf("{:.1f} °/s", maths::magnitude(Degrees)));
    ::SetText(this->Pitch, ::FormatSigned(-Degrees.x, "°/s"));
    ::SetText(this->Yaw, ::FormatSigned(-Degrees.y, "°/s"));
    ::SetText(this->Roll, ::FormatSigned(Degrees.z, "°/s"));
}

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
    Result.emplace_back(Power());
    Result.emplace_back(Fuel());
    Result.emplace_back(Shields());
    return Result;
}
