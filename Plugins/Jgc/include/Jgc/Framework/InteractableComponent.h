// Copyright mzoesch. All rights reserved.

#pragma once

#include "Framework/ActorComponent.h"
#include "InteractableComponent.generated.h"

namespace Jafg
{

class AActor;
class AActorComponent;
class AAvatarComponent;
class ASceneComponent;
class LLocalLackey;

} /* ~Namespace Jafg */

namespace Jgc
{

//# Where the cursor of a local lackey points at an interactable. @see AInteractableComponent::OnCursorOver
struct LInteractionCursorHit final
{
    //# Whose cursor it is.
    Jafg::LLocalLackey const& Lackey;
    //# What the cursor hit, e.g., a collider below the part of the interactable.
    Jafg::AActorComponent& Component;
    //# Where. In world space.
    LWorldVec3 Location;
    //# The ray of the cursor, in world space. The direction is normalized.
    LWorldVec3 RayOrigin;
    LWorldVec3 RayDirection;
};

//#
//# Something that an avatar can interact with, e.g., by pointing at the owning actor with the cursor and clicking it.
//# The interaction is found by tracing the physics of the world. The owning actor therefore needs a physical body.
//#
//# An interactable may belong to a part of its actor (#SetInteractionPart, e.g., the seat of a ship or a button on
//# it). Then only hits on the part (or below it, e.g., on its collider) interact with it. An actor may have many.
//#
DECLARE_JAFG_CLASS(::Jafg::EJxxClassBits::Abstract)
class JGC_API AInteractableComponent : public Jafg::AActorComponent
{
    GENERATED_CLASS_BODY()

protected:

    DEFAULT_WORLD_CONSTRUCTORS(AInteractableComponent)

public:

    //# Whether #Instigator can interact right now (e.g., the seat of a vehicle is still free).
    NODISCARD virtual bool CanInteract(Jafg::AAvatarComponent const& Instigator) const;
    //#
    //# Interact with this component. Only called if #CanInteract allowed it.
    //# @param Instigator The avatar that interacts. Its controller may be null (e.g., a bot without one).
    //# @return Whether the interaction happened.
    //#
    virtual bool Interact(Jafg::AAvatarComponent& Instigator) PURE_VIRTUAL(return false)
    //# Short description of the interaction for the user (e.g., "Enter"). Empty: None is shown.
    NODISCARD virtual LString GetInteractionText() const;
    //#
    //# Whether editor builds outline the owning actor while the cursor points at this. False for interactables that
    //# show it themselves, e.g., a display whose widgets react to the cursor.
    //#
    NODISCARD virtual bool ShouldOutlineUnderCursor() const { return true; }
    //#
    //# Called in every frame in which the cursor of a local lackey points at this interactable and it allows the
    //# interaction (@see #CanInteract). E.g., a display tells its widgets where the cursor is.
    //#
    virtual void OnCursorOver(LInteractionCursorHit const& Hit) {}

    //#
    //# The part of the owning actor that this interactable belongs to (e.g., the seat of a vehicle). Must be a
    //# component of the owning actor that lives as long as this one. Null: Every hit on the actor.
    //#
    FORCEINLINE void SetInteractionPart(Jafg::ASceneComponent* Part) noexcept { this->InteractionPart = Part; }
    NODISCARD FORCEINLINE Jafg::ASceneComponent* GetInteractionPart() const noexcept { return this->InteractionPart; }

    //#
    //# The interactable of #Actor that a hit on #Hit (a component of the actor, e.g., a collider) is meant for: The
    //# one whose part is closest above the hit (the hit component itself, its parent, ...). If there is none, the
    //# first one without a part. Null if there is neither.
    //#
    NODISCARD static AInteractableComponent* FindForHit(Jafg::AActor& Actor, Jafg::AActorComponent& Hit) noexcept;

    //# How far away from the eye of the instigator the interaction may happen. In meters.
    CLASS_FIELD(EditorEditable)
    f32 MaxInteractionDistance{ 25.0f };

private:

    Jafg::ASceneComponent* InteractionPart{};
};

} /* ~Namespace Jgc */
