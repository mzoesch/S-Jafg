// Copyright mzoesch. All rights reserved.

#include "Framework/StaticMeshComponent.h"
#include "User/UserPreferences.h"
#include "Framework/ShaderSubsystem.h"
#include "Framework/MeshSubsystem.h"
#include "Framework/Frontend.h"
#include "Engine/Engine.h"
#include "Rhi/PhysicalRendering.h"
#include "Framework/Actor.h"
#include "Rhi/StaticMeshRenderable.h"

void Jafg::AStaticMeshComponent::OnAttach(AActor& InOwner)
{
    Super::OnAttach(InOwner);
    this->ShaderSubsystem = this->GetMutableLocalEgo().GetFrontend().GetSubsystemChecked<JShaderSubsystem>();
}

void Jafg::AStaticMeshComponent::SetMesh(LPluginInfo Namespace, LStringView Mesh, EStaticMeshState MeshState /* = EStaticMeshStateBits::Device */, std::optional<LStaticMeshCreateInfo> Info /* = {} */)
{
    this->Mesh = this->GetEngine().GetSubsystemChecked<JMeshSubsystem>()->LoadMesh(Namespace, Mesh, MeshState, std::move(Info));
    this->Aabb = this->Mesh->GetAabb();
    this->PrimitivePbrMaterials.clear();
}

void Jafg::AStaticMeshComponent::SetMesh(LStaticMeshRef InMesh) noexcept
{
    this->Mesh = std::move(InMesh);
    this->Aabb = this->Mesh ? this->Mesh->GetAabb() : maths::identity<LWorldAabb3>;
    this->PrimitivePbrMaterials.clear();
}

void Jafg::AStaticMeshComponent::SetPrimitivePbrMaterialInstance(u32 Primitive, LPbrMaterialInstanceRef Instance) noexcept
{
    if (!this->Mesh || Primitive >= this->Mesh->GetPrimitiveCount())
    {
        LOG_ERROR(LogRhi, "[{}]: Cannot set the material of primitive [{}]. The mesh has [{}] primitives."
            , this->GetNameAsString(), Primitive, this->Mesh ? this->Mesh->GetPrimitiveCount() : 0u)
        return;
    }
    check(!Instance || !!Instance->Instance.get())
    if (this->PrimitivePbrMaterials.size() <= Primitive)
    {
        if (!Instance)
        {
            return;
        }
        this->PrimitivePbrMaterials.resize(Primitive + 1);
    }
    this->PrimitivePbrMaterials[Primitive] = std::move(Instance);
}

Jafg::LPbrMaterialInstanceRef Jafg::AStaticMeshComponent::GetPrimitivePbrMaterialInstance(u32 Primitive) const noexcept
{
    return Primitive < this->PrimitivePbrMaterials.size() ? this->PrimitivePbrMaterials[Primitive] : nullptr;
}

void Jafg::AStaticMeshComponent::SetMaterialInstance(LMaterialInstanceRef Instance) noexcept
{
    this->MaterialInstance = std::move(Instance);
    check(!this->MaterialInstance || !!this->MaterialInstance->Material.get())
    this->PbrMaterialInstance = nullptr;
}

void Jafg::AStaticMeshComponent::SetPbrMaterialInstance(LPbrMaterialInstanceRef Instance) noexcept
{
    this->PbrMaterialInstance = std::move(Instance);
    check(!this->PbrMaterialInstance || !!this->PbrMaterialInstance->Instance.get())
    if (this->PbrMaterialInstance)
    {
        this->MaterialInstance = this->PbrMaterialInstance->Instance;
        check(!this->MaterialInstance || !!this->MaterialInstance->Material.get())
    }
}

