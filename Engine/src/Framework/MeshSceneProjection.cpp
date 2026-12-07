// Copyright mzoesch. All rights reserved.

#include "Framework/MeshSceneProjection.h"
#include "Engine/World.h"
#include "Framework/Actor.h"
#include "Framework/SceneComponent.h"
#include "Framework/StaticMeshComponent.h"
#include "Framework/RigidComponent.h"
#include "Framework/MaterialSubsystem.h"
#include "Framework/Frontend.h"

TArray<Jafg::AStaticMeshComponent*> Jafg::LMeshSceneProjection::GetStaticMeshComponents() const noexcept
{
    TArray<AStaticMeshComponent*> Result;
    for (auto const& Node: this->Nodes)
    {
        if (auto* Comp{DynamicCast<AStaticMeshComponent>(Node.Component)})
        {
            Result.push_back(Comp);
        }
    }
    return Result;
}

namespace
{

NODISCARD bool IsCollisionNode(Jafg::LMeshSceneNode const& Node) noexcept
{
    return Jafg::GetMeshSceneCollisionShape(Node.Name) != Jafg::EColliderShape::None;
}

//#
//# How far the vertices of collision meshes may be off, relative to their size (e.g., 3 mm for a ramp of 3 m).
//# Primitives are exact, but meshes that were snapped to other meshes by hand are off by a little.
//#
constexpr f32 FitTolerance{1.0e-3f};
//#
//# Faces whose normals differ by less than 5 degrees are the same side of a box. Whether the mesh really is a box is
//# decided by its corners.
//#
constexpr f32 FitSameSideDot{0.9962f};
//#
//# How far the faces of a sphere must be from its center at least, relative to its radius. An icosahedron is at
//# 0.79, while a cube or an octahedron (that are no spheres) are below 0.64.
//#
constexpr f32 FitSphereFaceDistance{0.75f};

//#
//# A box that the points are the corners of. Empty if they are no box. The axes of the box are the directions of
//# its faces, so it may be rotated in any way.
//# @param Points In the space of the node, but scaled by it.
//#
NODISCARD std::optional<Jafg::LColliderPiece> FitBox(TArray<LVec3F> const& Points, TArray<u32> const& Indices, LWorldTrans const& Node) noexcept
{
    /* The three directions of the sides. Weighted by the areas of their faces, so that small faces are off less. */
    struct LSide final
    {
        LVec3F Normal;
        f32 Area;
    };
    TArray<LSide> Sides;
    for (std::size_t Idx{0}; Idx + 2 < Indices.size(); Idx += 3)
    {
        LVec3F const& A{Points[Indices[Idx + 0]]};
        LVec3F const Normal{maths::cross(Points[Indices[Idx + 1]] - A, Points[Indices[Idx + 2]] - A)};
        f32 const Length{maths::magnitude(Normal)};
        if (Length <= 0.0f)
        {
            continue;
        }

        LVec3F const Direction{Normal / Length};
        auto const It{std::ranges::find_if(Sides, [&](LSide const& Side)
        {
            return maths::abs(maths::dot(maths::normalize(Side.Normal), Direction)) >= FitSameSideDot;
        })};
        if (It != Sides.end())
        {
            /* Opposite faces point the other way. */
            It->Normal += maths::dot(It->Normal, Normal) < 0.0f ? -Normal : Normal;
            It->Area += Length;
        }
        else if (Sides.size() < 3)
        {
            Sides.push_back(LSide{.Normal = Normal, .Area = Length});
        }
        else
        {
            return {};
        }
    }
    if (Sides.size() != 3)
    {
        return {};
    }

    /* Right-handed, so that it is a rotation. The largest sides are the most exact. */
    std::ranges::sort(Sides, std::ranges::greater{}, &LSide::Area);
    LVec3F const X{maths::normalize(Sides[0].Normal)};
    LVec3F const Y{maths::normalize(Sides[1].Normal - X * maths::dot(Sides[1].Normal, X))};
    LVec3F const Z{maths::cross(X, Y)};

    LVec3F Min{std::numeric_limits<f32>::max()};
    LVec3F Max{std::numeric_limits<f32>::lowest()};
    for (LVec3F const& Point: Points)
    {
        LVec3F const Projected{maths::dot(Point, X), maths::dot(Point, Y), maths::dot(Point, Z)};
        Min = maths::min(Min, Projected);
        Max = maths::max(Max, Projected);
    }
    LVec3F const Extent{Max - Min};
    f32 const Tolerance{FitTolerance * maths::max(Extent.x, maths::max(Extent.y, Extent.z))};
    if (Extent.x <= Tolerance || Extent.y <= Tolerance || Extent.z <= Tolerance)
    {
        return {};
    }

    /* Only corners. */
    for (LVec3F const& Point: Points)
    {
        LVec3F const Projected{maths::dot(Point, X), maths::dot(Point, Y), maths::dot(Point, Z)};
        for (maths::length_t Axis{0}; Axis < 3; ++Axis)
        {
            if (maths::abs(Projected[Axis] - Min[Axis]) > Tolerance && maths::abs(Projected[Axis] - Max[Axis]) > Tolerance)
            {
                return {};
            }
        }
    }

    LVec3F const Center{(Min + Max) * 0.5f};
    LVec3F const LocalCenter{X * Center.x + Y * Center.y + Z * Center.z};
    return Jafg::LColliderPiece{
        .Shape = Jafg::EColliderShape::Box,
        .Transform = LWorldTrans{
            .t = Node.t + LWorldVec3{Node.r * LocalCenter},
            .r = maths::normalize(Node.r * LWorldQuat{glm::quat_cast(LMat3F{X, Y, Z})}),
            .s = LVec3F{1.0f},
            },
        .HalfExtent = Extent * 0.5f,
        };
}

//#
//# A sphere that the points lie on. Empty if they are no sphere: Not equally far from the center, or too few faces.
//# @param Points In the space of the node, but scaled by it.
//#
NODISCARD std::optional<Jafg::LColliderPiece> FitSphere(TArray<LVec3F> const& Points, TArray<u32> const& Indices, LWorldTrans const& Node) noexcept
{
    if (Points.empty() || Indices.empty())
    {
        return {};
    }

    LVec3F Min{std::numeric_limits<f32>::max()};
    LVec3F Max{std::numeric_limits<f32>::lowest()};
    for (LVec3F const& Point: Points)
    {
        Min = maths::min(Min, Point);
        Max = maths::max(Max, Point);
    }
    LVec3F const Center{(Min + Max) * 0.5f};

    f32 MinRadius{std::numeric_limits<f32>::max()};
    f32 MaxRadius{0.0f};
    for (LVec3F const& Point: Points)
    {
        f32 const Distance{maths::magnitude(Point - Center)};
        MinRadius = maths::min(MinRadius, Distance);
        MaxRadius = maths::max(MaxRadius, Distance);
    }
    if (MaxRadius <= 0.0f || MaxRadius - MinRadius > FitTolerance * MaxRadius)
    {
        return {};
    }

    /* The corners of a cube are equally far from its center as well. */
    for (std::size_t Idx{0}; Idx + 2 < Indices.size(); Idx += 3)
    {
        LVec3F const Centroid{(Points[Indices[Idx + 0]] + Points[Indices[Idx + 1]] + Points[Indices[Idx + 2]]) / 3.0f};
        if (maths::magnitude(Centroid - Center) < FitSphereFaceDistance * MaxRadius)
        {
            return {};
        }
    }

    return Jafg::LColliderPiece{
        .Shape = Jafg::EColliderShape::Sphere,
        .Transform = LWorldTrans{
            .t = Node.t + LWorldVec3{Node.r * Center},
            .r = Node.r,
            .s = LVec3F{1.0f},
            },
        .Radius = MaxRadius,
        };
}

//#
//# Whether every vertex lies on the same side of the plane of every face (give or take #FitTolerance). Not for meshes
//# that are hollow, dented, or several pieces. Stops at the first face that has vertices on both sides.
//#
NODISCARD bool IsConvex(TArray<LVec3F> const& Points, TArray<u32> const& Indices) noexcept
{
    LVec3F Min{std::numeric_limits<f32>::max()};
    LVec3F Max{std::numeric_limits<f32>::lowest()};
    for (LVec3F const& Point: Points)
    {
        Min = maths::min(Min, Point);
        Max = maths::max(Max, Point);
    }
    LVec3F const Extent{Max - Min};
    f32 const Tolerance{FitTolerance * maths::max(Extent.x, maths::max(Extent.y, Extent.z))};

    for (std::size_t Idx{0}; Idx + 2 < Indices.size(); Idx += 3)
    {
        LVec3F const& A{Points[Indices[Idx + 0]]};
        LVec3F const Normal{maths::cross(Points[Indices[Idx + 1]] - A, Points[Indices[Idx + 2]] - A)};
        f32 const Length{maths::magnitude(Normal)};
        if (Length <= 0.0f)
        {
            continue;
        }
        LVec3F const Direction{Normal / Length};

        bool bInFront{false};
        bool bBehind{false};
        for (LVec3F const& Point: Points)
        {
            f32 const Distance{maths::dot(Point - A, Direction)};
            bInFront = bInFront || Distance > Tolerance;
            bBehind = bBehind || Distance < -Tolerance;
            if (bInFront && bBehind)
            {
                return false;
            }
        }
    }
    return true;
}

//#
//# A piece of a collider for a collision node. Boxes and spheres are read from the mesh; the convex hull of the mesh
//# if that fails.
//#
NODISCARD Jafg::LColliderPiece MakeCollisionPiece(Jafg::LMeshSceneNode const& Node, Jafg::EColliderShape Shape, LPath const& ScenePath)
{
    check(Node.Mesh)
    Jafg::LStaticMesh& Mesh{*Node.Mesh};
    if (Shape == Jafg::EColliderShape::Triangles)
    {
        return Jafg::LColliderPiece{.Shape = Jafg::EColliderShape::Triangles, .Mesh = &Mesh, .Transform = Node.Transform};
    }

    if (!Mesh.HasTraceGeometry())
    {
        Mesh.BringToState(Jafg::EStaticMeshStateBits::Triangles);
    }

    Jafg::LColliderPiece const Convex{.Shape = Jafg::EColliderShape::Convex, .Mesh = &Mesh, .Transform = Node.Transform};
    if (Shape == Jafg::EColliderShape::Convex)
    {
        /* Scales keep meshes convex. */
        if (!::IsConvex(Mesh.GetTracePositions(), Mesh.GetTraceIndices()))
        {
            LOG_WARNING(LogPhysics, "[{}]: Collision node [{}] is not convex (or several pieces). Its convex hull fills what is hollow or in between. Split it into convex objects, or name it [{}] for its triangles."
                , ScenePath, Node.Name, Jafg::MeshSceneTrianglesPrefix
                )
        }
        return Convex;
    }
    /* The scale of the node is applied first, so that it may stretch a cube into any box. */
    LVec3F const Scale{Node.Transform.s};
    TArray<LVec3F> Points;
    Points.reserve(Mesh.GetTracePositions().size());
    for (LVec3F const& Position: Mesh.GetTracePositions())
    {
        Points.push_back(Position * Scale);
    }

    LWorldTrans const Placement{.t = Node.Transform.t, .r = Node.Transform.r, .s = LVec3F{1.0f}};
    if (Shape == Jafg::EColliderShape::Box)
    {
        if (auto Box{::FitBox(Points, Mesh.GetTraceIndices(), Placement)})
        {
            return *Box;
        }
        LOG_ERROR(LogPhysics, "[{}]: Collision node [{}] is no box (exactly the eight corners, no bevels or loop cuts). Using its convex hull."
            , ScenePath, Node.Name
            )
        return Convex;
    }

    check(Shape == Jafg::EColliderShape::Sphere)
    if (auto Sphere{::FitSphere(Points, Mesh.GetTraceIndices(), Placement)})
    {
        return *Sphere;
    }
    LOG_ERROR(LogPhysics, "[{}]: Collision node [{}] is no sphere (all vertices equally far from the center, uniform scale, at least as many faces as an icosahedron). Using its convex hull."
        , ScenePath, Node.Name
        )
    return Convex;
}

//# The collision nodes among #Nodes as pieces of a collider at the space that they are relative to.
NODISCARD TArray<Jafg::LColliderPiece> GatherCollisionPieces(TArray<Jafg::LMeshSceneNode> const& Nodes, LPath const& ScenePath)
{
    TArray<Jafg::LColliderPiece> Result;
    for (auto const& Node: Nodes)
    {
        Jafg::EColliderShape const Shape{Jafg::GetMeshSceneCollisionShape(Node.Name)};
        if (Shape == Jafg::EColliderShape::None)
        {
            continue;
        }
        if (!Node.Mesh)
        {
            LOG_WARNING(LogPhysics, "[{}]: Collision node [{}] has no mesh. Ignoring it.", ScenePath, Node.Name)
            continue;
        }
        if (!Node.Children.empty())
        {
            LOG_WARNING(LogPhysics, "[{}]: The children of collision node [{}] are ignored.", ScenePath, Node.Name)
        }
        Result.push_back(::MakeCollisionPiece(Node, Shape, ScenePath));
    }
    return Result;
}

} /* ~Namespace <Anonymous> */

