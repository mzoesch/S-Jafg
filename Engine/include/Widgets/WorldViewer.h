// Copyright mzoesch. All rights reserved.

#pragma once

#include "Nodes/UserWidget.h"
#include "Framework/Lackey.h"
#include "Rhi/RenderTarget.h"
#include "Rhi/Shadow.h"
#include "Rhi/ReflectionProbe.h"
#include "Rhi/Light.h"
#include "Framework/ActorComponentForward.h"
#include "Framework/Surface.h"
#include "Framework/EditorForward.h"
#include "User/UserPreferencesForward.h"
#include "WorldViewer.generated.h"

namespace Jafg
{

class AEyeComponent;
struct LActorRenderInfo;

//# A widget to perspectively view a world in a primitive manner.
DECLARE_JAFG_WIDGET()
class ENGINE_API WWorldViewer : public WUserWidget, public LLocalLackey
{
    GENERATED_CLASS_BODY()

protected:

    explicit WWorldViewer(LNodeDynamicInit const& Init) noexcept
        : Super{Init}, LLocalLackey{this->RenderTargetViewport}
    , RenderTarget{}, RenderTargetViewport{Init.Outer.GetSurface(), this->RenderTarget.GetExtentAsLValue(), &Init.Outer}
    {
        this->SetVisibility(ENodeVisibility::Visible);
        this->SetShouldTick(true);
        this->_ctor_SetBackgroundTint();
    }
    template<typename TCxxClass>
    explicit WWorldViewer(TNodeStaticInit<TCxxClass> const& Init) noexcept
        : Super{Init}, LLocalLackey{Init.Outer}
    , RenderTarget{}, RenderTargetViewport{Init.Outer.GetSurface(), this->RenderTarget.GetExtentAsLValue(), &Init.Outer}
    {
        this->SetVisibility(ENodeVisibility::Visible);
        this->SetShouldTick(true);
        this->_ctor_SetBackgroundTint();
    }

public:

    static constexpr rhi::extent2 MinViewportExtent{128,128};

    virtual ~WWorldViewer() override;

    virtual void Construct() override;
    virtual void Tick(f32 Dt) override;
    virtual void Draw(LNodeRenderInfo const& Info) const override;

    virtual void OnFocusLost() override;
    //# A click into the world hands the mouse and the keyboard to the controller (@see #ShouldCaptureInputOnClick).
    virtual LNodeReply OnKeyEventFocused(LNodeKeyEventInfo const& Info, LKeyEvent const& Event) override;

    NODISCARD FORCEINLINE constexpr LRenderTarget const& GetWorldRenderTarget() const noexcept { return this->RenderTarget; }
    NODISCARD FORCEINLINE constexpr LViewport& GetWorldRenderTargetViewport() noexcept { return this->RenderTargetViewport; }
    NODISCARD FORCEINLINE constexpr LViewport const& GetWorldRenderTargetViewport() const noexcept { return this->RenderTargetViewport; }

    NODISCARD ENGINE_API LRect2F GetWorldTargetRectFromMostOuter() const noexcept;
    NODISCARD ENGINE_API LRect2F GetWorldTargetRectFromMostOuter(LVec2F Translation) const noexcept;

    //# Maps a location in surface space to the pixels of the world render target. Empty if outside the world.
    NODISCARD ENGINE_API std::optional<LVec2F> SurfaceToWorldTargetLocation(LVec2F SurfaceLocation) const noexcept;
    //# Maps a location in the pixels of the world render target to surface space.
    NODISCARD ENGINE_API std::optional<LVec2F> WorldTargetToSurfaceLocation(LVec2F TargetLocation) const noexcept;

    virtual LVec2F GetWorldViewExtent() const noexcept override;
    virtual std::optional<LVec2F> GetCursorLocationInWorldView() const noexcept override;
    virtual bool SetCursorLocationInWorldView(LVec2F Location) noexcept override;
    virtual LViewport* GetWorldViewport() noexcept override { return &this->RenderTargetViewport; }
    virtual LViewport& GetParentViewport() noexcept override { return this->GetViewport(); }
    virtual std::optional<LRect2F> GetWorldViewRectInParentViewport() const noexcept override;

