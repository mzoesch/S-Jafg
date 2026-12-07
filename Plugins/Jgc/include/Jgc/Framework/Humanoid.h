// Copyright mzoesch. All rights reserved.

#pragma once

#include "JgcMinimal.afx"

namespace Jafg
{
class AActor;
class LWorld;
class ASkeletalMeshComponent;
} /* ~Namespace Jafg */

namespace Jgc
{

//# The joint of a humanoid body that moves its head (Rigify).
inline constexpr LStringView HumanoidHeadJoint{ "DEF-spine.006" };

//# What a humanoid body is made of. All paths are relative to the content dir of Jgc.
struct LHumanoidBodyInfo final
{
    LStringView Mesh{ "Rigged/Human/FacelessMale.glb" };
    //# The files with the clips. @see Documentation/Animation.md
    TArray<LStringView> Animations{ "Rigged/Human/FacelessMale_Locomotion.glb", "Rigged/Human/FacelessMale_Misc.glb" };
    //#
    //# The skin, with maps of #Mesh (@see Content/Shaders/src/Skin.slang). Customized per character (@see
    //# #AHumanoidAppearanceComponent).
    //#
    LStringView PbrMaterial{ "Materials/HumanSkin" };
    //# The hair cards (@see #BuildHumanoidHair).
    LStringView HairMaterial{ "Materials/Hair" };
    //# The file with every hair to choose from (@see #AHumanoidAppearanceComponent::HairFile).
    LStringView HairFile{ "Rigged/Human/HairCards.glb" };
    //# The eyes (@see Content/Shaders/src/Eye.slang), and the primitives (glTF meshes) of #Mesh that are the eyes.
    LStringView EyeMaterial{ "Materials/Eye" };
    LStringView LeftEyePrimitive{ "MaleLowEyesL" };
    LStringView RightEyePrimitive{ "MaleLowEyesR" };
    //# The joints that are drawn in first person (prefixes of their names). Rigify names by default.
    TArray<LString> FirstPersonJoints{ "DEF-upper_arm", "DEF-forearm", "DEF-hand", "DEF-palm", "DEF-thumb", "DEF-f_" };
    //#
    //# Whether to add a third person view behind the head: An eye on a camera boom (#ACameraBoomComponent) on a gimbal
    //# that orbits it (#Jafg::AGimbalComponent). Only worth it for characters that humans possess.
    //# @see #ACharacterInputComponent
    //#
    bool bThirdPersonView{};
};

//#
//# Gives a character a body: A skeletal mesh below the root that is animated from the movement of the character
//# (#ACharacterAnimationComponent), can be reshaped (#AHumanoidShapeComponent) and has a skin, hair and eyes that can
//# be changed (#AHumanoidAppearanceComponent). The head eye becomes a first-person eye, from which only the arms are seen.
//#
//# The character must have its root at the feet, a head eye (the first eye directly below the root) and a
//# #Jafg::ACharacterMovementComponent. Works for living actors and inside the callback of a deferred spawn.
//#
//# @return The body. Null if the mesh could not be loaded (logged); the character then stays without a body.
//#
JGC_API Jafg::ASkeletalMeshComponent* EquipHumanoidBody(Jafg::AActor& Character, LHumanoidBodyInfo const& Info = {});

//#
//# Roughly the middle of the head of a humanoid body, in world space, in the pose of its last tick: Above the joint
//# that moves the head (#HumanoidHeadJoint), which is at the top of the neck. Empty if the body has no such joint.
//#
NODISCARD JGC_API std::optional<LWorldVec3> FindHumanoidHeadCenter(Jafg::ASkeletalMeshComponent const& Body) noexcept;

//#
//# Spawns a humanoid character that runs between #Waypoints (#APatrolComponent). E.g., to see animations without
//# a second player.
//#
//# @param Waypoints At least one. The character starts at the first one, with its feet there.
//#
JGC_API Jafg::AActor& SpawnPatrollingHumanoid(Jafg::LWorld& World, TArray<LWorldVec3> Waypoints, LHumanoidBodyInfo const& Info = {});

} /* ~Namespace Jgc */
