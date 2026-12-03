// Copyright mzoesch. All rights reserved.

#include "Rhi/ReflectionProbe.h"
#include "Engine/World.h"
#include "Engine/WorldData.h"
#include "Framework/Frontend.h"
#include "Framework/MaterialSubsystem.h"
#include "Framework/TextureSubsystem.h"
#include "Rhi/PhysicalRendering.h"
#include "Rhi/RenderInfo.h"

namespace
{

Jafg::LPushConstantRegistrator<Jafg::PC::ReflectionProbeOctahedral> _0{};
Jafg::LPushConstantRegistrator<Jafg::PC::ReflectionProbeFilter> _1{};

//# How many directions the filters average per texel.
constexpr u32 SpecularSamples{ 64 };
constexpr u32 IrradianceSamples{ 128 };
//# The near plane of a face. Closer is cut off.
constexpr LWorldReal FaceNear{ 0.05f };
//# The faces of the cube, as (front, up).
constexpr std::array<std::pair<LWorldVec3, LWorldVec3>, Jafg::LReflectionProbe::FaceCount> Faces{{
    {LWorldVec3{ 1.0f,  0.0f,  0.0f}, LWorldVec3{0.0f, 1.0f,  0.0f}},
    {LWorldVec3{-1.0f,  0.0f,  0.0f}, LWorldVec3{0.0f, 1.0f,  0.0f}},
    {LWorldVec3{ 0.0f,  1.0f,  0.0f}, LWorldVec3{0.0f, 0.0f, -1.0f}},
    {LWorldVec3{ 0.0f, -1.0f,  0.0f}, LWorldVec3{0.0f, 0.0f,  1.0f}},
    {LWorldVec3{ 0.0f,  0.0f,  1.0f}, LWorldVec3{0.0f, 1.0f,  0.0f}},
    {LWorldVec3{ 0.0f,  0.0f, -1.0f}, LWorldVec3{0.0f, 1.0f,  0.0f}},
    }};
//# Of the distance map: Meters are far beyond what 8 bits hold.
constexpr vk::Format DistanceFormat{ vk::Format::eR16Sfloat };
//# The faces side by side in the atlas.
constexpr u32 AtlasColumns{ 3 };
constexpr u32 AtlasRows{ 2 };

NODISCARD constexpr vk::ImageSubresourceRange MipRange(u32 const Base, u32 const Count) noexcept
{
    return {.aspectMask = vk::ImageAspectFlagBits::eColor, .baseMipLevel = Base, .levelCount = Count, .baseArrayLayer = 0, .layerCount = 1};
}

NODISCARD constexpr vk::ImageSubresourceLayers MipLayers(u32 const Mip) noexcept
{
    return {.aspectMask = vk::ImageAspectFlagBits::eColor, .mipLevel = Mip, .baseArrayLayer = 0, .layerCount = 1};
}

void Barrier(Jafg::LRenderInfo const& Info, vk::Image const Image, vk::ImageSubresourceRange const& Range
    , vk::PipelineStageFlags2 const SrcStage, vk::AccessFlags2 const SrcAccess, vk::ImageLayout const OldLayout
    , vk::PipelineStageFlags2 const DstStage, vk::AccessFlags2 const DstAccess, vk::ImageLayout const NewLayout)
{
    Info.TransitionImageLayout({
        .srcStageMask = SrcStage,
        .srcAccessMask = SrcAccess,
        .dstStageMask = DstStage,
        .dstAccessMask = DstAccess,
        .oldLayout = OldLayout,
        .newLayout = NewLayout,
        .srcQueueFamilyIndex = vk::QueueFamilyIgnored,
        .dstQueueFamilyIndex = vk::QueueFamilyIgnored,
        .image = Image,
        .subresourceRange = Range,
        });
}

//# Writes a sampled image into the set of an instance that is bound rarely.
void WriteTexture(Jafg::LFrontend const& Frontend, Jafg::LMaterialInstance& Instance, LStringView const Name, vk::ImageView const View)
{
    auto const Binding{Instance.GetBinding(Name)};
    vk::DescriptorImageInfo const Info{.imageView = View, .imageLayout = vk::ImageLayout::eShaderReadOnlyOptimal};
    auto const It{algo::find(Instance.InfrequentDescriptorSets, Binding.space, &Jafg::LMaterialInstance::DescriptorSetInstance::Space)};
    check(It != Instance.InfrequentDescriptorSets.end())
    std::array const Writes{vk::WriteDescriptorSet{
        .dstSet = **It,
        .dstBinding = Binding.index,
        .dstArrayElement = 0,
        .descriptorCount = 1,
        .descriptorType = vk::DescriptorType::eSampledImage,
        .pImageInfo = &Info,
        }};
    Frontend.Vk_GetDevice().updateDescriptorSets(Writes, {});
}

//# Binds a pass and draws a triangle that covers the target.
void DrawFullscreen(Jafg::LRenderInfo const& Info, Jafg::LMaterialInstance const& Instance, auto const& PushConstants)
{
    auto& Pipeline{Instance.Material->Pipeline};
    for (auto& Set: Instance.InfrequentDescriptorSets)
    {
        Info.CommandBuffer.bindDescriptorSets2({
            .stageFlags = vk::ShaderStageFlagBits::eVertex | vk::ShaderStageFlagBits::eFragment,
            .layout = *Pipeline.pipeline_layout,
            .firstSet = Set.Space,
            .descriptorSetCount = 1,
            .pDescriptorSets = &**Set,
            .dynamicOffsetCount = 0,
            .pDynamicOffsets = nullptr
            });
    }
    Info.CommandBuffer.bindPipeline(vk::PipelineBindPoint::eGraphics, *Pipeline);
    Info.CommandBuffer.setPolygonModeEXT(vk::PolygonMode::eFill);
    PushConstants.upload(Info.CommandBuffer, Pipeline);
    Info.CommandBuffer.draw(3, 1, 0, 0);
}

//# Renders into one mip of an image, which has to be a color attachment already.
template<typename TWhat>
void RenderInto(Jafg::LRenderInfo const& Info, vk::ImageView const View, vk::Extent2D const Extent, TWhat&& What)
{
    vk::RenderingAttachmentInfo const Color{
        .imageView = View,
        .imageLayout = vk::ImageLayout::eColorAttachmentOptimal,
        .resolveMode = vk::ResolveModeFlagBits::eNone,
        .loadOp = vk::AttachmentLoadOp::eClear,
        .storeOp = vk::AttachmentStoreOp::eStore,
        .clearValue = vk::ClearValue{vk::ClearColorValue{std::array<f32, 4>{0.0f, 0.0f, 0.0f, 1.0f}}},
        };
    Info.CommandBuffer.beginRendering({
        .renderArea = {.offset = {0, 0}, .extent = Extent},
        .layerCount = 1,
        .colorAttachmentCount = 1,
        .pColorAttachments = &Color,
        });
    Info.CommandBuffer.setViewport(0, vk::Viewport{
        .x = 0.0f, .y = 0.0f, .width = static_cast<f32>(Extent.width), .height = static_cast<f32>(Extent.height), .minDepth = 0.0f, .maxDepth = 1.0f,
        });
    Info.CommandBuffer.setScissor(0, vk::Rect2D{.offset = {0, 0}, .extent = Extent});
    What();
    Info.CommandBuffer.endRendering();
}

} /* ~Namespace <Anonymous> */

