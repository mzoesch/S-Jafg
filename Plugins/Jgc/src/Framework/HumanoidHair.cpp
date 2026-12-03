// Copyright mzoesch. All rights reserved.

#include "Jgc/Framework/HumanoidHair.h"
#include "Framework/MeshSubsystem.h"
#include "Jgc/Framework/Humanoid.h"

namespace
{

using Jafg::LSkeletalMesh;
using Jafg::LSkeletalMeshRef;
using Jafg::LSkinInfluence;
using Jgc::LHumanoidHairs;
using Jgc::LHumanoidHairsRef;
using Vertex = Jafg::LStaticMesh::Vertex;

//# The middle of the head (that the cards face away from) above the joint that moves the head, in meters.
constexpr f32 HeadCenterAboveJoint{ 0.09f };

NODISCARD LMat4F ToMatrix(LWorldTrans const& Transform) noexcept
{
    return glm::translate(maths::identity<LMat4F>, LVec3F{Transform.t})
        *  glm::mat4_cast(LQuatF{Transform.r})
        *  glm::scale(maths::identity<LMat4F>, LVec3F{Transform.s});
}

//# Adds every node with a mesh, depth-first.
void AddHairs(TArray<Jafg::LMeshSceneNode> const& Nodes, LMat4F const& Parent, TArray<LHumanoidHairs::LHair>& Out)
{
    for (Jafg::LMeshSceneNode const& Node: Nodes)
    {
        LMat4F const Transform{Parent * ::ToMatrix(Node.Transform)};
        if (Node.Mesh)
        {
            Out.push_back({.Name = Node.Name, .Cards = Node.Mesh, .Transform = Transform});
        }
        ::AddHairs(Node.Children, Transform, Out);
    }
}

//# Turns every triangle and normal to the other side. The directions across and along the strands stay as they are.
void TurnAround(LSkeletalMesh::LPrimitive& Primitive) noexcept
{
    for (Vertex& V: Primitive.Vertices)
    {
        V.Normal = -V.Normal;
        V.Tangent.w = -V.Tangent.w;
    }
    for (auto Idx{0uz}; Idx + 2 < Primitive.Indices.size(); Idx += 3)
    {
        std::swap(Primitive.Indices[Idx + 1], Primitive.Indices[Idx + 2]);
    }
}

//# A hair, without the cache.
NODISCARD LSkeletalMeshRef MakeHair(LSkeletalMeshRef const& Body, LHumanoidHairs const& Hairs, LHumanoidHairs::LHair const& Hair, u16 const HeadJoint)
{
    STAT_FUNCTION()

    auto Mesh{std::make_shared<LSkeletalMesh>()};
    Mesh->Name = algo::sprintf("Hair.{}", Hair.Name);
    Mesh->Path = algo::sprintf("{}#{}", Hairs.Path, Hair.Name);
    Mesh->Skeleton = Body->Skeleton;

    LMat3F const Linear{Hair.Transform};
    LMat3F const NormalMatrix{glm::transpose(glm::inverse(Linear))};
    bool const bMirrored{glm::determinant(Linear) < 0.0f};
    for (Jafg::LStaticMesh::HostMesh const& Source: Hair.Cards->HostMeshes)
    {
        for (Jafg::LStaticMesh::HostPrimitive const& SourcePrimitive: Source.Primitives)
        {
            auto& Primitive{Mesh->Primitives.emplace_back()};
            Primitive.Name = SourcePrimitive.MaterialName;
            Primitive.Vertices = SourcePrimitive.Vertices;
            Primitive.Indices = SourcePrimitive.Indices;
            Primitive.Influences.assign(Primitive.Vertices.size(), LSkinInfluence{.Joints = {HeadJoint, 0, 0, 0}, .Weights = {1.0f, 0.0f, 0.0f, 0.0f}});
            for (Vertex& V: Primitive.Vertices)
            {
                V.Position = LVec3F{Hair.Transform * LVec4F{V.Position, 1.0f}};
                V.Normal = glm::normalize(NormalMatrix * V.Normal);
                V.Tangent = LVec4F{glm::normalize(Linear * LVec3F{V.Tangent}), bMirrored ? -V.Tangent.w : V.Tangent.w};
            }
            if (bMirrored)
            {
                for (auto Idx{0uz}; Idx + 2 < Primitive.Indices.size(); Idx += 3)
                {
                    std::swap(Primitive.Indices[Idx + 1], Primitive.Indices[Idx + 2]);
                }
            }
        }
    }
    if (Mesh->Primitives.empty())
    {
        LOG_WARNING(LogJgc, "[{}]: The hair has no cards.", Mesh->Path)
        return nullptr;
    }

    /* The joint is at the top of the neck. */
    LVec3F const Neck{glm::inverse(Body->Skeleton->Joints[HeadJoint].InverseBind)[3]};
    LVec3F const HeadCenter{Neck + LVec3F{0.0f, HeadCenterAboveJoint, 0.0f}};
    f32 Outward{0.0f};
    for (LSkeletalMesh::LPrimitive const& Primitive: Mesh->Primitives)
    {
        for (Vertex const& V: Primitive.Vertices)
        {
            Outward += glm::dot(V.Normal, V.Position - HeadCenter);
        }
    }
    if (Outward < 0.0f)
    {
        for (LSkeletalMesh::LPrimitive& Primitive: Mesh->Primitives)
        {
            ::TurnAround(Primitive);
        }
    }

    Mesh->Finalize();
    Mesh->LoadToDevice();
    for (LSkeletalMesh::LPrimitive const& Primitive: Mesh->Primitives)
    {
        LOG_VERBOSE(LogJgc, "[{}]: Built the cards [{}] ([{}] vertices, [{}] triangles{}).", Mesh->Path, Primitive.Name
            , Primitive.Vertices.size(), Primitive.Indices.size() / 3, Outward < 0.0f ? ", turned around" : "")
    }
    return Mesh;
}

//# Weak, so that what no character uses anymore is freed. Every body and hair is touched on the game thread only.
TArray<std::weak_ptr<LHumanoidHairs const>> GHairsCache;
struct LHairCacheEntry final
{
    std::weak_ptr<LSkeletalMesh const> Body;
    std::weak_ptr<LHumanoidHairs const> Hairs;
    LString Name;
    std::weak_ptr<LSkeletalMesh> Hair;
};
TArray<LHairCacheEntry> GHairCache;

} /* ~Namespace <Anonymous> */