void Jafg::AStaticMeshComponent::GatherDraws(LDrawGatherInfo const& Gather, LParentRenderInfo const& Parent) const
{
    checkCode
    (
        if (!this->Mesh.get())
        {
            LOG_FATAL(LogRhi, "No mesh set for this static mesh component. Failed to render.")
        }
    )

    LWorldTrans const Transform{this->GetWorldTransform(Parent)};
    LWorldAabb3 const& Local{this->Mesh->GetAabb()};
    LDrawPacket Packet{
        .Bounds = Local.empty() ? maths::identity<LWorldAabb3> : Local.apply(Transform),
        .Transform = Transform,
        .Model = maths::model(Transform),
        .Center = GetWorldCenter(Local, Transform),
        .Component = this,
        .Mesh = this->Mesh.get(),
        .Instance = this->MaterialInstance.get(),
        .Pbr = this->PbrMaterialInstance.get(),
        .Plan = this->PbrMaterialInstance ? this->PbrMaterialInstance->GetDrawPlan() : LPbrDrawPlan{},
        };
    if (this->PrimitivePbrMaterials.empty())
    {
        Gather.List.Packets.push_back(Packet);
    }
    else
    {
        /* A draw per primitive, each with its own material or else the one of the component. */
        u32 const Count{this->Mesh->GetPrimitiveCount()};
        for (u32 Idx{0}; Idx < Count; ++Idx)
        {
            LDrawPacket& Draw{Gather.List.Packets.emplace_back(Packet)};
            Draw.Primitive = Idx;
            if (LPbrMaterialInstance const* const Own{Idx < this->PrimitivePbrMaterials.size() ? this->PrimitivePbrMaterials[Idx].get() : nullptr})
            {
                Draw.Instance = Own->Instance.get();
                Draw.Pbr = Own;
                Draw.Plan = Own->GetDrawPlan();
            }
        }
    }

    /* E.g., meshes of a mesh scene that are attached to this mesh. */
    this->GatherChildDraws(Gather, Transform);
}

std::optional<LWorldReal> Jafg::AStaticMeshComponent::TraceNonPhysical(LWorldMagRay3 const& Ray) const
{
    /* Cheap rejection first. */
    auto const AabbHit{Super::TraceNonPhysical(Ray)};
    if (!AabbHit || !this->Mesh || !this->Mesh->HasTraceGeometry())
    {
        return AabbHit;
    }

    LWorldTrans const World{this->GetWorldTransformSlow()};
    LWorldVec3 const Scale{World.s};
    if (Scale.x == 0 || Scale.y == 0 || Scale.z == 0)
    {
        return {};
    }

    /*
     * Into mesh space. The direction is deliberately not normalized there: The parameter along the ray stays the
     * same in both spaces.
     */
    LWorldQuat const InverseRotation{maths::inverse(World.r)};
    LVec3F const Origin{(InverseRotation * (Ray.origin - World.t)) / Scale};
    LVec3F const Direction{(InverseRotation * Ray.direction) / Scale};

    if (auto const T{this->Mesh->TraceTriangles(Origin, Direction, static_cast<f32>(Ray.magnitude))})
    {
        return static_cast<LWorldReal>(*T);
    }
    return {};
}

void Jafg::LStaticMeshRenderable::Render(LActorRenderInfo const& Info) const
{
    checkCode
    (
        if (!this->Mesh.get())
        {
            LOG_FATAL(LogRhi, "No mesh set for this static mesh component. Failed to render.")
        }
    )
    this->Mesh->Render(Info, this->GetTransform(), &GetPreferredMaterialInstance(Info, this->MaterialInstance.get()));
}

void Jafg::LStaticMeshRenderable::ForceRenderWithOwnedMaterial(LActorRenderInfo const& Info) const
{
    checkCode
    (
        if (!this->Mesh.get())
        {
            LOG_FATAL(LogRhi, "No mesh set for this static mesh component. Failed to render.")
        }
    )

    check(this->MaterialInstance.get())

    this->Mesh->Render(Info, this->GetTransform(), &*this->MaterialInstance);
}

void Jafg::LStaticMeshRenderable::SetMesh(LPluginInfo Namespace, LStringView Mesh, EStaticMeshState MeshState)
{
    check(GEngine)
    this->Mesh = GEngine->GetSubsystemChecked<JMeshSubsystem>()->LoadMesh(Namespace, Mesh, MeshState);
}
