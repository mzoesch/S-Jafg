// Copyright mzoesch. All rights reserved.

#include "Framework/MeshSubsystem.h"
#include "../Rhi/Gltf.h"
#include "Engine/Engine.h"
#include "Rhi/MaxFramesInFlight.h"

void Jafg::JMeshSubsystem::PurgeUnused() noexcept
{
    std::erase_if(this->Meshes, [](auto& E) -> bool
    {
        if (E.second.use_count() == 1)
        {
            LOG_VERBOSE(LogRhi, "Purging unused mesh [{}].", E.first)
            return true;
        }

        return false;
    });

    auto const PurgeByPath{[](auto& PerNamespace, LStringView What)
    {
        for (auto& [Namespace, Paths]: PerNamespace)
        {
            std::erase_if(Paths, [&](auto& E) -> bool
            {
                if (E.second.use_count() == 1)
                {
                    LOG_VERBOSE(LogRhi, "Purging unused {} [{}].", What, E.first)
                    return true;
                }
                return false;
            });
        }
    }};
    PurgeByPath(this->SkeletalMeshes, "skeletal mesh"sv);
    PurgeByPath(this->AnimationLibraries, "animations"sv);

    // TODO: Do we want to rehash??
}

namespace
{

NODISCARD bool IsNearlyIdentity(LWorldTrans const& Transform) noexcept
{
    constexpr f32 Epsilon{1.0e-5f};
    return maths::magnitude(LVec3F{Transform.t}) < Epsilon
        && maths::abs(maths::abs(Transform.r.w) - 1.0f) < Epsilon
        && maths::magnitude(LVec3F{Transform.s} - LVec3F{1.0f}) < Epsilon;
}

} /* ~Namespace <Anonymous> */

LString Jafg::JMeshSubsystem::NormalizePath(LStringView Path) noexcept
{
    return LPath{Path}.lexically_normal().generic_string();
}

Jafg::LStaticMeshRef Jafg::JMeshSubsystem::FromSource(LStaticMeshSource const& Source, EStaticMeshState State, std::optional<LStaticMeshCreateInfo> const& Info) const
{
    auto& Mesh{this->FindOrAllocate(Source, Info)};
    if (auto Result{Mesh->BringToState(State)}; Result != LStaticMesh::EResult::Success)
    {
        LOG_FATAL(LogRhi, "[{}]: Failed to bring mesh to the requested state: [{}]."
            , Source, std::to_underlying(Result))
    }
    return Mesh;
}

std::shared_ptr<Jafg::LStaticMesh>& Jafg::JMeshSubsystem::FindOrAllocate(LStaticMeshSource const& Source, std::optional<LStaticMeshCreateInfo> const& Info) const
{
    check(Source.Namespace)
    auto& Mesh{this->Meshes[Source]};
    if (!Mesh)
    {
        Mesh = std::make_shared<LStaticMesh>(Source, *Source.Namespace / Source.Path);
    }
    if (Info)
    {
        Mesh->MaxConvexVertices = Info->MaxConvexVertices;
        Mesh->ConvexTolerance = Info->ConvexTolerance;
    }
    return Mesh;
}

