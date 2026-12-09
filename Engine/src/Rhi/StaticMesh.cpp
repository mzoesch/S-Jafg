// Copyright mzoesch. All rights reserved.

#include "Rhi/StaticMesh.h"
#include "Engine/Engine.h"
#include "Rhi/RenderInfo.h"
#include "Framework/Editor.h"
#include "Widgets/EditorFactory.h"
#include "User/UserPreferences.h"
#include "Framework/MeshSubsystem.h"
#include "Framework/ShaderSubsystem.h"
#include "Framework/TextureSubsystem.h"
#include "Framework/MaterialSubsystem.h"
#include "Framework/StaticMeshComponent.h"
#include "../Framework/PhysicsForeignCore.h"
#include "Gltf.h"
#include "UniquePositions.h"

#if JAFG_WITH_CLANG
    #pragma clang diagnostic push
    #pragma clang diagnostic ignored "-W#warnings"
    #pragma clang diagnostic ignored "-Wc++98-compat-extra-semi"
    #pragma clang diagnostic ignored "-Wcast-qual"
    #pragma clang diagnostic ignored "-Wdeprecated-literal-operator"
    #pragma clang diagnostic ignored "-Wextra-semi-stmt"
    #pragma clang diagnostic ignored "-Wformat-nonliteral"
    #pragma clang diagnostic ignored "-Wmissing-format-attribute"
    #pragma clang diagnostic ignored "-Wold-style-cast"
    #pragma clang diagnostic ignored "-Wtautological-type-limit-compare"
    #pragma clang diagnostic ignored "-Wunused-function"
#endif /* JAFG_WITH_CLANG */
#if JAFG_WITH_GCC
    #pragma GCC diagnostic push
    #pragma GCC diagnostic ignored "-Wunused-function"
#endif /* JAFG_WITH_GCC */
    #define TINYOBJLOADER_IMPLEMENTATION
    #include <tiny_obj_loader.h>
#if JAFG_WITH_CLANG
    #pragma clang diagnostic pop
#endif /* JAFG_WITH_CLANG */
#if JAFG_WITH_GCC
    #pragma GCC diagnostic pop
#endif /* JAFG_WITH_GCC */

namespace
{

Jafg::LVertexInputRegistrator<Jafg::LStaticMesh::Vertex> _{};

#if JAFG_WITH_EDITOR
//#
//# Whether #JMeshSubsystem::LoadMesh can load the file. It is fatal for files that do not have exactly one mesh.
//# Allocates the meshes of the file, but loads none of them. Logged, if not.
//#
NODISCARD bool HasSingleMesh(Jafg::JMeshSubsystem const& Meshes, Jafg::LPluginInfo Namespace, LStringView Path)
{
    auto const Scene{Meshes.LoadScene(Namespace, Path, {}, Jafg::EStaticMeshStateBits::None)};
    if (!Scene)
    {
        LOG_ERROR(LogEditor, "[{}]: Failed to read the file: [{}]. Discarding request.", Path, std::to_underlying(Scene.error()))
        return false;
    }

    std::unordered_set<Jafg::LStaticMesh const*> Unique;
    auto const Walk{[&Unique](this auto const& Self, TArray<Jafg::LMeshSceneNode> const& Nodes) -> void
    {
        for (auto const& Node: Nodes)
        {
            if (Node.Mesh)
            {
                Unique.insert(Node.Mesh.get());
            }
            Self(Node.Children);
        }
    }};
    Walk(Scene->Nodes);

    if (Unique.size() != 1uz)
    {
        LOG_ERROR(LogEditor, "[{}]: Expected exactly one mesh, but the file has [{}]. Discarding request.", Path, Unique.size())
        return false;
    }
    return true;
}
#endif /* JAFG_WITH_EDITOR */

} /* ~Namespace <Anonymous> */