Jafg::LReflectionProbe::~LReflectionProbe()
{
    this->Release();
}

void Jafg::LReflectionProbe::Release()
{
    if (!this->IsInitialized())
    {
        return;
    }
    /* The maps may still be sampled and drawn into by frames in flight. */
    this->Frontend->_Vk_WaitIdle();
    /* Gone with the global bindless array if the frontend is torn down. */
    if (auto* const Textures{this->Frontend->GetSubsystem<JTextureSubsystem>()})
    {
        for (std::array<LImage, 2>* const Maps: {&this->Specular, &this->Irradiance, &this->Distance})
        {
            for (LImage const& Map: *Maps)
            {
                if (Map.BindlessIndex != rhi::invalid_resource_index)
                {
                    Textures->_Vk_RemoveTransientImageFromGlobalBindlessArray(Map.BindlessIndex);
                }
            }
        }
    }
    for (std::array<LImage, 2>* const Maps: {&this->Specular, &this->Irradiance, &this->Distance})
    {
        *Maps = {};
    }
    this->Atlas = {};
    this->DepthAtlas = {};
    this->Map = {};
    this->FaceTarget = {};
    this->bAtlasWritten = false;
    this->Face = 0;
    this->Current = 0;
    this->bMadeOther = false;
    this->bAnyMade = false;
    this->RoundEye.reset();
}

