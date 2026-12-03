// Copyright mzoesch. All rights reserved.

//#
//# Runs over every texel of a texture when it is loaded (millions), so it is compiled with optimizations in every
//# configuration (see Engine/CMakeLists.txt).
//#

#include "Rhi/MipMaps.h"

namespace
{

constexpr std::size_t Channels{ 4 };
//# The alpha of a mip is scaled by at most this much. More would only blow up noise.
constexpr f32 MaxAlphaScale{ 4.0f };

struct LMip final
{
    u8* Texels;
    u32 Width;
    u32 Height;

    NODISCARD FORCEINLINE u8* At(u32 const X, u32 const Y) const noexcept
    {
        return this->Texels + (static_cast<std::size_t>(Y) * this->Width + X) * Channels;
    }
    NODISCARD FORCEINLINE std::size_t GetTexelCount() const noexcept { return static_cast<std::size_t>(this->Width) * this->Height; }
};

//# Each texel of #Dst from the (up to) four below it in #Src: Their colors weighted by their alpha, and their average alpha.
void Downsample(LMip const& Src, LMip const& Dst) noexcept
{
    for (u32 Y{0}; Y < Dst.Height; ++Y)
    {
        u32 const Y0{std::min(Y * 2, Src.Height - 1)};
        u32 const Y1{std::min(Y * 2 + 1, Src.Height - 1)};
        for (u32 X{0}; X < Dst.Width; ++X)
        {
            u32 const X0{std::min(X * 2, Src.Width - 1)};
            u32 const X1{std::min(X * 2 + 1, Src.Width - 1)};
            u8 const* const Quad[]{Src.At(X0, Y0), Src.At(X1, Y0), Src.At(X0, Y1), Src.At(X1, Y1)};
            u32 Color[3]{};
            u32 Alpha{0};
            for (u8 const* const Texel: Quad)
            {
                for (auto C{0}; C < 3; ++C)
                {
                    Color[C] += static_cast<u32>(Texel[C]) * Texel[3];
                }
                Alpha += Texel[3];
            }
            u8* const Out{Dst.At(X, Y)};
            for (auto C{0}; C < 3; ++C)
            {
                Out[C] = Alpha > 0 ? static_cast<u8>((Color[C] + Alpha / 2) / Alpha) : u8{0};
            }
            /* Rounded up: A texel above covered ones has their color, so it counts as covered too. */
            Out[3] = static_cast<u8>((Alpha + 3) / 4);
        }
    }
}

//# Texels without any alpha take the color of the one above them in #Parent.
void FillUncovered(LMip const& Mip, LMip const& Parent) noexcept
{
    for (u32 Y{0}; Y < Mip.Height; ++Y)
    {
        u32 const ParentY{std::min(Y / 2, Parent.Height - 1)};
        for (u32 X{0}; X < Mip.Width; ++X)
        {
            u8* const Texel{Mip.At(X, Y)};
            if (Texel[3] == 0)
            {
                std::memcpy(Texel, Parent.At(std::min(X / 2, Parent.Width - 1), ParentY), 3);
            }
        }
    }
}

NODISCARD std::array<std::size_t, 256> CountAlpha(LMip const& Mip) noexcept
{
    std::array<std::size_t, 256> Counts{};
    u8 const* Texel{Mip.Texels};
    for (auto Idx{0uz}; Idx < Mip.GetTexelCount(); ++Idx, Texel += Channels)
    {
        ++Counts[Texel[3]];
    }
    return Counts;
}

//# Scales the alpha so that the share #Coverage of the texels passes the cutoff.
void PreserveCoverage(LMip const& Mip, f64 const Coverage, f32 const Cutoff) noexcept
{
    std::array<std::size_t, 256> const Counts{::CountAlpha(Mip)};
    f64 const Wanted{Coverage * static_cast<f64>(Mip.GetTexelCount())};
    /*
     * The alpha that would have to be the cutoff. Of the two values around it, the one that gets closer, but never so
     * that nothing passes: Parts that are too wide look better than parts that are gone.
     */
    std::size_t Passing{0};
    u32 Threshold{255};
    for (u32 Alpha{255}; Alpha > 0; --Alpha)
    {
        std::size_t const Next{Passing + Counts[Alpha]};
        if (Passing > 0 && static_cast<f64>(Next) > Wanted && static_cast<f64>(Next) - Wanted > Wanted - static_cast<f64>(Passing))
        {
            break;
        }
        Passing = Next;
        Threshold = Alpha;
    }
    if (Passing == 0)
    {
        /* Nothing is covered at all. */
        return;
    }

    f32 const Scale{std::min(Cutoff * 255.0f / static_cast<f32>(Threshold), MaxAlphaScale)};
    std::array<u8, 256> Scaled;
    for (auto Alpha{0uz}; Alpha < Scaled.size(); ++Alpha)
    {
        /* Rounded up, so that the threshold itself passes. */
        Scaled[Alpha] = static_cast<u8>(std::min(std::ceil(static_cast<f32>(Alpha) * Scale - 1.0e-3f), 255.0f));
    }
    u8* Texel{Mip.Texels};
    for (auto Idx{0uz}; Idx < Mip.GetTexelCount(); ++Idx, Texel += Channels)
    {
        Texel[3] = Scaled[Texel[3]];
    }
}

} /* ~Namespace <Anonymous> */