    LColor BorderTint{ Colors::Black };

    //#
    //# The desired extent.
    //# If not set, then the extent of the render target will be determined by the size of this node.
    //#
    std::optional<rhi::extent2> DesiredViewportExtent;
    FORCEINLINE bool IsManual() const noexcept { return this->DesiredViewportExtent.has_value(); }

    void TravelTo(LWorld& World);
    void Disconnect();

    void OnPerspectiveDepthTestChanged();

    NODISCARD FORCEINLINE constexpr EWorldRenderFlags GetWorldRenderPreferences() const noexcept { return this->WorldRenderPreferences; }
    FORCEINLINE void SetWorldRenderPreferences(EWorldRenderFlags New) noexcept { this->WorldRenderPreferences = New; }
    NODISCARD FORCEINLINE constexpr EPolygonMode GetPolygonMode() const noexcept { return this->PolygonMode; }
    FORCEINLINE void SetPolygonMode(EPolygonMode New) noexcept { this->PolygonMode = New; }

    //#
    //# Screen space ambient occlusion. Requires a second (depth only) pass of the world.
    //#
    NODISCARD FORCEINLINE constexpr bool IsAmbientOcclusionEnabled() const noexcept { return this->bAmbientOcclusion; }
    FORCEINLINE void SetAmbientOcclusionEnabled(bool bEnabled) noexcept { this->bAmbientOcclusion = bEnabled; }
    LAmbientOcclusionSettings AmbientOcclusion;

    //#
    //# Shadows of the lights that cast them. Requires one depth only pass of the world per shadow casting light.
    //# The atlas is only allocated once the first light wants to cast shadows.
    //#
    NODISCARD FORCEINLINE constexpr bool IsShadowsEnabled() const noexcept { return this->bShadows; }
    FORCEINLINE void SetShadowsEnabled(bool bEnabled) noexcept { this->bShadows = bEnabled; }
    //# Changes to the extents only apply before #Construct. All other settings apply immediately.
    LShadowSettings ShadowSettings;

    NODISCARD FORCEINLINE constexpr auto const& Vk_GetWorldDescriptorSet(std::size_t Frame) const noexcept { return this->WorldDescriptorSets[Frame]; }
    NODISCARD FORCEINLINE constexpr auto const& Vk_GetWorldDescriptorSets() const noexcept { return this->WorldDescriptorSets; }
    NODISCARD FORCEINLINE constexpr auto const& Vk_GetPbrLightDescriptorSet(std::size_t Frame) const noexcept { return this->PbrLightDescriptorSets[Frame]; }
    NODISCARD FORCEINLINE constexpr auto const& Vk_GetPbrLightDescriptorSets() const noexcept { return this->PbrLightDescriptorSets; }

protected:

    virtual void InitializeRenderTarget();
    virtual bool OnPreDrawImpl(LRenderInfo const& Info);
    virtual void OnPostWorldDrawImpl(LRenderInfo const& Info, APersonaController& Ctrl, LWorldEye const& Eye) {}
    //# Passed to the world when drawing from the eye of this viewer. @see #LWorld::DrawInfo::FrustumOverride
    NODISCARD virtual std::optional<LFrustum> GetFrustumOverride() const noexcept { return std::nullopt; }

    virtual LTransientPersona::Local GetTransientPersona() noexcept;
    virtual void OnConnect() {}
    virtual void OnDisconnect();

    LRaiiViewportHandle& GetConsumeHandle() noexcept { return this->ConsumeHandle; }
    void BindConsumeHandle();
    void DispatchInputDelegates();