Jafg::LStaticMeshRef Jafg::JMeshSubsystem::LoadMesh(LPluginInfo Namespace, LStringView Path, EStaticMeshState State /* = EStaticMeshStateBits::Device */, std::optional<LStaticMeshCreateInfo> Info /* = {} */) const
{
    STAT_FUNCTION()

    check(Namespace)

    LString const Normalized{NormalizePath(Path)};

    /* Fast path. Known file; the file is only read if the mesh has to be brought to a new state. */
    auto& Indices{this->SingleMeshIndices[Namespace]};
    if (auto It{Indices.find(Normalized)}; It != Indices.end())
    {
        return this->FromSource(LStaticMeshSource{.Namespace = Namespace, .Path = Normalized, .MeshIdx = It->second}, State, Info);
    }

    auto Scene{this->LoadScene(Namespace, Normalized, {}, State, std::move(Info))};
    if (!Scene)
    {
        LOG_FATAL(LogRhi, "[{}/{}]: Failed to load mesh: [{}].", *Namespace, Normalized, std::to_underlying(Scene.error()))
    }

    /* Exactly one mesh. Remember the first node that uses it and whether any transform is on the way to it. */
    LMeshSceneNode const* MeshNode{};
    bool bTransformed{};
    std::size_t MeshNodeCount{};
    std::unordered_set<LStaticMesh const*> Meshes;
    auto const Walk{[&](this auto const& Self, TArray<LMeshSceneNode> const& Nodes, bool bParentTransformed) -> void
    {
        for (auto const& Node: Nodes)
        {
            bool const bNodeTransformed{bParentTransformed || !::IsNearlyIdentity(Node.Transform)};
            if (Node.Mesh)
            {
                Meshes.insert(Node.Mesh.get());
                ++MeshNodeCount;
                if (!MeshNode)
                {
                    MeshNode = &Node;
                    bTransformed = bNodeTransformed;
                }
            }
            Self(Node.Children, bNodeTransformed);
        }
    }};
    Walk(Scene->Nodes, false);

    if (Meshes.size() != 1uz)
    {
        LOG_FATAL(LogRhi, "[{}]: Expected exactly one mesh, but the scene has [{}]. Use LoadScene (or LoadAndProjectScene) for this file."
            , Normalized, Meshes.size())
    }
    check(MeshNode && MeshNode->Mesh)

    if (bTransformed)
    {
        LOG_WARNING(LogRhi, "[{}]: The node [{}] of the mesh (or one of its parents) has a transform. It is ignored. Use LoadScene to respect it."
            , Normalized, MeshNode->Name)
    }
    if (MeshNodeCount > 1uz)
    {
        LOG_WARNING(LogRhi, "[{}]: The mesh is used by [{}] nodes. Only one instance of it is loaded. Use LoadScene to get all of them."
            , Normalized, MeshNodeCount)
    }

    Indices.emplace(Normalized, MeshNode->Mesh->GetSource().MeshIdx);
    return MeshNode->Mesh;
}

Jafg::LMeshSceneProjection Jafg::JMeshSubsystem::LoadAndProjectScene(
      LPluginInfo Namespace
    , LStringView Path
    , ASceneComponent& Parent
    , LMeshSceneProjectionInfo const& Projection /* = {} */
    , EStaticMeshState State /* = EStaticMeshStateBits::Device */
    , std::optional<u32> SceneIdx /* = {} */
    , std::optional<LStaticMeshCreateInfo> Info /* = {} */
    ) const
{
    auto Scene{this->LoadScene(Namespace, Path, SceneIdx, State, std::move(Info))};
    if (!Scene)
    {
        LOG_FATAL(LogRhi, "[{}/{}]: Failed to load scene: [{}].", *Namespace, Path, std::to_underlying(Scene.error()))
    }
    return ProjectMeshScene(*Scene, Parent, Projection);
}

