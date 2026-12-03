// Copyright mzoesch. All rights reserved.

//#
//# Runs over every vertex and triangle of a mesh when it is loaded (millions for large meshes), so it is compiled with
//# optimizations in every configuration (see Engine/CMakeLists.txt).
//#

#include "Rhi/StaticMesh.h"
#include "PositionBits.h"

namespace
{

//#
//# Vertices at the same position are one if their normals are at most about 11 degrees apart. UV seams and the seams
//# between primitives split vertices with the same normal, hard edges split them with very different ones.
//#
constexpr f32 MinWeldCosine{0.98f};
//# How often the curvature of a vertex is averaged with the one of its neighbors.
constexpr int SmoothingRounds{2};

//# Calls #Fn(First, I, J) for the three edges of every triangle. #First is where the vertices of the primitive start.
template<typename TFn>
FORCEINLINE void ForEachEdge(std::span<Jafg::LCurvaturePrimitive const> Primitives, TFn&& Fn)
{
    std::size_t First{0};
    for (auto const& Primitive: Primitives)
    {
        std::size_t const VertexCount{Primitive.Vertices.size()};
        std::size_t const IndexCount{Primitive.Indices.size() - Primitive.Indices.size() % 3};
        for (std::size_t Idx{0}; Idx < IndexCount; Idx += 3)
        {
            u32 const A{Primitive.Indices[Idx + 0]};
            u32 const B{Primitive.Indices[Idx + 1]};
            u32 const C{Primitive.Indices[Idx + 2]};
            if (A >= VertexCount || B >= VertexCount || C >= VertexCount)
            {
                continue;
            }
            Fn(First, A, B);
            Fn(First, B, C);
            Fn(First, C, A);
        }
        First += VertexCount;
    }
}

} /* ~Anonymous namespace */