Jgc::LHumanoidHairs::LHair const* Jgc::LHumanoidHairs::FindHair(LStringView const Name) const noexcept
{
    auto const It{algo::find(this->Hairs, Name, &LHair::Name)};
    return It != this->Hairs.end() ? &*It : nullptr;
}

Jgc::LHumanoidHairsRef Jgc::LoadHumanoidHairs(Jafg::JMeshSubsystem const& Meshes, LStringView const Path)
{
    std::erase_if(::GHairsCache, [](std::weak_ptr<LHumanoidHairs const> const& Entry) { return Entry.expired(); });
    for (std::weak_ptr<LHumanoidHairs const> const& Entry: ::GHairsCache)
    {
        if (LHumanoidHairsRef Loaded{Entry.lock()}; Loaded && Loaded->Path == Path)
        {
            return Loaded;
        }
    }

    auto const Scene{Meshes.LoadScene(JgcInfo, Path, {}, Jafg::EStaticMeshStateBits::Host)};
    if (!Scene)
    {
        LOG_ERROR(LogJgc, "[{}]: Failed to load the hairs: [{}].", Path, std::to_underlying(Scene.error()))
        return nullptr;
    }
    auto Hairs{std::make_shared<LHumanoidHairs>()};
    Hairs->Path = LString{Path};
    ::AddHairs(Scene->Nodes, maths::identity<LMat4F>, Hairs->Hairs);
    if (Hairs->Hairs.empty())
    {
        LOG_ERROR(LogJgc, "[{}]: The file has no hairs (nodes with a mesh).", Path)
        return nullptr;
    }
    ::GHairsCache.push_back(Hairs);
    return Hairs;
}

Jafg::LSkeletalMeshRef Jgc::BuildHumanoidHair(Jafg::LSkeletalMeshRef const& Body, LHumanoidHairsRef const& Hairs, LStringView Name)
{
    check(Body && Hairs)

    std::erase_if(::GHairCache, [](LHairCacheEntry const& Entry)
    {
        return Entry.Body.expired() || Entry.Hairs.expired() || Entry.Hair.expired();
    });
    for (LHairCacheEntry const& Entry: ::GHairCache)
    {
        if (Entry.Body.lock() == Body && Entry.Hairs.lock() == Hairs && Entry.Name == Name)
        {
            return Entry.Hair.lock();
        }
    }

    LHumanoidHairs::LHair const* const Source{Hairs->FindHair(Name)};
    if (!Source)
    {
        LOG_WARNING(LogJgc, "[{}]: There is no hair [{}].", Hairs->Path, Name)
        return nullptr;
    }
    std::optional<u32> const HeadJoint{Body->Skeleton ? Body->Skeleton->FindJoint(HumanoidHeadJoint) : std::nullopt};
    if (!HeadJoint)
    {
        LOG_WARNING(LogJgc, "[{}]: The body has no head joint [{}]. It gets no hair.", Body->Path, HumanoidHeadJoint)
        return nullptr;
    }

    LSkeletalMeshRef Hair{::MakeHair(Body, *Hairs, *Source, static_cast<u16>(*HeadJoint))};
    if (Hair)
    {
        ::GHairCache.push_back({.Body = Body, .Hairs = Hairs, .Name = LString{Name}, .Hair = Hair});
    }
    return Hair;
}
