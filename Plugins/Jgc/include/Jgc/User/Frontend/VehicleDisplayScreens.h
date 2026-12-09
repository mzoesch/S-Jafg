// Copyright mzoesch. All rights reserved.

#pragma once

#include "JgcMinimal.afx"
#include "Nodes/UserWidget.h"
#include "Jgc/User/Frontend/DisplayShell.h"
#include "VehicleDisplayScreens.generated.h"

namespace Jafg
{

class WButton;
class WRegion;
class WText;

} /* ~Namespace Jafg */

namespace Jgc
{

class AVehicleComponent;
enum struct EVehicleAxis: u8;

namespace VehicleDisplayScreens
{

//# The vehicle of a display: Of the actor of the display. Found once, on the first call that can (see #Get).
struct LVehicleLookup final
{
    //#
    //# The vehicle, or null if the display does not belong to one. The screen may be made while the actor is spawned,
    //# before the display belongs to it: Then null until it does.
    //#
    NODISCARD AVehicleComponent* Get(ADisplayComponent* Display) noexcept;

private:

    AVehicleComponent* Vehicle{};
    bool bLooked{};
};

//# A small tag on the right of a row of a screen that says whether the dampener of its axis is engaged.
struct LDampenerBadge final
{
    Jafg::WRegion* Region{};
    Jafg::WText* Text{};

    //# Lit in the accent color while engaged, an outline while not.
    void Set(WDisplayShell::LStyle const& Style, bool bEngaged) noexcept;
};

} /* ~Namespace VehicleDisplayScreens */

//#
//# The velocity of the vehicle of a display, in the frame of the vehicle (@see VehicleDisplayScreens::Velocity):
//#  - Linear: The speed, and its parts forward, right and up (in m/s, negative backward, left and down).
//#  - Angular: How fast the vehicle turns, and its parts pitch (nose up), yaw (nose right) and roll (top right), in
//#    degrees per second.
//# Each part has a tag that is lit while the dampener of its axis is engaged.
//#
DECLARE_JAFG_WIDGET()
class JGC_API WVelocityDisplayScreen : public Jafg::WUserWidget
{
    GENERATED_CLASS_BODY()

protected:

    DEFAULT_NODE_CONSTRUCTORS(WVelocityDisplayScreen)

public:

    virtual void Construct() override;
    //# Only right before the display draws it. Reads the velocity.
    virtual void Tick(f32 Dt) override;

    //# Makes the screen for #LDisplayScreen::Create. Shows nothing if the display does not belong to a vehicle.
    NODISCARD static TJxxUnique<Jafg::WNode> Create(LDisplayScreenContext const& Context);

private:

    //# Shows the current velocity, if it changed.
    void Refresh() noexcept;

    //# Owns the widgets, so it outlives them.
    ADisplayComponent* Display{};
    WDisplayShell::LStyle Style{};
    VehicleDisplayScreens::LVehicleLookup Vehicle;

    Jafg::WText* Speed{};
    Jafg::WText* Forward{};
    Jafg::WText* Right{};
    Jafg::WText* Up{};
    Jafg::WText* TurnRate{};
    Jafg::WText* Pitch{};
    Jafg::WText* Yaw{};
    Jafg::WText* Roll{};
    //# By #EVehicleAxis.
    std::array<VehicleDisplayScreens::LDampenerBadge, 6> Badges{};
};

//#
//# The accelerations on the vehicle of a display (@see VehicleDisplayScreens::Acceleration):
//#  - The g-force (what the crew feels, @see AVehicleComponent::GetProperAcceleration) and its peak.
//#  - A table forward, right, up and in total: The gravity (m/s^2), the acceleration (m/s^2, how fast the velocity
//#    changes) and the g-force (g).
//#  - How fast the turning changes (°/s^2), and the thrust upward over the weight (below one, the vehicle cannot hover).
//#
DECLARE_JAFG_WIDGET()
class JGC_API WAccelerationDisplayScreen : public Jafg::WUserWidget
{
    GENERATED_CLASS_BODY()

protected:

