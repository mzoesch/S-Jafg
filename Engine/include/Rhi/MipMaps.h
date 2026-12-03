// Copyright mzoesch. All rights reserved.

#pragma once

#include "Minimal.afx"

namespace Jafg
{

//# The size of the mips of a R8G8B8A8 texture in bytes, tightly packed.
NODISCARD ENGINE_API std::size_t GetMipChainSize(u32 Width, u32 Height, u32 MipLevels) noexcept;

//#
//# Builds the mips of a R8G8B8A8 texture with linear color channels whose alpha is a coverage that is masked (discarded
//# below #Cutoff), e.g., hair cards. Averaging all texels alike, as the device does, breaks such textures twice:
//#
//# - The color behind the surface (often black) leaks into the surface. Here, texels weigh as much as they are covered,
//#   and texels without any coverage take the color of the covered ones around them, in every mip (also the first one),
//#   so that filtering between texels does not pick it up either.
//# - Thin parts fall below the cutoff and vanish in the distance. Here, the alpha of every mip is scaled so that as many
//#   texels pass the cutoff as in the first one. [Castano 2010, "Computing Alpha Mipmaps"]
//#
//# @param Mip0 Width * Height texels.
//# @param Cutoff In (0,1].
//# @return All mips, the largest first, tightly packed. @see #GetMipChainSize
//#
//# Compiled with optimizations in every configuration (see Engine/CMakeLists.txt).
//#
NODISCARD ENGINE_API TArray<std::byte> BuildMaskedMipChain(std::span<std::byte const> Mip0, u32 Width, u32 Height, u32 MipLevels, f32 Cutoff);

} /* ~Namespace Jafg */
