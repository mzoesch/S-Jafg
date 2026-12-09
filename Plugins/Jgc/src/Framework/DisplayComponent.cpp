// Copyright mzoesch. All rights reserved.

#include "Jgc/Framework/DisplayComponent.h"
#include "Engine/Frustum.h"
#include "Engine/World.h"
#include "Framework/Actor.h"
#include "Framework/Frontend.h"
#include "Framework/Lackey.h"
#include "Framework/MaterialSubsystem.h"
#include "Framework/PersonaController.h"
#include "Framework/StaticMeshComponent.h"
#include "Framework/Surface.h"
#include "Nodes/Overlay.h"
#include "Nodes/Spacer.h"
#include "Nodes/Text.h"
#include "Nodes/VParent.h"
#include "Jgc/User/Frontend/DisplayShell.h"

void Jgc::ADisplayComponent::OnGarbage(Jafg::EJxxRecordTearDownReason Reason)
{
    /* The events belong to components that are only killed after every component of the actor was told. */
    for (TFunction2<void()>& Unbind: std::exchange(this->Unbinders, {}))
    {
        Unbind();
    }
    /* Its widgets with it, while what they show is still there. The screen keeps the material as long as it needs it. */
    this->Standby = nullptr;
    this->HiddenByStandby.clear();
    this->Texture.reset();
    this->Material = {};
    this->Screen = nullptr;

    Super::OnGarbage(Reason);
}

void Jgc::ADisplayComponent::ParentTick(f32 Dt)
{
    Super::ParentTick(Dt);

    if (!this->Texture)
    {
        return;
    }

    /* Also when it was changed in the editor. */
    if (this->bOn != this->bWasOn)
    {
        this->SetOn(this->bOn);
    }
    this->Texture->SetUpdate(this->ComputeUpdate());
    if (this->GetShownLuminance() != this->MaterialLuminance)
    {
        this->UpdateMaterial();
    }
}

bool Jgc::ADisplayComponent::CanInteract(Jafg::AAvatarComponent const& Instigator) const
{
    return Super::CanInteract(Instigator) && this->Texture;
}

bool Jgc::ADisplayComponent::Interact(Jafg::AAvatarComponent& Instigator)
{
    (void)Instigator;
    if (this->bOn)
    {
        return false;
    }
    LOG_VERBOSE(LogJgc, "[{}]: Turned on by a click.", this->GetNameAsString())
    this->SetOn(true);
    return true;
}

LString Jgc::ADisplayComponent::GetInteractionText() const
{
    /* Its widgets say what they do, and the standby image says how to turn it on. */
    return {};
}

void Jgc::ADisplayComponent::OnCursorOver(LInteractionCursorHit const& Hit)
{
    Super::OnCursorOver(Hit);

    /* Off, a click turns it on (#Interact). Its widgets get nothing. */
    if (!this->bOn || !this->Texture || !this->Screen || !this->Screen->IsMeshValid())
    {
        return;
    }
    Jafg::LStaticMesh const& Mesh{this->Screen->GetMesh()};
    if (!Mesh.HasTraceGeometry())
    {
        return;
    }

    /* Into mesh space, as #Jafg::AStaticMeshComponent::TraceNonPhysical does. The hit was on the collider. */
    LWorldTrans const World{this->Screen->GetWorldTransformSlow()};
    if (World.s.x == 0 || World.s.y == 0 || World.s.z == 0)
    {
        return;
    }
    LWorldQuat const InverseRotation{maths::inverse(World.r)};
    LVec3F const Origin{(InverseRotation * (Hit.RayOrigin - World.t)) / World.s};
    LVec3F const Direction{(InverseRotation * Hit.RayDirection) / World.s};
    /* A little past the hit on the collider, which may be in front of the screen. */
    f32 const Length{static_cast<f32>(maths::magnitude(Hit.Location - Hit.RayOrigin)) + 0.5f};
    auto const Trace{Mesh.TraceTrianglesWithTexCoord(Origin, Direction, Length)};
    if (!Trace)
    {
        return;
    }

    LVec2F const Normalized{(Trace->TexCoord - this->TexCoordMin) / this->TexCoordSize};
    LVec2F const Extent{this->Texture->GetExtent().ToVec<f32>()};
    this->Texture->SetHover(Hit.Lackey, maths::clamp(Normalized, LVec2F{0.0f}, LVec2F{1.0f}) * Extent);
}