std::expected<Jafg::LMeshScene, Jafg::LStaticMesh::EResult> Jafg::JMeshSubsystem::LoadScene(
      LPluginInfo Namespace
    , LStringView InPath
    , std::optional<u32> SceneIdx /* = {} */
    , EStaticMeshState State /* = EStaticMeshStateBits::Device */
    , std::optional<LStaticMeshCreateInfo> Info /* = {} */
    ) const
{
    STAT_CUSTOM_ZONE_FMT("LoadScene::{}#{}", InPath, SceneIdx ? algo::sprintf("{}", *SceneIdx) : "<default>")

    check(Namespace)

    /* The cache keys use the normalized relative path. The file is read from the absolute path. */
    LString const Normalized{NormalizePath(InPath)};
    LPath const Path{*Namespace / Normalized};
    LOG_VERBOSE(LogRhi, "[{}]: Loading scene [{}].", Path, SceneIdx ? algo::sprintf("{}", *SceneIdx) : "<default>")

    if (!is_regular_file(Path))
    {
        return std::unexpected{LStaticMesh::EResult::FileNotFound};
    }

    Gltf::LModel Model;
    if (auto Result{Gltf::Parse(Path, Model)}; Result != LStaticMesh::EResult::Success)
    {
        return std::unexpected{Result};
    }

    LMeshScene Scene;
    Scene.Path = Path;

    /* The root nodes of the scene. */
    TArray<u32> Roots;
    if (SceneIdx)
    {
        if (*SceneIdx >= Model->scenes_count)
        {
            LOG_ERROR(LogRhi, "[{}]: No scene [{}]. The file has [{}] scenes.", Path, *SceneIdx, Model->scenes_count)
            return std::unexpected{LStaticMesh::EResult::NoSuchScene};
        }
        Scene.SceneIdx = *SceneIdx;
    }
    else if (Model->default_scene >= 0)
    {
        Scene.SceneIdx = static_cast<u32>(Model->default_scene);
    }
    else if (Model->scenes_count > 0)
    {
        Scene.SceneIdx = 0;
    }

    if (Scene.SceneIdx)
    {
        tg3_scene const& Src{Model->scenes[*Scene.SceneIdx]};
        Scene.Name = Gltf::ToString(Src.name);
        Roots.assign(Src.nodes, Src.nodes + Src.nodes_count);
    }
    else
    {
        LOG_VERBOSE(LogRhi, "[{}]: The file has no scenes. Using all nodes without a parent as roots.", Path)
        TArray<u8> bHasParent(Model->nodes_count, 0);
        for (decltype(Model->nodes_count) Idx{}; Idx < Model->nodes_count; ++Idx)
        {
            tg3_node const& Node{Model->nodes[Idx]};
            for (decltype(Node.children_count) ChildIdx{}; ChildIdx < Node.children_count; ++ChildIdx)
            {
                bHasParent[static_cast<size_t>(Node.children[ChildIdx])] = 1;
            }
        }
        for (decltype(Model->nodes_count) Idx{}; Idx < Model->nodes_count; ++Idx)
        {
            if (!bHasParent[Idx])
            {
                Roots.push_back(Idx);
            }
        }
    }

    /*
     * Meshes referenced by many nodes are allocated only once. Collision meshes are never rendered (see
     * #GetMeshSceneCollisionShape), so they are only brought to the host.
     */
    std::unordered_map<u32, LStaticMeshRef> MeshesOfScene;
    auto GetMesh{[&](u32 MeshIdx, EStaticMeshState MeshState) -> LStaticMeshRef
    {
        LStaticMeshRef Mesh;
        if (auto It{MeshesOfScene.find(MeshIdx)}; It != MeshesOfScene.end())
        {
            if (!It->second)
            {
                return nullptr;
            }
            Mesh = It->second;
        }
        else
        {
            Mesh = this->FindOrAllocate(LStaticMeshSource{.Namespace = Namespace, .Path = Normalized, .MeshIdx = MeshIdx}, Info);
        }

        /* Nothing to do if a previous node brought it to this state already. */
        if (auto Result{Mesh->BringToState(MeshState, [&](TArray<LStaticMesh::HostMesh>& Out) -> LStaticMesh::EResult
            {
                return Gltf::PullMesh(Model, Path, MeshIdx, Out);
            })}; Result != LStaticMesh::EResult::Success)
        {
            LOG_WARNING(LogRhi, "[{}]: Failed to load mesh. Its nodes are kept without a mesh: [{}]."
                , Mesh->GetSource(), std::to_underlying(Result))
            return MeshesOfScene[MeshIdx] = nullptr;
        }
        return MeshesOfScene[MeshIdx] = Mesh;
    }};

    /* glTF requires nodes to form disjoint trees. Guard against malformed files anyway, a cycle would never end. */
    TArray<u8> bVisited(Model->nodes_count, 0);
    auto BuildNode{[&](this auto const& Self, u32 NodeIdx, TArray<LMeshSceneNode>& Siblings) -> void
    {
        check(NodeIdx < Model->nodes_count)
        if (bVisited[NodeIdx])
        {
            LOG_WARNING(LogRhi, "[{}]: Node [{}] is referenced more than once in the scene. Skipping it.", Path, NodeIdx)
            return;
        }
        bVisited[NodeIdx] = 1;

        tg3_node const& Src{Model->nodes[NodeIdx]};
        LMeshSceneNode& Dst{Siblings.emplace_back()};
        Dst.NodeIdx = NodeIdx;
        Dst.Name = Gltf::ToString(Src.name);
        Dst.Transform = Gltf::GetLocalTransform(Src, Path);
        if (Src.mesh >= 0)
        {
            Dst.Mesh = GetMesh(static_cast<u32>(Src.mesh), GetMeshSceneCollisionShape(Dst.Name) == EColliderShape::None ? State : MeshSceneCollisionState);
        }

        /* Only #Dst.Children grows below. #Dst itself stays where it is. */
        Dst.Children.reserve(Src.children_count);
        for (decltype(Src.children_count) ChildIdx{}; ChildIdx < Src.children_count; ++ChildIdx)
        {
            Self(static_cast<u32>(Src.children[ChildIdx]), Dst.Children);
        }
    }};

    Scene.Nodes.reserve(Roots.size());
    for (u32 const Root: Roots)
    {
        BuildNode(Root, Scene.Nodes);
    }

    LOG_VERBOSE(LogRhi, "[{}]: Loaded scene [{}] with [{}] root nodes and [{}] meshes."
        , Path, Scene.Name, Scene.Nodes.size(), MeshesOfScene.size())

    return Scene;
}

