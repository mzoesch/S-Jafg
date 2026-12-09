// Copyright mzoesch. All rights reserved.

#include "Framework/MeshSceneAnimationComponent.h"
#include "Framework/CharacterMovementComponent.h"
#include "Framework/MeshSceneProjection.h"
#include "Framework/MeshSubsystem.h"
#include "Framework/SceneComponent.h"
#include "Framework/Actor.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Nodes/Node.h"
#include "Nodes/Text.h"
#include "Widgets/EditorFactory.h"
#include "Widgets/Input_Boolean.h"
#include "Widgets/Input_List.h"
#include "Widgets/Input_Slider.h"

namespace Jafg
{

namespace
{

NODISCARD LJointTransform ToJointTransform(LWorldTrans const& Transform) noexcept
{
    return LJointTransform{.T = LVec3F{Transform.t}, .R = LQuatF{Transform.r}, .S = LVec3F{Transform.s}};
}

NODISCARD constexpr u8 ToPathBit(EAnimationPath Path) noexcept
{
    return static_cast<u8>(1u << std::to_underlying(Path));
}

//#
//# Sets the properties of a target component that are animated (#Paths, bits of #EAnimationPath) to the given values.
//# The others keep theirs. Nothing happens if nothing changes.
//#
void MoveTarget(ASceneComponent& Component, u8 Paths, LWorldVec3 const& T, LWorldQuat const& R, LWorldVec3 const& S) noexcept
{
    LWorldTrans const& Current{Component.GetLocalTransform()};
    LWorldTrans Local{Current};
    if (Paths & ::Jafg::ToPathBit(EAnimationPath::Translation))
    {
        Local.t = T;
    }
    if (Paths & ::Jafg::ToPathBit(EAnimationPath::Rotation))
    {
        Local.r = R;
    }
    if (Paths & ::Jafg::ToPathBit(EAnimationPath::Scale))
    {
        Local.s = S;
    }
    if (Local.t != Current.t || Local.r != Current.r || Local.s != Current.s)
    {
        Component.SetLocalTransformByTeleport(Local);
    }
}

} /* ~Namespace <Anonymous> */

} /* ~Namespace Jafg */

void Jafg::AMeshSceneAnimationComponent::ParentTick(f32 Dt)
{
    Super::ParentTick(Dt);

    for (LTrack& Track: this->Tracks)
    {
        Track.BlockedCooldownRemaining = maths::max(Track.BlockedCooldownRemaining - Dt, 0.0f);
        if (Track.StoppedRate && Track.BlockedCooldownRemaining <= 0.0f)
        {
            /* Free again. */
            Track.Player.SetCurrentRate(*std::exchange(Track.StoppedRate, std::nullopt));
            this->NotifyPlaybackChanged(Track.Clip->Name);
        }
    }

    this->UpdatePose(Dt);
}

void Jafg::AMeshSceneAnimationComponent::OnSqueezing(LCharacterSqueeze const& Squeeze)
{
    Super::OnSqueezing(Squeeze);

    if (this->BlockedBehavior == EMeshSceneAnimationBlocked::Crush)
    {
        return;
    }

    for (LTrack& Track: this->Tracks)
    {
        /* Only the clips that move the parts in question (e.g., not the deck of a ship that flies, nor its other doors). */
        LAnimationPlayer& Player{Track.Player};
        if (!Player.IsPlaying() || !std::ranges::any_of(Squeeze.Squeezers, [&](AActorComponent const* Squeezer) { return this->Moves(Track, Squeezer); }))
        {
            continue;
        }

        switch (this->BlockedBehavior)
        {
        case EMeshSceneAnimationBlocked::Stop:
        {
            if (!Track.StoppedRate && Player.GetCurrentRate() != 0.0f)
            {
                LOG_VERBOSE(LogAnimation, "[{}]: Blocked. Holding [{}].", this->GetNameAsString(), Track.Clip->Name)
                Track.StoppedRate = Player.GetCurrentRate();
                Player.SetCurrentRate(0.0f);
                this->NotifyPlaybackChanged(Track.Clip->Name);
            }
            /* Held until nothing squeezes for a while. */
            Track.BlockedCooldownRemaining = this->BlockedCooldown;
            break;
        }
        case EMeshSceneAnimationBlocked::Reverse:
        {
            /* The parts squeeze for a moment while they turn around. That is the same blockage. */
            if (Track.BlockedCooldownRemaining <= 0.0f && !Player.HasCurrentClipFinished() && Player.GetCurrentRate() != 0.0f)
            {
                LOG_VERBOSE(LogAnimation, "[{}]: Blocked. Reversing [{}].", this->GetNameAsString(), Track.Clip->Name)
                Player.SetCurrentRate(-Player.GetCurrentRate());
                Track.BlockedCooldownRemaining = this->BlockedCooldown;
                this->NotifyPlaybackChanged(Track.Clip->Name);
            }
            break;
        }
        default:
        {
            break;
        }
        }
    }
}

