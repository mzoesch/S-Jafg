// Copyright mzoesch. All rights reserved.

#include "Framework/ViewportTexture.h"
#include "Engine/Engine.h"
#include "Framework/Frontend.h"
#include "Framework/Lackey.h"
#include "Framework/Surface.h"
#include "Framework/TextureSubsystem.h"
#include "Rhi/RenderInfo.h"

namespace
{

//# The widgets of a texture that was not drawn for a long time do not catch up on all of that time at once.
constexpr f32 MaxTickDt{ 0.25f };

NODISCARD FORCEINLINE u64 GetFrame() noexcept
{
    check(GEngine)
    return GEngine->FrameCount;
}

} /* ~Namespace <Anonymous> */

Jafg::LViewportTexture::LViewportTexture(LSurface& Surface, LCreateInfo const& Info)
    : Surface{Surface}
    , Subsystem{*Surface.GetMutableFrontend().GetSubsystemChecked<JViewportTextureSubsystem>()}
    , ClearColor{Info.ClearColor}
    , Target{}
    /* Nested in the viewport of the surface: Only told where the cursor is, and only dispatched by its lackey. */
    , Viewport{Surface, this->Target.GetExtentAsLValue(), &Surface.GetViewport()}
    , Update{Info.Update}
    , PreRenderHandle{Surface.OnPreRender}
{
    this->InitializeTarget(Info.Extent);
    this->Viewport.Vk_OnLateInit();
    this->Viewport.SetFixedApplicationScale(Info.Scale == EApplicationScale::Auto ? EApplicationScale::Single : Info.Scale);

    auto& Textures{*Surface.GetMutableFrontend().GetSubsystemChecked<JTextureSubsystem>()};
    if (auto const Index{Textures._Vk_AddTransientImageToGlobalBindlessArray(this->Target.GetResolved().ImageView)})
    {
        this->TextureIndex = *Index;
    }
    else
    {
        LOG_ERROR(LogVulkan, "A viewport texture cannot be shown. The global bindless array is full.")
    }

    this->Subsystem.Textures.push_back(this);
    this->PreRenderHandle = decltype(this->PreRenderHandle)::Make(Surface.OnPreRender, [this](LRenderInfo const& RenderInfo)
    {
        this->OnPreRender(RenderInfo);
        return false;
    });

    /* Shows the clear color until the widgets were drawn. */
    this->MarkDirty();
}

Jafg::LViewportTexture::~LViewportTexture()
{
    this->PreRenderHandle.Unbind();
    algo::erase_once_checked(&this->Subsystem.Textures, this);

    /* Its widgets first, while the viewport is still whole. */
    this->Viewport.TearDown();

    /* The texture may still be sampled and drawn into by frames in flight. */
    this->Surface.GetMutableFrontend()._Vk_WaitIdle();
    if (this->TextureIndex != rhi::invalid_resource_index)
    {
        this->Surface.GetMutableFrontend().GetSubsystemChecked<JTextureSubsystem>()->_Vk_RemoveTransientImageFromGlobalBindlessArray(this->TextureIndex);
    }
}

void Jafg::LViewportTexture::SetExtent(rhi::extent2 const Extent)
{
    if (Extent.width == this->Target.GetExtent().width && Extent.height == this->Target.GetExtent().height)
    {
        return;
    }

    /* Nothing may sample or draw into the old one anymore. */
    this->Surface.GetMutableFrontend()._Vk_WaitIdle();
    this->InitializeTarget(Extent);
    if (this->TextureIndex != rhi::invalid_resource_index)
    {
        this->Surface.GetMutableFrontend().GetSubsystemChecked<JTextureSubsystem>()
            ->_Vk_UpdateTransientImageInGlobalBindlessArray(this->TextureIndex, this->Target.GetResolved().ImageView);
    }
    this->MarkDirty();
}

void Jafg::LViewportTexture::SetScale(EApplicationScale const Scale) noexcept
{
    EApplicationScale const New{Scale == EApplicationScale::Auto ? EApplicationScale::Single : Scale};
    if (New != this->GetScale())
    {
        this->Viewport.SetFixedApplicationScale(New);
        this->MarkDirty();
    }
}

void Jafg::LViewportTexture::MarkDirty() noexcept
{
    if (!this->DirtySince)
    {
        this->DirtySince = algo::now();
    }
}

void Jafg::LViewportTexture::SetHover(LLocalLackey const& Lackey, LVec2F const Location) noexcept
{
    this->Hover = LHover{.Lackey = &Lackey, .Location = Location, .Frame = ::GetFrame()};
}

bool Jafg::LViewportTexture::IsHovered() const noexcept
{
    return this->Hover && this->Hover->Frame + 1 >= ::GetFrame();
}