#if JAFG_WITH_EDITOR
template<>
Jafg::Detail::LNodeFactoryBase Jafg::GetEditorNode<Jafg::LStaticMeshRef>(TEditorNodeCreateInfo<LStaticMeshRef> const& Info) noexcept
{
    auto& Prefs{GetSingleton<JUserPreferences>()};

    struct RowState final: LEditorRowStateExt
    {
        LStaticMeshRef* Field{};
        JCxxClass* Owner{};
        std::optional<LStaticMeshRef> Default;
        EJxxFieldFlags Flags{ EJxxFieldBits::Identity };

        WEditableTextButton* Source{};
        //# The mesh that the row shows. The field may also change elsewhere. Weak, to not keep old meshes alive.
        std::weak_ptr<LStaticMesh> Displayed;

        NODISCARD static LString Describe(LStaticMeshRef const& Mesh)
        {
            return Mesh ? algo::sprintf("{}", Mesh->GetSource()) : LString{"<not-set>"};
        }

        NODISCARD bool IsResettable() const
        {
            check(this->Field)
            return JxxFieldBits::IsEditorEditable(this->Flags) && this->Default && *this->Field != *this->Default;
        }

        void Refresh()
        {
            check(this->Field && this->Source && this->ResetButton)
            if (std::owner_less<>{}(this->Displayed, *this->Field) || std::owner_less<>{}(*this->Field, this->Displayed))
            {
                this->Displayed = *this->Field;
                this->Source->SetContent(Describe(*this->Field));
            }
            if (bool const bResettable{this->IsResettable()}; bResettable != this->ResetButton->IsEnabled())
            {
                this->ResetButton->SetEnabled(bResettable);
            }
        }

        void Set(LStaticMeshRef Mesh)
        {
            check(this->Field)
            if (auto* Comp{DynamicCast<AStaticMeshComponent>(this->Owner)})
            {
                /* Keeps the bounds of the component in sync. */
                Comp->SetMesh(std::move(Mesh));
            }
            else
            {
                *this->Field = std::move(Mesh);
            }
            this->Refresh();
        }
    };

    auto SharedState{std::make_shared<RowState>()};
    SharedState->Field = &Info.Field;
    SharedState->Owner = Info.Owner;
    SharedState->Default = Info.Default;
    SharedState->Flags = Info.Flags;
    SharedState->Displayed = Info.Field;

    if (Info.UpdateValue)
    {
        check(!*Info.UpdateValue)
        *Info.UpdateValue = [SharedState]
        {
            SharedState->Refresh();
        };
    }

    return NewNode(Info.Viewport).Class<WHParent>()
        .Anchor(EAnchor::HFill)
        .Space(1_spt)
        .Tooltip(LString{Info.RecordTooltip})
    [
        EditorComponentLabel(Info.Flags, Info.Viewport, LString{Info.RecordName}, SharedState)
        + EditorComponentContentWrapper(Info.Flags, Info.Viewport, SharedState)
        [
            NewNode(Info.Viewport).Class<WHParent>()
                .Anchor(EAnchor::Fill)
            [
                NewNode(Info.Viewport).Class<WEditableTextButton>().SaveTo(&SharedState->Source)
                    .Anchor(EAnchor::HFill)
                    .Palette(*Prefs.InputPaletteSolid)
                    .Content(RowState::Describe(Info.Field))
                    .OnContentCommitted([SharedState](WEditableTextButton& Self, LString const& Content, ETextCommit Commit)
                    {
                        /* Only shows the source (and lets it be copied). Typed text is discarded. */
                        Self.SetContent(RowState::Describe(*SharedState->Field));
                    })
                + NewNode(Info.Viewport).Class<WTextButtonIconizedDouble>()
                    .Palette(*Prefs.SecondaryPaletteSolid)
                    .InAllBrushes<&LBoxBrush::Padding>(Prefs.InputPadding)
                    .Content("Browse")
                    .LeftIcon({JafgInfo, "Icons/DirectorySearch"})
                    .Enabled(JxxFieldBits::IsEditorEditable(Info.Flags))
                    .OnKeyEventFocused([SharedState](WNode& Self, LNodeKeyEventInfo const& Info, LKeyEvent const& Event)
                    {
                        if (!Event.Is<ERawInputStateBits::Release>(ELogicalKey::LeftMouseButton) || !Self.AabbTest(Info))
                        {
                            return LNodeReply::Unhandled();
                        }

                        check(GEngine && SharedState->Field)
                        LStaticMesh const* Current{SharedState->Field->get()};

                        LPath DefaultPath;
                        if (Current && !Current->GetPath().empty() && Current->GetPath().has_parent_path())
                        {
                            DefaultPath = Current->GetPath().parent_path();
                        }
                        else
                        {
                            DefaultPath = **JafgInfo;
                        }

                        auto const AbsolutePath{Info.Viewport.GetSurface().OpenBlockingDialogForFile({
                            .Filters = {FileDialogFilterPresets::Models}
                            }, DefaultPath)};
                        if (!AbsolutePath)
                        {
                            LOG_INFO(LogEditor, "Mesh selection cancelled. No path provided. Discarding request.")
                            return LNodeReply::Handled();
                        }
                        LOG_VERBOSE(LogEditor, "Selected path: [{}].", *AbsolutePath)

                        if (!Detail::LPluginInfoRegistry::FindContaining(*AbsolutePath))
                        {
                            LOG_ERROR(LogEditor, "[{}]: Path is not inside the content dir of any namespace. Discarding request.", *AbsolutePath)
                            return LNodeReply::Handled();
                        }
                        auto const [Namespace, Path]{SplitIntoNamespace(*AbsolutePath)};

                        auto const& Meshes{*GEngine->GetSubsystemChecked<JMeshSubsystem>()};
                        if (!::HasSingleMesh(Meshes, Namespace, Path))
                        {
                            return LNodeReply::Handled();
                        }

                        /* The component draws it. And keep what else the current mesh was brought to (e.g., the convex hull). */
                        EStaticMeshState State{EStaticMeshStateBits::Device};
                        if (Current && Current->IsOnHost())
                        {
                            State |= EStaticMeshStateBits::Host;
                        }
                        if (Current && Current->HasConvex())
                        {
                            State |= EStaticMeshStateBits::Convex;
                        }

                        SharedState->Set(Meshes.LoadMesh(Namespace, Path, State));
                        return LNodeReply::Handled();
                    })
            ]
        ]
        + EditorResetButton(Info.Flags, Info.Viewport, SharedState->IsResettable(), [SharedState](WButton& Self)
        {
            check(SharedState->Default)
            SharedState->Set(*SharedState->Default);
        }, LEditorRowState::Lambda<WButton>(SharedState)).SaveTo(&SharedState->ResetButton)
    ];
}
#endif /* JAFG_WITH_EDITOR */

Jafg::LStaticMesh::EResult Jafg::LStaticMesh::BringToState(EStaticMeshState State)
{
    return this->BringToState(State, [this](TArray<HostMesh>& Out) -> EResult
    {
        return this->PullHostFromSource(Out);
    });
}