std::size_t Jafg::GetMipChainSize(u32 Width, u32 Height, u32 const MipLevels) noexcept
{
    std::size_t Size{0};
    for (u32 Level{0}; Level < MipLevels; ++Level)
    {
        Size += static_cast<std::size_t>(Width) * Height * Channels;
        Width = std::max(Width / 2, 1u);
        Height = std::max(Height / 2, 1u);
    }
    return Size;
}

TArray<std::byte> Jafg::BuildMaskedMipChain(std::span<std::byte const> const Mip0, u32 const Width, u32 const Height, u32 const MipLevels, f32 const Cutoff)
{
    STAT_FUNCTION()
    check(Width > 0 && Height > 0 && MipLevels > 0)
    check(Mip0.size() == static_cast<std::size_t>(Width) * Height * Channels)
    check(Cutoff > 0.0f && Cutoff <= 1.0f)

    TArray<std::byte> Result(GetMipChainSize(Width, Height, MipLevels));
    std::memcpy(Result.data(), Mip0.data(), Mip0.size());

    TArray<LMip> Mips;
    u8* Texels{reinterpret_cast<u8*>(Result.data())};
    for (u32 Level{0}, W{Width}, H{Height}; Level < MipLevels; ++Level, W = std::max(W / 2, 1u), H = std::max(H / 2, 1u))
    {
        Mips.push_back(LMip{.Texels = Texels, .Width = W, .Height = H});
        Texels += Mips.back().GetTexelCount() * Channels;
        if (Level > 0)
        {
            ::Downsample(Mips[Level - 1], Mips[Level]);
        }
    }
    /* From the smallest to the largest, so that the colors spread as far as they have to. */
    for (auto Level{Mips.size() - 1}; Level > 0; --Level)
    {
        ::FillUncovered(Mips[Level - 1], Mips[Level]);
    }

    std::array<std::size_t, 256> const Counts{::CountAlpha(Mips.front())};
    std::size_t Passing{0};
    for (auto Alpha{0uz}; Alpha < Counts.size(); ++Alpha)
    {
        Passing += static_cast<f32>(Alpha) / 255.0f >= Cutoff ? Counts[Alpha] : 0;
    }
    f64 const Coverage{static_cast<f64>(Passing) / static_cast<f64>(Mips.front().GetTexelCount())};
    for (auto Level{1uz}; Level < Mips.size(); ++Level)
    {
        ::PreserveCoverage(Mips[Level], Coverage, Cutoff);
    }
    return Result;
}
