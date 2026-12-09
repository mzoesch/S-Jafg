// Copyright mzoesch. All rights reserved.

#pragma once

#include "Framework/SceneComponent.h"
#include "Framework/GravityTypes.h"
#include "GravityComponent.generated.h"

namespace Jafg
{

struct LStaticMesh;
class AStaticMeshComponent;

#if JAFG_WITH_EDITOR
template<> ENGINE_API Detail::LNodeFactoryBase GetEditorNode<LGravityVolume>(TEditorNodeCreateInfo<LGravityVolume> const& Info) noexcept;
#endif /* JAFG_WITH_EDITOR */

//#
//# A region with a gravity of its own (#LGravityVolume): a box, a sphere or a convex hull around the origin of this
//# component, with a directional field (a deck, a room) or a spherical one (a planet). It moves, turns and scales
//# with this component, wherever it is in the hierarchy of its actor (e.g., the artificial gravity inside of a ship).
//#
//# The gravity at a location of the world (#ASupremePolicies::GetGravityAt) is the gravity of the world
//# (#ASupremePolicies::GetPreferredGravity), changed by every volume that contains the location: by priority, and
//# blended by the weights of the volumes (see #Gravity::Blend). Characters and dynamic rigid bodies follow it.
//# A volume never pulls its own actor (e.g., the artificial gravity of a ship pulls the crew, but not the ship).
//#
//# Volumes are invisible. In the editor the shape and the field are drawn while the component is selected.
//#
//# Usage:
//#
//#     Actor.EmplaceRootComponent<AGravityComponent>([](AGravityComponent& Comp)
//#     {
//#         LGravityVolume& Planet{Comp.GetMutableVolume()};
//#         Planet.SetSphere(400.0f);
//#         Planet.SphereFalloff = 100.0f;
//#         Planet.SetSpherical(9.81f, 120.0f, EGravityAltitudeFalloff::InverseSquare);
//#     });
//#
DECLARE_JAFG_CLASS()
class ENGINE_API AGravityComponent : public ASceneComponent
{
    GENERATED_CLASS_BODY()

protected:

    DEFAULT_WORLD_CONSTRUCTORS(AGravityComponent)

public:

    virtual void OnAttach(AActor& InOwner) override;
    virtual void OnGarbage(EJxxRecordTearDownReason Reason) override;
#if JAFG_WITH_EDITOR
    virtual void SelectedTick(WEditorWorldViewer& Viewer, f32 Dt) override;
#endif /* JAFG_WITH_EDITOR */

    NODISCARD FORCEINLINE constexpr LGravityVolume const& GetVolume() const noexcept { return this->Volume; }
    //# Changes take effect in the next query (e.g., the next physics tick).
    NODISCARD FORCEINLINE constexpr LGravityVolume& GetMutableVolume() noexcept { return this->Volume; }
    void SetVolume(LGravityVolume InVolume) noexcept { this->Volume = std::move(InVolume); }

    NODISCARD FORCEINLINE constexpr bool IsEnabled() const noexcept { return this->Volume.bEnabled; }
    FORCEINLINE constexpr void SetEnabled(bool bEnabled) noexcept { this->Volume.bEnabled = bEnabled; }

    //#
    //# Makes the volume the convex hull of a mesh (of its convex hull, #EStaticMeshStateBits::Convex; built
    //# otherwise), placed by #Transform relative to this component.
    //# @return Whether the mesh spans a volume.
    //#
    bool SetConvex(LStaticMesh& Mesh, LWorldTrans const& Transform = maths::identity<LWorldTrans>, f32 Falloff = 0.0f);
    //# The mesh of a component, where it is relative to this component (e.g., a hidden mesh modeled in Blender).
    bool SetConvex(AStaticMeshComponent& Mesh, f32 Falloff = 0.0f);

    //#
    //# What this volume contributes at a location of the world: Its weight there and its gravity at full weight in
    //# world space. Empty outside of it and while disabled.
    //#
    NODISCARD std::optional<LGravityContribution> ComputeContribution(LWorldVec3 const& Location) const noexcept;

    //#
    //# The gravity at a location of the world: #Base (the gravity of the world), changed by all volumes of the
    //# world that contain the location. @see Gravity::Blend
    //# Deterministic for a given state of the world.
    //# @param Subject What is pulled, if anything. The volumes of its actor are skipped (a ship is not pulled by its
    //#                own artificial gravity).
    //#
    NODISCARD static LVec3F ComputeGravityAt(LWorld const& World, LWorldVec3 const& Location, LVec3F const& Base, AActor const* Subject = nullptr) noexcept;

private:

    CLASS_FIELD(EditorEditable)
    LGravityVolume Volume;

    //# Whether this component is in #LWorld::GetGravityComponents.
    bool bRegistered{};
};

} /* ~Namespace Jafg */
