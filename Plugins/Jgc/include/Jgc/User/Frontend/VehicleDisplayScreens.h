// Copyright mzoesch. All rights reserved.

#pragma once

#include "JgcMinimal.afx"
#include "Nodes/UserWidget.h"
#include "Jgc/User/Frontend/DisplayShell.h"
#include "VehicleDisplayScreens.generated.h"

namespace Jafg
{

class WText;

} /* ~Namespace Jafg */

namespace Jgc
{

class AVehicleComponent;

//#
//# The velocity of the vehicle of a display, in the frame of the vehicle (@see VehicleDisplayScreens::Velocity):
//#  - Linear: The speed, and its parts forward, right and up (in m/s, negative backward, left and down).
//#  - Angular: How fast the vehicle turns, and its parts pitch (nose up), yaw (nose right) and roll (top right), in
//#    degrees per second.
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
    //#
    //# Of the actor of the display, so it lives as long as the display and its widgets. Found on the first refresh: The
    //# screen may be made while the actor is spawned, before the display belongs to it.
    //#
    AVehicleComponent* Vehicle{};
    bool bLookedForVehicle{};

    Jafg::WText* Speed{};
    Jafg::WText* Forward{};
    Jafg::WText* Right{};
    Jafg::WText* Up{};
    Jafg::WText* TurnRate{};
    Jafg::WText* Pitch{};
    Jafg::WText* Yaw{};
    Jafg::WText* Roll{};
};

//#
//# The screens that a display of a vehicle can show (@see WDisplayShell). Most are placeholders for systems that
//# vehicles do not have yet: They show what they will show, without values.
//#
namespace VehicleDisplayScreens
{

//# "Velocity": Linear and angular. @see WVelocityDisplayScreen
NODISCARD JGC_API LDisplayScreen Velocity();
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
