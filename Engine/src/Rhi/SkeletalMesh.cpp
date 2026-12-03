// Copyright mzoesch. All rights reserved.

#include "Rhi/SkeletalMesh.h"
#include "Engine/Engine.h"

namespace
{

NODISCARD rhi::device_buffer StageIndices(TArray<u32> const& Indices)
{
    check(!Indices.empty())
    return Jafg::Detail::GMutableEngine->GetLocalEgo().GetFrontend().Vk_StageBuffer(Jafg::LStageBufferCreateInfo::Index({
        .BufferCopy = vk::BufferCopy{0, 0, sizeof(u32) * Indices.size()},
        .Data = Indices.data(),
        }));
}

} /* ~Namespace <Anonymous> */

void Jafg::LSkeletalMesh::Finalize()
{
    check(this->Skeleton)

    this->VertexCount = 0;
    this->SkinnedVertexCount = 0;
    this->BindAabb = maths::identity<LWorldAabb3>;
    this->JointRadii.assign(this->Skeleton->GetJointCount(), 0.0f);

    /* Where the joints are in the bind pose. */
    TArray<LVec3F> JointOrigins(this->Skeleton->GetJointCount());
    for (auto Idx{0uz}; Idx < JointOrigins.size(); ++Idx)
    {
        JointOrigins[Idx] = LVec3F{glm::inverse(this->Skeleton->Joints[Idx].InverseBind)[3]};
    }

    /* In the bind pose. The skinning scales it with the joints. */
    {
        TArray<LCurvaturePrimitive> CurvaturePrimitives;
        CurvaturePrimitives.reserve(this->Primitives.size());
        for (auto& Primitive: this->Primitives)
        {
            CurvaturePrimitives.push_back({.Vertices = Primitive.Vertices, .Indices = Primitive.Indices});
        }
        ComputeVertexCurvature(CurvaturePrimitives);
    }

    for (auto& Primitive: this->Primitives)
    {
        check(Primitive.Vertices.size() == Primitive.Influences.size())

        /* Rigid if one joint moves every vertex entirely. */
        Primitive.RigidJoint.reset();
        if (!Primitive.Influences.empty())
        {
            u16 const Joint{Primitive.Influences.front().Joints[0]};
            bool const bRigid{algo::all_of(Primitive.Influences, [Joint](LSkinInfluence const& Influence)
            {
                return Influence.Joints[0] == Joint && Influence.Weights[0] >= 0.9999f;
            })};
            if (bRigid)
            {
                Primitive.RigidJoint = Joint;
            }
        }

        this->VertexCount += static_cast<u32>(Primitive.Vertices.size());
        Primitive.FirstVertex = Primitive.RigidJoint ? 0u : this->SkinnedVertexCount;
        if (!Primitive.RigidJoint)
        {
            this->SkinnedVertexCount += static_cast<u32>(Primitive.Vertices.size());
        }

        for (auto Idx{0uz}; Idx < Primitive.Vertices.size(); ++Idx)
        {
            LVec3F const& Position{Primitive.Vertices[Idx].Position};
            this->BindAabb.inline_merge(LWorldAabb3{.min = LWorldVec3{Position}, .max = LWorldVec3{Position}});

            LSkinInfluence const& Influence{Primitive.Influences[Idx]};
            for (auto Slot{0uz}; Slot < Influence.Joints.size(); ++Slot)
            {
                if (Influence.Weights[Slot] > 0.0f)
                {
                    u16 const Joint{Influence.Joints[Slot]};
                    check(Joint < JointOrigins.size())
                    this->JointRadii[Joint] = maths::max(this->JointRadii[Joint], glm::distance(Position, JointOrigins[Joint]));
                }
            }
        }
    }
}

std::optional<u32> Jafg::LSkeletalMesh::FindPrimitive(LStringView PrimitiveName) const noexcept
{
    for (auto Idx{0uz}; Idx < this->Primitives.size(); ++Idx)
    {
        if (this->Primitives[Idx].Name == PrimitiveName)
        {
            return static_cast<u32>(Idx);
        }
    }
    return std::nullopt;
}

void Jafg::LSkeletalMesh::LoadToDevice()
{
    LOG_TRACE(LogRhi, "[{}]: Loading skeletal mesh to device.", this->Path)

    for (auto& Primitive: this->Primitives)
    {
        Primitive.DeviceIndices = ::StageIndices(Primitive.Indices);
        if (Primitive.RigidJoint)
        {
            Primitive.DeviceVertices = Jafg::Detail::GMutableEngine->GetLocalEgo().GetFrontend().Vk_StageBuffer(Jafg::LStageBufferCreateInfo::Vertex({
                .BufferCopy = vk::BufferCopy{0, 0, sizeof(LStaticMesh::Vertex) * Primitive.Vertices.size()},
                .Data = Primitive.Vertices.data(),
                }));
        }
    }
}

Jafg::LSkeletalMesh::LSubset const& Jafg::LSkeletalMesh::GetSubset(std::vector<bool> const& Mask, f32 MinWeight /* = 0.5f */)
{
    check(this->Skeleton)
    check(Mask.size() == this->Skeleton->GetJointCount())

    auto [It, bInserted]{this->Subsets.try_emplace(std::pair{Mask, MinWeight})};
    if (!bInserted)
    {
        return It->second;
    }

    LSubset& Subset{It->second};
    Subset.Parts.resize(this->Primitives.size());
    for (auto PrimitiveIdx{0uz}; PrimitiveIdx < this->Primitives.size(); ++PrimitiveIdx)
    {
        LPrimitive const& Primitive{this->Primitives[PrimitiveIdx]};

        TArray<bool> Inside(Primitive.Vertices.size());
        for (auto Idx{0uz}; Idx < Primitive.Influences.size(); ++Idx)
        {
            f32 Weight{};
            LSkinInfluence const& Influence{Primitive.Influences[Idx]};
            for (auto Slot{0uz}; Slot < Influence.Joints.size(); ++Slot)
            {
                if (Mask[Influence.Joints[Slot]])
                {
                    Weight += Influence.Weights[Slot];
                }
            }
            Inside[Idx] = Weight >= MinWeight;
        }

        TArray<u32> Indices;
        for (auto Idx{0uz}; Idx + 2 < Primitive.Indices.size(); Idx += 3)
        {
            u32 const A{Primitive.Indices[Idx + 0]};
            u32 const B{Primitive.Indices[Idx + 1]};
            u32 const C{Primitive.Indices[Idx + 2]};
            if (Inside[A] && Inside[B] && Inside[C])
            {
                Indices.insert(Indices.end(), {A, B, C});
            }
        }

        if (!Indices.empty())
        {
            Subset.Parts[PrimitiveIdx].Indices = ::StageIndices(Indices);
            Subset.Parts[PrimitiveIdx].IndexCount = static_cast<u32>(Indices.size());
            Subset.TriangleCount += static_cast<u32>(Indices.size() / 3uz);
        }
    }

    LOG_VERBOSE(LogRhi, "[{}]: Built a subset of [{}] triangles for [{}] joints."
        , this->Path, Subset.TriangleCount, std::ranges::count(Mask, true))
    return Subset;
}
