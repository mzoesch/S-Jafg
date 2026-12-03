// Copyright mzoesch. All rights reserved.

#pragma once

#include "JgcMinimal.afx"
#include "Framework/SurfaceForward.h"
#include "Jgc/Framework/Humanoid.h"
#include "Jgc/Framework/HumanoidShapeComponent.h"
#include "Jgc/Framework/HumanoidAppearanceComponent.h"

namespace Jafg
{

class LWorld;
class AActor;
class ASkeletalMeshComponent;
class LWorldCapture;

} /* ~Namespace Jafg */

namespace Jgc
{

//#
//# Portraits of a humanoid bald and with every hair of its hair file (#LHumanoidBodyInfo::HairFile), e.g., to pick a hair
//# from. They are rendered once whenever asked to (#Capture), not every frame, and kept in the tiles of a
//# #Jafg::LWorldCapture (#GetPictures): Tile 0 shows it bald, tile i + 1 with GetHairs()[i].
//#
//# The humanoid is a copy that no view of the world shows: An actor of its own at the origin of the world, with a body
//# in its rest pose, the shape and the look of the humanoid, and every hair (only the one of the portrait that is
//# drawn renders). Each portrait shows its head from the front and a little from its left, in a studio light of its
//# own. The copy is destroyed with this.
//#
//# Must not outlive the world.
//#
class JGC_API LHumanoidHairPreviews final
{
public:

    //# Tile extent in pixels.
    static constexpr u32 PortraitExtent{ 128 };

    //# @param Info The body of the humanoid. Only its mesh, its materials and its hair file matter.
    explicit LHumanoidHairPreviews(Jafg::LWorld& World, LHumanoidBodyInfo const& Info = {});
    ~LHumanoidHairPreviews();
    PROHIBIT_COPY(LHumanoidHairPreviews)
    PROHIBIT_MOVE(LHumanoidHairPreviews)

    //#
    //# Where the portraits are, for the widgets of a surface that show them. Made for that surface on the first call.
    //# Kept only as long as somebody else holds it (e.g., the widgets), so that it never outlives the surface; the
    //# portraits are not rendered while nobody does.
    //#
    NODISCARD std::shared_ptr<Jafg::LWorldCapture const> GetPictures(Jafg::LSurface& Surface);

    //#
    //# Renders the portraits of a humanoid with this shape and look (each with its own hair instead of the one of
    //# #Appearance) soon (@see #Jafg::LWorldCapture).
    //#
    void Capture(LHumanoidShape const& Shape, LHumanoidAppearance const& Appearance);

    //# The hairs of the file, by name (@see #LHumanoidAppearance::Hair), in the order of their tiles after bald.
    NODISCARD FORCEINLINE std::span<LString const> GetHairs() const noexcept { return this->Hairs; }

private:

    //# Null if it is gone (e.g., the world was torn down before).
    NODISCARD Jafg::AActor* GetActor() const noexcept;

    Jafg::LWorld& World;
    //# Of the hair of the portraits.
    LString HairMaterialName;
    TClassStorage<Jafg::AActor> Actor;
    //# Of #Actor. Valid as long as it is.
    Jafg::ASkeletalMeshComponent* Body{};
    TArray<LString> Hairs;
    //# Keeps the file loaded, so that the meshes of its hairs stay cached.
    LHumanoidHairsRef HairFile;
    //# Per hair of #Hairs: Below the body.
    TArray<Jafg::ASkeletalMeshComponent*> HairComponents;
    //# Of the hair of the portraits, with its colors.
    Jafg::LPbrMaterialInstanceRef HairMaterial;
    std::weak_ptr<Jafg::LWorldCapture> Pictures;
};

} /* ~Namespace Jgc */
