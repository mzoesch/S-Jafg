// Copyright mzoesch. All rights reserved.

#include "Jgc/Framework/InteractableComponent.h"
#include "Framework/Actor.h"
#include "Framework/AvatarComponent.h"
#include "Framework/SceneComponent.h"

bool Jgc::AInteractableComponent::CanInteract(Jafg::AAvatarComponent const& Instigator) const
{
    /* Nothing interacts with itself. */
    return !Instigator.IsOwningActorValid() || &Instigator.GetOwningActor() != &this->GetOwningActor();
}

LString Jgc::AInteractableComponent::GetInteractionText() const
{
    return "Interact";
}

Jgc::AInteractableComponent* Jgc::AInteractableComponent::FindForHit(Jafg::AActor& Actor, Jafg::AActorComponent& Hit) noexcept
{
    auto const FindByPart{[&Actor](Jafg::ASceneComponent const* Part) -> AInteractableComponent*
    {
        for (auto const& Comp: Actor.GetComponents())
        {
            if (auto* Interactable{Comp->As<AInteractableComponent>()}; Interactable && Interactable->GetInteractionPart() == Part)
            {
                return Interactable;
            }
        }
        return nullptr;
    }};

    for (Jafg::ASceneComponent const* It{Jafg::DynamicCast<Jafg::ASceneComponent>(&Hit)}; It; It = It->GetParent())
    {
        if (auto* Interactable{FindByPart(It)})
        {
            return Interactable;
        }
    }
    return FindByPart(nullptr);
}