Jafg::LStaticMesh::EResult Jafg::LStaticMesh::BringToState(EStaticMeshState State, LPullHost const& PullHost)
{
    bool const bWasOnHost{this->IsOnHost()};
    bool const bNeedsHost{
           (State & EStaticMeshStateBits::Host)
        || ((State & EStaticMeshStateBits::Device) && !this->IsOnDevice())
        || ((State & EStaticMeshStateBits::Convex) && !this->HasConvex())
        || ((State & EStaticMeshStateBits::Triangles) && !this->HasTraceGeometry())
        };

    if (bNeedsHost && !bWasOnHost)
    {
        if (auto Result{this->LoadToHost(false, PullHost)}; Result != EResult::Success)
        {
            return Result;
        }
    }
    if ((State & EStaticMeshStateBits::Convex) && !this->HasConvex())
    {
        this->ReloadConvex();
    }
    if ((State & EStaticMeshStateBits::Triangles) && !this->HasTraceGeometry())
    {
        this->BuildTraceGeometry();
    }
    if ((State & EStaticMeshStateBits::Device) && !this->IsOnDevice())
    {
        this->LoadToDevice();
    }
    /* Host memory is orphaned if it was neither requested now nor by another client before. */
    if (!(State & EStaticMeshStateBits::Host) && !bWasOnHost)
    {
        this->FreeFromHost();
    }

    return EResult::Success;
}

#if JAFG_WITH_EDITOR
void Jafg::LStaticMesh::Reload(EStaticMeshState State)
{
    if (State & EStaticMeshStateBits::Host || State & EStaticMeshStateBits::Device)
    {
        if (auto Result{this->LoadToHost(!!(State & EStaticMeshStateBits::Convex))}; Result != EResult::Success)
        {
            LOG_FATAL(LogRhi, "[{}]: Failed to load mesh to host: {}.", this->Source, std::to_underlying(Result))
        }
    }
    else if (!!(State & EStaticMeshStateBits::Convex))
    {
        this->ReloadConvex();
    }

    if (State & EStaticMeshStateBits::Device)
    {
        this->LoadToDevice();
        if (!(State & EStaticMeshStateBits::Host))
        {
            this->FreeFromHost();
        }
    }
}
#endif /* JAFG_WITH_EDITOR */

Jafg::LStaticMesh::EResult Jafg::LStaticMesh::PullHostFromSource(TArray<HostMesh>& Out) const
{
    if (!is_regular_file(this->AbsolutePath))
    {
        return EResult::FileNotFound;
    }

    Gltf::LModel Model;
    if (auto Result{Gltf::Parse(this->AbsolutePath, Model)}; Result != EResult::Success)
    {
        return Result;
    }

    return Gltf::PullMesh(Model, this->AbsolutePath, this->Source.MeshIdx, Out);
}

Jafg::LStaticMesh::EResult Jafg::LStaticMesh::LoadToHost(bool bLoadConvex)
{
    return this->LoadToHost(bLoadConvex, [this](TArray<HostMesh>& Out) -> EResult
    {
        return this->PullHostFromSource(Out);
    });
}

Jafg::LStaticMesh::EResult Jafg::LStaticMesh::LoadToHost(bool bLoadConvex, LPullHost const& PullHost)
{
    STAT_FUNCTION()

    check(!this->Source.Path.empty())
    LOG_VERBOSE(LogRhi, "[{}]: Loading static mesh.", this->Source)

    /* Pulled aside first. A failed reload keeps the current host data. */
    TArray<HostMesh> Meshes;
    if (auto Result{PullHost(Meshes)}; Result != EResult::Success)
    {
        return Result;
    }
    if (Meshes.empty())
    {
        return EResult::Empty;
    }

    if (this->IsOnHost())
    {
        LOG_VERBOSE(LogRhi, "[{}]: Already loaded to host. Reloading.", this->Source)
    }
    if (this->Source.MeshIdx && this->IsOnDevice() && this->DeviceMeshes.front().Name != Meshes.front().Name)
    {
        LOG_WARNING(LogRhi, "[{}]: The mesh index now refers to [{}] instead of [{}]. Did a re-export reorder the meshes?"
            , this->Source, Meshes.front().Name, this->DeviceMeshes.front().Name)
    }

    this->HostMeshes = std::move(Meshes);
    check(this->IsOnHost())

    this->PrimitiveMaterialNames.clear();
    for (auto const& Mesh: this->HostMeshes)
    {
        for (auto const& Primitive: Mesh.Primitives)
        {
            this->PrimitiveMaterialNames.push_back(Primitive.MaterialName);
        }
    }

    /* All primitives of all meshes share the space of this mesh. */
    {
        TArray<LCurvaturePrimitive> CurvaturePrimitives;
        for (auto& Mesh: this->HostMeshes)
        {
            for (auto& Primitive: Mesh.Primitives)
            {
                CurvaturePrimitives.push_back({.Vertices = Primitive.Vertices, .Indices = Primitive.Indices});
            }
        }
        ComputeVertexCurvature(CurvaturePrimitives);
    }
    if constexpr (LogRhi.CompilesFor<ELogVerbosity::Trace>)
    {
        std::stringstream SS;
        SS << "Meshes: " << this->HostMeshes.size() << "\n";
        for (auto const& Mesh: this->HostMeshes)
        {
            SS << "  Mesh: " << Mesh.Name << ", Primitives: " << Mesh.Primitives.size() << "\n";
            for (auto const& Primitive: Mesh.Primitives)
            {
                SS << "    Primitive: Vertices: " << Primitive.Vertices.size() << ", Indices: " << Primitive.Indices.size() << "\n";
            }
        }
        LOG_TRACE(LogRhi, "[{}]: {}", this->Source, SS.str())
    }

    {
        STAT_NAMED_ZONE(__CalculatingAabb, "LoadToHost::CalculatingAabb")
        this->Aabb.min = this->HostMeshes[0].Primitives[0].Vertices[0].Position;
        this->Aabb.max = this->HostMeshes[0].Primitives[0].Vertices[0].Position;
        for (auto& Mesh: this->HostMeshes)
        {
            for (auto const& Primitive: Mesh.Primitives)
            {
                for (auto const& Vertex: Primitive.Vertices)
                {
                    this->Aabb.min = maths::min(this->Aabb.min, Vertex.Position);
                    this->Aabb.max = maths::max(this->Aabb.max, Vertex.Position);
                }
            }
        }
    }

#if JAFG_WITH_EDITOR
    this->BuildTraceGeometry();
#endif /* JAFG_WITH_EDITOR */

    if (bLoadConvex)
    {
        this->ReloadConvex();
    }

    return EResult::Success;
}

