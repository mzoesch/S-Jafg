// Copyright mzoesch. All rights reserved.

#include "Jgc/Framework/AnimationToggleComponent.h"
#include "Framework/Actor.h"
#include "Framework/MeshSceneAnimationComponent.h"

bool Jgc::AAnimationToggleComponent::CanInteract(Jafg::AAvatarComponent const& Instigator) const
{
    auto const* Animation{this->GetAnimation()};
    return Super::CanInteract(Instigator) && Animation && !!Animation->FindClip(this->Clip);
}

bool Jgc::AAnimationToggleComponent::Interact(Jafg::AAvatarComponent& Instigator)
{
    auto* Animation{this->GetAnimation()};
    if (!Animation)
    {
        return false;
    }

    bool const bTurnOn{!this->IsOn()};
    LOG_VERBOSE(LogJgc, "[{}]: Playing [{}] {}.", this->GetNameAsString(), this->Clip, bTurnOn ? "forward" : "backward")
    /* Without a restart, the clip turns around where it is. */
    return Animation->Play(this->Clip, {
        .BlendTime = 0.0f,
        .Rate = bTurnOn ? maths::abs(this->Rate) : -maths::abs(this->Rate),
        .bLoop = false,
        .bRestart = false,
        });
}

LString Jgc::AAnimationToggleComponent::GetInteractionText() const
{
    return this->IsOn() ? this->OffText : this->OnText;
}

bool Jgc::AAnimationToggleComponent::IsOn() const noexcept
{
    auto const* Animation{this->GetAnimation()};
    if (!Animation)
    {
        return false;
    }
    Jafg::LAnimationPlayer const& Player{Animation->GetPlayer()};
    auto const Found{Animation->FindClip(this->Clip)};
    return Found && Player.GetCurrentClip() == Found.get() && Player.GetCurrentRate() > 0.0f;
}

Jafg::AMeshSceneAnimationComponent* Jgc::AAnimationToggleComponent::GetAnimation() const noexcept
{
    return this->IsOwningActorValid() ? this->GetOwningActor().GetComponent<Jafg::AMeshSceneAnimationComponent>() : nullptr;
}