    //#
    //# Whether a click into the world (left or right mouse button) enters the user input capture. True for a plain
    //# viewer (e.g., a game, or play in a window of its own). The editor decides this itself (e.g., left clicks select
    //# while nothing plays).
    //#
    NODISCARD virtual bool ShouldCaptureInputOnClick() const noexcept { return true; }
    //#
    //# Hands the mouse and the keyboard to the user input contexts of our controller, from this frame on. Noop if they
    //# already have them. Left with Shift+F1 or when we lose the focus (@see #EscapeInputCapture).
    //#
    void EnterInputCapture();
    //# Gives the mouse back. Noop if the user input contexts do not have it.
    void EscapeInputCapture();

    NODISCARD constexpr auto GetLastUnstableExtent() const noexcept { return this->LastUnstableExtent; }

private:

    bool OnPreDraw(LRenderInfo const& Info);
    void PreDraw(LRenderInfo const& Info);

    //# Keeps a confined mouse cursor inside the world, where the platform allows to move the cursor.
    void ConfineMouseCursorToWorld();

    //#
    //# Lets the widgets of the world viewport (@see #GetWorldViewport) handle the inputs, before our viewport and the
    //# user input contexts do. They see the cursor only where nothing of our viewport is over the world view.
    //#
    void DispatchWorldViewportInputs();
    //# Whether a click at the location in our viewport would go to us, and not to something over us (e.g., a menu).
    NODISCARD bool IsTopmostAt(LVec2F Location) const noexcept;

    void _ctor_SetBackgroundTint();

    //# Points the materials of the ambient occlusion to the (new) targets of the render target.
    void InitializeAmbientOcclusion();
    //# Puts the (new) targets of the translucency of the render target into the global bindless array.
    void InitializeTranslucency();
    //# After everything opaque: Copies the scene and draws the thickness of the translucent draws. @see LWorld::DrawInfo::LTranslucency
    void PrepareTranslucency(LActorRenderInfo const& Info) const;
    NODISCARD bool ShouldDrawAmbientOcclusion() const noexcept;
    void DrawAmbientOcclusion(LRenderInfo const& Info);

    NODISCARD bool ShouldDrawShadows() const noexcept;
    //# Allocates the atlas and puts it into the global bindless array. False if that failed.
    NODISCARD bool InitializeShadowAtlas();
    //#
    //# Assigns the shadow casting lights of the world to the tiles of the atlas. False if there is nothing to draw,
    //# e.g. because no light casts shadows.
    //#
    NODISCARD bool GatherShadows();
    //#
    //# Renders the shadow maps of the gathered views (see #GatherShadows). All views at once with viewport arrays
    //# (see #ShadowViewsMaterialInstance), else one after another. The views must already be uploaded.
    //#
    void DrawShadows(LRenderInfo const& Info);
    //# Writes the lights of the world and the views of the shadows (if drawn) for the frame. Before any pass.
    void UploadPbrLights(LRenderInfo const& Info);

    WNode* Placeholder{};

    algo::clock::time_point LastUnstableDiff;
    std::optional<rhi::extent2> LastUnstableExtent;

    bool bDatedRenderTarget{};
    LRenderTarget RenderTarget;
    LViewport RenderTargetViewport;
    LRaiiPreDrawHandle OnPreDrawHandle{this->GetViewport().GetSurface().OnPreRender};

    LRaiiViewportHandle ConsumeHandle{this->GetViewport().OnEarlyTick};
    //# Bound before #ConsumeHandle, so that the widgets of the world viewport get the inputs before the user input.
    LRaiiViewportHandle WorldViewportInputHandle{this->GetViewport().OnEarlyTick};
    //# Of the last #Tick. The inputs of the world viewport are dispatched before we tick.
    f32 LastDt{};

    EWorldRenderFlags WorldRenderPreferences{ EWorldRenderBits::All };
    EPolygonMode PolygonMode{ EPolygonMode::Fill };