void Jgc::ADisplayComponent::SetScreen(Jafg::AStaticMeshComponent& InScreen, rhi::extent2 const Resolution, Jafg::EApplicationScale const Scale /* = Jafg::EApplicationScale::Single */)
{
    check(!this->Screen && "A display has one screen.")
    /* Also inside of the callback of a deferred spawn, where neither is attached yet. */
    check(!this->IsOwningActorValid() || !InScreen.IsOwningActorValid() || &InScreen.GetOwningActor() == &this->GetOwningActor())

    this->Screen = &InScreen;
    this->SetInteractionPart(&InScreen);

    if (!InScreen.IsMeshValid() || !InScreen.GetMesh().HasTraceGeometry())
    {
        LOG_ERROR(LogJgc, "[{}]: The screen [{}] has no mesh with trace geometry. Nothing is shown."
            , this->GetNameAsString(), InScreen.GetNameAsString())
        return;
    }

    auto& Frontend{this->GetWorld().GetMutableFrontend()};
    if (Frontend.GetSurfaces().empty())
    {
        LOG_WARNING(LogJgc, "[{}]: No surface to show the screen on.", this->GetNameAsString())
        return;
    }

    /* What the screen covers: The bounds of its texture coordinates, its center, its size and the side it faces. */
    Jafg::LStaticMesh const& Mesh{InScreen.GetMesh()};
    {
        LVec2F Min{std::numeric_limits<f32>::max()};
        LVec2F Max{std::numeric_limits<f32>::lowest()};
        for (LVec2F const& TexCoord: Mesh.GetTraceTexCoords())
        {
            Min = maths::min(Min, TexCoord);
            Max = maths::max(Max, TexCoord);
        }
        if (Mesh.GetTraceTexCoords().empty() || Max.x - Min.x <= 0.0f || Max.y - Min.y <= 0.0f)
        {
            LOG_WARNING(LogJgc, "[{}]: The screen [{}] has no texture coordinates. Its whole texture is shown."
                , this->GetNameAsString(), InScreen.GetNameAsString())
            Min = LVec2F{0.0f};
            Max = LVec2F{1.0f};
        }
        this->TexCoordMin = Min;
        this->TexCoordSize = Max - Min;

        LVec3F PosMin{std::numeric_limits<f32>::max()};
        LVec3F PosMax{std::numeric_limits<f32>::lowest()};
        for (LVec3F const& Position: Mesh.GetTracePositions())
        {
            PosMin = maths::min(PosMin, Position);
            PosMax = maths::max(PosMax, Position);
        }
        this->LocalCenter = (PosMin + PosMax) * 0.5f;
        this->LocalRadius = maths::magnitude(PosMax - PosMin) * 0.5f;

        /* Weighted by the areas of the triangles. Flat if they all (nearly) face the same way. */
        LVec3F Sum{0.0f};
        f32 Area{};
        auto const& Positions{Mesh.GetTracePositions()};
        auto const& Indices{Mesh.GetTraceIndices()};
        for (std::size_t Idx{0}; Idx + 2 < Indices.size(); Idx += 3)
        {
            LVec3F const Cross{maths::cross(Positions[Indices[Idx + 1]] - Positions[Indices[Idx]], Positions[Indices[Idx + 2]] - Positions[Indices[Idx]])};
            Sum += Cross;
            Area += maths::magnitude(Cross);
        }
        this->LocalNormal = Area > 0.0f && maths::magnitude(Sum) > Area * 0.95f ? maths::normalize(Sum) : LVec3F{0.0f};
    }

    this->Texture = std::make_unique<Jafg::LViewportTexture>(*Frontend.GetSurfaces().front(), Jafg::LViewportTexture::LCreateInfo{
        .Extent = Resolution,
        .Scale = Scale,
        .ClearColor = LinearColors::Black,
        /* Drawn once, as soon as someone sees it. */
        .Update = {.Mode = Jafg::EViewportTextureUpdate::OnDemand},
        });

    /* Hidden until the display is turned off. If it already is (e.g., in the editor), it shows it right away. */
    this->CreateStandby();
    if (!this->bOn)
    {
        this->ShowStandby(true);
    }
    this->bWasOn = this->bOn;

    auto& Materials{*Frontend.GetSubsystemChecked<Jafg::JMaterialSubsystem>()};
    this->Material = Materials.CreateUniquePbrInstance(JgcInfo, ScreenMaterial);
    this->UpdateMaterial();

    /* Every primitive shows the screen, whatever material the file named. */
    InScreen.SetPbrMaterialInstance(this->Material);
    for (u32 Primitive{0}; Primitive < Mesh.GetPrimitiveCount(); ++Primitive)
    {
        InScreen.SetPrimitivePbrMaterialInstance(Primitive, {});
    }
}

