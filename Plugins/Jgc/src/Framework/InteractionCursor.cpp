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

//#
//# What a zoomed view shows at #Plane: The point of the image plane of the unzoomed view there. Both in units of half
//# the height of the unzoomed image plane (@see Jafg::LViewZoom::Center). In the space of the eye, the zoomed view is
//# made as #Jafg::AEyeComponent::ZoomEye makes it.
//# @param Plane Where on the zoomed view, in units of half its height at a magnification of one (x right, y up).
//#
NODISCARD LVec2F ShownOnUnzoomedPlane(Jafg::LViewZoom const& Zoom, LVec2F const Plane, f32 const TanHalf) noexcept
{
    constexpr LVec3F Front{0.0f, 0.0f, 1.0f};
    LVec3F const Right{maths::normalize(maths::cross(Front, LVec3F{0.0f, 1.0f, 0.0f}))};
    LVec3F const Up{maths::cross(Right, Front)};

    LVec3F const ZoomedFront{maths::normalize(Front + (Right * Zoom.Center.x + Up * Zoom.Center.y) * TanHalf)};
    LVec3F const ZoomedUp{maths::normalize(Up - ZoomedFront * maths::dot(Up, ZoomedFront))};
    LVec3F const ZoomedRight{maths::normalize(maths::cross(ZoomedFront, ZoomedUp))};
    LVec3F const Ray{ZoomedFront + (ZoomedRight * Plane.x + ZoomedUp * Plane.y) * (TanHalf / maths::max(Zoom.Magnification, 1.0f))};

    f32 const Depth{maths::max(maths::dot(Ray, Front), 1.0e-4f)};
    return LVec2F{maths::dot(Ray, Right), maths::dot(Ray, Up)} / (Depth * TanHalf);
}

} /* ~Namespace <Anonymous> */

void Jgc::LInteractionCursor::Update(LInteractionCursorUser const& User, f32 const Dt) noexcept
{
    Jafg::LLocalLackey* const Lackey{::GetLocalLackey(User.Controller)};
    /* Holding is polled, so that a lost release (e.g., focus loss) never leaves the cursor active. */
    if (std::exchange(this->bFrameHeld, false) != this->bActive)
    {
        this->SetActive(!this->bActive, Lackey);
    }
    /* Before tracing, which sees through the zoomed view. */
    this->UpdateZoom(User, Lackey, Dt);
    this->UpdateEdgeTurn(User, Lackey, Dt);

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
                    /* As large on the screen at any zoom. */
                    .Height = maths::max(0.1f, static_cast<f32>(Distance) * 0.03f) / maths::max(this->Zoom.Magnification, 1.0f),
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
    this->FrameZoom = 0.0f;
    if (this->bActive)
    {
        this->SetActive(false, Lackey);
    }
    this->SetHovers(false, Lackey);
    this->EdgeTurn = LVec2F{0.0f};

    this->ZoomTarget = 1.0f;
    if (!this->Zoom.IsIdentity())
    {
        this->Zoom = {};
        if (Jafg::APersonaController* const Ctrl{Lackey ? Lackey->GetOwnedPersonaController() : nullptr})
        {
            Ctrl->SetViewZoom({});
        }
    }
}