void Jafg::LStaticMesh::BuildTraceGeometry()
{
    STAT_FUNCTION()
    check(this->IsOnHost())

    this->TracePositions.clear();
    this->TraceTexCoords.clear();
    this->TraceIndices.clear();

    {
        size_t NumPositions{0};
        size_t NumIndices{0};
        for (auto const& Mesh: this->HostMeshes)
        {
            for (auto const& Primitive: Mesh.Primitives)
            {
                NumPositions += Primitive.Vertices.size();
                NumIndices += Primitive.Indices.size();
            }
        }
        this->TracePositions.reserve(NumPositions);
        this->TraceTexCoords.reserve(NumPositions);
        this->TraceIndices.reserve(NumIndices);
    }

    for (auto const& Mesh: this->HostMeshes)
    {
        for (auto const& Primitive: Mesh.Primitives)
        {
            auto const Base{static_cast<u32>(this->TracePositions.size())};
            for (auto const& Vertex: Primitive.Vertices)
            {
                this->TracePositions.push_back(Vertex.Position);
                this->TraceTexCoords.push_back(Vertex.TexCoord);
            }
            for (auto Idx{0uz}; Idx + 2 < Primitive.Indices.size(); Idx += 3)
            {
                u32 const A{Primitive.Indices[Idx + 0]};
                u32 const B{Primitive.Indices[Idx + 1]};
                u32 const C{Primitive.Indices[Idx + 2]};
                if (A >= Primitive.Vertices.size() || B >= Primitive.Vertices.size() || C >= Primitive.Vertices.size())
                {
                    /* Malformed. Index values are not validated when parsing. */
                    continue;
                }
                this->TraceIndices.push_back(Base + A);
                this->TraceIndices.push_back(Base + B);
                this->TraceIndices.push_back(Base + C);
            }
        }
    }
}

std::optional<f32> Jafg::LStaticMesh::TraceTriangles(LVec3F const& Origin, LVec3F const& Direction, f32 MaxParameter) const noexcept
{
    if (auto const Hit{this->TraceTrianglesWithTexCoord(Origin, Direction, MaxParameter)})
    {
        return Hit->Parameter;
    }
    return {};
}

std::optional<Jafg::LStaticMesh::LTraceHit> Jafg::LStaticMesh::TraceTrianglesWithTexCoord(LVec3F const& Origin, LVec3F const& Direction, f32 MaxParameter) const noexcept
{
    STAT_FUNCTION()

    /* Moeller-Trumbore. Brute force; fine for single traces like clicks. */
    std::optional<LTraceHit> Closest;
    f32 Best{MaxParameter};
    for (auto Idx{0uz}; Idx + 2 < this->TraceIndices.size(); Idx += 3)
    {
        LVec3F const& A{this->TracePositions[this->TraceIndices[Idx + 0]]};
        LVec3F const& B{this->TracePositions[this->TraceIndices[Idx + 1]]};
        LVec3F const& C{this->TracePositions[this->TraceIndices[Idx + 2]]};

        LVec3F const E1{B - A};
        LVec3F const E2{C - A};
        LVec3F const P{maths::cross(Direction, E2)};
        f32 const Det{maths::dot(E1, P)};
        if (maths::abs(Det) < std::numeric_limits<f32>::min())
        {
            /* Parallel to the triangle (or degenerate). */
            continue;
        }
        f32 const InvDet{1.0f / Det};

        LVec3F const S{Origin - A};
        f32 const U{maths::dot(S, P) * InvDet};
        if (U < 0.0f || U > 1.0f)
        {
            continue;
        }
        LVec3F const Q{maths::cross(S, E1)};
        f32 const V{maths::dot(Direction, Q) * InvDet};
        if (V < 0.0f || U + V > 1.0f)
        {
            continue;
        }

        if (f32 const T{maths::dot(E2, Q) * InvDet}; T >= 0.0f && T <= Best)
        {
            Best = T;
            /* U and V weigh the second and the third corner. */
            LVec2F TexCoord{0.0f};
            if (this->TraceTexCoords.size() == this->TracePositions.size())
            {
                TexCoord = this->TraceTexCoords[this->TraceIndices[Idx + 0]] * (1.0f - U - V)
                    + this->TraceTexCoords[this->TraceIndices[Idx + 1]] * U
                    + this->TraceTexCoords[this->TraceIndices[Idx + 2]] * V;
            }
            Closest = LTraceHit{.Parameter = T, .TexCoord = TexCoord};
        }
    }

    return Closest;
}

