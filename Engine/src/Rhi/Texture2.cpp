// Copyright mzoesch. All rights reserved.

#include "Rhi/Texture2.h"
#include "Engine/Engine.h"
#include "Framework/TextureSubsystem.h"
#include "Rhi/MipMaps.h"

#define STB_IMAGE_IMPLEMENTATION
// #define STBI_NO_JPEG
// #define STBI_NO_PNG
#define STBI_NO_BMP
#define STBI_NO_PSD
#define STBI_NO_TGA
#define STBI_NO_GIF
#define STBI_NO_HDR
#define STBI_NO_PIC
#define STBI_NO_PNM
//        STBI_ONLY_JPEG
//        STBI_ONLY_PNG
//        STBI_ONLY_BMP
//        STBI_ONLY_PSD
//        STBI_ONLY_TGA
//        STBI_ONLY_GIF
//        STBI_ONLY_HDR
//        STBI_ONLY_PIC
//        STBI_ONLY_PNM   (.ppm and .pgm)
#include "Definitions/PushNoWarnings.h"
    #include <stb_image.h>
    #define STB_IMAGE_WRITE_IMPLEMENTATION
    #include <stb_image_write.h>
#include "Definitions/PopDiagnostics.h"

Jafg::LTexture2 Jafg::LTexture2::FromMemory(
      algo::byte_bulk&& Data
    , vk::Format SrcFormat
    , rhi::extent2 Extent
    , HostInfo HostCreateInfo
    , DeviceInfo DeviceCreateInfo
    , ETexture2State State /* = ETexture2StateBits::Host */
    )
{
    LTexture2 Tex;
    check(!Tex.IsOnHost() && !Tex.IsOnDevice())
    Tex.HostCreateInfo = HostCreateInfo;
    Tex.DeviceCreateInfo = DeviceCreateInfo;

    Tex.Meta.Format = Tex.HostCreateInfo.Format;
    Tex.Meta.Extent = Extent;

    if (SrcFormat == Tex.HostCreateInfo.Format)
    {
        Tex.MipMap0 = std::move(Data);
    }
    else if (SrcFormat == vk::Format::eR8G8B8Unorm && Tex.HostCreateInfo.Format == vk::Format::eR8G8B8A8Srgb)
    {
        Tex.MipMap0.allocate(rhi::vk_bytes_per_pixel(Tex.HostCreateInfo.Format) * Tex.GetWidth() * Tex.GetHeight());
        for (u32 i{0}; i < Tex.GetWidth() * Tex.GetHeight(); ++i)
        {
            Tex.MipMap0[i * 4 + 0] = Data[i * 3 + 0];
            Tex.MipMap0[i * 4 + 1] = Data[i * 3 + 1];
            Tex.MipMap0[i * 4 + 2] = Data[i * 3 + 2];
            Tex.MipMap0[i * 4 + 3] = std::byte{std::numeric_limits<std::underlying_type_t<std::byte>>::max()};
        }
    }
    else if (SrcFormat == vk::Format::eR8G8B8Unorm && Tex.HostCreateInfo.Format == vk::Format::eR8G8B8A8Unorm)
    {
        Tex.MipMap0.allocate(rhi::vk_bytes_per_pixel(Tex.HostCreateInfo.Format) * Tex.GetWidth() * Tex.GetHeight());
        for (u32 i{0}; i < Tex.GetWidth() * Tex.GetHeight(); ++i)
        {
            Tex.MipMap0[i * 4 + 0] = Data[i * 3 + 0];
            Tex.MipMap0[i * 4 + 1] = Data[i * 3 + 1];
            Tex.MipMap0[i * 4 + 2] = Data[i * 3 + 2];
            Tex.MipMap0[i * 4 + 3] = std::byte{std::numeric_limits<std::underlying_type_t<std::byte>>::max()};
        }
    }
    else
    {
        LOG_FATAL(LogTextureSubsystem, "Unsupported format conversion from [{}] to [{}] when loading texture from memory."
            , vk::to_string(SrcFormat), vk::to_string(Tex.HostCreateInfo.Format)
            )
    }
    check(Tex.MipMap0.allocated())

    return Tex;
}

