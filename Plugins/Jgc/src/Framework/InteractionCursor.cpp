// Copyright mzoesch. All rights reserved.

#include "Jgc/Framework/InteractionCursor.h"
#include "Engine/World.h"
#include "Framework/AvatarComponent.h"
#include "Framework/Cursor.h"
#include "Framework/DebugDrawerComponent.h"
#include "Framework/Lackey.h"
#include "Framework/PersonaController.h"
#include "Framework/Surface.h"
#include "Framework/TraceUtility.h"
#include "User/Input/UserInput.h"
#include "Jgc/Framework/InteractableComponent.h"

namespace
{

NODISCARD Jafg::LLocalLackey* GetLocalLackey(Jafg::APersonaController* Ctrl) noexcept
{
    return Ctrl ? Ctrl->TryGetOwningLackey<Jafg::ELackey::Local>() : nullptr;
}

} /* ~Namespace <Anonymous> */

void Jgc::LInteractionCursor::Update(LInteractionCursorUser const& User) noexcept
{
    Jafg::LLocalLackey* const Lackey{::GetLocalLackey(User.Controller)};
    /* Holding is polled, so that a lost release (e.g., focus loss) never leaves the cursor active. */
    if (std::exchange(this->bFrameHeld, false) != this->bActive)
    {
        this->SetActive(!this->bActive, Lackey);
    }

    std::optional<LInteractionTarget> const Target{this->Trace(User)};
    this->SetHovers(Target.has_value(), Lackey);
    if (Target && Lackey)
    {
        Target->Interactable->OnCursorOver({
            .Lackey = *Lackey,
            .Component = *Target->Component,
            .Location = Target->Location,
            .RayOrigin = Target->RayOrigin,
            .RayDirection = Target->RayDirection,
            });
    }

#if JAFG_WITH_EDITOR
    if (Target && User.Controller && User.Controller->GetView())
    {
        if (auto* Drawer{User.Controller->GetComponent<Jafg::ADebugDrawerComponent>()})
        {
            if (Target->Interactable->ShouldOutlineUnderCursor())
            {
                Jafg::AActor const& Actor{Target->Interactable->GetOwningActor()};
                Drawer->AddAabb({.Tint = Colors::Yellow, .Value = Actor.GetTransformedActorAabb()});
            }

            if (LString Text{Target->Interactable->GetInteractionText()}; !Text.empty())
            {
                LWorldReal const Distance{maths::magnitude(Target->Location - User.Controller->GetView()->translation)};
                Drawer->AddText({
                    .Tint = Colors::Yellow,
                    .Height = maths::max(0.1f, static_cast<f32>(Distance) * 0.03f),
                    .Location = Target->Location,
                    .Text = std::move(Text),
                    });
            }
        }
    }
#endif /* JAFG_WITH_EDITOR */
}

void Jgc::LInteractionCursor::Reset(Jafg::LLocalLackey* Lackey) noexcept
{
    this->bFrameHeld = false;
    if (this->bActive)
    {
        this->SetActive(false, Lackey);
    }
    this->SetHovers(false, Lackey);
}

bool Jgc::LInteractionCursor::Interact(LInteractionCursorUser const& User) noexcept
{
    if (!this->bActive || !User.Instigator)
    {
        return false;
    }

    if (auto Target{this->Trace(User)})
    {
        LOG_VERBOSE(LogJgcInput, "[{}]: Interacting with [{}] of [{}]."
            , User.Instigator->GetOwningActor().GetNameAsString()
            , Target->Interactable->GetNameAsString()
            , Target->Interactable->GetOwningActor().GetNameAsString()
            )
        return Target->Interactable->Interact(*User.Instigator);
    }

    return false;
}

