// Copyright mzoesch. All rights reserved.

#include "Framework/WorldCapture.h"
#include "Engine/World.h"
#include "Engine/WorldData.h"
#include "Framework/Actor.h"
#include "Framework/Frontend.h"
#include "Framework/MaterialSubsystem.h"
#include "Framework/Surface.h"
#include "Framework/TextureSubsystem.h"
#include "Rhi/PhysicalRendering.h"
#include "Rhi/RenderInfo.h"
#include "Rhi/Shadow.h"

Jafg::LWorldCapture::LWorldCapture(LSurface& Surface, LCreateInfo const& Info)
    : Frontend{Surface.GetMutableFrontend()}
    , TileExtent{Info.TileExtent}
    , TileCount{maths::max(Info.TileCount, 1u)}
    , Columns{maths::clamp(Info.Columns, 1u, maths::max(Info.TileCount, 1u))}
    , LightLimit{maths::max(Info.LightLimit, 1uz)}
    , PreRenderHandle{Surface.OnPreRender}
{
    check(this->TileExtent.width > 0 && this->TileExtent.height > 0)

    u32 const Rows{(this->TileCount + this->Columns - 1) / this->Columns};
    this->Target.Initialize({
        .Frontend = this->Frontend,
        .Extent = rhi::extent2{this->TileExtent.width * this->Columns, this->TileExtent.height * Rows},
        /* Every pipeline is made for as many samples as the device allows. */
        .SampleCount = this->Frontend.Vk_GetMsaaSampleCount(),
        .ResolveMode = vk::ResolveModeFlagBits::eAverage,
        .ClearColor = Info.ClearColor,
        .bDepthTest = true,
        });

    auto& Textures{*this->Frontend.GetSubsystemChecked<JTextureSubsystem>()};
    if (auto const Index{Textures._Vk_AddTransientImageToGlobalBindlessArray(this->Target.GetResolved().ImageView)})
    {
        this->TextureIndex = *Index;
    }
    else
    {
        LOG_ERROR(LogVulkan, "A world capture cannot be shown. The global bindless array is full.")
    }

    /* The sets of the eyes of the tiles and of the lights, as a world viewer has them. */
    auto const& Materials{*this->Frontend.GetSubsystemChecked<JMaterialSubsystem>()};
    std::size_t const Frames{this->Frontend.Vk_GetNumberOfFramesInFlight()};
    TArray<vk::DescriptorSetLayout> Layouts;
    for (u32 Tile{0}; Tile < this->TileCount; ++Tile)
    {
        for (auto Frame{0uz}; Frame < Frames; ++Frame)
        {
            Layouts.push_back(*Materials.GetSharedDescriptorSetLayout<UBO::WorldData>());
        }
    }
    for (auto Frame{0uz}; Frame < Frames; ++Frame)
    {
        Layouts.push_back(*Materials.GetSharedDescriptorSetLayout<SSBO::BindlessPbrLight>());
    }
    std::vector Sets{rhi::vk_allocate(this->Frontend.Vk_GetDevice(), vk::DescriptorSetAllocateInfo{
        .descriptorPool = this->Frontend.Vk_GetDescriptorPool(),
        .descriptorSetCount = static_cast<u32>(Layouts.size()),
        .pSetLayouts = Layouts.data(),
        })};
    check(Sets.size() == Layouts.size())

    auto Next{Sets.begin()};
    this->WorldBuffers.reserve(this->TileCount);
    this->WorldDescriptorSets.reserve(this->TileCount);
    for (u32 Tile{0}; Tile < this->TileCount; ++Tile)
    {
        this->WorldBuffers.push_back(this->Frontend.Vk_CreateFrequentMappedBuffer(UBO::WorldData::buffer_create_info()));
        rhi::frame_array<vk::raii::DescriptorSet> TileSets JAFG_VK_FRAME_ARRAY_INIT(nullptr);
        for (auto Frame{0uz}; Frame < Frames; ++Frame)
        {
            TileSets[Frame] = std::move(*Next++);
        }
        this->WorldDescriptorSets.push_back(std::move(TileSets));
    }
    for (auto Frame{0uz}; Frame < Frames; ++Frame)
    {
        this->LightDescriptorSets[Frame] = std::move(*Next++);
    }
    this->LightBuffers = this->Frontend.Vk_CreateFrequentMappedBuffer(SSBO::BindlessPbrLight::buffer_create_info(this->LightLimit));
    /* Nothing is shadowed. The binding needs a buffer all the same. */
    this->ShadowViewBuffers = this->Frontend.Vk_CreateFrequentMappedBuffer(SSBO::PbrShadowView::buffer_create_info(1));

    this->PreRenderHandle = decltype(this->PreRenderHandle)::Make(Surface.OnPreRender, [this](LRenderInfo const& RenderInfo)
    {
        this->Render(RenderInfo);
        return false;
    });
}