bool Jafg::AMeshSceneAnimationComponent::Moves(LTrack const& Track, AActorComponent const* Component) const
{
    LBoundClip const& Bound{this->GetBoundClip(*Track.Clip)};
    for (auto const* It{DynamicCast<ASceneComponent>(Component)}; It; It = It->GetParent())
    {
        if (std::ranges::any_of(Bound.Animated, [&](auto const& Animated) { return this->Targets[Animated.first].Component == It; }))
        {
            return true;
        }
    }
    return false;
}

#if JAFG_WITH_EDITOR
void Jafg::AMeshSceneAnimationComponent::SelectedTick(WEditorWorldViewer& Viewer, f32 Dt)
{
    Super::SelectedTick(Viewer, Dt);

    /*
     * In a world without time, the actor does not tick (unless it was made to), and neither does this component. The
     * editor then plays the clips while this component is selected, so that the controls in its details work.
     */
    if (this->GetWorld().IsTimeDesisted() && !this->GetOwningActor().CanEverTickInDormantTimes())
    {
        this->UpdatePose(Dt);
    }
}
#endif /* JAFG_WITH_EDITOR */

void Jafg::AMeshSceneAnimationComponent::SetTargets(LMeshSceneProjection const& Projection)
{
    this->Reset();
    this->Targets.clear();
    this->Skeleton = {};
    this->Bindings.clear();

    this->Targets.reserve(Projection.Nodes.size());
    this->Skeleton.Joints.reserve(Projection.Nodes.size());
    for (auto const& Node: Projection.Nodes)
    {
        check(Node.Component)
        LWorldTrans const& Rest{Node.Component->GetLocalTransform()};
        this->Targets.push_back(LTarget{.Component = Node.Component, .Rest = Rest});
        this->Skeleton.Joints.push_back(LSkeleton::LJoint{.Name = Node.Name, .Parent = -1, .Rest = ::Jafg::ToJointTransform(Rest)});
    }
    this->Skeleton.RebuildLookup();
}

void Jafg::AMeshSceneAnimationComponent::AddTarget(LString Name, ASceneComponent& Component)
{
    /* Bindings refer to the targets by their index. Start over from the rest pose. */
    this->Reset();
    this->Bindings.clear();
    for (LTarget& Target: this->Targets)
    {
        Target.AnimatedPaths = 0;
    }

    LWorldTrans const& Rest{Component.GetLocalTransform()};
    this->Targets.push_back(LTarget{.Component = &Component, .Rest = Rest});
    this->Skeleton.Joints.push_back(LSkeleton::LJoint{.Name = std::move(Name), .Parent = -1, .Rest = ::Jafg::ToJointTransform(Rest)});
    this->Skeleton.RebuildLookup();
}