std::optional<Jgc::LInteractionTarget> Jgc::LInteractionCursor::Trace(LInteractionCursorUser const& User) const noexcept
{
    if (!this->bActive || !User.Instigator)
    {
        return {};
    }

    Jafg::LLocalLackey* const Lackey{::GetLocalLackey(User.Controller)};
    std::optional<LWorldEye> const View{User.Controller ? User.Controller->GetView() : std::nullopt};
    if (!Lackey || !View)
    {
        return {};
    }

    LVec2F const Extent{Lackey->GetWorldViewExtent()};
    std::optional<LVec2F> const Cursor{Lackey->GetCursorLocationInWorldView()};
    if (!Cursor || Extent.x < 1.0f || Extent.y < 1.0f || User.TraceLength <= 0.0f)
    {
        return {};
    }

    /* The cursor is over what the controller sees. */
    LWorldEye const& Eye{*View};
    auto const Ray{maths::screen_to_world_space(Extent, *Cursor, Eye)};

    TArray<Jafg::LHitResult> Hits;
    Jafg::LCollisionQueryParams Params{.bSingleHit = true};
    for (Jafg::AActor const* Ignored: User.IgnoredActors)
    {
        if (Ignored)
        {
            Params.IgnoredActors.emplace_back(Ignored);
        }
    }
    LWorldVec3 const Begin{Eye.translation};
    LWorldVec3 const End{Begin + LWorldVec3{Ray.direction} * static_cast<LWorldReal>(User.TraceLength)};
    /* Not the hulls: The parts inside (e.g., the seat of a ship) are what is pointed at. */
    if (!User.Instigator->GetWorld().LineTraceByChannel(&Hits, Begin, End
        , Jafg::ECollisionChannelBits::Static | Jafg::ECollisionChannelBits::Dynamic | Jafg::ECollisionChannelBits::Pawn
        , Params
        ))
    {
        return {};
    }

    /* The closest hit blocks everything behind it. */
    Jafg::LHitResult const& Hit{Hits.front()};
    auto* Interactable{AInteractableComponent::FindForHit(Hit.Actor, Hit.Component)};
    if (!Interactable)
    {
        return {};
    }
    if (maths::magnitude(Hit.GlobalWorldLocation - Begin) > static_cast<LWorldReal>(Interactable->MaxInteractionDistance))
    {
        return {};
    }
    if (!Interactable->CanInteract(*User.Instigator))
    {
        return {};
    }

    return LInteractionTarget{
        .Interactable = Interactable,
        .Component = &Hit.Component,
        .Location = Hit.GlobalWorldLocation,
        .RayOrigin = Begin,
        .RayDirection = maths::normalize(End - Begin),
        };
}

void Jgc::LInteractionCursor::SetActive(bool bEnabled, Jafg::LLocalLackey* Lackey) noexcept
{
    LOG_VERBOSE(LogJgcInput, "{} cursor mode.", bEnabled ? "Entering" : "Leaving")
    this->bActive = bEnabled;

    if (Lackey)
    {
        auto& UserInput{Lackey->GetUserInput()};
        if (bEnabled)
        {
            /* Confine first, so that the cursor never shows up unconfined. */
            UserInput.SetConfineMouse(true);
            UserInput.SetConsumeMouse(false);

            /* Start where the view looks at. */
            if (LVec2F const Extent{Lackey->GetWorldViewExtent()}; Extent.x > 0.0f && Extent.y > 0.0f)
            {
                (void)Lackey->SetCursorLocationInWorldView(Extent * 0.5f);
            }
        }
        else
        {
            UserInput.SetConsumeMouse(true);
            UserInput.SetConfineMouse(false);
        }
    }

    if (!bEnabled)
    {
        this->SetHovers(false, Lackey);
    }
}

void Jgc::LInteractionCursor::SetHovers(bool bNewHovers, Jafg::LLocalLackey* Lackey) noexcept
{
    if (this->bHovers == bNewHovers)
    {
        return;
    }
    this->bHovers = bNewHovers;

    if (Lackey)
    {
        Lackey->Viewport.GetSurface()._SetMouseCursor(bNewHovers ? Jafg::ECursor::Hand : Jafg::ECursor::Default);
    }
}
