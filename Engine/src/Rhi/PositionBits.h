// Copyright mzoesch. All rights reserved.

#pragma once

#include "Rhi/StaticMesh.h"

namespace Jafg::Detail
{

//# The bits of a position. Used to find the vertices at the same position exactly and cheaply.
struct LPositionBits final
{
    u32 X;
    u32 Y;
    u32 Z;

    FORCEINLINE bool operator==(LPositionBits const&) const noexcept = default;
};

//# Bitwise, so that it is exact and cheap. But -0 and +0 are the same position.
FORCEINLINE u32 ToBits(f32 const Value) noexcept
{
    return Value == 0.0f ? 0u : std::bit_cast<u32>(Value);
}

FORCEINLINE LPositionBits ToBits(LVec3F const& Position) noexcept
{
    return {ToBits(Position.x), ToBits(Position.y), ToBits(Position.z)};
}

//# For open addressing (the low bits pick the slot).
FORCEINLINE u64 Hash(LPositionBits const& Bits) noexcept
{
    u64 H{  (static_cast<u64>(Bits.X) * 0x9E3779B97F4A7C15ull)
          ^ (static_cast<u64>(Bits.Y) * 0xC2B2AE3D27D4EB4Full)
          ^ (static_cast<u64>(Bits.Z) * 0x165667B19E3779F9ull)
          };
    H ^= H >> 29;
    return H;
}

} /* ~Namespace Jafg::Detail */