Jafg::LViewport& Jgc::ADisplayComponent::GetViewport() noexcept
{
    check(this->Texture && "Only after the screen was set.")
    return this->Texture->GetViewport();
}

void Jgc::ADisplayComponent::SetResolution(rhi::extent2 const Resolution)
{
    if (this->Texture)
    {
        this->Texture->SetExtent(Resolution);
    }
}

void Jgc::ADisplayComponent::SetWidgetScale(Jafg::EApplicationScale const Scale) noexcept
{
    if (this->Texture)
    {
        this->Texture->SetScale(Scale);
    }
}

rhi::extent2 Jgc::ADisplayComponent::GetResolution() const noexcept
{
    return this->Texture ? this->Texture->GetExtent() : rhi::extent2{0, 0};
}

void Jgc::ADisplayComponent::MarkDirty() noexcept
{
    if (this->Texture)
    {
        this->Texture->MarkDirty();
    }
}

void Jgc::ADisplayComponent::SetOn(bool const bNewOn) noexcept
{
    bool const bChanged{bNewOn != this->bWasOn};
    this->bOn = bNewOn;
    this->bWasOn = bNewOn;
    if (!bChanged)
    {
        return;
    }

    LOG_VERBOSE(LogJgc, "[{}]: Turned {}.", this->GetNameAsString(), bNewOn ? "on" : "off")
    if (this->Texture)
    {
        /* Either way, it shows something else now (and what it showed before may be stale by now). */
        this->ShowStandby(!bNewOn);
        this->Texture->SetUpdate(this->ComputeUpdate());
        this->Texture->MarkDirty();
    }
    this->OnPowerChanged.Broadcast(bNewOn);
}