Jafg::LTexture2Ref Jafg::LTexture2::FromFile(LPluginInfo Namespace, LStringView Path
    , HostInfo HostCreateInfo
    , DeviceInfo DeviceCreateInfo
    , ETexture2State State /* = = ETexture2StateBits::Device */
    )
{
    check(Detail::GMutableEngine)
    return Detail::GMutableEngine->GetLocalEgo().GetFrontend().GetSubsystemChecked<JTextureSubsystem>()
        ->FromFile(Namespace, Path, HostCreateInfo, DeviceCreateInfo, State);
}

Jafg::LTexture2Ref Jafg::LTexture2::FromTextureView(LPluginInfo Namespace, LStringView Name, ETexture2State State)
{
    check(Detail::GMutableEngine)
    return Detail::GMutableEngine->GetLocalEgo().GetFrontend().GetSubsystemChecked<JTextureSubsystem>()
        ->FromTextureView(Namespace, Name, State);
}

void Jafg::LTexture2::BringToState(ETexture2State State)
{
    bool bWasOnHost{this->IsOnHost()};
    if (State & ETexture2StateBits::Host || ((State & ETexture2StateBits::Device) && !this->IsOnDevice()))
    {
        if (!this->IsOnHost())
        {
            if (auto Result{this->LoadToHost()}; Result != EResult::Success)
            {
                LOG_FATAL(LogRhi, "[{}]: Failed to load texture to host: [{}].", this->Path, LTexture2::ResultToString(Result))
            }
        }
    }
    if (State & ETexture2StateBits::Device)
    {
        if (!this->IsOnDevice())
        {
            this->LoadToDevice();
            if (!(State & ETexture2StateBits::Host) && !bWasOnHost)
            {
                this->FreeFromHost();
            }
        }
    }
}

Jafg::LTexture2::EResult Jafg::LTexture2::LoadToHost()
{
    STAT_CUSTOM_ZONE_FMT("LoadToHost::{}", this->Path)

    check(this->Path.empty() == false)
    LOG_VERBOSE(LogRhi, "Loading texture2 from path [{}].", this->Path)

    if (is_regular_file(this->Path) == false)
    {
        return EResult::FileNotFound;
    }

    if (this->IsOnHost())
    {
        LOG_VERBOSE(LogRhi, "Texture2 [{}] already loaded to host memory. Freeing previous host memory and reloading.", this->Path)
        this->FreeFromHost();
    }
    check(!this->Handle.get_allocation())

    this->Meta.Format = this->HostCreateInfo.Format;

    auto Bin{finder::read_binary_file(this->Path)};
    LVec2i32 StbiExtent;
    i32 NrChannels;
    /* Per thread. Textures may be decoded concurrently (see JTextureSubsystem::FromFiles). */
    ::stbi_set_flip_vertically_on_load_thread(false);
    u8* Data{::stbi_load_from_memory(
          reinterpret_cast<stbi_uc const*>(Bin.data()), static_cast<int>(Bin.size())
        , &StbiExtent.x, &StbiExtent.y, &NrChannels
        , static_cast<i32>(rhi::vk_channels_per_pixel(this->Meta.Format))
        )};
    /* The failure reason is never reset, so it may be stale from an earlier failure on this thread. */
    if (Data == nullptr)
    {
        LOG_FATAL(LogRhi, "Failed to load texture2 [{}] from disk. Reason: [{}].", this->Path, stbi_failure_reason())
    }
    check(Data && StbiExtent.x > 0 && StbiExtent.y > 0)

    if constexpr (LogRhi.CompilesFor<ELogVerbosity::Verbose>)
    if (NrChannels != static_cast<i32>(rhi::vk_channels_per_pixel(this->Meta.Format)))
    {
        LOG_TRACE(LogRhi,
            "Potential misuse: Texture2 [{}] was loaded from disk with [{}] channels to memory with [{}] channels.",
            this->Path, NrChannels, rhi::vk_channels_per_pixel(this->Meta.Format)
            )
    }

    this->Meta.Extent = rhi::extent2{static_cast<rhi::extent2::domain_type>(StbiExtent.x), static_cast<rhi::extent2::domain_type>(StbiExtent.y)};
    this->MipMap0.serialize(reinterpret_cast<algo::byte_bulk::value_type*>(Data), static_cast<std::size_t>(StbiExtent.x * StbiExtent.y) * this->GetBytesPerPixel());

    ::stbi_image_free(Data);

    return EResult::Success;
}