std::size_t Jafg::AMeshSceneAnimationComponent::AddAnimations(LPluginInfo Namespace, LStringView Path)
{
    LAnimationLibraryRef Library{this->GetEngine().GetSubsystemChecked<JMeshSubsystem>()->LoadAnimations(Namespace, Path)};
    if (!Library)
    {
        LOG_ERROR(LogAnimation, "[{}]: Failed to add the animations of [{}].", this->GetNameAsString(), Path)
        return 0;
    }
    std::size_t const Count{Library->Clips.size()};
    this->AddAnimations(std::move(Library));
    return Count;
}

void Jafg::AMeshSceneAnimationComponent::AddAnimations(LAnimationLibraryRef Library)
{
    check(Library)
    if (!algo::contains(this->Libraries, Library))
    {
        this->Libraries.push_back(std::move(Library));
    }
}

Jafg::LAnimationClipRef Jafg::AMeshSceneAnimationComponent::FindClip(LStringView Name) const noexcept
{
    /* Later files hide earlier ones. */
    for (auto It{this->Libraries.rbegin()}; It != this->Libraries.rend(); ++It)
    {
        if (LAnimationClipRef Clip{(*It)->FindClip(Name)})
        {
            return Clip;
        }
    }
    return nullptr;
}

TArray<Jafg::LAnimationClipRef> Jafg::AMeshSceneAnimationComponent::GetClips() const
{
    TArray<LAnimationClipRef> Result;
    for (auto const& Library: this->Libraries)
    {
        for (auto const& Clip: Library->Clips)
        {
            /* Not the ones that are hidden by a clip of the same name. */
            if (this->FindClip(Clip->Name) == Clip)
            {
                Result.push_back(Clip);
            }
        }
    }
    return Result;
}

bool Jafg::AMeshSceneAnimationComponent::Play(LStringView Clip, LAnimationPlayParams const& Params /* = DefaultPlayParams */)
{
    LAnimationClipRef Found{this->FindClip(Clip)};
    if (!Found)
    {
        LOG_VERBOSE(LogAnimation, "[{}]: No clip [{}] to play.", this->GetNameAsString(), Clip)
        return false;
    }
    this->Play(std::move(Found), Params);
    return true;
}

void Jafg::AMeshSceneAnimationComponent::Play(LAnimationClipRef Clip, LAnimationPlayParams const& Params /* = DefaultPlayParams */)
{
    if (!Clip)
    {
        this->Stop(Params.BlendTime);
        return;
    }

    /* Its own player, moved to the end: Of clips that animate the same parts, the one played last wins. */
    auto It{std::ranges::find(this->Tracks, Clip, &LTrack::Clip)};
    if (It == this->Tracks.end())
    {
        this->Tracks.push_back(LTrack{.Clip = Clip});
    }
    else
    {
        std::rotate(It, std::next(It), this->Tracks.end());
    }
    LTrack& Track{this->Tracks.back()};

    /* A new request: Whatever blocked the previous one is forgotten. */
    Track.StoppedRate.reset();
    Track.BlockedCooldownRemaining = 0.0f;
    Track.Player.Play(Clip, Params);
    this->NotifyPlaybackChanged(Clip->Name);
}

void Jafg::AMeshSceneAnimationComponent::Stop(f32 BlendTime /* = 0.0f */)
{
    for (LTrack& Track: this->Tracks)
    {
        Track.StoppedRate.reset();
        Track.BlockedCooldownRemaining = 0.0f;
        Track.Player.Stop(BlendTime);
        this->NotifyPlaybackChanged(Track.Clip->Name);
    }
}

void Jafg::AMeshSceneAnimationComponent::Reset()
{
    /* Their names, as the clips may go with the tracks. */
    TArray<LString> Stopped;
    for (LTrack const& Track: this->Tracks)
    {
        Stopped.push_back(Track.Clip->Name);
    }
    this->Tracks.clear();
    for (LTarget const& Target: this->Targets)
    {
        ::Jafg::MoveTarget(*Target.Component, Target.AnimatedPaths, Target.Rest.t, Target.Rest.r, Target.Rest.s);
    }
    for (LString const& Clip: Stopped)
    {
        this->NotifyPlaybackChanged(Clip);
    }
}

