// Copyright mzoesch. All rights reserved.

#pragma once

#include "Framework/SceneComponent.h"
#include "Rhi/SkeletalMesh.h"
#include "Rhi/Animation.h"
#include "Rhi/Material.h"
#include "Rhi/PhysicalRendering.h"
#include "Rhi/MaxFramesInFlight.h"
#include "SkeletalMeshComponent.generated.h"

namespace Jafg
{

//# What a body draws while a controller sees through a first-person eye of its actor (@see #AEyeComponent::bFirstPerson).
enum struct EFirstPersonBody: u8
{
    //# Everything. The eye is probably inside of the mesh.
    Full,
    //# Only the triangles that the first-person joints move (e.g., arms and hands). @see #SetFirstPersonJoints
    Partial,
    //# Nothing.
    Hidden,
};

//#
//# Draws a skeletal mesh in a pose and animates it with clips.
//#
//# Every tick, the animation player (@see #GetPlayer) is advanced and evaluated into a local pose. An optional pose
//# modifier changes that pose (e.g., the head follows the view), before it is resolved into model space. Drawing skins
//# the mesh on the host into a vertex buffer of this component, once per frame and only if the pose changed.
//#
//# Animation is cosmetic: Nothing that is simulated (movement, physics, netcode) should depend on the pose.
//#
//# The model space of the mesh is the local space of this component. E.g., a character whose root is at its feet and
//# whose mesh has its origin at the feet puts this component directly below the root.
//#
DECLARE_JAFG_CLASS()
class ENGINE_API ASkeletalMeshComponent : public ASceneComponent
{
    GENERATED_CLASS_BODY()

protected:

    DEFAULT_WORLD_CONSTRUCTORS_BODY(ASkeletalMeshComponent)
    {
        this->SetShouldRender(true);
        this->bTick = true;
    }

public:

    virtual void OnGarbage(EJxxRecordTearDownReason Reason) override;
    virtual void ParentTick(f32 Dt) override;
    //# Skins the mesh to the current pose for the frame, adds it as a custom draw and then the draws of the children.
    virtual void GatherDraws(LDrawGatherInfo const& Gather, LParentRenderInfo const& Parent) const override;
    //# Draws the skinned mesh, without the parts a first-person viewer is inside of.
    virtual void RecordCustomDraw(LActorRenderInfo const& Info, LDrawPacket const& Packet) const override;

    //# ---------- Mesh ----------

    //#
    //# The skinned mesh of a glTF file. @see #JMeshSubsystem::LoadSkeletalMesh
    //# @return Whether the mesh could be loaded. If not, the previous mesh is kept. Logged.
    //#
    bool SetMesh(LPluginInfo Namespace, LStringView Path);
    //# Shows a loaded mesh. Null shows nothing. The pose starts in the rest pose; clips keep playing.
    void SetMesh(LSkeletalMeshRef InMesh);
    NODISCARD FORCEINLINE bool IsMeshValid() const noexcept { return !!this->Mesh; }
    NODISCARD FORCEINLINE LSkeletalMeshRef const& GetMesh() const noexcept { return this->Mesh; }
    //# Null if there is no mesh.
    NODISCARD FORCEINLINE LSkeleton const* GetSkeleton() const noexcept { return this->Mesh ? this->Mesh->Skeleton.get() : nullptr; }

    void SetMaterialInstance(LMaterialInstanceRef Instance) noexcept;
    //# What every primitive is drawn with that has no pbr material of its own (@see #SetPrimitivePbrMaterialInstance).
    void SetPbrMaterialInstance(LPbrMaterialInstanceRef Instance) noexcept;
    NODISCARD FORCEINLINE LPbrMaterialInstanceRef const& GetPbrMaterialInstance() const noexcept { return this->PbrMaterialInstance; }

    //#
    //# Draws one primitive of the mesh (@see #LSkeletalMesh::FindPrimitive) with a pbr material of its own, e.g., the
    //# eyes of a body. Null draws it with the one of the component again. Belongs to the current mesh: Setting
    //# another mesh removes them all.
    //#
    void SetPrimitivePbrMaterialInstance(u32 Primitive, LPbrMaterialInstanceRef Instance) noexcept;
    //# The own pbr material of the primitive. Null if it has none.
    NODISCARD LPbrMaterialInstanceRef GetPrimitivePbrMaterialInstance(u32 Primitive) const noexcept;

