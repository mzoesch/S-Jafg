// Copyright mzoesch. All rights reserved.

#pragma once

#include "Framework/ActorComponent.h"
#include "Rhi/Animation.h"
#include "MeshSceneAnimationComponent.generated.h"

namespace Jafg
{

class ASceneComponent;
struct LMeshSceneProjection;

//#
//# The playback controls of a #AMeshSceneAnimationComponent in the details of the editor: A clip, play, play
//# backwards, pause, back to the rest pose and the time. Only the choices of the controls live here, the playback is
//# the one of the component.
//#
struct LMeshSceneAnimationControls final
{
    //# The clip that the controls play. Empty: The first clip of the component.
    LString Clip;
    //# Whether the controls play the clip in a loop.
    bool bLoop{};
};

template<> ENGINE_API Detail::LNodeFactoryBase GetEditorNode<LMeshSceneAnimationControls>(TEditorNodeCreateInfo<LMeshSceneAnimationControls> const& Info) noexcept;

//# What a playing clip does when an animated part squeezes a character (see #AActorComponent::OnSqueezing).
SERDE_DECLARE_TRIVIAL_ENUM(EMeshSceneAnimationBlocked, u8,
    //# Keep going. The character escapes on its own (e.g., a crusher).
    Crush,
    //# Hold still while something is in the way, go on once it is free.
    Stop,
    //# Turn around, back to where the clip came from (e.g., a ramp or a door that opens again, like a garage door).
    Reverse
    )

//#
//# Plays the animations of a glTF file on the scene components that a scene of a file was projected to (e.g., the
//# doors and ramps of a vehicle; @see #ProjectMeshScene). Rigid parts, no skinning: Each animated node moves its
//# component (and everything below it) by setting its local transform.
//#
//# Channels target nodes by name. Every node of the projection is a target; a clip may animate any of them. Properties
//# (translation, rotation, scale) without a channel are left alone, so a clip that only rotates a node keeps its
//# translation. The rest pose is the transform of every node in the file.
//#
//# The clips are played by a #LAnimationPlayer: Clips crossfade into each other (cuts by default), play backwards with
//# a negative rate and hold their last pose when they do not loop. E.g., to close a ramp that was opened, play the same
//# clip backwards; it turns around where it is.
//#
//# Ticks with its actor. In a world without time (the editor world), the clips only advance while this component is
//# selected in the editor, so that the controls in its details can play them.
//#
//# Colliders below animated components (see #AColliderComponent) follow them in the physics ticks, so an animated
//# ramp pushes and carries characters. If a moving part squeezes a character, the clip reacts (#BlockedBehavior).
//#
DECLARE_JAFG_CLASS()
class ENGINE_API AMeshSceneAnimationComponent : public AActorComponent
{
    GENERATED_CLASS_BODY()

protected:

    DEFAULT_WORLD_CONSTRUCTORS_BODY(AMeshSceneAnimationComponent)
    {
        this->bTick = true;
    }

public:

    virtual void ParentTick(f32 Dt) override;
    virtual void OnSqueezing(LCharacterSqueeze const& Squeeze) override;
#if JAFG_WITH_EDITOR
    virtual void SelectedTick(WEditorWorldViewer& Viewer, f32 Dt) override;
#endif /* JAFG_WITH_EDITOR */

    //# ---------- Targets ----------

    //#
    //# Makes every node of a projection a target, with the current local transform of its component as its rest
    //# pose. Replaces the previous targets; whatever plays starts over from the rest pose. The components must belong
    //# to the actor of this component and live as long as it.
    //#
    void SetTargets(LMeshSceneProjection const& Projection);
    //# Adds one target. If there is one with this name already, the first one is animated.
    void AddTarget(LString Name, ASceneComponent& Component);
    NODISCARD FORCEINLINE std::size_t GetTargetCount() const noexcept { return this->Targets.size(); }

    //# ---------- Clips ----------

    //#
    //# Makes the clips of a glTF file available by their names. @see #JMeshSubsystem::LoadAnimations
    //# Clips of files that are added later hide clips with the same name of earlier files.
    //# @return The number of clips that were added. Zero if the file could not be loaded. Logged.
    //#
    std::size_t AddAnimations(LPluginInfo Namespace, LStringView Path);
    void AddAnimations(LAnimationLibraryRef Library);
    //# Null if no added file has a clip with this name.
    NODISCARD LAnimationClipRef FindClip(LStringView Name) const noexcept;
    //# Every clip that can be found by its name, in the order of the files and their clips.
    NODISCARD TArray<LAnimationClipRef> GetClips() const;

    //# ---------- Playback ----------

    //# The defaults for parts of a machine: no crossfade and no loop.
    static constexpr LAnimationPlayParams DefaultPlayParams{.BlendTime = 0.0f, .bLoop = false};

    //# Fades a clip in by its name. @return Whether the clip exists. Nothing changes if not.
    bool Play(LStringView Clip, LAnimationPlayParams const& Params = DefaultPlayParams);
    //# Fades a clip in. Null fades to the rest pose.
    void Play(LAnimationClipRef Clip, LAnimationPlayParams const& Params = DefaultPlayParams);
    //# Fades to the rest pose.
    void Stop(f32 BlendTime = 0.0f) { this->Player.Stop(BlendTime); }
    //# Back to the rest pose at once.
    void Reset();
    NODISCARD FORCEINLINE LAnimationPlayer& GetPlayer() noexcept { return this->Player; }
    NODISCARD FORCEINLINE LAnimationPlayer const& GetPlayer() const noexcept { return this->Player; }

    //# Scales the time of all clips. Zero freezes them.
    CLASS_FIELD(EditorEditable)
    f32 PlayRate{ 1.0f };

    CLASS_FIELD(EditorEditable)
    LMeshSceneAnimationControls Controls;

    //# What the playing clip does when an animated part squeezes a character.
    CLASS_FIELD(EditorEditable)
    EMeshSceneAnimationBlocked BlockedBehavior{ EMeshSceneAnimationBlocked::Reverse };
    //#
    //# Reverse: How long after turning around the clip does not turn again. Stop: How long the parts must be free
    //# before the clip goes on. In seconds.
    //#
    CLASS_FIELD(EditorEditable)
    f32 BlockedCooldown{ 0.5f };

private:

    struct LTarget final
    {
        ASceneComponent* Component{};
        //# The local transform of the component without animation.
        LWorldTrans Rest{ maths::identity<LWorldTrans> };
        //# The properties that a channel of a played clip animates (bits of #EAnimationPath). Only those are set.
        u8 AnimatedPaths{};
    };

    //# Advances the clips by #Dt and moves the targets.
    void UpdatePose(f32 Dt);
    NODISCARD LAnimationClipBinding const& GetBinding(LAnimationClip const& Clip) const;
    //# Moves every animated target to the pose.
    void ApplyPose();

    //# In the order of #Skeleton.
    mutable TArray<LTarget> Targets;
    //# One root joint per target (in the order of #Targets), with its rest pose. Only for the player.
    LSkeleton Skeleton;

    TArray<LAnimationLibraryRef> Libraries;
    //# Per clip, against #Skeleton. Cleared when the targets change.
    mutable std::unordered_map<LAnimationClip const*, LAnimationClipBinding> Bindings;
    LAnimationPlayer Player;
    TArray<LJointTransform> Pose;

    //# @see #BlockedCooldown
    f32 BlockedCooldownRemaining{};
    //# The rate of the clip that #EMeshSceneAnimationBlocked::Stop holds. Empty while nothing holds it.
    std::optional<f32> StoppedRate;
};

} /* ~Namespace Jafg */