Jafg::LMeshSceneProjection Jafg::ProjectMeshScene(LMeshScene const& Scene, ASceneComponent& Parent, LMeshSceneProjectionInfo const& Info /* = {} */)
{
    STAT_FUNCTION()

    check(!Info.Collision || algo::contains(std::array{EColliderShape::None, EColliderShape::Triangles, EColliderShape::Convex}, Info.Collision->Fallback))

    LMeshSceneProjection Result;
    bool bWarnedAboutMaterial{false};

    /* Materials by their names, per namespace. Null: There is none of that name (logged once). */
    JMaterialSubsystem* Materials{};
    std::unordered_map<LPluginInfo, algo::transparent_unordered_string_map<LPbrMaterialInstanceRef>> Resolved;
    auto const FindPbr{[&](LPluginInfo Namespace, LStringView Name, LStringView NodeName) -> LPbrMaterialInstanceRef
    {
        if (!Namespace || Name.empty())
        {
            return nullptr;
        }
        auto& Known{Resolved[Namespace]};
        if (auto const It{Known.find(Name)}; It != Known.end())
        {
            return It->second;
        }
        if (!Materials)
        {
            Materials = Parent.GetMutableFrontend().GetSubsystemChecked<JMaterialSubsystem>();
        }
        LPbrMaterialInstanceRef Pbr;
        if (Materials->HasPbrMaterial(Namespace, Name))
        {
            Pbr = Materials->GetPbrInstance(Namespace, Name);
        }
        else if (Name != MeshSceneDefaultMaterial)
        {
            LOG_WARNING(LogRhi, "[{}]: No pbr material [{}/{}] (first used by [{}]). Its primitives are drawn with the {}."
                , Scene.Path, *Namespace, Name, NodeName
                , Info.OverridePbrMaterialInstance || Info.OverrideMaterialInstance ? "override of the projection" : "default material")
        }
        Known.emplace(LString{Name}, Pbr);
        return Pbr;
    }};

    auto const Setup{[&](ASceneComponent& Comp, LMeshSceneNode const& Node)
    {
#if JAFG_WITH_EDITOR
        Comp.EditorName = Node.Name;
#endif /* JAFG_WITH_EDITOR */
        Comp.SetLocalTransformByTeleport(Node.Transform);
    }};

    //#
    //# A collider below #Into, from collision pieces if there are any, else from #Mesh with the fallback shape.
    //# @param Name For the editor.
    //#
    auto const MakeCollider{[&](ASceneComponent& Into, LStringView Name, TArray<LColliderPiece> const& Pieces, LStaticMesh* Mesh)
    {
        if (!Info.Collision || (Pieces.empty() && (!Mesh || Info.Collision->Fallback == EColliderShape::None)))
        {
            return;
        }

        auto& Collider{Into.EmplaceSceneComponent<AColliderComponent>([&](AColliderComponent& Comp)
        {
#if JAFG_WITH_EDITOR
            Comp.EditorName = algo::sprintf("{}_Collider", Name);
#endif /* JAFG_WITH_EDITOR */
            Comp.SetPhysicsLayer(Info.Collision->Layer);
            Comp.SetPhysicsMotion(Info.Collision->Motion);
        })};

        if (!Pieces.empty())
        {
            Collider.MakeShape(Pieces);
        }
        else
        {
            LColliderPiece const Piece{.Shape = Info.Collision->Fallback, .Mesh = Mesh};
            Collider.MakeShape(std::span{&Piece, 1});
        }
        Result.Colliders.push_back(&Collider);
    }};

    auto const Project{[&](this auto const& Self, LMeshSceneNode const& Node, ASceneComponent& Into) -> ASceneComponent&
    {
        ASceneComponent* Comp;
        if (Node.Mesh)
        {
            Comp = &Into.EmplaceSceneComponent<AStaticMeshComponent>([&](AStaticMeshComponent& Mesh)
            {
                Setup(Mesh, Node);
                Mesh.SetMesh(Node.Mesh);

                /* What the primitives without a material of their own are drawn with. */
                LPluginInfo const Namespace{Node.Mesh->GetSource().Namespace};
                LPbrMaterialInstanceRef ComponentPbr;
                if (Info.OverridePbrMaterialInstance)
                {
                    ComponentPbr = Info.OverridePbrMaterialInstance;
                    Mesh.SetPbrMaterialInstance(ComponentPbr);
                }
                else if (Info.OverrideMaterialInstance)
                {
                    Mesh.SetMaterialInstance(Info.OverrideMaterialInstance);
                }
                else if ((ComponentPbr = FindPbr(Namespace, MeshSceneDefaultMaterial, Node.Name)))
                {
                    Mesh.SetPbrMaterialInstance(ComponentPbr);
                }
                else if (!Info.OnNodeProjected.IsValid() && !bWarnedAboutMaterial)
                {
                    bWarnedAboutMaterial = true;
                    LOG_WARNING(LogRhi, "[{}]: No material for the static meshes of the scene: Neither an override nor [{}/{}]."
                        , Scene.Path, Namespace ? algo::sprintf("{}", *Namespace) : LString{"?"}, MeshSceneDefaultMaterial)
                }

                /* The materials the primitives name. */
                TArray<LString> const& Names{Node.Mesh->GetPrimitiveMaterialNames()};
                u32 const Count{std::min(static_cast<u32>(Names.size()), Node.Mesh->GetPrimitiveCount())};
                for (u32 Idx{0}; Idx < Count; ++Idx)
                {
                    if (LPbrMaterialInstanceRef Pbr{FindPbr(Namespace, Names[Idx], Node.Name)}; Pbr && Pbr != ComponentPbr)
                    {
                        Mesh.SetPrimitivePbrMaterialInstance(Idx, std::move(Pbr));
                    }
                }

                Info.OnNodeProjected.InvokeIfBound(Mesh, Node);
            });
        }
        else
        {
            Comp = &Into.EmplaceSceneComponent<ASceneComponent>([&](ASceneComponent& Empty)
            {
                Setup(Empty, Node);
                /* Plain scene components render nothing themselves, but their children. */
                Empty.SetShouldRender(true);
                Info.OnNodeProjected.InvokeIfBound(Empty, Node);
            });
        }
        check(Comp)

        Result.Nodes.push_back(LMeshSceneProjection::LNode{.NodeIdx = Node.NodeIdx, .Name = Node.Name, .Component = Comp});
        MakeCollider(*Comp, Node.Name, ::GatherCollisionPieces(Node.Children, Scene.Path), Node.Mesh ? &*Node.Mesh : nullptr);
        for (auto const& Child: Node.Children)
        {
            if (!::IsCollisionNode(Child))
            {
                Self(Child, *Comp);
            }
        }
        return *Comp;
    }};

    Result.Roots.reserve(Scene.Nodes.size());
    for (auto const& Root: Scene.Nodes)
    {
        if (!::IsCollisionNode(Root))
        {
            Result.Roots.push_back(&Project(Root, Parent));
        }
    }
    /* Collision of the scene itself. */
    MakeCollider(Parent, Scene.Path.stem().string(), ::GatherCollisionPieces(Scene.Nodes, Scene.Path), nullptr);

    return Result;
}

