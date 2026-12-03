// Copyright mzoesch. All rights reserved.

#pragma once

#include "Rhi/RenderTarget.h"
#include "Rhi/Light.h"
#include "Framework/SurfaceForward.h"

namespace Jafg
{

class LWorld;
class AActor;
struct LRenderInfo;

//#
//# Renders parts of a world into the tiles of one texture, once whenever asked to and not every frame (e.g., previews
//# of a character in a menu). The texture keeps what was rendered until the next capture.
//#
//# A capture (#Capture) is rendered once every frame in flight has the materials as they are at the time of the request
//# (with the second frame of the surface after it, for two frames in flight), before its widgets are drawn: Materials
//# are uploaded per frame in flight, and the capture is not drawn again to catch up. Each tile shows
//# some actors of the world from an eye of its own, lit only by the lights of the capture (unshadowed, plus the ambient
//# light of the world), on the clear color. The actors need not be rendered otherwise: Hide them from every view with
//# #AActor::SetAllowRendering.
//#
//# Widgets show a tile with #GetTextureIndex and #GetTileTexCoords (@see #WWorldCaptureImage). The texture takes one
//# slot of the global bindless array for the lifetime of the capture. It is multisampled as much as the device allows,
//# as the pipelines of every material are made for that.
//#
//# Must not outlive its surface. Destroying it waits for the device.
//#
class ENGINE_API LWorldCapture final
{
public:

    struct LCreateInfo final
    {
        //# In pixels.
        rhi::extent2 TileExtent{ 128, 128 };
        u32 TileCount{ 1 };
        //# How many tiles are side by side in the texture. The others continue in further rows.
        u32 Columns{ 1 };
        LLinearColor ClearColor{ LinearColors::Black };
        //# The most lights that a capture uses.
        std::size_t LightLimit{ 8 };
    };

    //# What a tile shows.
    struct LTileView final
    {
        LWorldEye Eye;
        //# Drawn with all of their components. Not empty.
        TArray<AActor*> Actors;
    };

    //#
    //# Called with every tile right before it is drawn. Tells what the tile shows; empty leaves it clear. May change
    //# the actors before (e.g., which of their components render).
    //#
    typedef TFunction2<std::optional<LTileView>(u32 Tile)> LPrepareTile;

    LWorldCapture(LSurface& Surface, LCreateInfo const& Info);
    ~LWorldCapture();
    PROHIBIT_COPY(LWorldCapture)
    PROHIBIT_MOVE(LWorldCapture)

    //#
    //# Renders every tile soon (see above). Replaces a capture that is not rendered yet. The world (and whatever
    //# #Prepare uses) has to be alive then, or the capture be canceled before (@see #Cancel).
    //#
    void Capture(LWorld const& World, TArray<LLight> Lights, LPrepareTile Prepare);
    //# Drops the capture that is not rendered yet, if any. The texture keeps the last one.
    void Cancel() noexcept;
    NODISCARD FORCEINLINE bool IsPending() const noexcept { return this->Pending.has_value(); }
    //# Counts the captures that were rendered. Zero while the texture shows nothing yet.
    NODISCARD FORCEINLINE constexpr u64 GetCaptureCount() const noexcept { return this->CaptureCount; }

    NODISCARD FORCEINLINE constexpr u32 GetTileCount() const noexcept { return this->TileCount; }
    NODISCARD FORCEINLINE constexpr rhi::extent2 GetTileExtent() const noexcept { return this->TileExtent; }
    //# Bindless index of the texture with all tiles. Invalid if the global bindless array was full (logged).
    NODISCARD FORCEINLINE constexpr rhi::resource_index_t GetTextureIndex() const noexcept { return this->TextureIndex; }
    //# Where a tile is in the texture: Its texture coordinates, left, top, right and bottom.
    NODISCARD LVec4F GetTileTexCoords(u32 Tile) const noexcept;

private:

    //# Renders the pending capture, if any. @see LSurface::OnPreRender
    void Render(LRenderInfo const& Info);

    struct LPending final
    {
        LWorld const* World{};
        TArray<LLight> Lights;
        LPrepareTile Prepare;
        //# How many frames of the surface have passed since the request.
        std::size_t Frames{};
    };

    LFrontend& Frontend;
    rhi::extent2 TileExtent;
    u32 TileCount{};
    u32 Columns{};
    std::size_t LightLimit{};

    LRenderTarget Target;
    rhi::resource_index_t TextureIndex{ rhi::invalid_resource_index };

    std::optional<LPending> Pending;
    u64 CaptureCount{};

    //# Per tile and frame: The eye of the tile. Each tile has its own, as a set must not change once it is bound.
    TArray<rhi::frame_array<rhi::mapped_device_buffer>> WorldBuffers;
    TArray<rhi::frame_array<vk::raii::DescriptorSet>> WorldDescriptorSets;
    //# Per frame: The lights of the capture, shared by all tiles.
    rhi::frame_array<rhi::mapped_device_buffer> LightBuffers;
    rhi::frame_array<rhi::mapped_device_buffer> ShadowViewBuffers;
    rhi::frame_array<vk::raii::DescriptorSet> LightDescriptorSets JAFG_VK_FRAME_ARRAY_INIT(nullptr);

    TRaiiDelegateHandle<TMulticastDelegate<bool(LRenderInfo const& Info)>> PreRenderHandle;
};

} /* ~Namespace Jafg */
