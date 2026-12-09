// Copyright mzoesch. All rights reserved.

#pragma once

#include "Jgc/Framework/InteractableComponent.h"
#include "Framework/ViewportTexture.h"
#include "Rhi/PhysicalRendering.h"
#include "DisplayComponent.generated.h"

namespace Jafg
{

class AStaticMeshComponent;
class WUserWidget;
enum struct ENodeVisibility : u8;

} /* ~Namespace Jafg */

namespace Jgc
{

//# How often a display that someone can see draws its widgets. @see ADisplayComponent
SERDE_DECLARE_TRIVIAL_ENUM(EDisplayRefresh, u8,
    //# Only when marked dirty (e.g., by an event of what it shows). E.g., a panel with buttons.
    OnDemand,
    //# Also at intervals: Every NearInterval up close, up to every FarInterval at FarDistance. E.g., a clock or a radar.
    Periodic,
    //# Every frame. E.g., a camera feed.
    Realtime
    )

//#
//# A screen in the world: Shows the widgets of a viewport (@see Jafg::LViewportTexture) on a mesh, e.g., on the pad next
//# to the ramp of a ship. Put widgets into #GetViewport. Holding the cursor action (`F`) and pointing at the screen
//# moves a cursor over the widgets; clicks go to them (and never also to the game).
//#
//# The screen is drawn as rarely as possible. Each frame the display picks how often (see
//# #Jafg::EViewportTextureUpdate), from the closest local viewer:
//#  - Someone points at it: Every frame.
//#  - Nobody sees it (behind every viewer, outside of every view, from behind the screen, or farther than
//#    #MaxDrawDistance): Never. It keeps its last image, and marks (#MarkDirty) wait until someone sees it.
//#  - Else as #Refresh says.
//#
//# What it shows covers the texture coordinates of the mesh (their bounds, so the island may be anywhere and of any
//# size). The island must be upright: Its smallest coordinates are the top left of the widgets.
//#
//# A display can be turned off (#SetOn, e.g., by a button of its widgets). Then its widgets are hidden and get no cursor,
//# and it shows its standby image instead: The power symbol and #StandbyText, dim on black. It is drawn once (as soon as
//# someone sees it) and never while someone points at it. Clicking it turns it on again.
//#
DECLARE_JAFG_CLASS()
class JGC_API ADisplayComponent : public AInteractableComponent
{
    GENERATED_CLASS_BODY()

protected:

    DEFAULT_WORLD_CONSTRUCTORS_BODY(ADisplayComponent)
    {
        this->bTick = true;
        this->MaxInteractionDistance = 3.0f;
    }

public:

    virtual void OnGarbage(Jafg::EJxxRecordTearDownReason Reason) override;
    virtual void ParentTick(f32 Dt) override;

    virtual bool CanInteract(Jafg::AAvatarComponent const& Instigator) const override;
    //#
    //# Turns the display on if it is off. Else nothing: The widgets get the clicks (they come first), this only gets
    //# clicks that no widget took.
    //#
    virtual bool Interact(Jafg::AAvatarComponent& Instigator) override;
    //# None. The widgets say what they do, and the standby image says how to turn it on.
    virtual LString GetInteractionText() const override;
    //# No. The widgets react to the cursor themselves.
    virtual bool ShouldOutlineUnderCursor() const override { return false; }
    virtual void OnCursorOver(LInteractionCursorHit const& Hit) override;

    //#
    //# Shows the screen on a mesh of the owning actor (all of its primitives; e.g., the "Display" of a pad) and makes it
    //# the interaction part. The mesh needs its trace geometry (@see Jafg::LStaticMesh::HasTraceGeometry) to know
    //# where the cursor points. Call once.
    //# @param Resolution In pixels. E.g., with the aspect of the mesh.
    //# @param Scale How large the widgets are. @see Jafg::LViewportTexture::LCreateInfo::Scale
    //#
    void SetScreen(Jafg::AStaticMeshComponent& Screen, rhi::extent2 Resolution, Jafg::EApplicationScale Scale = Jafg::EApplicationScale::Single);
    NODISCARD FORCEINLINE Jafg::AStaticMeshComponent* GetScreen() const noexcept { return this->Screen; }

    //# Where the widgets go. Only after #SetScreen.
    NODISCARD Jafg::LViewport& GetViewport() noexcept;
    NODISCARD FORCEINLINE bool HasViewport() const noexcept { return !!this->Texture; }

    //# In pixels. Changing it waits for the device.
    void SetResolution(rhi::extent2 Resolution);
    NODISCARD rhi::extent2 GetResolution() const noexcept;
    //# How large the widgets are. @see Jafg::LViewportTexture::LCreateInfo::Scale
    void SetWidgetScale(Jafg::EApplicationScale Scale) noexcept;

    //# What the widgets show has changed. They are drawn again as soon as someone sees the display.
    void MarkDirty() noexcept;