Jafg::AMeshSceneAnimationComponent::LTrack const* Jafg::AMeshSceneAnimationComponent::FindTrack(LStringView Clip) const noexcept
{
    LAnimationClipRef const Found{this->FindClip(Clip)};
    if (!Found)
    {
        return nullptr;
    }
    auto const It{std::ranges::find(this->Tracks, Found, &LTrack::Clip)};
    return It == this->Tracks.end() ? nullptr : &*It;
}

Jafg::LAnimationPlayer* Jafg::AMeshSceneAnimationComponent::FindPlayer(LStringView Clip) noexcept
{
    LTrack const* const Track{this->FindTrack(Clip)};
    return Track ? &const_cast<LTrack*>(Track)->Player : nullptr;
}

Jafg::LAnimationPlayer const* Jafg::AMeshSceneAnimationComponent::FindPlayer(LStringView Clip) const noexcept
{
    LTrack const* const Track{this->FindTrack(Clip)};
    return Track ? &Track->Player : nullptr;
}

void Jafg::AMeshSceneAnimationComponent::UpdatePose(f32 Dt)
{
    bool bAny{false};
    for (LTrack& Track: this->Tracks)
    {
        if (Track.Player.IsPlaying())
        {
            Track.Player.Advance(Dt * this->PlayRate);
            bAny = true;
        }
    }
    /* Else in the rest pose. Nothing moves. */
    if (bAny)
    {
        this->ApplyPose();
    }
}

void Jafg::AMeshSceneAnimationComponent::ApplyPose()
{
    for (LTrack const& Track: this->Tracks)
    {
        if (!Track.Player.IsPlaying())
        {
            continue;
        }

        Track.Player.Evaluate(this->Skeleton, [this](LAnimationClip const& Clip) -> LAnimationClipBinding const&
        {
            return this->GetBoundClip(Clip).Binding;
        }, this->Pose);
        check(this->Pose.size() == this->Targets.size())

        /* Only what the clip animates. The parts of other clips are theirs. */
        for (auto const& [Idx, Paths]: this->GetBoundClip(*Track.Clip).Animated)
        {
            LTarget const& Target{this->Targets[Idx]};
            LJointTransform const& Joint{this->Pose[Idx]};
            LJointTransform const& Rest{this->Skeleton.Joints[Idx].Rest};
            /* The rest pose exactly as it was (the pose is single precision, the world might not be). */
            ::Jafg::MoveTarget(*Target.Component, Paths
                , Joint.T == Rest.T ? Target.Rest.t : LWorldVec3{Joint.T}
                , Joint.R == Rest.R ? Target.Rest.r : LWorldQuat{Joint.R}
                , Joint.S == Rest.S ? Target.Rest.s : LWorldVec3{Joint.S}
                );
        }
    }
}

Jafg::AMeshSceneAnimationComponent::LBoundClip const& Jafg::AMeshSceneAnimationComponent::GetBoundClip(LAnimationClip const& Clip) const
{
    auto [It, bInserted]{this->Bindings.try_emplace(&Clip)};
    if (bInserted)
    {
        LBoundClip& Bound{It->second};
        Bound.Binding = LAnimationClipBinding::Bind(Clip, this->Skeleton);
        for (auto const& Entry: Bound.Binding.Entries)
        {
            u8 const Path{::Jafg::ToPathBit(Clip.Channels[Entry.Channel].Path)};
            this->Targets[Entry.Joint].AnimatedPaths |= Path;
            auto Animated{std::ranges::find(Bound.Animated, static_cast<u32>(Entry.Joint), &std::pair<u32, u8>::first)};
            if (Animated == Bound.Animated.end())
            {
                Bound.Animated.emplace_back(static_cast<u32>(Entry.Joint), Path);
            }
            else
            {
                Animated->second |= Path;
            }
        }

        if (Bound.Binding.Entries.empty())
        {
            LOG_WARNING(LogAnimation, "[{}]: Clip [{}] does not animate any of the [{}] nodes. Is it made for another scene?"
                , this->GetNameAsString(), Clip.Name, this->Targets.size())
        }
        else if (Bound.Binding.UnboundChannels > 0)
        {
            LOG_VERBOSE(LogAnimation, "[{}]: [{}] channels of clip [{}] animate nodes that are no targets. They are ignored."
                , this->GetNameAsString(), Bound.Binding.UnboundChannels, Clip.Name)
        }
    }
    return It->second;
}

