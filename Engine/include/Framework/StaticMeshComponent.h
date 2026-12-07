// Copyright mzoesch. All rights reserved.

#pragma once

#include "Framework/SceneComponent.h"
#include "Rhi/Texture2.h"
#include "Rhi/StaticMesh.h"
#include "Rhi/Material.h"
#include "Rhi/PhysicalRendering.h"
#include "StaticMeshComponent.generated.h"

namespace Jafg
{

class JShaderSubsystem;

DECLARE_JAFG_CLASS()
class ENGINE_API AStaticMeshComponent : public ASceneComponent
{
    GENERATED_CLASS_BODY()

protected:

    DEFAULT_WORLD_CONSTRUCTORS_BODY(AStaticMeshComponent)
    {
        this->SetShouldRender(true);
    }

public:

    virtual void OnAttach(AActor& InOwner) override;

    //# The only mesh of the file. @see #JMeshSubsystem::LoadMesh
    void SetMesh(LPluginInfo Namespace, LStringView Mesh, EStaticMeshState MeshState = EStaticMeshStateBits::Device, std::optional<LStaticMeshCreateInfo> Info = {});
    //# Use an already allocated mesh (e.g., of a #LMeshScene). Its state is not changed.
    void SetMesh(LStaticMeshRef InMesh) noexcept;
    NODISCARD FORCEINLINE constexpr bool IsMeshValid() const noexcept { return !!this->Mesh; }
    NODISCARD FORCEINLINE constexpr LStaticMeshRef GetMeshRef() const noexcept { return this->Mesh; }
    NODISCARD FORCEINLINE constexpr LStaticMesh& GetMutableMesh() noexcept { check(this->IsMeshValid()) return *this->Mesh; }
    NODISCARD FORCEINLINE constexpr LStaticMesh const& GetMesh() const noexcept { check(this->IsMeshValid()) return *this->Mesh; }
    void SetMaterialInstance(LMaterialInstanceRef Instance) noexcept;
    //# What every primitive is drawn with that has no pbr material of its own (@see #SetPrimitivePbrMaterialInstance).
    void SetPbrMaterialInstance(LPbrMaterialInstanceRef Instance) noexcept;

    //#
    //# Draws one primitive of the mesh (counted over all of its meshes, @see LStaticMesh::GetPrimitiveMaterialNames)
    //# with a pbr material of its own, e.g., the windows of a hull. Null draws it with the one of the component again.
    //# Belongs to the current mesh: Setting another mesh removes them all.
    //#
    void SetPrimitivePbrMaterialInstance(u32 Primitive, LPbrMaterialInstanceRef Instance) noexcept;
    //# The own pbr material of the primitive. Null if it has none.
    NODISCARD LPbrMaterialInstanceRef GetPrimitivePbrMaterialInstance(u32 Primitive) const noexcept;

    //# Adds the mesh and then the draws of the child components. The world records the mesh (see #RecordMeshDraw).
    virtual void GatherDraws(LDrawGatherInfo const& Gather, LParentRenderInfo const& Parent) const override;

    //#
    //# Traces the triangles of the mesh if it has trace geometry (editor builds, @see #LStaticMesh::HasTraceGeometry).
    //# Else only the aabb.
    //#
    NODISCARD virtual std::optional<LWorldReal> TraceNonPhysical(LWorldMagRay3 const& Ray) const override;

private:

    CLASS_FIELD(EditorVisible)
    LMaterialInstanceRef MaterialInstance;
    CLASS_FIELD(EditorEditable)
    LPbrMaterialInstanceRef PbrMaterialInstance;
    CLASS_FIELD(EditorEditable)
    LStaticMeshRef Mesh;
    //# Per primitive (or fewer): Its own pbr material. Null where it has none. @see #SetPrimitivePbrMaterialInstance
    TArray<LPbrMaterialInstanceRef> PrimitivePbrMaterials;

    JShaderSubsystem* ShaderSubsystem{};
};

} /* ~Namespace Jafg */