void Jafg::LViewportTexture::InitializeTarget(rhi::extent2 const Extent)
{
    auto& Frontend{this->Surface.GetMutableFrontend()};
    this->Target.Initialize({
        .Frontend = Frontend,
        .Extent = rhi::extent2{maths::max(Extent.width, 1u), maths::max(Extent.height, 1u)},
        /* The pipeline of the widgets is made for as many samples as the device allows. */
        .SampleCount = Frontend.Vk_GetMsaaSampleCount(),
        .ResolveMode = vk::ResolveModeFlagBits::eAverage,
        .ClearColor = this->ClearColor,
        .bDepthTest = false,
        });

    /*
     * Cleared right away and ready to be sampled. Its first draw is recorded before the frame of the surface, but other
     * passes (e.g., the reflections of a world viewer, on worker threads) run before that and may already see it.
     */
    vk::Image const Image{*this->Target.GetResolved().Image};
    vk::ImageSubresourceRange const Range{
        .aspectMask = vk::ImageAspectFlagBits::eColor,
        .baseMipLevel = 0,
        .levelCount = 1,
        .baseArrayLayer = 0,
        .layerCount = 1,
        };
    vk::raii::CommandBuffer CommandBuffer{Frontend.Vk_BeginSingleTimeCommands()};
    vk::ImageMemoryBarrier2 ToTransfer{
        .srcStageMask = vk::PipelineStageFlagBits2::eNone,
        .srcAccessMask = {},
        .dstStageMask = vk::PipelineStageFlagBits2::eClear,
        .dstAccessMask = vk::AccessFlagBits2::eTransferWrite,
        .oldLayout = vk::ImageLayout::eUndefined,
        .newLayout = vk::ImageLayout::eTransferDstOptimal,
        .srcQueueFamilyIndex = vk::QueueFamilyIgnored,
        .dstQueueFamilyIndex = vk::QueueFamilyIgnored,
        .image = Image,
        .subresourceRange = Range,
        };
    CommandBuffer.pipelineBarrier2(vk::DependencyInfo{.imageMemoryBarrierCount = 1, .pImageMemoryBarriers = &ToTransfer});
    CommandBuffer.clearColorImage(Image, vk::ImageLayout::eTransferDstOptimal
        , vk::ClearColorValue{std::array<f32, 4>{this->ClearColor.r, this->ClearColor.g, this->ClearColor.b, this->ClearColor.a}}
        , Range);
    vk::ImageMemoryBarrier2 ToShader{
        .srcStageMask = vk::PipelineStageFlagBits2::eClear,
        .srcAccessMask = vk::AccessFlagBits2::eTransferWrite,
        .dstStageMask = vk::PipelineStageFlagBits2::eFragmentShader,
        .dstAccessMask = vk::AccessFlagBits2::eShaderRead,
        .oldLayout = vk::ImageLayout::eTransferDstOptimal,
        .newLayout = vk::ImageLayout::eShaderReadOnlyOptimal,
        .srcQueueFamilyIndex = vk::QueueFamilyIgnored,
        .dstQueueFamilyIndex = vk::QueueFamilyIgnored,
        .image = Image,
        .subresourceRange = Range,
        };
    CommandBuffer.pipelineBarrier2(vk::DependencyInfo{.imageMemoryBarrierCount = 1, .pImageMemoryBarriers = &ToShader});
    Frontend.Vk_EndSingleTimeCommands(std::move(CommandBuffer));
}

void Jafg::LViewportTexture::OnPreRender(LRenderInfo const& Info)
{
    this->Subsystem.SelectDraws();
    if (std::exchange(this->bDrawThisFrame, false))
    {
        this->Draw(Info);
    }
}

void Jafg::LViewportTexture::Draw(LRenderInfo const& Info)
{
    STAT_FUNCTION()

    algo::clock::time_point const Now{algo::now()};
    /* The widgets are up to date when they are drawn. Only then do they tick. */
    f32 const Dt{maths::min(static_cast<f32>(algo::time_diff(this->LastTick, Now)), MaxTickDt)};
    this->LastTick = Now;
    this->Viewport.Tick(Dt);

    this->Target.Render(Info, [this](LRenderInfo const& TargetInfo)
    {
        this->Viewport.Draw(TargetInfo);
    });

    /* The render target leaves the resolved image as it was drawn to. Materials sample it from now on. */
    Info.TransitionImageLayout({
        .srcStageMask = vk::PipelineStageFlagBits2::eColorAttachmentOutput,
        .srcAccessMask = vk::AccessFlagBits2::eColorAttachmentWrite,
        .dstStageMask = vk::PipelineStageFlagBits2::eFragmentShader,
        .dstAccessMask = vk::AccessFlagBits2::eShaderRead,
        .oldLayout = vk::ImageLayout::eColorAttachmentOptimal,
        .newLayout = vk::ImageLayout::eShaderReadOnlyOptimal,
        .srcQueueFamilyIndex = vk::QueueFamilyIgnored,
        .dstQueueFamilyIndex = vk::QueueFamilyIgnored,
        .image = *this->Target.GetResolved().Image,
        .subresourceRange = {
            .aspectMask = vk::ImageAspectFlagBits::eColor,
            .baseMipLevel = 0,
            .levelCount = 1,
            .baseArrayLayer = 0,
            .layerCount = 1,
            },
        });

    this->DirtySince.reset();
    this->LastDraw = Now;
    ++this->DrawCount;
}