void Jafg::LStaticMesh::ReloadConvex()
{
    STAT_CUSTOM_ZONE_FMT("ReloadConvex::{}", this->Source)

    this->FreeConvex();

    bool const bWasOnHost{this->IsOnHost()};
    if (!bWasOnHost)
    {
        LOG_VERBOSE(LogRhi, "[{}]: Not on host. Temporarily loading from secondary storage to build convex hull.", this->Source)
        if (auto Result{this->LoadToHost(false)}; Result != EResult::Success)
        {
            LOG_FATAL(LogRhi, "[{}]: Failed to load to host for convex hull generation: [{}]."
                , this->Source, std::to_underlying(Result))
        }
    }

    std::size_t VertexCount{};
    if constexpr (LogRhi.CompilesFor<ELogVerbosity::Verbose>)
    for (auto const& Mesh: this->HostMeshes)
    {
        for (auto const& Primitive: Mesh.Primitives)
        {
            VertexCount += Primitive.Vertices.size();
        }
    }
    /* Duplicates do not change the hull, but make building it a lot slower. */
    JPH::Array<JPH::Vec3> const Positions{Detail::GatherUniquePositions(this->HostMeshes)};

    if (!bWasOnHost)
    {
        this->FreeFromHost();
    }

    char const* Error{nullptr};
    JPH::ConvexHullBuilder Builder{Positions};
    auto const Result{Builder.Initialize(this->MaxConvexVertices, this->ConvexTolerance, Error)};
    if (Result == JPH::ConvexHullBuilder::EResult::MaxVerticesReached)
    {
        LOG_TRACE(LogRhi, "[{}]: Convex hull reached the max vertex count of [{}]. The hull is an approximation."
            , this->Source, this->MaxConvexVertices
            )
    }
    else if (Result != JPH::ConvexHullBuilder::EResult::Success)
    {
        if (Result == JPH::ConvexHullBuilder::EResult::TooFewPoints)
        {
            LOG_FATAL(LogRhi, "[{}]: Failed to build convex hull. The mesh has too few points: [{}]."
                , this->Source, Error ? Error : "Unknown error."
                )
        }
        if (Result == JPH::ConvexHullBuilder::EResult::TooFewFaces)
        {
            LOG_FATAL(LogRhi, "[{}]: Failed to build convex hull. The mesh has too few faces: [{}]."
                , this->Source, Error ? Error : "Unknown error."
                )
        }
        if (Result == JPH::ConvexHullBuilder::EResult::Degenerate)
        {
            LOG_FATAL(LogRhi, "[{}]: Failed to build convex hull. The mesh is degenerate: [{}]."
                , this->Source, Error ? Error : "Unknown error."
                )
        }
        LOG_FATAL(LogRhi, "[{}]: Failed to build convex hull. Unknown error: [{}]."
            , this->Source, Error ? Error : "Unknown error."
            )
    }

    TArray<u8> bUsed(Positions.size(), 0);
    for (JPH::ConvexHullBuilder::Face const* Face: Builder.GetFaces())
    {
        if (Face->mRemoved)
        {
            continue;
        }

        JPH::ConvexHullBuilder::Edge const* Edge{Face->mFirstEdge};
        do
        {
            if (bUsed[Edge->mStartIdx] == 0)
            {
                bUsed[Edge->mStartIdx] = 1;
                JPH::Vec3 const& P{Positions[Edge->mStartIdx]};
                this->ConvexHull.emplace_back(P.GetX(), P.GetY(), P.GetZ());
            }
            Edge = Edge->mNextEdge;
        }
        while (Edge != Face->mFirstEdge);
    }

    LOG_VERBOSE(LogRhi, "[{}]: Built convex hull with [{}] vertices from [{}] vertices ([{}] unique positions)."
        , this->Source, this->ConvexHull.size(), VertexCount, Positions.size()
        )

    if (!this->HasConvex())
    {
        LOG_FATAL(LogRhi, "[{}]: Failed to build convex hull from [{}] vertices."
            , this->Source, Positions.size()
            )
    }
}

void Jafg::LStaticMesh::LoadToDevice()
{
    LOG_TRACE(LogRhi, "[{}]: Loading to device.", this->Source)
    check(this->IsOnHost())

    if (this->IsOnDevice())
    {
        LOG_TRACE(LogRhi, "[{}]: Already loaded to device. Reloading.", this->Source)
        this->FreeFromDevice();
    }
    check(this->DeviceMeshes.empty())

    for (auto const& HostMesh: this->HostMeshes)
    {
        auto& DeviceMesh{this->DeviceMeshes.emplace_back(HostMesh.Name)};
        for (auto const& HostPrimitive: HostMesh.Primitives)
        {
            auto& DevicePrimitive{DeviceMesh.Primitives.emplace_back()};
            DevicePrimitive.Vertices = Detail::GMutableEngine->GetLocalEgo().GetFrontend().Vk_StageBuffer(LStageBufferCreateInfo::Vertex({
                .BufferCopy = vk::BufferCopy{0, 0, sizeof(decltype(HostPrimitive.Vertices)::value_type) * HostPrimitive.Vertices.size()},
                .Data = HostPrimitive.Vertices.data(),
                }));
            DevicePrimitive.Indices = Detail::GMutableEngine->GetLocalEgo().GetFrontend().Vk_StageBuffer(LStageBufferCreateInfo::Index({
                .BufferCopy = vk::BufferCopy{0, 0, sizeof(decltype(HostPrimitive.Indices)::value_type) * HostPrimitive.Indices.size()},
                .Data = HostPrimitive.Indices.data(),
                }));
            DevicePrimitive.IndexCount = static_cast<u32>(HostPrimitive.Indices.size());
        }
    }
}