Jafg::LReflectionProbe::LImage Jafg::LReflectionProbe::MakeImage(u32 const Width, u32 const Height, u32 const Mips, vk::ImageUsageFlags const Usage, vk::Format const Format) const
{
    check(this->Frontend)

    LImage Result;
    Result.Mips = Mips;
    Result.Extent = vk::Extent2D{Width, Height};
    Result.Image = this->Frontend->Vk_CreateDeviceLocalImage({
        .imageType = vk::ImageType::e2D,
        .format = Format,
        .extent = vk::Extent3D{Width, Height, 1},
        .mipLevels = Mips,
        .arrayLayers = 1,
        .samples = vk::SampleCountFlagBits::e1,
        .tiling = vk::ImageTiling::eOptimal,
        .usage = Usage,
        .sharingMode = vk::SharingMode::eExclusive,
        .initialLayout = vk::ImageLayout::eUndefined,
        });
    auto const MakeView{[&](vk::ImageSubresourceRange const& Range)
    {
        return rhi::vk_build(this->Frontend->Vk_GetDevice(), vk::ImageViewCreateInfo{
            .image = *Result.Image,
            .viewType = vk::ImageViewType::e2D,
            .format = Format,
            .subresourceRange = Range,
            });
    }};
    Result.View = MakeView(::MipRange(0, Mips));
    for (u32 Mip{0}; Mip < Mips; ++Mip)
    {
        Result.MipViews.push_back(MakeView(::MipRange(Mip, 1)));
    }
    return Result;
}

