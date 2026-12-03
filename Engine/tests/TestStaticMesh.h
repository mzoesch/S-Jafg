// Copyright mzoesch. All rights reserved.

#pragma once

#include "Rhi/StaticMesh.h"

#if JAFG_WITH_EDITOR /* Trace geometry is only built in editor builds. */
TRIVIAL_TEST_CASE("mesh", TraceTriangles)
{
    using namespace Jafg;
    constexpr f32 Epsilon{1.0e-4f};
    constexpr f32 Miss{-100.0f};

    /* A unit quad in the xy plane at z = 0. Two triangles. Pulled from memory instead of a file. */
    LStaticMesh Mesh{LStaticMeshSource{.Path = "<test-quad>", .MeshIdx = 0}, "<test-quad>"};
    auto const Result{Mesh.LoadToHost(false, [](TArray<LStaticMesh::HostMesh>& Out) -> LStaticMesh::EResult
    {
        LStaticMesh::HostPrimitive Primitive;
        for (LVec3F const& Position: {LVec3F{0.0f, 0.0f, 0.0f}, LVec3F{1.0f, 0.0f, 0.0f}, LVec3F{1.0f, 1.0f, 0.0f}, LVec3F{0.0f, 1.0f, 0.0f}})
        {
            LStaticMesh::Vertex Vertex{};
            Vertex.Position = Position;
            Primitive.Vertices.push_back(Vertex);
        }
        Primitive.Indices = {0, 1, 2, 0, 2, 3};

        LStaticMesh::HostMesh HostMesh;
        HostMesh.Name = "Quad";
        HostMesh.Primitives.push_back(std::move(Primitive));
        Out.push_back(std::move(HostMesh));
        return LStaticMesh::EResult::Success;
    })};
    TEST_TRUE(Result == LStaticMesh::EResult::Success)
    TEST_TRUE(Mesh.HasTraceGeometry())

    /* Kept after the host memory is gone. */
    Mesh.FreeFromHost();
    TEST_TRUE(Mesh.HasTraceGeometry())

    /* Front face. */
    TEST_LESS(maths::abs(Mesh.TraceTriangles({0.5f, 0.5f, 1.0f}, {0.0f, 0.0f, -1.0f}, 10.0f).value_or(Miss) - 1.0f), Epsilon)
    /* Back face; the second triangle. */
    TEST_LESS(maths::abs(Mesh.TraceTriangles({0.25f, 0.75f, -2.0f}, {0.0f, 0.0f, 1.0f}, 10.0f).value_or(Miss) - 2.0f), Epsilon)
    /* The parameter is in multiples of the (not normalized) direction. */
    TEST_LESS(maths::abs(Mesh.TraceTriangles({0.5f, 0.5f, 1.0f}, {0.0f, 0.0f, -2.0f}, 10.0f).value_or(Miss) - 0.5f), Epsilon)
    /* Beside the quad. */
    TEST_FALSE(Mesh.TraceTriangles({2.0f, 2.0f, 1.0f}, {0.0f, 0.0f, -1.0f}, 10.0f).has_value())
    /* Pointing away. */
    TEST_FALSE(Mesh.TraceTriangles({0.5f, 0.5f, 1.0f}, {0.0f, 0.0f, 1.0f}, 10.0f).has_value())
    /* Too short. */
    TEST_FALSE(Mesh.TraceTriangles({0.5f, 0.5f, 1.0f}, {0.0f, 0.0f, -1.0f}, 0.5f).has_value())
    /* Parallel to the quad. */
    TEST_FALSE(Mesh.TraceTriangles({-1.0f, 0.5f, 0.0f}, {1.0f, 0.0f, 0.0f}, 10.0f).has_value())
}
#endif /* JAFG_WITH_EDITOR */

namespace TestStaticMesh
{

struct LTestPrimitive final
{
    TArray<Jafg::LStaticMesh::Vertex> Vertices;
    TArray<u32> Indices;
};

inline void ComputeCurvature(std::span<LTestPrimitive> Primitives)
{
    TArray<Jafg::LCurvaturePrimitive> Views;
    for (auto& Primitive: Primitives)
    {
        Views.push_back({.Vertices = Primitive.Vertices, .Indices = Primitive.Indices});
    }
    Jafg::ComputeVertexCurvature(Views);
}

inline Jafg::LStaticMesh::Vertex MakeVertex(LVec3F const& Position, LVec3F const& Normal)
{
    Jafg::LStaticMesh::Vertex Vertex{};
    Vertex.Position = Position;
    Vertex.Normal = glm::normalize(Normal);
    Vertex.Curvature = -1.0f;
    return Vertex;
}

//#
//# A grid of 7 x 7 vertices on the paraboloid z = (x^2 + y^2) / 2 over [-1,1]^2, with a curvature of 1 at the apex.
//# If #bSplit, the triangles right of the middle column are a second primitive with their own copies of the
//# vertices of that column (like a UV seam).
//#
inline TArray<LTestPrimitive> MakeParaboloid(bool const bSplit)
{
    constexpr u32 N{7};
    constexpr u32 Seam{N / 2};
    TArray<LTestPrimitive> Primitives(bSplit ? 2 : 1);
    auto const Vertex{[](u32 const I, u32 const J)
    {
        f32 const X{-1.0f + 2.0f * static_cast<f32>(I) / static_cast<f32>(N - 1)};
        f32 const Y{-1.0f + 2.0f * static_cast<f32>(J) / static_cast<f32>(N - 1)};
        return MakeVertex(LVec3F{X, Y, 0.5f * (X * X + Y * Y)}, LVec3F{-X, -Y, 1.0f});
    }};
    /* The index of the vertex in the primitive, added on the first use. */
    TArray<std::map<std::pair<u32, u32>, u32>> Lookup(Primitives.size());
    auto const Index{[&](u32 const Primitive, u32 const I, u32 const J) -> u32
    {
        auto [It, bNew]{Lookup[Primitive].try_emplace({I, J}, static_cast<u32>(Primitives[Primitive].Vertices.size()))};
        if (bNew)
        {
            Primitives[Primitive].Vertices.push_back(Vertex(I, J));
        }
        return It->second;
    }};
    for (u32 J{0}; J + 1 < N; ++J)
    {
        for (u32 I{0}; I + 1 < N; ++I)
        {
            u32 const Primitive{bSplit && I >= Seam ? 1u : 0u};
            u32 const A{Index(Primitive, I, J)};
            u32 const B{Index(Primitive, I + 1, J)};
            u32 const C{Index(Primitive, I, J + 1)};
            u32 const D{Index(Primitive, I + 1, J + 1)};
            Primitives[Primitive].Indices.insert(Primitives[Primitive].Indices.end(), {A, B, D, A, D, C});
        }
    }
    return Primitives;
}

} /* ~Namespace TestStaticMesh */