namespace Jafg
{

namespace
{

//# Steps of the time in the controls. In seconds.
constexpr f64 ControlsTimeStep{ 0.01 };

//# What the rows of the controls share. @see #GetEditorNode<LMeshSceneAnimationControls>
struct LMeshSceneAnimationControlsState final
{
    AMeshSceneAnimationComponent* Comp{};
    //# The field itself.
    LMeshSceneAnimationControls* Controls{};
    WInput_Slider* Time{};
    WText* Status{};

    //# The clip of the controls: the chosen one, else the first one. Null if there is none.
    NODISCARD LAnimationClipRef GetClip() const
    {
        if (LAnimationClipRef Clip{this->Comp->FindClip(this->Controls->Clip)})
        {
            return Clip;
        }
        TArray<LAnimationClipRef> const Clips{this->Comp->GetClips()};
        return Clips.empty() ? nullptr : Clips.front();
    }

    //# The player of the clip of the controls. Null if it was not played (yet).
    NODISCARD LAnimationPlayer* GetPlayer() const
    {
        LAnimationClipRef const Clip{this->GetClip()};
        return Clip ? this->Comp->FindPlayer(Clip->Name) : nullptr;
    }

    //# Whether #Clip plays (and is not fading out to the rest pose).
    NODISCARD bool IsCurrent(LAnimationClip const* Clip) const
    {
        LAnimationPlayer const* const Player{Clip ? this->Comp->FindPlayer(Clip->Name) : nullptr};
        return Player && Player->GetCurrentClip() == Clip;
    }

    //#
    //# Plays the clip forwards (#Direction 1) or backwards (-1). From where it is if it already plays, else from its
    //# start (from its end backwards). Also from there if it reached the end it is played towards.
    //#
    void Play(f32 Direction)
    {
        LAnimationClipRef Clip{this->GetClip()};
        if (!Clip)
        {
            return;
        }
        LAnimationPlayer const* const Player{this->GetPlayer()};
        f32 const Time{Player ? Player->GetCurrentTime() : 0.0f};
        bool const bContinue{this->IsCurrent(Clip.get())
            && (this->Controls->bLoop || (Direction > 0.0f ? Time < Clip->Duration : Time > 0.0f))};
        this->Comp->Play(std::move(Clip), {.BlendTime = 0.0f, .Rate = Direction, .bLoop = this->Controls->bLoop, .bRestart = !bContinue});
    }

    void Pause() const
    {
        if (LAnimationPlayer* const Player{this->GetPlayer()})
        {
            Player->SetCurrentRate(0.0f);
            if (LAnimationClipRef const Clip{this->GetClip()})
            {
                this->Comp->NotifyPlaybackChanged(Clip->Name);
            }
        }
    }

    //# Moves the clip to a time and pauses it there.
    void Scrub(f32 Time)
    {
        LAnimationClipRef Clip{this->GetClip()};
        if (!Clip)
        {
            return;
        }
        if (!this->IsCurrent(Clip.get()))
        {
            this->Comp->Play(std::move(Clip), {.BlendTime = 0.0f, .Rate = 0.0f, .bLoop = this->Controls->bLoop, .StartTime = Time, .bRestart = true});
            return;
        }
        LAnimationPlayer& Player{*this->GetPlayer()};
        Player.SetCurrentRate(0.0f);
        Player.SetCurrentTime(Time);
        this->Comp->NotifyPlaybackChanged(Clip->Name);
    }