void Jafg::LReflectionProbe::Initialize(LFrontend& InFrontend, u32 const InFaceExtent)
{
    check(!this->IsInitialized())
    check(std::has_single_bit(InFaceExtent) && InFaceExtent >= 16)
    this->Frontend = &InFrontend;
    this->FaceExtent = InFaceExtent;
    this->MapExtent = 2 * InFaceExtent;
    vk::Format const SceneFormat{InFrontend.Vk_GetSurfaceFormat().format};
    auto& Materials{*InFrontend.GetSubsystemChecked<JMaterialSubsystem>()};
    auto& Textures{*InFrontend.GetSubsystemChecked<JTextureSubsystem>()};

    this->FaceTarget.Initialize({
        .Frontend = InFrontend,
        .Extent = rhi::extent2{InFaceExtent, InFaceExtent},
        /* Every pipeline of the world is made for these samples. */
        .SampleCount = InFrontend.Vk_GetMsaaSampleCount(),
        .ResolveMode = vk::ResolveModeFlagBits::eAverage,
        .ClearColor = LinearColors::Black,
        .bDepthTest = true,
        /* For its depth prepass, which the distance map is made of. The occlusion itself is never drawn. */
        .bAmbientOcclusion = true,
        });

    constexpr vk::ImageUsageFlags Target{vk::ImageUsageFlagBits::eColorAttachment | vk::ImageUsageFlagBits::eSampled};
    this->Atlas = this->MakeImage(this->FaceExtent * AtlasColumns, this->FaceExtent * AtlasRows, 1
        , vk::ImageUsageFlagBits::eTransferDst | vk::ImageUsageFlagBits::eSampled, SceneFormat);
    this->DepthAtlas = this->MakeImage(this->FaceExtent * AtlasColumns, this->FaceExtent * AtlasRows, 1
        , vk::ImageUsageFlagBits::eTransferDst | vk::ImageUsageFlagBits::eSampled, LRenderTarget::SceneDepthFormat);
    this->Map = this->MakeImage(this->MapExtent, this->MapExtent, static_cast<u32>(std::bit_width(this->MapExtent))
        , Target | vk::ImageUsageFlagBits::eTransferSrc | vk::ImageUsageFlagBits::eTransferDst, SceneFormat);
    for (auto Set{0uz}; Set < 2; ++Set)
    {
        this->Specular[Set] = this->MakeImage(this->MapExtent, this->MapExtent, SpecularMips, Target, SceneFormat);
        this->Irradiance[Set] = this->MakeImage(IrradianceExtent, IrradianceExtent, 1, Target, SceneFormat);
        this->Distance[Set] = this->MakeImage(this->MapExtent, this->MapExtent, 1, Target, DistanceFormat);
        for (LImage* const Image: {&this->Specular[Set], &this->Irradiance[Set], &this->Distance[Set]})
        {
            Image->BindlessIndex = Textures._Vk_AddTransientImageToGlobalBindlessArray(*Image->View).value_or(rhi::invalid_resource_index);
            if (Image->BindlessIndex == rhi::invalid_resource_index)
            {
                LOG_WARNING(LogVulkan, "A reflection probe cannot be sampled. The global bindless array is full.")
            }
        }
    }

    /* Made once. Initialized again (e.g., with another size), only the images that they sample change. */
    if (!this->OctahedralInstance)
    {
        vk::Sampler const Sampler{*Textures.Vk_GetLinearSamplerClampToEdge()};
        this->OctahedralInstance = Materials.GetInstanceFromName(JafgInfo, "Materials/ReflectionProbe.Octahedral");
        this->OctahedralInstance->Vk_SetSampler(InFrontend, this->OctahedralInstance->GetBinding("atlas_sampler"), Sampler);
        this->FilterInstance = Materials.GetInstanceFromName(JafgInfo, "Materials/ReflectionProbe.Filter");
        this->FilterInstance->Vk_SetSampler(InFrontend, this->FilterInstance->GetBinding("source_sampler"), Sampler);
        this->DistanceInstance = Materials.GetInstanceFromName(JafgInfo, "Materials/ReflectionProbe.Distance");
        /* Depths are not blended across the edges of what is in front. */
        this->DistanceInstance->Vk_SetSampler(InFrontend, this->DistanceInstance->GetBinding("depth_sampler")
            , *Textures.Vk_GetNearestSamplerClampToEdge());
        this->DepthInstance = Materials.GetInstanceFromName(JafgInfo, "Materials/Mesh.Depth");
    }
    ::WriteTexture(InFrontend, *this->OctahedralInstance, "atlas", *this->Atlas.View);
    ::WriteTexture(InFrontend, *this->FilterInstance, "source", *this->Map.View);
    ::WriteTexture(InFrontend, *this->DistanceInstance, "depth_atlas", *this->DepthAtlas.View);
    if (*this->WorldSets[0])
    {
        return;
    }

    /* The data of the world of a face, as a world viewer has it. */
    std::size_t const Frames{InFrontend.Vk_GetNumberOfFramesInFlight()};
    TArray<vk::DescriptorSetLayout> const Layouts(Frames, *Materials.GetSharedDescriptorSetLayout<UBO::WorldData>());
    std::vector Sets{rhi::vk_allocate(InFrontend.Vk_GetDevice(), vk::DescriptorSetAllocateInfo{
        .descriptorPool = InFrontend.Vk_GetDescriptorPool(),
        .descriptorSetCount = static_cast<u32>(Layouts.size()),
        .pSetLayouts = Layouts.data(),
        })};
    check(Sets.size() == Frames)
    for (auto Frame{0uz}; Frame < Frames; ++Frame)
    {
        this->WorldSets[Frame] = std::move(Sets[Frame]);
    }
    this->WorldBuffers = InFrontend.Vk_CreateFrequentMappedBuffer(UBO::WorldData::buffer_create_info());
}