TRIVIAL_TEST_CASE("mesh", VertexCurvature)
{
    using namespace TestStaticMesh;
    constexpr f32 Epsilon{1.0e-4f};

    /* A UV sphere of radius 2, with copies of the vertices along the seam and at the poles: 1 / R everywhere. */
    {
        constexpr f32 Radius{2.0f};
        constexpr u32 Rings{12};
        constexpr u32 Segments{16};
        TArray<LTestPrimitive> Sphere(1);
        for (u32 Ring{0}; Ring <= Rings; ++Ring)
        {
            f32 const Theta{glm::pi<f32>() * static_cast<f32>(Ring) / static_cast<f32>(Rings)};
            for (u32 Segment{0}; Segment <= Segments; ++Segment)
            {
                f32 const Phi{glm::two_pi<f32>() * static_cast<f32>(Segment % Segments) / static_cast<f32>(Segments)};
                LVec3F const Normal{std::sin(Theta) * std::cos(Phi), std::cos(Theta), std::sin(Theta) * std::sin(Phi)};
                Sphere[0].Vertices.push_back(MakeVertex(Normal * Radius, Normal));
            }
        }
        for (u32 Ring{0}; Ring < Rings; ++Ring)
        {
            for (u32 Segment{0}; Segment < Segments; ++Segment)
            {
                u32 const A{Ring * (Segments + 1) + Segment};
                u32 const B{A + 1};
                u32 const C{A + Segments + 1};
                u32 const D{C + 1};
                Sphere[0].Indices.insert(Sphere[0].Indices.end(), {A, C, D, A, D, B});
            }
        }
        ComputeCurvature(Sphere);
        for (auto const& Vertex: Sphere[0].Vertices)
        {
            TEST_LESS(std::abs(Vertex.Curvature - 1.0f / Radius), Epsilon)
        }
    }

    /* Splitting the vertices along a seam (and into primitives) changes nothing. */
    {
        TArray<LTestPrimitive> Whole{MakeParaboloid(false)};
        TArray<LTestPrimitive> Split{MakeParaboloid(true)};
        ComputeCurvature(Whole);
        ComputeCurvature(Split);
        u32 Compared{0};
        for (auto const& Primitive: Split)
        {
            for (auto const& Vertex: Primitive.Vertices)
            {
                for (auto const& Other: Whole[0].Vertices)
                {
                    if (Other.Position == Vertex.Position)
                    {
                        TEST_LESS(std::abs(Other.Curvature - Vertex.Curvature), Epsilon)
                        ++Compared;
                    }
                }
            }
        }
        /* 7 x 7 vertices and the 7 copies along the seam. */
        TEST_EQUAL(Compared, 56u)

        /* Curved the most at the apex. Smoothed and from coarse edges, so not quite 1. */
        f32 const Apex{std::ranges::find(Whole[0].Vertices, LVec3F{0.0f}, &Jafg::LStaticMesh::Vertex::Position)->Curvature};
        TEST_GREATER(Apex, 0.7f)
        TEST_LESS(Apex, 1.0f)
        TEST_LESS(Whole[0].Vertices.front().Curvature, Apex)
    }

    /* A flat shaded cube: Its edges are hard, the faces do not bend. */
    {
        TArray<LTestPrimitive> Cube(1);
        for (int Axis{0}; Axis < 3; ++Axis)
        {
            for (f32 const Side: {-1.0f, 1.0f})
            {
                LVec3F Normal{0.0f};
                Normal[Axis] = Side;
                LVec3F U{0.0f};
                U[(Axis + 1) % 3] = 1.0f;
                LVec3F V{0.0f};
                V[(Axis + 2) % 3] = 1.0f;
                u32 const First{static_cast<u32>(Cube[0].Vertices.size())};
                for (LVec2F const& Corner: {LVec2F{-1.0f, -1.0f}, LVec2F{1.0f, -1.0f}, LVec2F{1.0f, 1.0f}, LVec2F{-1.0f, 1.0f}})
                {
                    Cube[0].Vertices.push_back(MakeVertex(Normal + U * Corner.x + V * Corner.y, Normal));
                }
                Cube[0].Indices.insert(Cube[0].Indices.end(), {First, First + 1, First + 2, First, First + 2, First + 3});
            }
        }
        ComputeCurvature(Cube);
        for (auto const& Vertex: Cube[0].Vertices)
        {
            TEST_EQUAL(Vertex.Curvature, 0.0f)
        }
    }
}