Jafg::LSkeletalMeshRef Jafg::JMeshSubsystem::LoadSkeletalMesh(LPluginInfo Namespace, LStringView Path) const
{
    STAT_FUNCTION()
    check(Namespace)

    LString const Normalized{NormalizePath(Path)};
    auto& Loaded{this->SkeletalMeshes[Namespace]};
    if (auto It{Loaded.find(Normalized)}; It != Loaded.end())
    {
        return It->second;
    }

    LPath const Absolute{*Namespace / Normalized};
    Gltf::LModel Model;
    if (auto Result{Gltf::Parse(Absolute, Model)}; Result != LStaticMesh::EResult::Success)
    {
        LOG_ERROR(LogRhi, "[{}]: Failed to parse the file of the skeletal mesh: [{}].", Absolute, std::to_underlying(Result))
        return nullptr;
    }

    auto Mesh{std::make_shared<LSkeletalMesh>()};
    Mesh->Path = Normalized;
    if (auto Result{Gltf::PullSkeletalMesh(Model, Absolute, *Mesh)}; Result != LStaticMesh::EResult::Success)
    {
        LOG_ERROR(LogRhi, "[{}]: Failed to load the skeletal mesh: [{}].", Absolute, std::to_underlying(Result))
        return nullptr;
    }
    Mesh->Finalize();
    Mesh->LoadToDevice();

    LOG_VERBOSE(LogRhi, "[{}]: Loaded skeletal mesh [{}] with [{}] primitives, [{}] vertices and [{}] joints."
        , Normalized, Mesh->Name, Mesh->Primitives.size(), Mesh->VertexCount, Mesh->Skeleton->GetJointCount())

    Loaded.emplace(Normalized, Mesh);
    return Mesh;
}

Jafg::LAnimationLibraryRef Jafg::JMeshSubsystem::LoadAnimations(LPluginInfo Namespace, LStringView Path) const
{
    STAT_FUNCTION()
    check(Namespace)

    LString const Normalized{NormalizePath(Path)};
    auto& Loaded{this->AnimationLibraries[Namespace]};
    if (auto It{Loaded.find(Normalized)}; It != Loaded.end())
    {
        return It->second;
    }

    LPath const Absolute{*Namespace / Normalized};
    Gltf::LModel Model;
    if (auto Result{Gltf::Parse(Absolute, Model)}; Result != LStaticMesh::EResult::Success)
    {
        LOG_ERROR(LogRhi, "[{}]: Failed to parse the file of the animations: [{}].", Absolute, std::to_underlying(Result))
        return nullptr;
    }

    auto Library{std::make_shared<LAnimationLibrary>()};
    Library->Path = Normalized;
    if (auto Result{Gltf::PullAnimations(Model, Absolute, Library->Clips)}; Result != LStaticMesh::EResult::Success)
    {
        LOG_ERROR(LogRhi, "[{}]: The file has no usable animation: [{}].", Absolute, std::to_underlying(Result))
        return nullptr;
    }

    for (auto const& Clip: Library->Clips)
    {
        LOG_VERBOSE(LogRhi, "[{}]: Loaded animation [{}] of [{:.3f}] seconds with [{}] channels."
            , Normalized, Clip->Name, Clip->Duration, Clip->Channels.size())
    }

    Loaded.emplace(Normalized, Library);
    return Library;
}

void Jafg::JMeshSubsystem::DeferRelease(TArray<rhi::mapped_device_buffer> Buffers) const
{
    if (Buffers.empty())
    {
        return;
    }
    check(GEngine)
    /* The frames that are in flight now finish before this many more frames started. */
    this->DeferredReleases.push_back(LDeferredRelease{
        .Frame = GEngine->FrameCount + static_cast<u64>(rhi::max_frames_in_flight) + 1u,
        .Buffers = std::move(Buffers),
        });
}

void Jafg::JMeshSubsystem::DeferRelease(std::shared_ptr<void const> Resource) const
{
    if (!Resource)
    {
        return;
    }
    check(GEngine)
    this->DeferredReleases.push_back(LDeferredRelease{
        .Frame = GEngine->FrameCount + static_cast<u64>(rhi::max_frames_in_flight) + 1u,
        .Buffers = {},
        .Resource = std::move(Resource),
        });
}

void Jafg::JMeshSubsystem::ReleaseDeferred() const noexcept
{
    check(GEngine)
    while (!this->DeferredReleases.empty() && this->DeferredReleases.front().Frame <= GEngine->FrameCount)
    {
        this->DeferredReleases.pop_front();
    }
}

void Jafg::JMeshSubsystem::ReleaseAllDeferred() const noexcept
{
    this->DeferredReleases.clear();
}