void Jafg::LReflectionProbe::BeginFrame() noexcept
{
    if (this->bMadeOther)
    {
        this->Current ^= 1u;
        this->bMadeOther = false;
        this->bAnyMade = true;
    }
}

rhi::resource_index_t Jafg::LReflectionProbe::GetSpecularTexture() const noexcept
{
    return this->bAnyMade ? this->Specular[this->Current].BindlessIndex : rhi::invalid_resource_index;
}

rhi::resource_index_t Jafg::LReflectionProbe::GetIrradianceTexture() const noexcept
{
    return this->bAnyMade ? this->Irradiance[this->Current].BindlessIndex : rhi::invalid_resource_index;
}

rhi::resource_index_t Jafg::LReflectionProbe::GetDistanceTexture() const noexcept
{
    return this->bAnyMade ? this->Distance[this->Current].BindlessIndex : rhi::invalid_resource_index;
}

LWorldVec3 Jafg::LReflectionProbe::GetCenter() const noexcept
{
    return this->Centers[this->Current];
}

LWorldEye Jafg::LReflectionProbe::GetFaceEye(u32 const Face, LWorldEye const& Viewer) noexcept
{
    check(Face < FaceCount)
    return LWorldEye{
        .vert_fov = maths::radians(LWorldReal{90.0f}),
        .near_frustum = FaceNear,
        .far_frustum = Viewer.far_frustum,
        .translation = Viewer.translation,
        .front = Faces[Face].first,
        .up = Faces[Face].second,
        };
}

LMat4F Jafg::LReflectionProbe::GetFaceViewProj(u32 const Face, LWorldEye const& Viewer) noexcept
{
    /* As LWorld::Draw. */
    LWorldEye const Eye{GetFaceEye(Face, Viewer)};
    auto const View{maths::look_at(LWorldVec3{0.0f}, Eye.front, Eye.up)};
    auto Proj{maths::perspective<LWorldReal, world_qual>(Eye.vert_fov, LWorldReal{1.0f}, Eye.near_frustum, Eye.far_frustum)};
    Proj[1][1] *= -1.0f;
    return LMat4F{Proj * View};
}

void Jafg::LReflectionProbe::Record(LRenderInfo const& Info, LRecordInfo const& Record)
{
    check(this->IsInitialized())
    STAT_FUNCTION()

    /* Every face of a round from the same place, so that they fit together. */
    if (this->Face == 0 || !this->RoundEye)
    {
        this->RoundEye = Record.Eye;
    }
    this->RecordFace(Info, Record, this->Face);
    if (this->Face == FaceCount - 1)
    {
        this->RecordMaps(Info, Record, this->Current ^ 1u);
        this->Centers[this->Current ^ 1u] = this->RoundEye->translation;
        this->bMadeOther = true;
    }
    this->Face = (this->Face + 1) % FaceCount;
}