Jafg::LWorldCapture::~LWorldCapture()
{
    this->PreRenderHandle.Unbind();
    /* The texture may still be sampled and drawn into by frames in flight. */
    this->Frontend._Vk_WaitIdle();
    if (this->TextureIndex != rhi::invalid_resource_index)
    {
        this->Frontend.GetSubsystemChecked<JTextureSubsystem>()->_Vk_RemoveTransientImageFromGlobalBindlessArray(this->TextureIndex);
    }
}

void Jafg::LWorldCapture::Capture(LWorld const& World, TArray<LLight> Lights, LPrepareTile Prepare)
{
    check(!!Prepare)
    this->Pending = LPending{.World = &World, .Lights = std::move(Lights), .Prepare = std::move(Prepare)};
}

void Jafg::LWorldCapture::Cancel() noexcept
{
    this->Pending.reset();
}

LVec4F Jafg::LWorldCapture::GetTileTexCoords(u32 const Tile) const noexcept
{
    check(Tile < this->TileCount)
    u32 const Rows{(this->TileCount + this->Columns - 1) / this->Columns};
    f32 const Width{1.0f / static_cast<f32>(this->Columns)};
    f32 const Height{1.0f / static_cast<f32>(Rows)};
    f32 const Left{static_cast<f32>(Tile % this->Columns) * Width};
    f32 const Top{static_cast<f32>(Tile / this->Columns) * Height};
    return LVec4F{Left, Top, Left + Width, Top + Height};
}

void Jafg::LWorldCapture::Render(LRenderInfo const& Info)
{
    if (!this->Pending)
    {
        return;
    }
    /* Until every frame in flight has the materials of the request (e.g., the colors that it was made for). */
    if (++this->Pending->Frames < this->Frontend.Vk_GetNumberOfFramesInFlight())
    {
        return;
    }
    STAT_FUNCTION()

    LPending Capture{std::move(*this->Pending)};
    this->Pending.reset();
    check(Capture.World)

    /* Before any tile binds the set. */
    Capture.World->UploadPbrLights(Info, {
        .Set = this->LightDescriptorSets[Info.Frame],
        .LightBuffer = this->LightBuffers[Info.Frame],
        .LightLimit = this->LightLimit,
        .ShadowViewBuffer = this->ShadowViewBuffers[Info.Frame],
        .ShadowViewLimit = 1,
        .Shadows = nullptr,
        .Lights = std::span<LLight const>{Capture.Lights},
        });

    this->Target.Render(Info, [this, &Capture](LRenderInfo const& TargetInfo)
    {
        for (u32 Tile{0}; Tile < this->TileCount; ++Tile)
        {
            std::optional<LTileView> const View{Capture.Prepare(Tile)};
            if (!View || View->Actors.empty())
            {
                continue;
            }

            LRenderInfo TileInfo{TargetInfo};
            TileInfo.VkViewport = vk::Viewport{
                .x = static_cast<f32>(Tile % this->Columns * this->TileExtent.width),
                .y = static_cast<f32>(Tile / this->Columns * this->TileExtent.height),
                .width = static_cast<f32>(this->TileExtent.width),
                .height = static_cast<f32>(this->TileExtent.height),
                .minDepth = 0.0f,
                .maxDepth = 1.0f,
                };
            TileInfo.VkScissor = vk::Rect2D{
                .offset = {static_cast<i32>(TileInfo.VkViewport.x), static_cast<i32>(TileInfo.VkViewport.y)},
                .extent = *this->TileExtent,
                };
            TileInfo.CommandBuffer.setViewport(0, TileInfo.VkViewport);
            TileInfo.CommandBuffer.setScissor(0, TileInfo.VkScissor);

            algo::transparent_unordered_string_map<vk::DescriptorSet> SharedSets;
            SharedSets.emplace(UBO::WorldData::name(), this->WorldDescriptorSets[Tile][TileInfo.Frame]);
            SharedSets.emplace(SSBO::BindlessPbrLight::name(), this->LightDescriptorSets[TileInfo.Frame]);
            algo::transparent_unordered_string_map<rhi::mapped_device_buffer*> SharedBuffers;
            SharedBuffers.emplace(UBO::WorldData::name(), &this->WorldBuffers[Tile][TileInfo.Frame]);

            std::optional<TArray<AActor*>> const Filter{View->Actors};
            Capture.World->Draw(TileInfo, {
                .Eye = View->Eye,
                .Instance = nullptr,
                .SharedSets = std::move(SharedSets),
                .SharedBuffers = std::move(SharedBuffers),
                .Filter = Filter,
                .Viewer = nullptr,
                });
        }
    });

    /* The render target leaves the resolved image as it was drawn to. Widgets sample it from now on. */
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

    ++this->CaptureCount;
}
