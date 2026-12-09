// Copyright mzoesch. All rights reserved.

#pragma once

#include "JgcMinimal.afx"
#include "Framework/EyeComponent.h"

namespace Jafg
{

class AActor;
class AActorComponent;
class AAvatarComponent;
class APersonaController;
class LLocalLackey;

} /* ~Namespace Jafg */

namespace Jgc
{

class AInteractableComponent;

struct LInteractionTarget final
{
    AInteractableComponent* Interactable;
    //# What the cursor hit, e.g., a collider below the part of the interactable.
    Jafg::AActorComponent* Component;
    //# Where the cursor points at the interactable. In world space.
    LWorldVec3 Location;
    //# The ray of the cursor, in world space. The direction is normalized.
    LWorldVec3 RayOrigin;
    LWorldVec3 RayDirection;
};

//# Who uses an #LInteractionCursor, and how.
struct LInteractionCursorUser final
{
    //# Whose view and mouse are used. Only local controllers have a cursor.
    Jafg::APersonaController* Controller{};
    //# Who interacts. E.g., the character, also while it drives a vehicle.
    Jafg::AAvatarComponent* Instigator{};
    //# Never hit (e.g., the character itself). Null entries are skipped.
    std::array<Jafg::AActor const*, 2> IgnoredActors{};
    //# How far the cursor traces for interactables. Each interactable limits this further. In meters.
    f32 TraceLength{ 100.0f };
    //# The factor of the magnification per notch of the mouse wheel. @see LInteractionCursor::OnZoom
    f32 ZoomStep{ 1.25f };
    //# The largest magnification.
    f32 MaxZoom{ 5.0f };
    //# How fast the magnification follows the mouse wheel. In 1/s; about the inverse of the time to get there.
    f32 ZoomSharpness{ 14.0f };
    //#
    //# How wide the edges of the view are in which the view follows the cursor (@see LInteractionCursor::GetEdgeTurn). In
    //# parts of the shorter side of the view, so that they are equally wide everywhere. Zero: The view never follows.
    //#
    f32 EdgeSize{ 0.06f };
    //# How fast the view turns with the cursor at the very border of the view, without zoom. In radians per second.
    f32 EdgeTurnRate{ 1.75f };
};

//#
//# While held, the mouse no longer looks around but moves a cursor that is kept inside the view. Clicking an
//# interactable under the cursor (e.g., a vehicle) interacts with it. For the input components of whatever a human
//# possesses (a character, a vehicle): They forward the input (#OnHeld, #OnZoom, #Interact) and call #Update once per
//# frame.
//#
//# The mouse wheel zooms in while the cursor is shown (e.g., to read a display): The view narrows toward what is under
//# the cursor, which stays under it (@see Jafg::APersonaController::SetViewZoom). The zoomed view never shows more than
//# the unzoomed one. Releasing the cursor zooms out again.
//#
//# The view follows the cursor at its edges: The deeper the cursor is in an edge, the faster the view turns that way
//# (@see #GetEdgeTurn; as fast on the screen at any zoom). Only once the cursor was away from the edges since it was
//# shown, so that a cursor that shows up at an edge does not turn the view.
//#
//# Holding is polled every frame, so that a lost release (e.g., focus loss) never leaves the cursor active.
//#
class JGC_API LInteractionCursor final
{
public:

    //# Call in every frame in which the cursor is held.
    void OnHeld() noexcept { this->bFrameHeld = true; }
    //# In notches of the mouse wheel. Positive zooms in. Only zooms while the cursor is shown. @see #TakesZoom
    void OnZoom(f32 Notches) noexcept { this->FrameZoom += Notches; }
    //# Whether the mouse wheel is for this cursor in this frame (it is shown or held). Else, it is for the owner.
    NODISCARD FORCEINLINE constexpr bool TakesZoom() const noexcept { return this->bActive || this->bFrameHeld; }
    //#
    //# Shows or hides the cursor as it was held since the last call, zooms, and gives feedback for the interactable
    //# under it (@see AInteractableComponent::OnCursorOver).
    //# @param Dt Since the last call. In seconds.
    //#
    void Update(LInteractionCursorUser const& User, f32 Dt) noexcept;
    //#
    //# Hides the cursor, gives the mouse back and ends the zoom at once (e.g., when the possession ends).
    //# @param Lackey Whose input and view are changed. Null to only forget the state.
    //#
    void Reset(Jafg::LLocalLackey* Lackey) noexcept;

    //# Interacts with the interactable under the cursor. @return Whether an interaction happened (it may change the
    //# active input contexts).
    bool Interact(LInteractionCursorUser const& User) noexcept;
    //# The interactable under the cursor. Empty while the cursor is hidden or if nothing interactable is there.
    NODISCARD std::optional<LInteractionTarget> Trace(LInteractionCursorUser const& User) const noexcept;

    //# Whether the cursor is shown instead of looking around.
    NODISCARD FORCEINLINE constexpr bool IsActive() const noexcept { return this->bActive; }
    //#
    //# How far the view should turn in this frame because the cursor is at an edge of it. In radians: X turns right, Y
    //# turns up. The owner turns its view (e.g., looks around), as only it knows how. Zero while the cursor is hidden.
    //# Set by #Update.
    //#
    NODISCARD FORCEINLINE constexpr LVec2F GetEdgeTurn() const noexcept { return this->EdgeTurn; }

private:

    void SetActive(bool bEnabled, Jafg::LLocalLackey* Lackey) noexcept;
    void SetHovers(bool bNewHovers, Jafg::LLocalLackey* Lackey) noexcept;
    //# Follows the mouse wheel (or zooms out while hidden) and sets the zoom of the view.
    void UpdateZoom(LInteractionCursorUser const& User, Jafg::LLocalLackey* Lackey, f32 Dt) noexcept;
    //# How far the view should turn in this frame. @see #GetEdgeTurn
    void UpdateEdgeTurn(LInteractionCursorUser const& User, Jafg::LLocalLackey* Lackey, f32 Dt) noexcept;

    //# Collected while the input is dispatched. Reset once per frame.
    bool bFrameHeld{};
    f32 FrameZoom{};
    bool bActive{};
    bool bHovers{};

    //# The magnification that the zoom moves to.
    f32 ZoomTarget{ 1.0f };
    //# What the view was last set to.
    Jafg::LViewZoom Zoom;

    //# @see #GetEdgeTurn
    LVec2F EdgeTurn{ 0.0f };
    //# Whether the cursor was away from the edges since it was shown. Only then does the view follow it.
    bool bEdgeArmed{};
};

} /* ~Namespace Jgc */