void Jafg::LTexture2::LoadToDevice()
{
    STAT_CUSTOM_ZONE_FMT("LoadToDevice::{}", this->Path)

    check(this->IsOnHost())
    LOG_TRACE(LogRhi, "Loading texture2 [{}] to device.", this->Path)
    auto& Frontend{GEngine->GetLocalEgo().GetFrontend()};

    if (this->IsOnDevice())
    {
        LOG_TRACE(LogRhi, "Texture2 [{}] already loaded to device memory. Freeing previous device memory and reloading.", this->Path)
        this->FreeFromDevice();
    }

    if (this->DeviceCreateInfo.DesiredMipLevels.has_value())
    {
        this->Meta.MipLevels = this->DeviceCreateInfo.DesiredMipLevels.value();
    }
    else if (this->Meta.MipLevels == std::numeric_limits<decltype(this->Meta.MipLevels)>::max())
    {
        this->Meta.MipLevels = static_cast<u32>(std::floor(std::log2(std::max(this->GetWidth(), this->GetHeight())))) + 1;
    }

    this->Meta.Samples = Frontend.Vk_GetMsaaSampleCount();
    if (this->DeviceCreateInfo.Samples.has_value())
    {
        if (auto PreferredSampleCount{rhi::vk_get_max_msaa_sample(this->DeviceCreateInfo.Samples.value())};
            PreferredSampleCount > Frontend.Vk_GetMsaaSampleCount())
        {
            LOG_WARNING(LogRhi
                , "Requested MSAA samples [{}] for texture2 [{}] exceeds device capabilities. Clamping to maximum supported samples [{}]."
                , vk::to_string(*this->DeviceCreateInfo.Samples)
                , this->Path, vk::to_string(Frontend.Vk_GetMsaaSampleCount())
                )
            this->Meta.Samples = Frontend.Vk_GetMsaaSampleCount();
        }
        else
        {
            this->Meta.Samples = PreferredSampleCount;
        }
    }

    checkCode
    (
        if (this->Meta.MipLevels > 1)
        {
            if (this->Meta.Samples != vk::SampleCountFlagBits::e1)
            {
                LOG_FATAL(LogRhi,
                    "[{}]: Texture2 has [{}] mipmaps and uses MSAA samples [{}] which is not VK_SAMPLE_COUNT_1_BIT.",
                    this->Path, this->Meta.MipLevels, vk::to_string(this->Meta.Samples)
                    )
            }
        }
    )

    TArray<std::byte> Mips;
    if (this->DeviceCreateInfo.MaskCutoff && this->GetMipLevels() > 1)
    {
        check(this->GetFormat() == vk::Format::eR8G8B8A8Unorm)
        Mips = BuildMaskedMipChain(
              std::span{this->MipMap0.data(), static_cast<std::size_t>(this->GetWidth()) * this->GetHeight() * this->GetBytesPerPixel()}
            , this->GetWidth(), this->GetHeight(), this->GetMipLevels(), *this->DeviceCreateInfo.MaskCutoff
            );
    }

    this->Handle = Frontend.Vk_StageLinearImage({
        .Data = Mips.empty() ? this->MipMap0.data() : Mips.data(),
        .Info = {
            .flags = {},
            .imageType = vk::ImageType::e2D,
            .format = this->GetFormat(),
            .extent = vk::Extent3D{this->GetWidth(), this->GetHeight(), 1},
            .mipLevels = this->GetMipLevels(),
            .arrayLayers = 1,
            .samples = this->GetSamplesPerTexel(),
            .tiling = vk::ImageTiling::eOptimal,
            .usage = vk::ImageUsageFlagBits::eTransferSrc | vk::ImageUsageFlagBits::eTransferDst | vk::ImageUsageFlagBits::eSampled,
            .sharingMode = vk::SharingMode::eExclusive,
            .initialLayout = vk::ImageLayout::eUndefined,
            },
        .bAllMips = !Mips.empty(),
        });

    this->View = rhi::vk_build(Frontend.Vk_GetDevice(), vk::ImageViewCreateInfo{
        .image = *this->Handle,
        .viewType = vk::ImageViewType::e2D,
        .format = this->GetFormat(),
        .subresourceRange = {
            .aspectMask = vk::ImageAspectFlagBits::eColor,
            .baseMipLevel = 0, // TODO: This should probably be an user option.
            .levelCount = this->GetMipLevels(),
            .baseArrayLayer = 0,
            .layerCount = 1,
            },
        });
}
