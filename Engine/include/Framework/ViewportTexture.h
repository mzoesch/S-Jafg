// Copyright mzoesch. All rights reserved.

#pragma once

#include "Framework/FrontendSubsystem.h"
#include "Framework/SurfaceForward.h"
#include "Framework/LackeyForward.h"
#include "Nodes/Viewport.h"
#include "Rhi/RenderTarget.h"
#include "ViewportTexture.generated.h"

namespace Jafg
{

class JViewportTextureSubsystem;
struct LRenderInfo;

//# When a #LViewportTexture draws its widgets again. Its owner picks one, as often as it likes (e.g., every frame).
SERDE_DECLARE_TRIVIAL_ENUM(EViewportTextureUpdate, u8,
    //# Never. Keeps showing the last image. Marks (#LViewportTexture::MarkDirty) wait until another mode is set.
    Frozen,
    //# Only when marked dirty (e.g., by an event of what it shows).
    OnDemand,
    //# When marked dirty, and at least every #LViewportTextureUpdate::Interval seconds.
    Interval,
    //# Every frame (e.g., while someone uses it).
    Realtime
    )

struct LViewportTextureUpdate final
{
    EViewportTextureUpdate Mode{ EViewportTextureUpdate::OnDemand };
    //# For #EViewportTextureUpdate::Interval. In seconds.
    f32 Interval{ 1.0f };

    NODISCARD constexpr bool operator==(LViewportTextureUpdate const&) const noexcept = default;
};

//#
//# A viewport whose widgets are drawn into a texture instead of onto a surface. E.g., the screen of a display in the
//# world (a material samples #GetTextureIndex), or a preview in a menu. The texture keeps its image until the widgets
//# are drawn again, and they are drawn only when the owner asks for it (#SetUpdate and #MarkDirty). Many textures
//# therefore cost nothing while nothing changes, and the ones that need to be drawn share a budget per frame (@see
//# #JViewportTextureSubsystem::MaxDrawsPerFrame).
//#
//# The widgets of #GetViewport tick right before they are drawn (with the time since they last ticked), not every frame.
//# Drawing is recorded before the surface draws anything else (#LSurface::OnPreRender), so the new image is what
//# everything of that frame samples.
//#
//# The viewport is nested (@see LViewport::GetParent): It sees the cursor only where its owner says so (#SetHover).
//# The world viewer of the lackey dispatches its inputs then, right after the widgets of the world viewport and before
//# the user input contexts. So a click on a button of a display never also reaches the game (e.g., an interaction).
//# The inputs come from the surface of that lackey, whichever window it is in (@see LViewport::SetInputSurface).
//#
//# The texture is valid from the start (cleared to #LCreateInfo::ClearColor) and keeps its bindless index for its
//# whole lifetime, also when its size changes. It is multisampled as much as the device allows, as the pipeline of
//# the widgets is made for that.
//#
//# Must not outlive its surface, nor any surface whose lackey pointed at it. Creating it and changing its size wait for
//# the device; destroying it too.
//#
class ENGINE_API LViewportTexture final
{
    friend JViewportTextureSubsystem;

public:

    struct LCreateInfo final
    {
        //# In pixels.
        rhi::extent2 Extent{ 256, 256 };
        //#
        //# How large the widgets are (@see LViewport::SetFixedApplicationScale). Not the preference of the user, as the
        //# texture may be seen by anyone at any size (e.g., on a display in the world).
        //#
        EApplicationScale Scale{ EApplicationScale::Single };
        //# Behind the widgets, and what the texture shows until they were drawn the first time.
        LLinearColor ClearColor{ LinearColors::Black };
        LViewportTextureUpdate Update{};
    };

    //# @param Surface Before whose frames the widgets are drawn. Its inputs, until a lackey of another surface points at it.
    LViewportTexture(LSurface& Surface, LCreateInfo const& Info);
    ~LViewportTexture();
    PROHIBIT_COPY(LViewportTexture)
    PROHIBIT_MOVE(LViewportTexture)

    //# Where the widgets go. E.g., #ConstructWidget(TNodeStaticInit<...>{GetViewport()}).
    NODISCARD FORCEINLINE constexpr LViewport& GetViewport() noexcept { return this->Viewport; }
    NODISCARD FORCEINLINE constexpr LViewport const& GetViewport() const noexcept { return this->Viewport; }
    NODISCARD FORCEINLINE constexpr LSurface& GetSurface() noexcept { return this->Surface; }

    //# ---------- Resolution ----------

    NODISCARD FORCEINLINE constexpr rhi::extent2 GetExtent() const noexcept { return this->Target.GetExtent(); }
    //# Makes the texture again in this size and draws the widgets in it soon. Waits for the device if it changes.
    void SetExtent(rhi::extent2 Extent);
    //# How large the widgets are. @see LCreateInfo::Scale
    void SetScale(EApplicationScale Scale) noexcept;
    NODISCARD FORCEINLINE constexpr EApplicationScale GetScale() const noexcept { return *this->Viewport.GetFixedApplicationScale(); }

    //# ---------- Updates ----------