    //# ---------- Animation ----------

    //#
    //# Makes the clips of a glTF file available by their names. @see #JMeshSubsystem::LoadAnimations
    //# Clips of files that are added later hide clips with the same name of earlier files.
    //# @return The number of clips that were added. Zero if the file could not be loaded. Logged.
    //#
    std::size_t AddAnimations(LPluginInfo Namespace, LStringView Path);
    void AddAnimations(LAnimationLibraryRef Library);
    //# Null if no added file has a clip with this name.
    NODISCARD LAnimationClipRef FindClip(LStringView Name) const noexcept;
    NODISCARD FORCEINLINE bool HasClip(LStringView Name) const noexcept { return !!this->FindClip(Name); }

    //# Fades a clip in by its name. @return Whether the clip exists. Nothing changes if not.
    bool Play(LStringView Clip, LAnimationPlayParams const& Params = {});
    //# Fades a clip in. Null fades to the rest pose.
    void Play(LAnimationClipRef Clip, LAnimationPlayParams const& Params = {}) { this->Player.Play(std::move(Clip), Params); }
    //# Fades to the rest pose.
    void Stop(f32 BlendTime = 0.2f) { this->Player.Stop(BlendTime); }
    NODISCARD FORCEINLINE LAnimationPlayer& GetPlayer() noexcept { return this->Player; }
    NODISCARD FORCEINLINE LAnimationPlayer const& GetPlayer() const noexcept { return this->Player; }

    //#
    //# Changes the local pose after the clips were sampled and before it is resolved, every tick. E.g., to let the
    //# head follow the pitch of the view (@see #LSkeleton::RotateInModelSpace). Empty removes it.
    //#
    typedef TCopyableFunction<void(ASkeletalMeshComponent& Comp, std::span<LJointTransform> Pose)> LPoseModifier;
    void SetPoseModifier(LPoseModifier Modifier) { this->PoseModifier = std::move(Modifier); }

    //# Scales the time of all clips. Zero freezes the pose.
    CLASS_FIELD(EditorEditable)
    f32 PlayRate{ 1.0f };

    //# ---------- Proportions ----------

    //#
    //# Changes the proportions of the body on top of every pose, after the pose modifier (e.g., the longer arms of a
    //# customized character). Applied at once. @see #LJointProportion
    //# @param InProportions One per joint of the skeleton, in its order. Empty keeps the authored proportions.
    //#                      Ignored (logged) if the count does not match.
    //# The proportions belong to the skeleton of the current mesh. Setting another mesh removes them.
    //#
    void SetProportions(TArray<LJointProportion> InProportions);
    //# One per joint, or empty.
    NODISCARD FORCEINLINE std::span<LJointProportion const> GetProportions() const noexcept { return this->Proportions; }

    //# ---------- Following ----------

    //#
    //# Whether to take the pose of the parent instead of animating itself, e.g., for hair or clothes that are made for
    //# the skeleton of a body: Skinned with the skinning matrices of the parent skeletal mesh (with its proportions)
    //# of the same frame. The mesh must be made for a skeleton with the same joints in the same order. The clips, the
    //# pose modifier and the proportions of this component are not used then, and its own pose stays as it is.
    //# Place it directly below the body without a transform of its own. Without such a parent, it shows its own pose.
    //#
    void SetFollowParentPose(bool bFollow) noexcept;
    NODISCARD FORCEINLINE bool IsFollowingParentPose() const noexcept { return this->bFollowParentPose; }
    //# The parent whose pose is drawn. Null if not following, or if the parent has no such pose (yet).
    NODISCARD ASkeletalMeshComponent const* GetPoseLeader() const noexcept;

    //# ---------- Pose ----------

