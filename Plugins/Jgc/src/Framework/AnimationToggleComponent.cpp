// Copyright mzoesch. All rights reserved.

#include "Jgc/Framework/AnimationToggleComponent.h"
#include "Framework/Actor.h"
#include "Framework/MeshSceneAnimationComponent.h"

bool Jgc::AnimationToggle::IsOn(Jafg::AMeshSceneAnimationComponent const& Animation, LStringView const Clip) noexcept
{
    Jafg::LAnimationPlayer const* const Player{Animation.FindPlayer(Clip)};
    return Player && Player->GetCurrentClip() && Player->GetCurrentRate() > 0.0f;
}

bool Jgc::AnimationToggle::Toggle(Jafg::AMeshSceneAnimationComponent& Animation, LStringView const Clip, f32 const Rate)
{
    bool const bTurnOn{!IsOn(Animation, Clip)};
    /* Without a restart, the clip turns around where it is. */
    return Animation.Play(Clip, {
        .BlendTime = 0.0f,
        .Rate = bTurnOn ? maths::abs(Rate) : -maths::abs(Rate),
        .bLoop = false,
        .bRestart = false,
        });
}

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

    LOG_VERBOSE(LogJgc, "[{}]: Toggling [{}].", this->GetNameAsString(), this->Clip)
    return AnimationToggle::Toggle(*Animation, this->Clip, this->Rate);
}

LString Jgc::AAnimationToggleComponent::GetInteractionText() const
{
    return this->IsOn() ? this->OffText : this->OnText;
}

bool Jgc::AAnimationToggleComponent::IsOn() const noexcept
{
    auto const* Animation{this->GetAnimation()};
    return Animation && AnimationToggle::IsOn(*Animation, this->Clip);
}

Jafg::AMeshSceneAnimationComponent* Jgc::AAnimationToggleComponent::GetAnimation() const noexcept
{
    return this->IsOwningActorValid() ? this->GetOwningActor().GetComponent<Jafg::AMeshSceneAnimationComponent>() : nullptr;
}