Jafg::AActor& Jafg::SpawnMeshScene(
      LMeshScene const& Scene
    , LWorld& World
    , LWorldTrans const& Transform
    , std::optional<LMeshSceneRigidInfo> const& Rigid /* = LMeshSceneRigidInfo{} */
    , LMeshSceneProjectionInfo const& Info /* = {} */
    , LMeshSceneProjection* OutProjection /* = nullptr */
    )
{
    STAT_FUNCTION()
    check(!Rigid || Rigid->bMakeConvex || !Rigid->AddToSimulation)

    LMeshSceneProjection Projection;
    ARigidComponent* RigidRoot{};

    AActor& Actor{*SpawnDeferredObject(TWorldStaticInit<AActor>{World})([&](AActor& Spawned)
    {
#if JAFG_WITH_EDITOR
        Spawned.EditorName = Scene.Path.stem().string();
#endif /* JAFG_WITH_EDITOR */

        ASceneComponent* Root;
        if (Rigid)
        {
            RigidRoot = &Spawned.EmplaceRootComponent<ARigidComponent>([&](ARigidComponent& Comp)
            {
                Comp.SetPhysicsMotion(Rigid->Motion);
                Comp.SetPhysicsLayer(Rigid->Layer);
            });
            Root = RigidRoot;
        }
        else
        {
            Root = &Spawned.EmplaceRootComponent<ASceneComponent>([](ASceneComponent& Comp)
            {
                Comp.SetShouldRender(true);
            });
        }
        Root->SetLocalTransformByTeleport(Transform);

        Projection = ProjectMeshScene(Scene, *Root, Info);
    })};

    if (RigidRoot)
    {
        if (Rigid->bMakeConvex)
        {
            RigidRoot->MakeConvex(Projection.GetStaticMeshComponents(), Rigid->ConvexRadius);
        }
        if (Rigid->AddToSimulation && RigidRoot->GetRigidObject().IsValid())
        {
            RigidRoot->AddToSimulation(*Rigid->AddToSimulation);
        }
    }

    if (OutProjection)
    {
        *OutProjection = std::move(Projection);
    }

    return Actor;
}