Jafg::LMaterialInstance const& Jafg::GetPreferredMaterialInstance(LActorRenderInfo const& Info, LMaterialInstance const* Owned) noexcept
{
    LMaterialInstance const* InstancePtr{};
    if (Info.PreferredMaterial)
    {
        InstancePtr = &*Info.PreferredMaterial;
    }
    else if (Info.UserPreferences.EditorMeshMaterialPreference)
    {
        InstancePtr = &**Info.UserPreferences.EditorMeshMaterialPreference;
    }
    else if (Owned)
    {
        InstancePtr = Owned;
    }
    else
    {
        LOG_FATAL(LogRhi, " No material given.")
    }
    check(InstancePtr)

    return *InstancePtr;
}

void Jafg::BindActorMeshMaterial(LActorRenderInfo const& Info, LWorldTrans const& Transform, std::variant<LMaterialInstance const*,LPbrMaterialInstance const*> InstanceVariant)
{
    if (std::holds_alternative<LMaterialInstance const*>(InstanceVariant))
    {
        check(std::get<LMaterialInstance const*>(InstanceVariant))
        BindActorMeshMaterial(Info, Transform, *std::get<LMaterialInstance const*>(InstanceVariant), rhi::invalid_resource_index);
    }
    else if (std::holds_alternative<LPbrMaterialInstance const*>(InstanceVariant))
    {
        auto const* Pbr{std::get<LPbrMaterialInstance const*>(InstanceVariant)};
        check(Pbr && Pbr->Instance)
        BindActorMeshMaterial(Info, Transform, *Pbr->Instance, Pbr->GetBindlessIndex());
    }
    else
    {
        std::unreachable();
    }
}

LWorldVec3 Jafg::GetWorldCenter(LWorldAabb3 const& Aabb, LWorldTrans const& Transform) noexcept
{
    if (Aabb.empty())
    {
        return Transform.t;
    }
    LVec3F const Local{Aabb.center()};
    return Transform.t + LWorldVec3{Transform.r * (Transform.s * Local)};
}

void Jafg::DrawWithPbrMaterial(LActorRenderInfo const& Info, LPbrMaterialInstance const& Pbr, LWorldVec3 const& Center
    , TFunction2<void(LActorRenderInfo const& Info, LMaterialInstance const& Instance)> Draw)
{
    DrawWithPbrMaterial(Info, Pbr.GetDrawPlan(), Center, std::move(Draw));
}

void Jafg::DrawWithPbrMaterial(LActorRenderInfo const& Info, LPbrDrawPlan const& Plan, LWorldVec3 const& Center
    , TFunction2<void(LActorRenderInfo const& Info, LMaterialInstance const& Instance)> Draw)
{
    check(Draw)
    check(Plan.Front)
    if (!Plan.bTranslucent || !Info.bDeferTranslucent)
    {
        if (Plan.Back)
        {
            Draw(Info, *Plan.Back);
        }
        Draw(Info, *Plan.Front);
        return;
    }

    LWorldVec3 const ToEye{Center - Info.PerspectiveEye.translation};
    Info.TranslucentDraws.push_back({
        .DistanceSqr = static_cast<f64>(maths::dot(ToEye, ToEye)),
        .bThickness = Plan.bThickness,
        /* The plan points into the materials of the instance, which the drawable keeps alive during the draw. */
        .Draw = [Plan, Draw=std::move(Draw)](LActorRenderInfo const& Info, LMaterialInstance const* Override) mutable
        {
            if (Override)
            {
                Draw(Info, *Override);
                return;
            }
            if (Plan.Back)
            {
                Draw(Info, *Plan.Back);
            }
            Draw(Info, *Plan.Front);
        },
        });
}

namespace
{

//# Draws the mesh of a packet with the given instance.
void RecordMeshGeometry(Jafg::LActorRenderInfo const& Info, Jafg::LDrawPacket const& Packet, Jafg::LMaterialInstance const& Instance)
{
#if JAFG_WITH_EDITOR
    /* Ok, but only in the editor. Else we should cull this comp from rendering beforehand; because performance. */
    if (!Packet.Mesh->IsOnDevice())
    {
        return;
    }
#endif /* !JAFG_WITH_EDITOR */
    check(Packet.Mesh->IsOnDevice())

    /* The preferred material (e.g., of the shadows) might still want to know the pbr material. */
    Jafg::BindActorMeshMaterial(Info, Packet.Model, Instance
        , Packet.Pbr ? Packet.Pbr->GetBindlessIndex() : rhi::invalid_resource_index);
    Info.SetPolygonMode(Info.DefaultPerspectivePolygonMode);
    if (Packet.Primitive == Jafg::LDrawPacket::AllPrimitives)
    {
        Packet.Mesh->DrawIndexed(Info);
    }
    else
    {
        Packet.Mesh->DrawPrimitive(Info, Packet.Primitive);
    }
}

} /* ~Namespace <Anonymous> */

