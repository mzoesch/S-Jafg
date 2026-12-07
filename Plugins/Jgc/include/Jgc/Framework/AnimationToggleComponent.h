// Copyright mzoesch. All rights reserved.

#pragma once

#include "Jgc/Framework/InteractableComponent.h"
#include "AnimationToggleComponent.generated.h"

namespace Jafg
{

class AMeshSceneAnimationComponent;

} /* ~Namespace Jafg */

namespace Jgc
{

//#
//# Toggles a clip of the #Jafg::AMeshSceneAnimationComponent of the owning actor when interacted with. E.g., a button
//# that opens and closes a ramp: The clip plays forward, or backward if it was played forward last. Either way it
//# turns around where it is, so pressing again while the ramp moves sends it back.
//#
DECLARE_JAFG_CLASS()
class JGC_API AAnimationToggleComponent : public AInteractableComponent
{
    GENERATED_CLASS_BODY()

protected:

    DEFAULT_WORLD_CONSTRUCTORS(AAnimationToggleComponent)

public:

    virtual bool CanInteract(Jafg::AAvatarComponent const& Instigator) const override;
    virtual bool Interact(Jafg::AAvatarComponent& Instigator) override;
    //# #OnText or #OffText.
    virtual LString GetInteractionText() const override;

    //# Whether the clip was played forward last (e.g., the ramp is open or opening).
    NODISCARD bool IsOn() const noexcept;

    //# The name of the clip.
    CLASS_FIELD(EditorEditable)
    LString Clip;
    //# The playback speed in both directions.
    CLASS_FIELD(EditorEditable)
    f32 Rate{ 1.0f };
    //# The interaction text while it is off (e.g., "Open ramp").
    CLASS_FIELD(EditorEditable)
    LString OnText{ "Turn on" };
    //# The interaction text while it is on (e.g., "Close ramp").
    CLASS_FIELD(EditorEditable)
    LString OffText{ "Turn off" };

private:

    NODISCARD Jafg::AMeshSceneAnimationComponent* GetAnimation() const noexcept;
};

} /* ~Namespace Jgc */