void Jafg::JViewportTextureSubsystem::DispatchInputs(LLocalLackey const& Lackey, f32 const Dt, TFunction2<bool()> IsWorldUnderCursor)
{
    std::optional<bool> bWorldUnderCursor;
    for (LViewportTexture* Texture: this->Textures)
    {
        check(Texture)
        if (!Texture->Hover || Texture->Hover->Lackey != &Lackey)
        {
            continue;
        }
        /* From the window of the lackey (e.g., play in a window of its own), until another one points at it. */
        if (LSurface& LackeySurface{Lackey.Viewport.GetSurface()}; &Texture->Viewport.GetSurface() != &LackeySurface)
        {
            Texture->Viewport.SetInputSurface(LackeySurface);
        }

        std::optional<LVec2F> Cursor;
        if (Texture->IsHovered())
        {
            if (!bWorldUnderCursor)
            {
                bWorldUnderCursor = IsWorldUnderCursor && IsWorldUnderCursor();
            }
            if (*bWorldUnderCursor)
            {
                Cursor = Texture->Hover->Location;
            }
        }
        else
        {
            /* Left. Told once more below, so that the widgets know. */
            Texture->Hover.reset();
        }

        if (!Cursor && !Texture->bHoverDispatched)
        {
            continue;
        }
        Texture->bHoverDispatched = Cursor.has_value();
        Texture->Viewport.SetCursorLocation(Cursor);
        Texture->Viewport.DispatchInputs(Dt);
        if (!Cursor)
        {
            /* E.g., a button that was highlighted under the cursor is no longer. */
            Texture->MarkDirty();
            if (!Texture->Hover)
            {
                Texture->Viewport.SetInputSurface(Texture->Surface);
            }
        }
    }
}

void Jafg::LViewportTexture::ForgetStaleHover() noexcept
{
    /* Its lackey would have told the widgets that the cursor left. It did not dispatch (e.g., it is gone). */
    if (!this->Hover || this->IsHovered())
    {
        return;
    }
    this->Hover.reset();
    this->bHoverDispatched = false;
    this->Viewport.SetCursorLocation({});
    this->Viewport.SetInputSurface(this->Surface);
    this->MarkDirty();
}

void Jafg::JViewportTextureSubsystem::SelectDraws()
{
    u64 const Frame{::GetFrame()};
    if (this->SelectedFrame == Frame)
    {
        return;
    }
    this->SelectedFrame = Frame;

    algo::clock::time_point const Now{algo::now()};
    /* How long each that is due has waited, in seconds. */
    TArray<std::pair<f64, LViewportTexture*>> Due;
    for (LViewportTexture* Texture: this->Textures)
    {
        check(Texture)
        Texture->bDrawThisFrame = false;
        Texture->ForgetStaleHover();

        LViewportTextureUpdate const& Update{Texture->Update};
        switch (Update.Mode)
        {
        case EViewportTextureUpdate::Frozen:
        {
            break;
        }
        case EViewportTextureUpdate::Realtime:
        {
            Texture->bDrawThisFrame = true;
            break;
        }
        case EViewportTextureUpdate::OnDemand:
        {
            if (Texture->DirtySince)
            {
                Due.emplace_back(algo::time_diff(*Texture->DirtySince, Now), Texture);
            }
            break;
        }
        case EViewportTextureUpdate::Interval:
        {
            if (Texture->DirtySince)
            {
                Due.emplace_back(algo::time_diff(*Texture->DirtySince, Now), Texture);
            }
            else if (!Texture->LastDraw)
            {
                Due.emplace_back(0.0, Texture);
            }
            else if (f64 const Waited{algo::time_diff(*Texture->LastDraw, Now) - static_cast<f64>(maths::max(Update.Interval, 0.0f))}; Waited >= 0.0)
            {
                Due.emplace_back(Waited, Texture);
            }
            break;
        }
        default:
        {
            std::unreachable();
        }
        }
    }

    /* The ones that wait the longest first, so that none waits forever. */
    std::size_t const Count{this->MaxDrawsPerFrame == 0 ? Due.size() : maths::min(Due.size(), static_cast<std::size_t>(this->MaxDrawsPerFrame))};
    std::partial_sort(Due.begin(), Due.begin() + static_cast<std::ptrdiff_t>(Count), Due.end(), [](auto const& A, auto const& B)
    {
        return A.first > B.first;
    });
    for (std::size_t Idx{0}; Idx < Count; ++Idx)
    {
        Due[Idx].second->bDrawThisFrame = true;
    }
}