void Jafg::LReflectionProbe::RecordFace(LRenderInfo const& Info, LRecordInfo const& Record, u32 const Face)
{
    LWorldEye const Eye{GetFaceEye(Face, *this->RoundEye)};
    /* How far it sees, for the distance map. Every mesh with the same material, which only needs the bindless sets. */
    this->FaceTarget.RenderSceneDepth(Info, [&](LRenderInfo const& FaceInfo)
    {
        std::optional<TArray<AActor*>> const Filter;
        Record.World.Draw(FaceInfo, {
            .Eye = Eye,
            .Instance = &*this->DepthInstance,
            .Filter = Filter,
            .DrawList = Record.DrawList,
            .bUpdateWorldDataSet = false,
            .bOverlays = false,
            .Viewer = Record.Viewer,
            });
    });
    this->FaceTarget.Render(Info, [&](LRenderInfo const& FaceInfo)
    {
        algo::transparent_unordered_string_map<vk::DescriptorSet> SharedSets;
        SharedSets.emplace(UBO::WorldData::name(), *this->WorldSets[FaceInfo.Frame]);
        SharedSets.emplace(SSBO::BindlessPbrLight::name(), Record.LightSet);
        algo::transparent_unordered_string_map<rhi::mapped_device_buffer*> SharedBuffers;
        SharedBuffers.emplace(UBO::WorldData::name(), &this->WorldBuffers[FaceInfo.Frame]);
        std::optional<TArray<AActor*>> const Filter;
        Record.World.Draw(FaceInfo, {
            .Eye = Eye,
            .SharedSets = std::move(SharedSets),
            .SharedBuffers = std::move(SharedBuffers),
            .Filter = Filter,
            .DrawList = Record.DrawList,
            .Preferences = Record.Preferences,
            .bOverlays = false,
            .Viewer = Record.Viewer,
            });
    });

    /* Into their tiles of the atlases. The render target leaves the resolved image as it was drawn to, the depth readable. */
    auto const CopyToTile{[&](vk::Image const Source, vk::ImageLayout const SourceLayout, vk::PipelineStageFlags2 const SourceStage
        , vk::AccessFlags2 const SourceAccess, vk::Image const Atlas)
    {
        ::Barrier(Info, Source, ::MipRange(0, 1), SourceStage, SourceAccess, SourceLayout
            , vk::PipelineStageFlagBits2::eTransfer, vk::AccessFlagBits2::eTransferRead, vk::ImageLayout::eTransferSrcOptimal);
        /* The other tiles are kept. */
        ::Barrier(Info, Atlas, ::MipRange(0, 1)
            , vk::PipelineStageFlagBits2::eFragmentShader, {}
            , this->bAtlasWritten ? vk::ImageLayout::eShaderReadOnlyOptimal : vk::ImageLayout::eUndefined
            , vk::PipelineStageFlagBits2::eTransfer, vk::AccessFlagBits2::eTransferWrite, vk::ImageLayout::eTransferDstOptimal);
        Info.CommandBuffer.copyImage(Source, vk::ImageLayout::eTransferSrcOptimal, Atlas, vk::ImageLayout::eTransferDstOptimal
            , vk::ImageCopy{
                .srcSubresource = ::MipLayers(0),
                .srcOffset = {},
                .dstSubresource = ::MipLayers(0),
                .dstOffset = {static_cast<i32>(Face % AtlasColumns * this->FaceExtent), static_cast<i32>(Face / AtlasColumns * this->FaceExtent), 0},
                .extent = vk::Extent3D{this->FaceExtent, this->FaceExtent, 1},
                });
        ::Barrier(Info, Atlas, ::MipRange(0, 1)
            , vk::PipelineStageFlagBits2::eTransfer, vk::AccessFlagBits2::eTransferWrite, vk::ImageLayout::eTransferDstOptimal
            , vk::PipelineStageFlagBits2::eFragmentShader, vk::AccessFlagBits2::eShaderRead, vk::ImageLayout::eShaderReadOnlyOptimal);
    }};
    CopyToTile(*this->FaceTarget.GetResolved().Image, vk::ImageLayout::eColorAttachmentOptimal
        , vk::PipelineStageFlagBits2::eColorAttachmentOutput | vk::PipelineStageFlagBits2::eTransfer
        , vk::AccessFlagBits2::eColorAttachmentWrite | vk::AccessFlagBits2::eTransferWrite, *this->Atlas.Image);
    CopyToTile(*this->FaceTarget.GetSceneDepthImage(), vk::ImageLayout::eShaderReadOnlyOptimal
        , vk::PipelineStageFlagBits2::eColorAttachmentOutput, vk::AccessFlagBits2::eColorAttachmentWrite, *this->DepthAtlas.Image);
    this->bAtlasWritten = true;
}