void Jgc::ADisplayComponent::CreateStandby()
{
    check(this->Texture && !this->Standby)
    Jafg::LViewport& Viewport{this->Texture->GetViewport()};

    /* Sized by the screen, so that it looks the same on every display: The symbol, and the text below it. */
    rhi::extent2 const Extent{this->Texture->GetExtent()};
    f32 const Short{static_cast<f32>(maths::min(Extent.width, Extent.height))};
    f32 const GlyphSize{maths::round(Short * 0.16f)};
    f32 const TextSize{maths::round(Short * 0.075f)};
    LColor const Dim{0x5E6B78FF_color};

    this->Standby = Jafg::ConstructWidget(Jafg::TNodeStaticInit<Jafg::WUserWidget>{Viewport});
    Jafg::WVParent* Column{};
    this->Standby->AddChild(Jafg::NewNode(Viewport).Class<Jafg::WVParent>().SaveTo(&Column)
        .Anchor(Jafg::EAnchor::CenterCenter)
        .MinDesiredSize(Jafg::LNodeSize2{Jafg::ENodeSize::StaticPoints, static_cast<f32>(Extent.width), 0.0f})
        .Unique());
    Jafg::WOverlay* GlyphRow{};
    Column->AddChild(Jafg::NewNode(Viewport).Class<Jafg::WOverlay>().SaveTo(&GlyphRow)
        .Anchor(Jafg::EAnchor::HFill)
        .MinDesiredSize(Jafg::LNodeSize2{Jafg::ENodeSize::StaticPoints, 0.0f, GlyphSize})
        .Unique());
    GlyphRow->AddChild(DisplayShell::CreatePowerGlyph(Viewport, GlyphSize, Dim));
    Column->AddChild(Jafg::NewNode(Viewport).Class<Jafg::WSpacer>()
        .MinDesiredSize(Jafg::LNodeSize2{Jafg::ENodeSize::StaticPoints, 0.0f, TextSize * 0.6f})
        .Unique());
    Column->AddChild(DisplayShell::CreateText(Viewport, LString{StandbyText}, TextSize, Dim, Jafg::ETextHAlign::Center));
    this->Standby->SetVisibility(Jafg::ENodeVisibility::Collapsed);
}

void Jgc::ADisplayComponent::ShowStandby(bool const bShow)
{
    if (!this->Texture || !this->Standby)
    {
        return;
    }
    Jafg::LViewport& Viewport{this->Texture->GetViewport()};

    if (!bShow)
    {
        this->Standby->SetVisibility(Jafg::ENodeVisibility::Collapsed);
        /* Only those that are still there. */
        auto const& Alive{Viewport.GetTopLevelWidgets()};
        for (auto const& [Widget, Visibility]: std::exchange(this->HiddenByStandby, {}))
        {
            if (algo::contains(Alive, Widget))
            {
                Widget->SetVisibility(Visibility);
            }
        }
        return;
    }

    /* Hides everything else, also what was added since the last time. */
    this->HiddenByStandby.clear();
    for (Jafg::WUserWidget* Widget: Viewport.GetTopLevelWidgets())
    {
        if (Widget != this->Standby && !Widget->IsCollapsed())
        {
            this->HiddenByStandby.emplace_back(Widget, Widget->GetVisibility());
            Widget->SetVisibility(Jafg::ENodeVisibility::Collapsed);
        }
    }
    this->Standby->SetVisibility(Jafg::ENodeVisibility::Visible);
}

std::optional<Jafg::LViewportTextureUpdate> Jgc::ADisplayComponent::GetCurrentUpdate() const noexcept
{
    if (this->Texture)
    {
        return this->Texture->GetUpdate();
    }
    return {};
}