    void SetLoop(bool bLoop)
    {
        this->Controls->bLoop = bLoop;
        if (LAnimationClipRef Clip{this->GetClip()}; this->IsCurrent(Clip.get()))
        {
            /* Playing the current clip again only changes how it plays. */
            this->Comp->Play(std::move(Clip), {.BlendTime = 0.0f, .Rate = this->GetPlayer()->GetCurrentRate(), .bLoop = bLoop});
        }
    }

    NODISCARD LString Describe() const
    {
        if (this->Comp->GetClips().empty())
        {
            return "No clips";
        }
        LAnimationPlayer const* const PlayerPtr{this->GetPlayer()};
        if (!PlayerPtr || !PlayerPtr->IsPlaying())
        {
            return "Rest pose";
        }
        LAnimationPlayer const& Player{*PlayerPtr};
        LAnimationClip const* const Current{Player.GetCurrentClip()};
        if (!Current)
        {
            return "Fading to the rest pose";
        }
        f32 const Rate{Player.GetCurrentRate()};
        LStringView const What{Rate == 0.0f
            ? "paused"
            : Player.HasCurrentClipFinished()
                ? "finished"
                : Rate > 0.0f ? "forwards" : "backwards"
            };
        return algo::sprintf("{} {} at {:.2f} of {:.2f} s", Current->Name, What, Player.GetCurrentTime(), Current->Duration);
    }

    //# Shows the playback of the component. Every tick of the inspector.
    void Refresh()
    {
        check(this->Time && this->Status)

        LAnimationClipRef const Clip{this->GetClip()};
        this->Time->SetRange(0.0, maths::max(Clip ? static_cast<f64>(Clip->Duration) : 0.0, ControlsTimeStep));
        f64 const Value{this->IsCurrent(Clip.get()) ? static_cast<f64>(this->GetPlayer()->GetCurrentTime()) : 0.0};
        if (maths::abs(Value - this->Time->GetValue()) >= ControlsTimeStep * 0.5)
        {
            this->Time->SetValue(Value, false);
        }

        if (LString Text{this->Describe()}; Text != this->Status->GetContent())
        {
            this->Status->SetContent(std::move(Text));
        }
    }
};

} /* ~Namespace <Anonymous> */

} /* ~Namespace Jafg */