void Jafg::RecordMeshDraw(LActorRenderInfo const& Info, LDrawPacket const& Packet)
{
    check(!Packet.IsCustom())

    LMaterialInstance const& Preferred{GetPreferredMaterialInstance(Info, Packet.Instance)};
    if (Packet.Pbr && Packet.Instance == &Preferred)
    {
        check(Packet.Pbr->Instance.get() == Packet.Instance)
        /* The packet lives in the draw list, which outlives the draw of the world. */
        DrawWithPbrMaterial(Info, Packet.Plan, Packet.Center, [Packet=&Packet](LActorRenderInfo const& Info, LMaterialInstance const& Instance)
        {
            RecordMeshGeometry(Info, *Packet, Instance);
        });
    }
    else
    {
        RecordMeshGeometry(Info, Packet, Preferred);
    }
}

void Jafg::BindActorMeshMaterial(LActorRenderInfo const& Info, LWorldTrans const& Transform, LMaterialInstance const& Instance, rhi::resource_index_t PbrMaterial)
{
    BindActorMeshMaterial(Info, LMat4F{maths::model(Transform)}, Instance, PbrMaterial);
}

void Jafg::BindActorMeshMaterial(LActorRenderInfo const& Info, LMat4F const& Model, LMaterialInstance const& Instance, rhi::resource_index_t PbrMaterial)
{
    check(Instance.Material.get())

    auto& Bound{Info.Bound};
    auto& Material{*Instance.Material};

    /* Everything but the push constants is the same for all draws with the same instance. */
    if (!Bound.bTrack || Bound.Instance != &Instance)
    {
        auto& Pipeline{Material.Pipeline};
        auto& Shader{Material.Template.my_shader};

        std::array<vk::DescriptorSet, rhi::bound_descriptor_set_limit> DescriptorSetsToBind{};
        u32 NumDescriptorSets{0};
        for (auto It{Shader.begin_space()}; It != Shader.end_space(); ++It)
        {
            checkCode
            (
                if (*It >= rhi::bound_descriptor_set_limit)
                {
                    LOG_FATAL(LogRhi, "Expected at most [{}] descriptor sets to bind. But got [{}].", rhi::bound_descriptor_set_limit, *It)
                }
            )

            if (auto* Set{Instance.Vk_FindUniqueDescriptorSet(*It, Info.Frame)}; Set)
            {
                DescriptorSetsToBind[*It] = **Set;
            }
            else
            {
                if (auto* Attribute{It->find_user_attribute("Shared", 1uz)}; Attribute != nullptr)
                {
                    if (auto Set{Info.Sets.find(Attribute->front())}; Set != Info.Sets.end())
                    {
                        check(DescriptorSetsToBind[*It] == nullptr)
                        DescriptorSetsToBind[*It] = Set->second;
                    }
                    else
                    {
                        LOG_FATAL(LogRhi, "[{}]: No descriptor set for space [{}@{}] found. Unexpected shared attribute [{}]."
                            , Shader.Identifier, *It, Info.Frame, Attribute->front())
                    }
                }
                else
                {
                    LOG_FATAL(LogRhi, "[{}]: No descriptor set for space [{}@{}] found."
                        , Shader.Identifier, *It, Info.Frame)
                }
            }

            NumDescriptorSets = maths::max(NumDescriptorSets, *It + 1);
        }

        checkCode
        (
            for (vk::DescriptorSet const& SetToBind: DescriptorSetsToBind | algo::views::take(NumDescriptorSets))
            {
                check(!!SetToBind)
            }
        )

        vk::Pipeline const PipelineHandle{*Pipeline};
        vk::PipelineLayout const Layout{*Pipeline.pipeline_layout};
        if (!Bound.bTrack || Bound.Pipeline != PipelineHandle)
        {
            Info.CommandBuffer.bindPipeline(vk::PipelineBindPoint::eGraphics, PipelineHandle);
        }
        /* Sets bound with another layout might be disturbed. */
        if (NumDescriptorSets > 0 && (!Bound.bTrack || Bound.Layout != Layout || Bound.SetCount != NumDescriptorSets
            || !std::equal(DescriptorSetsToBind.begin(), DescriptorSetsToBind.begin() + NumDescriptorSets, Bound.Sets.begin())))
        {
            Info.CommandBuffer.bindDescriptorSets2({
                /* TODO: Is this correct? The sets are vertex && fragment respectively -- not vertex | fragment. */
                .stageFlags = vk::ShaderStageFlagBits::eVertex | vk::ShaderStageFlagBits::eFragment,
                .layout = Layout,
                .firstSet = 0,
                .descriptorSetCount = NumDescriptorSets,
                .pDescriptorSets = DescriptorSetsToBind.data(),
                .dynamicOffsetCount = 0,
                .pDynamicOffsets = nullptr
                });
        }

        /* Resolved when the material was created. Every push constant of a mesh material has to be pushable. */
        for (LPushConstantProvider const* Pc: Material.PushConstants)
        {
            if (!Pc || !Pc->PushForActor)
            {
                LOG_FATAL(LogRhi, "[{}]: A push constant of the shader has no provider that can push it for actors."
                    , Shader.Identifier)
            }
        }

        Bound.Instance = &Instance;
        Bound.Pipeline = PipelineHandle;
        Bound.Layout = Layout;
        Bound.Sets = DescriptorSetsToBind;
        Bound.SetCount = NumDescriptorSets;
    }

    for (LPushConstantProvider const* Pc: Material.PushConstants)
    {
        Pc->PushForActor(Info, Material, {
            .Model = Model,
            .PbrMaterial = PbrMaterial,
            });
    }
}