void Jafg::LReflectionProbe::RecordMaps(LRenderInfo const& Info, LRecordInfo const& /* Record */, u32 const Set)
{
    STAT_ZONE("LReflectionProbe::RecordMaps")
    check(Set < 2)
    vk::Image const Map{*this->Map.Image};

    /* 1. The faces into the octahedral map, each where it sees. */
    ::Barrier(Info, Map, ::MipRange(0, this->Map.Mips)
        , vk::PipelineStageFlagBits2::eFragmentShader, {}, vk::ImageLayout::eUndefined
        , vk::PipelineStageFlagBits2::eColorAttachmentOutput, vk::AccessFlagBits2::eColorAttachmentWrite, vk::ImageLayout::eColorAttachmentOptimal);
    ::RenderInto(Info, *this->Map.MipViews[0], this->Map.Extent, [&]
    {
        for (u32 Face{0}; Face < FaceCount; ++Face)
        {
            ::DrawFullscreen(Info, *this->OctahedralInstance, PC::ReflectionProbeOctahedral{
                .FaceViewProj = GetFaceViewProj(Face, *this->RoundEye),
                .TileMin = LVec2F{static_cast<f32>(Face % AtlasColumns) / AtlasColumns, static_cast<f32>(Face / AtlasColumns) / AtlasRows},
                .TileSize = LVec2F{1.0f / AtlasColumns, 1.0f / AtlasRows},
                .TargetExtent = LVec2F{static_cast<f32>(this->MapExtent)},
                .FaceBorder = 0.5f / static_cast<f32>(this->FaceExtent),
                ._pad0 = 0.0f,
                });
        }
    });

    /* 2. Its mips, which the filters sample far from the direction of a texel. */
    ::Barrier(Info, Map, ::MipRange(0, 1)
        , vk::PipelineStageFlagBits2::eColorAttachmentOutput, vk::AccessFlagBits2::eColorAttachmentWrite, vk::ImageLayout::eColorAttachmentOptimal
        , vk::PipelineStageFlagBits2::eTransfer, vk::AccessFlagBits2::eTransferRead, vk::ImageLayout::eTransferSrcOptimal);
    ::Barrier(Info, Map, ::MipRange(1, this->Map.Mips - 1)
        , vk::PipelineStageFlagBits2::eColorAttachmentOutput, {}, vk::ImageLayout::eColorAttachmentOptimal
        , vk::PipelineStageFlagBits2::eTransfer, vk::AccessFlagBits2::eTransferWrite, vk::ImageLayout::eTransferDstOptimal);
    for (u32 Mip{1}; Mip < this->Map.Mips; ++Mip)
    {
        i32 const Src{static_cast<i32>(this->MapExtent >> (Mip - 1))};
        i32 const Dst{static_cast<i32>(this->MapExtent >> Mip)};
        Info.CommandBuffer.blitImage(Map, vk::ImageLayout::eTransferSrcOptimal, Map, vk::ImageLayout::eTransferDstOptimal
            , vk::ImageBlit{
                .srcSubresource = ::MipLayers(Mip - 1),
                .srcOffsets = std::array{vk::Offset3D{0, 0, 0}, vk::Offset3D{Src, Src, 1}},
                .dstSubresource = ::MipLayers(Mip),
                .dstOffsets = std::array{vk::Offset3D{0, 0, 0}, vk::Offset3D{Dst, Dst, 1}},
                }, vk::Filter::eLinear);
        ::Barrier(Info, Map, ::MipRange(Mip, 1)
            , vk::PipelineStageFlagBits2::eTransfer, vk::AccessFlagBits2::eTransferWrite, vk::ImageLayout::eTransferDstOptimal
            , vk::PipelineStageFlagBits2::eTransfer, vk::AccessFlagBits2::eTransferRead, vk::ImageLayout::eTransferSrcOptimal);
    }
    ::Barrier(Info, Map, ::MipRange(0, this->Map.Mips)
        , vk::PipelineStageFlagBits2::eTransfer, vk::AccessFlagBits2::eTransferWrite, vk::ImageLayout::eTransferSrcOptimal
        , vk::PipelineStageFlagBits2::eFragmentShader, vk::AccessFlagBits2::eShaderRead, vk::ImageLayout::eShaderReadOnlyOptimal);

    /* 3. The specular map, a mip per roughness, and 4. the irradiance map. Frames before sampled the other set. */
    auto const Filter{[&](LImage const& Target, f32 const Roughness, u32 const Samples)
    {
        ::Barrier(Info, *Target.Image, ::MipRange(0, Target.Mips)
            , vk::PipelineStageFlagBits2::eFragmentShader, {}, vk::ImageLayout::eUndefined
            , vk::PipelineStageFlagBits2::eColorAttachmentOutput, vk::AccessFlagBits2::eColorAttachmentWrite, vk::ImageLayout::eColorAttachmentOptimal);
        for (u32 Mip{0}; Mip < Target.Mips; ++Mip)
        {
            vk::Extent2D const Extent{std::max(Target.Extent.width >> Mip, 1u), std::max(Target.Extent.height >> Mip, 1u)};
            f32 const MipRoughness{Roughness >= 0.0f && Target.Mips > 1 ? static_cast<f32>(Mip) / static_cast<f32>(Target.Mips - 1) : Roughness};
            ::RenderInto(Info, *Target.MipViews[Mip], Extent, [&]
            {
                ::DrawFullscreen(Info, *this->FilterInstance, PC::ReflectionProbeFilter{
                    .TargetExtent = LVec2F{static_cast<f32>(Extent.width), static_cast<f32>(Extent.height)},
                    .Roughness = MipRoughness,
                    .SampleCount = Samples,
                    });
            });
        }
        ::Barrier(Info, *Target.Image, ::MipRange(0, Target.Mips)
            , vk::PipelineStageFlagBits2::eColorAttachmentOutput, vk::AccessFlagBits2::eColorAttachmentWrite, vk::ImageLayout::eColorAttachmentOptimal
            , vk::PipelineStageFlagBits2::eFragmentShader, vk::AccessFlagBits2::eShaderRead, vk::ImageLayout::eShaderReadOnlyOptimal);
    }};
    Filter(this->Specular[Set], 0.0f, SpecularSamples);
    Filter(this->Irradiance[Set], -1.0f, IrradianceSamples);

    /* 5. How far the probe sees, from the depths of the faces. */
    LImage const& Distance{this->Distance[Set]};
    ::Barrier(Info, *Distance.Image, ::MipRange(0, 1)
        , vk::PipelineStageFlagBits2::eFragmentShader, {}, vk::ImageLayout::eUndefined
        , vk::PipelineStageFlagBits2::eColorAttachmentOutput, vk::AccessFlagBits2::eColorAttachmentWrite, vk::ImageLayout::eColorAttachmentOptimal);
    ::RenderInto(Info, *Distance.MipViews[0], Distance.Extent, [&]
    {
        for (u32 Face{0}; Face < FaceCount; ++Face)
        {
            ::DrawFullscreen(Info, *this->DistanceInstance, PC::ReflectionProbeOctahedral{
                .FaceViewProj = GetFaceViewProj(Face, *this->RoundEye),
                .TileMin = LVec2F{static_cast<f32>(Face % AtlasColumns) / AtlasColumns, static_cast<f32>(Face / AtlasColumns) / AtlasRows},
                .TileSize = LVec2F{1.0f / AtlasColumns, 1.0f / AtlasRows},
                .TargetExtent = LVec2F{static_cast<f32>(this->MapExtent)},
                .FaceBorder = 0.5f / static_cast<f32>(this->FaceExtent),
                ._pad0 = 0.0f,
                });
        }
    });
    ::Barrier(Info, *Distance.Image, ::MipRange(0, 1)
        , vk::PipelineStageFlagBits2::eColorAttachmentOutput, vk::AccessFlagBits2::eColorAttachmentWrite, vk::ImageLayout::eColorAttachmentOptimal
        , vk::PipelineStageFlagBits2::eFragmentShader, vk::AccessFlagBits2::eShaderRead, vk::ImageLayout::eShaderReadOnlyOptimal);
}
