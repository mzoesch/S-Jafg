// Copyright mzoesch. All rights reserved.

#pragma once

#include "JgcMinimal.afx"
#include "Rhi/SkeletalMesh.h"

namespace Jafg
{

class JMeshSubsystem;

} /* ~Namespace Jafg */

namespace Jgc
{

//#
//# The hairs of a hair file (e.g., Rigged/Human/HairCards.glb, exported by ExportHair.py next to it). Each node with a
//# mesh is a hair: Cards, i.e., strips of triangles whose texture coordinates point into the atlas of Materials/Hair
//# (@see Content/Shaders/src/Hair.slang). Host data only.
//#
struct LHumanoidHairs final
{
    struct LHair final
    {
        //# Of the node. @see #LHumanoidAppearance::Hair
        LString Name;
        Jafg::LStaticMeshRef Cards;
        //# From the space of the mesh to the space of the file.
        LMat4F Transform;
    };

    //# Relative to the content dir of Jgc.
    LString Path;
    TArray<LHair> Hairs;

    //# Null if there is none.
    NODISCARD JGC_API LHair const* FindHair(LStringView Name) const noexcept;
};
typedef std::shared_ptr<LHumanoidHairs const> LHumanoidHairsRef;

//#
//# Loads the hairs of a hair file. Shared as long as somebody uses them.
//#
//# @param Path Relative to the content dir of Jgc.
//# @return Null if the file has no hairs. Logged.
//#
NODISCARD JGC_API LHumanoidHairsRef LoadHumanoidHairs(Jafg::JMeshSubsystem const& Meshes, LStringView Path);

//#
//# Builds a hair for a humanoid body: A skeletal mesh for the skeleton of the body whose vertices all follow its head
//# joint (#HumanoidHeadJoint), so that it is drawn below the body in its pose (@see
//# #Jafg::ASkeletalMeshComponent::SetFollowParentPose) and rigidly. Its primitives are named like their materials in
//# the file (e.g., "HairCard1"), but are all drawn with the same one: They only differ in their part of the atlas.
//#
//# The front faces of the cards are turned away from the head, if they are not yet: Passes that cull (e.g., the depth
//# for the ambient occlusion) would not see the hair from outside otherwise.
//#
//# The cards are expected in the space of the body (meters, +Y up, its model space in the bind pose), as when both
//# are exported from the same Blender scene. Built meshes are cached as long as they are used (e.g., by many
//# characters with the same hair).
//#
//# @param Name The name of a hair of #Hairs.
//# @return Null if there is no such hair or the body has no head joint. Logged.
//#
NODISCARD JGC_API Jafg::LSkeletalMeshRef BuildHumanoidHair(Jafg::LSkeletalMeshRef const& Body, LHumanoidHairsRef const& Hairs, LStringView Name);

} /* ~Namespace Jgc */