void Jafg::LStaticMesh::Render(LActorRenderInfo const& Info, LWorldTrans const& Transform, std::variant<LMaterialInstance const*,LPbrMaterialInstance const*> InstanceVariant) const
{
#if JAFG_WITH_EDITOR
    /* Ok, but only in the editor. Else we should cull this comp from rendering beforehand; because performance. */
    if (!this->IsOnDevice())
    {
        return;
    }
#endif /* !JAFG_WITH_EDITOR */
    check(this->IsOnDevice())

    BindActorMeshMaterial(Info, Transform, InstanceVariant);

    Info.SetPolygonMode(Info.DefaultPerspectivePolygonMode);

    this->DrawIndexed(Info);
}

void Jafg::LStaticMesh::Render(LActorRenderInfo const& Info, LWorldTrans const& Transform, LMaterialInstance const& Instance, rhi::resource_index_t PbrMaterial) const
{
#if JAFG_WITH_EDITOR
    /* Ok, but only in the editor. Else we should cull this comp from rendering beforehand; because performance. */
    if (!this->IsOnDevice())
    {
        return;
    }
#endif /* !JAFG_WITH_EDITOR */
    check(this->IsOnDevice())

    BindActorMeshMaterial(Info, Transform, Instance, PbrMaterial);

    Info.SetPolygonMode(Info.DefaultPerspectivePolygonMode);

    this->DrawIndexed(Info);
}

void Jafg::LStaticMesh::DrawIndexed(LRenderInfo const& Info) const
{
    check(this->IsOnDevice())

    for (auto& Mesh: this->DeviceMeshes)
    {
        for (auto& Primitive: Mesh.Primitives)
        {
            check(Primitive.IndexCount > 0)
            check(*Primitive.Vertices && *Primitive.Indices)

            Info.CommandBuffer.bindVertexBuffers(0, *Primitive.Vertices, {0});
            Info.CommandBuffer.bindIndexBuffer(*Primitive.Indices, 0, vk::IndexTypeValue<decltype(this->HostMeshes[0].Primitives[0].Indices)::value_type>::value);

            Info.CommandBuffer.drawIndexed(Primitive.IndexCount, 1, 0, 0, 0);
            STAT_COUNT_DRAW_CALLS(1)
        }
    }
}

namespace
{

//# Draws one primitive of a mesh of an actor. Binds only the buffers that the pass has not bound, while it tracks them.
void DrawActorPrimitive(Jafg::LActorRenderInfo const& Info, Jafg::LStaticMesh::DevicePrimitive const& Primitive)
{
    check(Primitive.IndexCount > 0)
    check(*Primitive.Vertices && *Primitive.Indices)

    /* E.g., the same mesh of many drawables one after another. */
    auto& Bound{Info.Bound};
    if (!Bound.bTrack || Bound.VertexBuffer != *Primitive.Vertices)
    {
        Info.CommandBuffer.bindVertexBuffers(0, *Primitive.Vertices, {0});
        Bound.VertexBuffer = *Primitive.Vertices;
    }
    if (!Bound.bTrack || Bound.IndexBuffer != *Primitive.Indices)
    {
        Info.CommandBuffer.bindIndexBuffer(*Primitive.Indices, 0, vk::IndexTypeValue<decltype(Jafg::LStaticMesh::HostPrimitive::Indices)::value_type>::value);
        Bound.IndexBuffer = *Primitive.Indices;
    }

    /* Instanced only when drawn into several views at once. */
    Info.CommandBuffer.drawIndexed(Primitive.IndexCount, Info.InstanceCount, 0, 0, Info.FirstInstance);
    STAT_COUNT_DRAW_CALLS(1)
}

} /* ~Namespace <Anonymous> */

void Jafg::LStaticMesh::DrawIndexed(LActorRenderInfo const& Info) const
{
    check(this->IsOnDevice())
    check(Info.InstanceCount > 0)

    for (auto& Mesh: this->DeviceMeshes)
    {
        for (auto& Primitive: Mesh.Primitives)
        {
            ::DrawActorPrimitive(Info, Primitive);
        }
    }
}

void Jafg::LStaticMesh::DrawPrimitive(LActorRenderInfo const& Info, u32 Primitive) const
{
    check(this->IsOnDevice())
    check(Info.InstanceCount > 0)

    for (auto& Mesh: this->DeviceMeshes)
    {
        if (Primitive < Mesh.Primitives.size())
        {
            ::DrawActorPrimitive(Info, Mesh.Primitives[Primitive]);
            return;
        }
        Primitive -= static_cast<u32>(Mesh.Primitives.size());
    }
    checkNoEntry()
}

u32 Jafg::LStaticMesh::GetPrimitiveCount() const noexcept
{
    u32 Count{0};
    if (this->IsOnDevice())
    {
        for (auto const& Mesh: this->DeviceMeshes)
        {
            Count += static_cast<u32>(Mesh.Primitives.size());
        }
    }
    else
    {
        for (auto const& Mesh: this->HostMeshes)
        {
            Count += static_cast<u32>(Mesh.Primitives.size());
        }
    }
    return Count;
}