void Jgc::LInteractionCursor::UpdateZoom(LInteractionCursorUser const& User, Jafg::LLocalLackey* Lackey, f32 const Dt) noexcept
{
    f32 const Notches{std::exchange(this->FrameZoom, 0.0f)};
    Jafg::APersonaController* const Ctrl{Lackey ? User.Controller : nullptr};
    std::optional<LWorldEye> const Unzoomed{Ctrl ? Ctrl->GetUnzoomedView() : std::nullopt};
    LVec2F const Extent{Lackey ? Lackey->GetWorldViewExtent() : LVec2F{0.0f}};
    if (!Ctrl || !Unzoomed || Extent.x < 1.0f || Extent.y < 1.0f)
    {
        this->ZoomTarget = 1.0f;
        this->Zoom = {};
        return;
    }

    /* Only while the cursor is shown. Hidden, it zooms out again. */
    f32 const MaxZoom{maths::max(User.MaxZoom, 1.0f)};
    if (!this->bActive)
    {
        this->ZoomTarget = 1.0f;
    }
    else if (Notches != 0.0f)
    {
        this->ZoomTarget = maths::clamp(this->ZoomTarget * std::pow(maths::max(User.ZoomStep, 1.0f), Notches), 1.0f, MaxZoom);
    }

    f32 const Previous{this->Zoom.Magnification};
    f32 Magnification{this->ZoomTarget + (Previous - this->ZoomTarget) * std::exp(-maths::max(User.ZoomSharpness, 0.0f) * Dt)};
    if (maths::abs(Magnification - this->ZoomTarget) < 1.0e-3f)
    {
        Magnification = this->ZoomTarget;
    }

    f32 const Aspect{Extent.x / Extent.y};
    f32 const TanHalf{static_cast<f32>(maths::tan(Unzoomed->vert_fov * 0.5_r))};
    LVec2F Center{this->Zoom.Center};

    /* What is under the cursor stays there. */
    if (std::optional<LVec2F> const Cursor{this->bActive ? Lackey->GetCursorLocationInWorldView() : std::nullopt}
        ; Cursor && Magnification != Previous && TanHalf > 0.0f)
    {
        LVec2F const Plane{(2.0f * Cursor->x / Extent.x - 1.0f) * Aspect, 1.0f - 2.0f * Cursor->y / Extent.y};
        LVec2F const Goal{::ShownOnUnzoomedPlane(this->Zoom, Plane, TanHalf)};
        /* Nearly linear: Start where it would be without the turn of the view, and correct the turn a few times. */
        Center = Goal - Plane / Magnification;
        for (u32 Iteration{0}; Iteration < 4; ++Iteration)
        {
            Center += Goal - ::ShownOnUnzoomedPlane({.Magnification = Magnification, .Center = Center}, Plane, TanHalf);
        }
    }

    /* Never more than the unzoomed view shows. At a magnification of one, only the unzoomed view itself. */
    LVec2F const Limit{LVec2F{Aspect, 1.0f} * (1.0f - 1.0f / Magnification)};
    Center = maths::clamp(Center, -Limit, Limit);

    this->Zoom = Jafg::LViewZoom{.Magnification = Magnification, .Center = Magnification > 1.0f ? Center : LVec2F{0.0f}};
    if (Ctrl->GetViewZoom() != this->Zoom)
    {
        Ctrl->SetViewZoom(this->Zoom);
    }
}

void Jgc::LInteractionCursor::UpdateEdgeTurn(LInteractionCursorUser const& User, Jafg::LLocalLackey* Lackey, f32 const Dt) noexcept
{
    this->EdgeTurn = LVec2F{0.0f};
    if (!this->bActive || !Lackey || User.EdgeSize <= 0.0f || Dt <= 0.0f)
    {
        return;
    }
    /* Not over the view (e.g., over a panel of the editor): Nothing to follow. */
    LVec2F const Extent{Lackey->GetWorldViewExtent()};
    std::optional<LVec2F> const Cursor{Lackey->GetCursorLocationInWorldView()};
    if (!Cursor || Extent.x < 1.0f || Extent.y < 1.0f)
    {
        return;
    }

    /* How deep the cursor is in each edge: Zero at its inner border, one at the border of the view. */
    f32 const Edge{maths::max(User.EdgeSize * maths::min(Extent.x, Extent.y), 1.0f)};
    auto const Depth{[Edge](f32 const FromBorder) { return maths::clamp(1.0f - FromBorder / Edge, 0.0f, 1.0f); }};
    LVec2F const Push{
        Depth(Extent.x - Cursor->x) - Depth(Cursor->x),
        Depth(Cursor->y) - Depth(Extent.y - Cursor->y),
        };
    if (Push == LVec2F{0.0f})
    {
        this->bEdgeArmed = true;
        return;
    }
    if (!this->bEdgeArmed)
    {
        return;
    }

    /* Gently at the inner border, fast at the border of the view. As fast on the screen at any zoom. */
    this->EdgeTurn = Push * maths::abs(Push) * (User.EdgeTurnRate * Dt / maths::max(this->Zoom.Magnification, 1.0f));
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
    /* The view follows the cursor only once it was away from the edges. */
    this->bEdgeArmed = false;
    this->EdgeTurn = LVec2F{0.0f};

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