    NODISCARD FORCEINLINE constexpr LViewportTextureUpdate GetUpdate() const noexcept { return this->Update; }
    FORCEINLINE constexpr void SetUpdate(LViewportTextureUpdate const& New) noexcept { this->Update = New; }
    //# What the widgets show has changed. They are drawn again soon, unless the update mode is #EViewportTextureUpdate::Frozen.
    void MarkDirty() noexcept;
    NODISCARD FORCEINLINE constexpr bool IsDirty() const noexcept { return this->DirtySince.has_value(); }
    //# How often the widgets were drawn. Stats only.
    NODISCARD FORCEINLINE constexpr u64 GetDrawCount() const noexcept { return this->DrawCount; }

    //# ---------- Texture ----------

    //# Bindless index of the texture. Invalid if the global bindless array was full (logged).
    NODISCARD FORCEINLINE constexpr rhi::resource_index_t GetTextureIndex() const noexcept { return this->TextureIndex; }

    //# ---------- Input ----------

    //#
    //# The cursor of #Lackey points at this texture, at #Location (in its pixels, top left is zero). Call in every
    //# frame in which it does, e.g., after tracing the cursor into the world. Its inputs go to the widgets in the next
    //# frame (@see #JViewportTextureSubsystem::DispatchInputs). Once it is no longer called, the widgets are told that
    //# the cursor left.
    //#
    void SetHover(LLocalLackey const& Lackey, LVec2F Location) noexcept;
    //# Whether a cursor pointed at this texture in this or the last frame.
    NODISCARD bool IsHovered() const noexcept;

private:

    //# (Re)makes the render target and clears it, so that it can be sampled right away.
    void InitializeTarget(rhi::extent2 Extent);
    //# Draws the widgets if the subsystem picked us for this frame. @see LSurface::OnPreRender
    void OnPreRender(LRenderInfo const& Info);
    void Draw(LRenderInfo const& Info);
    //# Forgets a cursor whose inputs were not dispatched (e.g., its window was closed), and takes our inputs again.
    void ForgetStaleHover() noexcept;

    LSurface& Surface;
    JViewportTextureSubsystem& Subsystem;
    LLinearColor ClearColor;

    //# Before the viewport, which refers to its extent.
    LRenderTarget Target;
    LViewport Viewport;
    rhi::resource_index_t TextureIndex{ rhi::invalid_resource_index };

    LViewportTextureUpdate Update;
    //# When it was marked dirty. Empty if it is not.
    std::optional<algo::clock::time_point> DirtySince;
    //# Empty until the widgets were drawn the first time.
    std::optional<algo::clock::time_point> LastDraw;
    //# When the widgets last ticked.
    algo::clock::time_point LastTick{ algo::now() };
    u64 DrawCount{};
    //# Whether the subsystem picked us to be drawn in the frame #DrawFrame.
    bool bDrawThisFrame{};

    struct LHover final
    {
        LLocalLackey const* Lackey{};
        LVec2F Location{ 0.0f };
        //# The engine frame in which it was set.
        u64 Frame{};
    };
    std::optional<LHover> Hover;
    //# Whether the widgets were last told where a cursor is. Then they are told once that it left.
    bool bHoverDispatched{};

    TRaiiDelegateHandle<TMulticastDelegate<bool(LRenderInfo const& Info)>> PreRenderHandle;
};

//#
//# Knows every #LViewportTexture and decides once per frame which of them are drawn:
//#  1. Every texture in #EViewportTextureUpdate::Realtime.
//#  2. Of the others that are due (dirty, or their interval has passed), at most #MaxDrawsPerFrame: the ones that wait
//#     the longest first. So many textures that become due at once (e.g., every display of a fleet) are spread over a
//#     few frames instead of making one frame slow.
//#
DECLARE_JAFG_CLASS()
class JViewportTextureSubsystem final : public JFrontendSubsystem
{
    GENERATED_CLASS_BODY(ENGINE_API)

    friend LViewportTexture;

protected:

    DEFAULT_OBJECT_CONSTRUCTORS(JViewportTextureSubsystem)

public:

    //# How many textures that are not drawn in realtime may be drawn in one frame. Zero: As many as are due.
    u32 MaxDrawsPerFrame{ 2 };

    //#
    //# Lets the widgets of the textures that the cursor of #Lackey points at handle the inputs of their surface (@see
    //# #LViewportTexture::SetHover). Called by the world viewer of the lackey, after the widgets of its world viewport.
    //# @param IsWorldUnderCursor Whether the cursor is over the world and not over a widget (e.g., a menu over it).
    //#                           Asked at most once, and only if a texture is hovered.
    //#
    ENGINE_API void DispatchInputs(LLocalLackey const& Lackey, f32 Dt, TFunction2<bool()> IsWorldUnderCursor);

    NODISCARD FORCEINLINE constexpr std::size_t GetTextureCount() const noexcept { return this->Textures.size(); }

private:

    //# Picks the textures that are drawn in this frame, once per frame.
    void SelectDraws();

    TArray<LViewportTexture*> Textures;
    //# The engine frame that #SelectDraws last ran for.
    std::optional<u64> SelectedFrame;
};

} /* ~Namespace Jafg */