    //# Of the last tick. Relative to the parent joints. Empty without a mesh.
    NODISCARD FORCEINLINE std::span<LJointTransform const> GetLocalPose() const noexcept { return this->LocalPose; }
    //# Of the last tick. In the space of this component. Empty without a mesh.
    NODISCARD FORCEINLINE std::span<LMat4F const> GetModelPose() const noexcept { return this->ModelPose; }
    NODISCARD std::optional<u32> FindJoint(LStringView Name) const noexcept;
    //# In world space, of the last tick. E.g., to attach a tool to a hand.
    NODISCARD LWorldTrans GetJointWorldTransform(u32 Joint) const noexcept;

    //# ---------- First person ----------

    //# @see #AEyeComponent::bFirstPerson
    EFirstPersonBody FirstPersonBody{ EFirstPersonBody::Hidden };
    //#
    //# The joints whose triangles are drawn in first person with #EFirstPersonBody::Partial: Every joint whose name
    //# starts with one of #NamePrefixes. A triangle is drawn if each of its vertices is moved at least half by them.
    //#
    void SetFirstPersonJoints(TArray<LString> NamePrefixes);

private:

    //# Sizes the pose to the mesh and resolves it from the player. Advances the player by #Dt first.
    void UpdatePose(f32 Dt);
    NODISCARD LAnimationClipBinding const& GetBinding(LAnimationClip const& Clip) const;
    void RebuildFirstPersonSubset();
    //# Hands the vertex buffers to the mesh subsystem, which frees them once the device no longer uses them.
    void ReleaseFrameBuffers() noexcept;
    //# Whether #Info is drawn for a controller that looks out of a first-person eye of this actor.
    NODISCARD bool IsSeenFromInside(LActorRenderInfo const& Info) const noexcept;
    //# The pose that is drawn: The one of the leader (see #GetPoseLeader), else the own one.
    struct LPoseSource final
    {
        ASkeletalMeshComponent const* Owner;
        std::span<LMat4F const> Model;
        std::span<LMat4F const> Skin;
        u64 Version;
    };
    //# Empty if there is nothing to draw (no mesh, or no valid pose).
    NODISCARD std::optional<LPoseSource> GetPoseSource() const noexcept;
    //# Skins the vertices of the frame of #Info to the pose, if they are not yet. Once per frame and pose.
    void SkinForFrame(LRenderInfo const& Info, LPoseSource const& Pose) const;
    //#
    //# Draws the vertices that #SkinForFrame skinned for the frame. @param Subset Null draws everything.
    //# @param Center Where translucent draws are sorted from.
    //#
    void DrawSkinned(LActorRenderInfo const& Info, LSkeletalMesh::LSubset const* Subset, LWorldTrans const& Transform, LWorldVec3 const& Center) const;

    LSkeletalMeshRef Mesh;
    LMaterialInstanceRef MaterialInstance;
    LPbrMaterialInstanceRef PbrMaterialInstance;
    //# Per primitive (or fewer): Its own pbr material. Null where it has none. @see #SetPrimitivePbrMaterialInstance
    TArray<LPbrMaterialInstanceRef> PrimitivePbrMaterials;

    TArray<LAnimationLibraryRef> Libraries;
    //# Per clip, against the skeleton of #Mesh. Cleared when the mesh changes.
    mutable std::unordered_map<LAnimationClip const*, LAnimationClipBinding> Bindings;
    LAnimationPlayer Player;
    LPoseModifier PoseModifier;
    TArray<LJointProportion> Proportions;

    TArray<LJointTransform> LocalPose;
    TArray<LMat4F> ModelPose;
    TArray<LMat4F> SkinMatrices;
    //# Changes whenever the pose changes. The vertex buffers remember which pose they hold.
    u64 PoseVersion{};
    bool bPoseValid{};

    TArray<LString> FirstPersonJoints;
    LSkeletalMesh::LSubset const* FirstPersonSubset{};

    //# @see #SetFollowParentPose
    bool bFollowParentPose{};

    struct LFrameBuffer final
    {
        rhi::mapped_device_buffer Vertices;
        //# The pose the vertices are skinned to: Of which component (see #LPoseSource), and its #PoseVersion.
        ASkeletalMeshComponent const* SkinnedOwner{};
        u64 SkinnedVersion{ ~0ull };
    };
    //# Per frame in flight. Allocated on the first draw.
    mutable rhi::frame_array<LFrameBuffer> FrameBuffers;
};

} /* ~Namespace Jafg */