    DEFAULT_NODE_CONSTRUCTORS(WAccelerationDisplayScreen)

public:

    virtual void Construct() override;
    //# Only right before the display draws it. Reads the accelerations.
    virtual void Tick(f32 Dt) override;

    //# Makes the screen for #LDisplayScreen::Create. Shows nothing if the display does not belong to a vehicle.
    NODISCARD static TJxxUnique<Jafg::WNode> Create(LDisplayScreenContext const& Context);

private:

    void Refresh() noexcept;

    ADisplayComponent* Display{};
    VehicleDisplayScreens::LVehicleLookup Vehicle;

    Jafg::WText* GForce{};
    Jafg::WText* PeakGForce{};
    //# The rows forward, right, up and total; the columns gravity, acceleration and g-force.
    std::array<std::array<Jafg::WText*, 3>, 4> Table{};
    Jafg::WText* AngularAcceleration{};
    Jafg::WText* ThrustToWeight{};
};

//#
//# The inertial dampeners of the vehicle of a display, as buttons that engage and disengage them (@see
//# VehicleDisplayScreens::Dampeners): One for all of them on top, and one for each axis below, linear on the left and
//# angular on the right. A button is lit while its dampener is engaged.
//#
DECLARE_JAFG_WIDGET()
class JGC_API WDampenerDisplayScreen : public Jafg::WUserWidget
{
    GENERATED_CLASS_BODY()

protected:

    DEFAULT_NODE_CONSTRUCTORS(WDampenerDisplayScreen)

public:

    virtual void Construct() override;
    //# Only right before the display draws it. Shows the dampeners (e.g., after a key toggled one).
    virtual void Tick(f32 Dt) override;

    //# Makes the screen for #LDisplayScreen::Create. Shows nothing if the display does not belong to a vehicle.
    NODISCARD static TJxxUnique<Jafg::WNode> Create(LDisplayScreenContext const& Context);

private:

    void Refresh() noexcept;
    //# A button for one dampener (an axis) or for all of them (none). Lit while engaged.
    NODISCARD TJxxUnique<Jafg::WNode> CreateToggle(LVec2F Size, std::optional<EVehicleAxis> Axis, LString Label);
    void OnToggleClicked(std::optional<EVehicleAxis> Axis);

    ADisplayComponent* Display{};
    WDisplayShell::LStyle Style{};
    VehicleDisplayScreens::LVehicleLookup Vehicle;

    struct LToggle final
    {
        Jafg::WButton* Button{};
        Jafg::WText* State{};
    };
    LToggle All;
    //# By #EVehicleAxis.
    std::array<LToggle, 6> Axes{};
};

//#
//# The screens that a display of a vehicle can show (@see WDisplayShell). Some are placeholders for systems that
//# vehicles do not have yet: They show what they will show, without values.
//#
namespace VehicleDisplayScreens
{

//# "Velocity": Linear and angular, with the dampeners of each axis. @see WVelocityDisplayScreen
NODISCARD JGC_API LDisplayScreen Velocity();
//# "Acceleration": G-force, gravity and acceleration. @see WAccelerationDisplayScreen
NODISCARD JGC_API LDisplayScreen Acceleration();
//# "Dampeners": Engage and disengage them. @see WDampenerDisplayScreen
NODISCARD JGC_API LDisplayScreen Dampeners();
//# "Power": Placeholder.
NODISCARD JGC_API LDisplayScreen Power();
//# "Fuel": Placeholder.
NODISCARD JGC_API LDisplayScreen Fuel();
//# "Shields": Placeholder.
NODISCARD JGC_API LDisplayScreen Shields();

//# Every screen that a display of a vehicle can show, in the order of the menu.
NODISCARD JGC_API TArray<LDisplayScreen> All();

} /* ~Namespace VehicleDisplayScreens */

} /* ~Namespace Jgc */
