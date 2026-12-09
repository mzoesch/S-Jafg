// Copyright mzoesch. All rights reserved.

#pragma once

#include "JgcMinimal.afx"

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
};

//#
//# While held, the mouse no longer looks around but moves a cursor that is kept inside the view. Clicking an
//# interactable under the cursor (e.g., a vehicle) interacts with it. For the input components of whatever a human
//# possesses (a character, a vehicle): They forward the input (#OnHeld, #Interact) and call #Update once per frame.
//#
//# Holding is polled every frame, so that a lost release (e.g., focus loss) never leaves the cursor active.
//#
class JGC_API LInteractionCursor final
{
public:

    //# Call in every frame in which the cursor is held.
    void OnHeld() noexcept { this->bFrameHeld = true; }
    //#
    //# Shows or hides the cursor as it was held since the last call, and gives feedback for the interactable under it
    //# (@see AInteractableComponent::OnCursorOver).
    //#
    void Update(LInteractionCursorUser const& User) noexcept;
    //#
    //# Hides the cursor and gives the mouse back (e.g., when the possession ends).
    //# @param Lackey Whose input is changed. Null to only forget the state.
    //#
    void Reset(Jafg::LLocalLackey* Lackey) noexcept;

    //# Interacts with the interactable under the cursor. @return Whether an interaction happened (it may change the
    //# active input contexts).
    bool Interact(LInteractionCursorUser const& User) noexcept;
    //# The interactable under the cursor. Empty while the cursor is hidden or if nothing interactable is there.
    NODISCARD std::optional<LInteractionTarget> Trace(LInteractionCursorUser const& User) const noexcept;

    //# Whether the cursor is shown instead of looking around.
    NODISCARD FORCEINLINE constexpr bool IsActive() const noexcept { return this->bActive; }

private:

    void SetActive(bool bEnabled, Jafg::LLocalLackey* Lackey) noexcept;
    void SetHovers(bool bNewHovers, Jafg::LLocalLackey* Lackey) noexcept;

    //# Collected while the input is dispatched. Reset once per frame.
    bool bFrameHeld{};
    bool bActive{};
    bool bHovers{};
};

} /* ~Namespace Jgc */