    //# Turns the screen on or off (@see ADisplayComponent). Turned on, it is drawn again as soon as someone sees it.
    void SetOn(bool bNewOn) noexcept;
    NODISCARD FORCEINLINE constexpr bool IsOn() const noexcept { return this->bOn; }
    //# After the display was turned on or off (@see #SetOn). With whether it is on now.
    MULTI_EVENT_DECL_VERBOSE(ADisplayComponent, OnPowerChanged, bool bNowOn)
    //#
    //# Marks this dirty whenever the event fires (e.g., when a ramp starts to open), until this display is torn down.
    //# The event must outlive our teardown, e.g., by belonging to a component of the same actor.
    //#
    template<typename... TParams>
    void MarkDirtyOn(TMulticastDelegate<bool(TParams...)>& Event)
    {
        LDelegateHandle Handle{Event.Emplace([this](TParams...) { this->MarkDirty(); return false; })};
        this->Unbinders.emplace_back([&Event, Handle]() mutable { (void)Event.Remove(&Handle); });
    }

    //# How often the screen is drawn right now. Empty before #SetScreen.
    NODISCARD std::optional<Jafg::LViewportTextureUpdate> GetCurrentUpdate() const noexcept;

    //# Whether the screen is on. @see #SetOn
    CLASS_FIELD(EditorEditable)
    bool bOn{ true };
    //# What the standby image says below the power symbol while the display is off.
    static constexpr LStringView StandbyText{ "Tap to Power On" };
    //# How often the screen is drawn while someone sees it and does not point at it.
    CLASS_FIELD(EditorEditable)
    EDisplayRefresh Refresh{ EDisplayRefresh::OnDemand };
    //# For #EDisplayRefresh::Periodic: Up to this distance, the screen is drawn every #NearInterval. In meters.
    CLASS_FIELD(EditorEditable)
    f32 NearDistance{ 2.0f };
    //# For #EDisplayRefresh::Periodic: From this distance on, the screen is drawn every #FarInterval. In meters.
    CLASS_FIELD(EditorEditable)
    f32 FarDistance{ 15.0f };
    //# In seconds.
    CLASS_FIELD(EditorEditable)
    f32 NearInterval{ 0.1f };
    //# In seconds.
    CLASS_FIELD(EditorEditable)
    f32 FarInterval{ 1.0f };
    //# Farther away from every viewer, the screen is not drawn at all. In meters.
    CLASS_FIELD(EditorEditable)
    f32 MaxDrawDistance{ 30.0f };
    //# How bright the screen is. 1 nit is the white of the display at the default exposure.
    CLASS_FIELD(EditorEditable)
    f32 Luminance{ 1.0f };

    //# The pbr material of the screen (@see #SetScreen). Its emission is the texture.
    static constexpr LStringView ScreenMaterial{ "Materials/Display" };

private:

    //# How often the screen should be drawn in this frame, for the viewers of the world.
    NODISCARD Jafg::LViewportTextureUpdate ComputeUpdate() const noexcept;
    //# Writes the texture, the luminance and the mapping of the texture coordinates into the material.
    void UpdateMaterial();
    //# What the material should glow with.
    NODISCARD FORCEINLINE constexpr f32 GetShownLuminance() const noexcept { return maths::max(this->Luminance, 0.0f); }
    //#
    //# Makes the standby image, hidden. Right after the texture, as the image must not be made while the widgets of the
    //# viewport tick (e.g., when a button of them turns the display off).
    //#
    void CreateStandby();
    //# Shows the standby image instead of the widgets, or the widgets again.
    void ShowStandby(bool bShow);

    Jafg::AStaticMeshComponent* Screen{};
    TUnique<Jafg::LViewportTexture> Texture;
    Jafg::LPbrMaterialInstanceRef Material;
    //# The luminance that the material has.
    f32 MaterialLuminance{ -1.0f };
    //# Whether the display was on in the last frame (#bOn may also be changed in the editor).
    bool bWasOn{ true };

    //# The bounds of the texture coordinates of the screen. What the widgets show covers them.
    LVec2F TexCoordMin{ 0.0f };
    LVec2F TexCoordSize{ 1.0f };
    //# In mesh space: The center and the radius of the screen.
    LVec3F LocalCenter{ 0.0f };
    f32 LocalRadius{};
    //# In mesh space: The side that shows the screen, if it is flat. Zero if it is not.
    LVec3F LocalNormal{ 0.0f };

    //# @see #MarkDirtyOn
    TArray<TFunction2<void()>> Unbinders;

    //# The standby image, a widget of the viewport. @see #CreateStandby
    Jafg::WUserWidget* Standby{};
    //# The other widgets of the viewport that the standby image hid, with how visible they were.
    TArray<std::pair<Jafg::WUserWidget*, Jafg::ENodeVisibility>> HiddenByStandby;
};

} /* ~Namespace Jgc */