template<>
Jafg::Detail::LNodeFactoryBase Jafg::GetEditorNode<Jafg::LMeshSceneAnimationControls>(TEditorNodeCreateInfo<LMeshSceneAnimationControls> const& Info) noexcept
{
    check(Info.Owner)
    auto& Prefs{GetSingleton<JUserPreferences>()};
    LViewport& Viewport{Info.Viewport};
    EJxxFieldFlags const Flags{Info.Flags};

    auto State{std::make_shared<LMeshSceneAnimationControlsState>(LMeshSceneAnimationControlsState{
        .Comp = &Info.Owner->AsStatic<AMeshSceneAnimationComponent>(),
        .Controls = &Info.Field,
        })};
    LAnimationClipRef const Clip{State->GetClip()};
    f64 const Duration{Clip ? static_cast<f64>(Clip->Duration) : 0.0};

    TArray<LInputListItem> Items;
    for (auto const& Each: State->Comp->GetClips())
    {
        Items.emplace_back(Each->Name);
    }
    bool const bHasClips{!Items.empty()};

    //# A row with a label and some content, as every other field.
    auto const Row{[&](LString Name, LString Tooltip, auto&& Content) -> Detail::LNodeFactoryBase
    {
        auto RowState{std::make_shared<LEditorRowState>()};
        return NewNode(Viewport).Class<WHParent>()
            .Anchor(EAnchor::HFill)
            .Space(1_spt)
            .Tooltip(std::move(Tooltip))
        [
            EditorComponentLabel(Flags, Viewport, std::move(Name), RowState)
            + EditorComponentContentWrapper(Flags, Viewport, RowState)
            [
                std::forward<decltype(Content)>(Content)
            ]
            + EditorResetButton(Flags, Viewport, false, [](WButton& Self) {}, LEditorRowState::Lambda<WButton>(RowState))
        ];
    }};

    auto const Button{[&](LString Content, LString Icon, LString Tooltip, auto OnClick)
    {
        return NewNode(Viewport).Class<WTextButtonIconizedDouble>()
            .Palette(*Prefs.SecondaryPaletteSolid)
            .InAllBrushes<&LBoxBrush::Padding>(Prefs.InputPadding)
            .Content(std::move(Content))
            .LeftIcon({JafgInfo, std::move(Icon)})
            .Tooltip(std::move(Tooltip))
            .Enabled(bHasClips)
            .OnKeyEventFocused([OnClick=std::move(OnClick)](WNode& Self, LNodeKeyEventInfo const& KeyInfo, LKeyEvent const& Event) mutable
            {
                if (Event.Is<ERawInputStateBits::Release>(ELogicalKey::LeftMouseButton) && Self.AabbTest(KeyInfo))
                {
                    OnClick();
                    return LNodeReply::Handled();
                }
                return LNodeReply::Unhandled();
            });
    }};

    auto Factory{
          Row("Clip", "The clip that the controls play.", NewNode(Viewport).Class<WInput_List>()
            .Anchor(EAnchor::HFill)
            .Content(Clip ? Clip->Name : LString{"<None>"})
            .Items(std::move(Items))
            .Enabled(bHasClips)
            .OnValueChanged([State](LInputListItem const& Selected)
            {
                State->Controls->Clip = Selected.Identifier;
            }))
        + Row("Playback", "Play the clip forwards or backwards from where it is, pause it, or go back to the rest pose."
            , NewNode(Viewport).Class<WHParent>()
                .Anchor(EAnchor::Fill)
                .Space(2_spt)
            [
                Button("Play", "Icons/Start", "Plays the clip forwards. From its start if it does not play or reached its end.", [State]
                {
                    State->Play(1.0f);
                })
                + Button("Reverse", "Icons/ArrowLeft", "Plays the clip backwards. From its end if it does not play or reached its start.", [State]
                {
                    State->Play(-1.0f);
                })
                + Button("Pause", "Icons/Pause", "Holds the clip where it is.", [State]
                {
                    State->Pause();
                })
                + Button("Rest", "Icons/Stop", "Stops the clip and moves everything back to the rest pose.", [State]
                {
                    State->Comp->Reset();
                })
            ])
        + Row("Loop", "Whether the controls play the clip in a loop.", NewNode(Viewport).Class<WInput_Boolean>()
            .Anchor(EAnchor::HFill)
            .Value(Info.Field.bLoop)
            .OnValueChanged([State](WInput_Boolean& Self)
            {
                State->SetLoop(Self.GetValue());
            }))
        + Row("Time", "Where the clip is, in seconds. Moving it pauses the clip there.", NewNode(Viewport).Class<WInput_Slider>().SaveTo(&State->Time)
            .Anchor(EAnchor::HFill)
            .Minimum(0.0)
            .Maximum(maths::max(Duration, ControlsTimeStep))
            .Step(ControlsTimeStep)
            .Value(State->IsCurrent(Clip.get()) ? static_cast<f64>(State->GetPlayer()->GetCurrentTime()) : 0.0)
            .OnValueChanged([State](f64 Value)
            {
                State->Scrub(static_cast<f32>(Value));
            }))
        + Row("State", "What plays.", NewNode(Viewport).Class<WText>().SaveTo(&State->Status)
            .Anchor(EAnchor::HFill)
            .TextTint(Colors::Gray)
            .Content(State->Describe()))
        };

    if (Info.UpdateValue)
    {
        check(!*Info.UpdateValue)
        *Info.UpdateValue = [State]
        {
            State->Refresh();
        };
    }

    return Factory;
}