void Jafg::ComputeVertexCurvature(std::span<LCurvaturePrimitive const> Primitives)
{
    STAT_FUNCTION()

    std::size_t Count{0};
    for (auto const& Primitive: Primitives)
    {
        Count += Primitive.Vertices.size();
    }
    if (Count == 0)
    {
        return;
    }
    check(Count < std::numeric_limits<u32>::max())

    //#
    //# Weld the vertices. Open addressing with linear probing over the positions. A slot holds the first welded vertex
    //# at a position plus one (zero is empty), the others at the same position are chained by #WeldedNext.
    //#
    std::size_t const Capacity{std::bit_ceil(std::max<std::size_t>(Count * 2, 16))};
    std::size_t const Mask{Capacity - 1};
    TArray<u32> Slots(Capacity, 0);
    TArray<Detail::LPositionBits> WeldedBits;
    //# Normalized. Zero if the vertex has no normal.
    TArray<LVec3F> WeldedNormals;
    TArray<LVec3F> WeldedPositions;
    //# The next welded vertex at the same position plus one (zero is none).
    TArray<u32> WeldedNext;
    //# Per vertex of all primitives.
    TArray<u32> Weld(Count);

    auto const AddWelded{[&](Detail::LPositionBits const& Bits, LVec3F const& Position, LVec3F const& Normal) -> u32
    {
        WeldedBits.push_back(Bits);
        WeldedPositions.push_back(Position);
        WeldedNormals.push_back(Normal);
        WeldedNext.push_back(0);
        return static_cast<u32>(WeldedBits.size() - 1);
    }};

    {
        std::size_t Global{0};
        for (auto const& Primitive: Primitives)
        {
            for (auto const& Vertex: Primitive.Vertices)
            {
                Detail::LPositionBits const Bits{Detail::ToBits(Vertex.Position)};
                f32 const NormalLength2{glm::dot(Vertex.Normal, Vertex.Normal)};
                LVec3F const Normal{NormalLength2 > 1.0e-12f ? Vertex.Normal / std::sqrt(NormalLength2) : LVec3F{0.0f}};

                u32 Welded{};
                for (std::size_t Slot{Detail::Hash(Bits) & Mask};; Slot = (Slot + 1) & Mask)
                {
                    if (Slots[Slot] == 0)
                    {
                        Welded = AddWelded(Bits, Vertex.Position, Normal);
                        Slots[Slot] = Welded + 1;
                        break;
                    }
                    u32 Candidate{Slots[Slot] - 1};
                    if (WeldedBits[Candidate] != Bits)
                    {
                        continue;
                    }
                    /* The same position. One of the vertices there with about the same normal, else a new one. */
                    for (;;)
                    {
                        if (glm::dot(WeldedNormals[Candidate], Normal) >= MinWeldCosine)
                        {
                            Welded = Candidate;
                            break;
                        }
                        if (WeldedNext[Candidate] == 0)
                        {
                            Welded = AddWelded(Bits, Vertex.Position, Normal);
                            WeldedNext[Candidate] = Welded + 1;
                            break;
                        }
                        Candidate = WeldedNext[Candidate] - 1;
                    }
                    break;
                }
                Weld[Global++] = Welded;
            }
        }
    }

    //# Of the welded vertices.
    std::size_t const WeldedCount{WeldedBits.size()};
    TArray<f32> Curvature(WeldedCount, 0.0f);

    /* The ratio of the bends and the squared lengths of the edges. Interior edges count twice for both. */
    {
        TArray<f32> Bend(WeldedCount, 0.0f);
        TArray<f32> Length2(WeldedCount, 0.0f);
        ::ForEachEdge(Primitives, [&](std::size_t const First, u32 const I, u32 const J)
        {
            u32 const WI{Weld[First + I]};
            u32 const WJ{Weld[First + J]};
            if (WI == WJ)
            {
                return;
            }
            LVec3F const& NI{WeldedNormals[WI]};
            LVec3F const& NJ{WeldedNormals[WJ]};
            /* Vertices without normals do not bend. */
            if (NI == LVec3F{0.0f} || NJ == LVec3F{0.0f})
            {
                return;
            }
            LVec3F const Edge{WeldedPositions[WJ] - WeldedPositions[WI]};
            f32 const EdgeLength2{glm::dot(Edge, Edge)};
            if (!(EdgeLength2 > 0.0f))
            {
                return;
            }
            f32 const EdgeBend{std::abs(glm::dot(NJ - NI, Edge))};
            Bend[WI] += EdgeBend;
            Bend[WJ] += EdgeBend;
            Length2[WI] += EdgeLength2;
            Length2[WJ] += EdgeLength2;
        });
        for (std::size_t Idx{0}; Idx < WeldedCount; ++Idx)
        {
            Curvature[Idx] = Length2[Idx] > 0.0f ? Bend[Idx] / Length2[Idx] : 0.0f;
        }
    }

    /* Half the own one, half the mean of the neighbors. Hard edges have no edges across them, so they stay sharp. */
    {
        TArray<f32> NeighborSum(WeldedCount);
        TArray<u32> NeighborCount(WeldedCount);
        for (int Round{0}; Round < SmoothingRounds; ++Round)
        {
            std::ranges::fill(NeighborSum, 0.0f);
            std::ranges::fill(NeighborCount, 0u);
            ::ForEachEdge(Primitives, [&](std::size_t const First, u32 const I, u32 const J)
            {
                u32 const WI{Weld[First + I]};
                u32 const WJ{Weld[First + J]};
                if (WI == WJ)
                {
                    return;
                }
                NeighborSum[WI] += Curvature[WJ];
                NeighborSum[WJ] += Curvature[WI];
                ++NeighborCount[WI];
                ++NeighborCount[WJ];
            });
            for (std::size_t Idx{0}; Idx < WeldedCount; ++Idx)
            {
                if (NeighborCount[Idx] > 0)
                {
                    Curvature[Idx] = 0.5f * Curvature[Idx] + 0.5f * NeighborSum[Idx] / static_cast<f32>(NeighborCount[Idx]);
                }
            }
        }
    }

    std::size_t Global{0};
    for (auto const& Primitive: Primitives)
    {
        for (auto& Vertex: Primitive.Vertices)
        {
            Vertex.Curvature = Curvature[Weld[Global++]];
        }
    }
}
