// Copyright mzoesch. All rights reserved.

#pragma once

#include "Rhi/MipMaps.h"

TRIVIAL_TEST_CASE("rhi", MaskedMipChain)
{
    using namespace Jafg;

    /* Two texels wide stripes of one color in front of black, a quarter of the texture. */
    constexpr u32 Size{64};
    constexpr u32 MipLevels{7};
    TArray<std::byte> Mip0(Size * Size * 4);
    for (u32 Idx{0}; Idx < Size * Size; ++Idx)
    {
        if (Idx % Size % 8 < 2)
        {
            Mip0[Idx * 4 + 0] = std::byte{200};
            Mip0[Idx * 4 + 1] = std::byte{100};
            Mip0[Idx * 4 + 2] = std::byte{50};
            Mip0[Idx * 4 + 3] = std::byte{255};
        }
    }

    TArray<std::byte> const Mips{BuildMaskedMipChain(Mip0, Size, Size, MipLevels, 0.5f)};
    TEST_EQUAL(GetMipChainSize(Size, Size, MipLevels), (64uz * 64 + 32 * 32 + 16 * 16 + 8 * 8 + 4 * 4 + 2 * 2 + 1) * 4)
    TEST_EQUAL(Mips.size(), GetMipChainSize(Size, Size, MipLevels))

    /* The color is everywhere, also behind the stripes. */
    for (auto Idx{0uz}; Idx < Mips.size(); Idx += 4)
    {
        TEST_TRUE(Mips[Idx] == std::byte{200} && Mips[Idx + 1] == std::byte{100} && Mips[Idx + 2] == std::byte{50})
    }
    /* The first mip keeps its alpha. The others cover as much, as long as a stripe is at least a texel wide. */
    std::size_t Offset{0};
    for (u32 Level{0}, Extent{Size}; Level < 2; ++Level, Extent /= 2)
    {
        std::size_t Passing{0};
        for (u32 Idx{0}; Idx < Extent * Extent; ++Idx)
        {
            Passing += std::to_integer<u32>(Mips[Offset + Idx * 4 + 3]) >= 128 ? 1 : 0;
        }
        TEST_EQUAL(Passing, static_cast<std::size_t>(Extent) * Extent / 4)
        Offset += static_cast<std::size_t>(Extent) * Extent * 4;
    }
}

TRIVIAL_TEST_CASE("rhi", MaskedMipChainKeepsThinParts)
{
    using namespace Jafg;

    /* Single texels, one in sixteen: Plain averages would be a quarter covered, below the cutoff. */
    constexpr u32 Size{64};
    TArray<std::byte> Mip0(Size * Size * 4);
    for (u32 Y{0}; Y < Size; Y += 4)
    {
        for (u32 X{0}; X < Size; X += 4)
        {
            Mip0[(Y * Size + X) * 4 + 3] = std::byte{255};
        }
    }
    TArray<std::byte> const Mips{BuildMaskedMipChain(Mip0, Size, Size, 2, 0.5f)};
    std::size_t Passing{0};
    for (auto Idx{static_cast<std::size_t>(Size) * Size * 4}; Idx < Mips.size(); Idx += 4)
    {
        Passing += std::to_integer<u32>(Mips[Idx + 3]) >= 128 ? 1 : 0;
    }
    TEST_TRUE(Passing > 0)
}