Jafg::LViewportTextureUpdate Jgc::ADisplayComponent::ComputeUpdate() const noexcept
{
    using Jafg::EViewportTextureUpdate;

    /* Someone uses it. Off, nobody can: The standby image never changes. */
    if (this->bOn && this->Texture->IsHovered())
    {
        return {.Mode = EViewportTextureUpdate::Realtime};
    }

    LWorldTrans const World{this->Screen->GetWorldTransformSlow()};
    LWorldVec3 const Center{World.t + World.r * (LWorldVec3{this->LocalCenter} * World.s)};
    LWorldReal const Radius{static_cast<LWorldReal>(this->LocalRadius) * maths::max(maths::abs(World.s.x), maths::max(maths::abs(World.s.y), maths::abs(World.s.z)))};
    std::optional<LWorldVec3> const Normal{this->LocalNormal != LVec3F{0.0f}
        ? std::optional{maths::normalize(World.r * (LWorldVec3{this->LocalNormal} / World.s))}
        : std::nullopt};

    /* The closest viewer that sees the screen. */
    std::optional<LWorldReal> Closest;
    for (Jafg::APersonaController const* Ctrl: this->GetWorld().GetPersonaControllers())
    {
        Jafg::LLocalLackey const* const Lackey{Ctrl ? Ctrl->TryGetOwningLackey<Jafg::ELackey::Local>() : nullptr};
        std::optional<LWorldEye> const View{Lackey ? Ctrl->GetView() : std::nullopt};
        if (!View)
        {
            continue;
        }

        LWorldVec3 const ToEye{View->translation - Center};
        /* From behind (with a margin for the size of the screen, which is not a point). */
        if (Normal && maths::dot(*Normal, ToEye) < -Radius * 0.1_r)
        {
            continue;
        }
        /* Outside of the view. Only the sides: The near plane is close to the eye, the far one far away. */
        if (LVec2F const Extent{Lackey->GetWorldViewExtent()}; Extent.x > 0.0f && Extent.y > 0.0f
            && View->near_frustum > 0.0_r && View->far_frustum > View->near_frustum)
        {
            Jafg::LFrustum const Frustum{Jafg::LFrustum::FromEye(*View, Extent.x / Extent.y)};
            bool bOutside{};
            for (u8 Plane: {Jafg::LFrustum::Left, Jafg::LFrustum::Right, Jafg::LFrustum::Bottom, Jafg::LFrustum::Top})
            {
                LWorldPlane3 const& P{Frustum.Planes[Plane]};
                if (maths::dot(P.normal, Center - P.origin) < -Radius)
                {
                    bOutside = true;
                    break;
                }
            }
            if (bOutside)
            {
                continue;
            }
        }

        LWorldReal const Distance{maths::max(maths::magnitude(ToEye) - Radius, 0.0_r)};
        if (!Closest || Distance < *Closest)
        {
            Closest = Distance;
        }
    }

    if (!Closest || *Closest > static_cast<LWorldReal>(this->MaxDrawDistance))
    {
        return {.Mode = EViewportTextureUpdate::Frozen};
    }
    /* The standby image is drawn once. */
    if (!this->bOn)
    {
        return {.Mode = EViewportTextureUpdate::OnDemand};
    }

    switch (this->Refresh)
    {
    case EDisplayRefresh::OnDemand:
    {
        return {.Mode = EViewportTextureUpdate::OnDemand};
    }
    case EDisplayRefresh::Periodic:
    {
        f32 const Span{maths::max(this->FarDistance - this->NearDistance, 0.001f)};
        f32 const Alpha{maths::clamp((static_cast<f32>(*Closest) - this->NearDistance) / Span, 0.0f, 1.0f)};
        return {.Mode = EViewportTextureUpdate::Interval, .Interval = maths::mix(this->NearInterval, this->FarInterval, Alpha)};
    }
    case EDisplayRefresh::Realtime:
    {
        return {.Mode = EViewportTextureUpdate::Realtime};
    }
    default:
    {
        std::unreachable();
    }
    }
}

void Jgc::ADisplayComponent::UpdateMaterial()
{
    if (!this->Material || !this->Texture)
    {
        return;
    }

    Jafg::SSBO::BindlessPbrMaterial& Data{this->Material->MakeDirty()};
    Data.EmissionTexture = this->Texture->GetTextureIndex();
    Data.EmissionColor = LVec3F{1.0f};
    Data.EmissionLuminance = this->GetShownLuminance();
    /* The bounds of the texture coordinates onto the whole texture. */
    Data.UVScale = LVec2F{1.0f} / this->TexCoordSize;
    Data.UVOffset = -this->TexCoordMin / this->TexCoordSize;
    Data.Sampler = Jafg::UBO::Bindless::Sampler::LinearClampToEdge;
    this->MaterialLuminance = this->GetShownLuminance();
}