    bool bAmbientOcclusion{ true };
    //# Whether the ambient occlusion has been drawn for the frame that is currently recorded.
    bool bAmbientOcclusionDrawn{};
    //# Around the eye, for the reflections. @see LReflectionProbe
    LReflectionProbe ReflectionProbe;
    bool bReflectionProbe{ true };
    //# Whether a face of it is drawn in the frame that is currently recorded.
    bool bReflectionProbeDrawn{};
    //# Stays the same for our whole lifetime, even if the render target gets recreated.
    rhi::resource_index_t AmbientOcclusionBindlessIndex{ rhi::invalid_resource_index };
    LMaterialInstanceRef SceneDepthMaterialInstance;
    LMaterialInstanceRef AmbientOcclusionMaterialInstance;
    LMaterialInstanceRef AmbientOcclusionBlurMaterialInstance;

    //# The draws of the world for the frame that is currently recorded. Gathered once, shared by all passes.
    LDrawList DrawList;

    //#
    //# The passes that depend on nothing that the master thread records (only on the draw list and the uploaded
    //# lights). They are recorded on worker threads into their own command buffers, which run before the frame of the
    //# surface, while the master thread records the scene. @see #OnPreDrawImpl
    //#
    enum EWorkerPass : u8
    {
        ShadowsPass,
        //# The scene depth, the ambient occlusion and its blur.
        AmbientOcclusionPass,
        //# A face of the reflection probe, and its maps once all faces are new.
        ReflectionProbePass,

        WorkerPassCount,
    };
    struct LWorkerPassCommands final
    {
        //# One pool per pass and frame, so that each is only ever used by a single thread at a time.
        vk::raii::CommandPool Pool{ nullptr };
        vk::raii::CommandBuffer CommandBuffer{ nullptr };
    };
    rhi::frame_array<std::array<LWorkerPassCommands, WorkerPassCount>> WorkerPassCommands;
    //# Records a worker pass into the command buffer of #Info.
    void RecordWorkerPass(EWorkerPass Pass, LRenderInfo const& Info);

    bool bShadows{ true };
    //# Whether the shadows have been drawn for the frame that is currently recorded.
    bool bShadowsDrawn{};
    //# Set if the atlas could not be made bindless. Shadows stay disabled for our whole lifetime then.
    bool bShadowAtlasFailed{};
    LShadowAtlas ShadowAtlas;
    LMaterialInstanceRef ShadowMaterialInstance;
    //# Draws all views of the atlas at once. Null without viewport arrays, then each view is drawn on its own.
    LMaterialInstanceRef ShadowViewsMaterialInstance;

    //# Stay the same for our whole lifetime, even if the render target gets recreated.
    rhi::resource_index_t SceneColorBindlessIndex{ rhi::invalid_resource_index };
    rhi::resource_index_t ThicknessBindlessIndex{ rhi::invalid_resource_index };
    LMaterialInstanceRef ThicknessMaterialInstance;

    rhi::frame_array<vk::raii::DescriptorSet> WorldDescriptorSets JAFG_VK_FRAME_ARRAY_INIT(nullptr);
    rhi::frame_array<rhi::mapped_device_buffer> WorldBuffers;
    // TODO: Is this correct here, or move to the light subsystem? I think later on we might cull lights
    //       based of eye translation. Therefore having one per eye is correct and not one at the frontend level?
    std::size_t PbrLightLimit{ 256uz }; // TODO: Make dynamic.
    rhi::frame_array<rhi::mapped_device_buffer> PbrLightBuffers;
    //# Allocated for the capacity of the atlas. They are bound to the second binding of #PbrLightDescriptorSets.
    std::size_t PbrShadowViewLimit{};
    rhi::frame_array<rhi::mapped_device_buffer> PbrShadowViewBuffers;
    rhi::frame_array<vk::raii::DescriptorSet> PbrLightDescriptorSets JAFG_VK_FRAME_ARRAY_INIT(nullptr);
};

} /* ~Namespace Jafg */
