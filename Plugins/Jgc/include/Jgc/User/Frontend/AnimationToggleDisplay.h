// Copyright mzoesch. All rights reserved.

#pragma once

#include "JgcMinimal.afx"
#include "Nodes/UserWidget.h"
#include "AnimationToggleDisplay.generated.h"

namespace Jafg
{

class AMeshSceneAnimationComponent;
class WText;
class WTextButton;

} /* ~Namespace Jafg */

namespace Jgc
{

class ADisplayComponent;

//#
//# The screen of a display with one button that toggles a clip (@see AnimationToggle), e.g., "Open ramp" and "Close
//# ramp" on the pad next to the ramp of a ship. The button says what pressing it does.
//#
//# The display draws it only when the clip changes (it is marked dirty by #Jafg::AMeshSceneAnimationComponent::OnPlaybackChanged)
//# and while someone points at it.
//#
DECLARE_JAFG_WIDGET()
class JGC_API WAnimationToggleDisplay : public Jafg::WUserWidget
{
    GENERATED_CLASS_BODY()

protected:

    DEFAULT_NODE_CONSTRUCTORS(WAnimationToggleDisplay)

public:

    struct LInfo final
    {
        //# Must belong to the actor of the display.
        Jafg::AMeshSceneAnimationComponent* Animation{};
        LString Clip;
        //# The playback speed in both directions.
        f32 Rate{ 1.0f };
        //# Above the button, e.g., "Ramp".
        LString Title;
        //# The text of the button while it is off (e.g., "Open ramp").
        LString OnText{ "Turn on" };
        //# The text of the button while it is on (e.g., "Close ramp").
        LString OffText{ "Turn off" };
    };

    virtual void Construct() override;
    //# Only right before the display draws it.
    virtual void Tick(f32 Dt) override;

    //# Shows the toggle on the screen of the display. Only after #ADisplayComponent::SetScreen.
    static WAnimationToggleDisplay& Open(ADisplayComponent& Display, LInfo Info);

private:

    //# Shows the current state, if it changed.
    void Refresh() noexcept;
    void Toggle() noexcept;

    LInfo Info;
    Jafg::WText* TitleText{};
    Jafg::WTextButton* Button{};
};

} /* ~Namespace Jgc */
