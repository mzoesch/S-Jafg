// Copyright mzoesch. All rights reserved.

#pragma once

#include "Rhi/RendererCore.h"
#include "Rhi/RenderInfo.h"
#include "Engine/WorldData.h"

namespace Jafg
{

class APersonaController;
struct LActorRenderInfo;

//#
//# A draw that is translucent: It is drawn after everything opaque, from the farthest to the closest, and might see
//# a copy of what is opaque behind it. @see LActorRenderInfo::TranslucentDraws
//#
struct LTranslucentDraw final
{
    //# Squared distance of the drawable from the eye.
    f64 DistanceSqr{};
    //# Whether the draw needs the thickness of the drawable (from its back faces on screen).
    bool bThickness{};
    //#
    //# Draws with the materials of the drawable. If an override is given, it draws only (the back faces of the
    //# drawable) with it instead, e.g. for the thickness.
    //#
    TFunction2<void(LActorRenderInfo const& Info, LMaterialInstance const* Override)> Draw;
};

//#
//# What a component inherits from its parent when it is rendered. Scene components hand their own world transform down
//# to their children, so that no component has to walk up the chain of its parents to find its world transform (see
//# ASceneComponent::GetWorldTransformSlow).
//#
struct LParentRenderInfo final
{
    //#
    //# The world transform of the transform parent of the rendered component (see ASceneComponent::GetTransformParent).
    //# The identity for roots that are not attached to another actor and for components without a transform.
    //#
    LWorldTrans WorldTransform{ maths::identity<LWorldTrans> };
};

class AActorComponent;
struct LStaticMesh;
struct LPbrMaterialInstance;

//# How to draw with a pbr material instance. @see LPbrMaterialInstance::GetDrawPlan
struct LPbrDrawPlan final
{
    //# Drawn first, if any. The back faces of double sided translucent materials.
    LMaterialInstance const* Back{};
    LMaterialInstance const* Front{};
    //# Drawn after everything opaque, sorted back to front.
    bool bTranslucent{};
    //# Whether the draw needs the thickness of the drawable, which comes from its back faces on screen.
    bool bThickness{};
};

//#
//# A single draw of a frame. The world gathers them once per frame (see AActorComponent::GatherDraws) and then records
//# each of them into every pass that can see it. Everything that does not depend on the pass is computed during the
//# gathering, e.g., the world transform and the bounds.
//#
struct LDrawPacket final
{
    //# World space bounds that a pass culls against. Empty if the draw is never culled, e.g., debug draws.
    LWorldAabb3 Bounds{ maths::identity<LWorldAabb3> };
    //# World transform of the component that added the draw.
    LWorldTrans Transform{ maths::identity<LWorldTrans> };
    //# The model matrix of #Transform.
    LMat4F Model{ 1.0f };
    //# Where translucent draws are sorted from. The center of the bounds or the translation of #Transform.
    LWorldVec3 Center{};
    //# The component that added the draw. It records it if it is a custom draw (see AActorComponent::RecordCustomDraw).
    AActorComponent const* Component{};

    //# Mesh draws only. Null for custom draws.
    LStaticMesh const* Mesh{};
    //# Mesh draws only. The material instance that the component owns, if any. Passes might prefer another one.
    LMaterialInstance const* Instance{};
    //# Mesh draws only. The pbr material of the component, if any. Its instance is #Instance.
    LPbrMaterialInstance const* Pbr{};
    //# Mesh draws with a pbr material only. Its plan for this frame (see LPbrMaterialInstance::GetDrawPlan).
    LPbrDrawPlan Plan{};
    //#
    //# Mesh draws only. The one primitive of #Mesh to draw, counted over all of its meshes (e.g., the one that has a
    //# material of its own). #AllPrimitives: All of them.
    //#
    u32 Primitive{ AllPrimitives };

    static constexpr u32 AllPrimitives{ std::numeric_limits<u32>::max() };

    NODISCARD FORCEINLINE constexpr bool IsCustom() const noexcept { return !this->Mesh; }
};

//# The draws of a frame. @see LDrawPacket
struct LDrawList final
{
    TArray<LDrawPacket> Packets;

    FORCEINLINE void Reset() noexcept { this->Packets.clear(); }
};

//# What a component needs to add its draws to a draw list. @see AActorComponent::GatherDraws
struct LDrawGatherInfo final
{
    //# The frame that the draws are gathered for.
    LRenderInfo const& Info;
    LDrawList& List;
};

//#
//# What a pass has bound for mesh draws so far, so that the same is not bound again for the next draw. Only used while
//# #bTrack is set: Between draws that bind everything through BindActorMeshMaterial and LStaticMesh::DrawIndexed. Code
//# that binds anything itself must not run while it is set, or invalidate it afterwards (see #Invalidate).
//#
struct LBoundMeshState final
{
    bool bTrack{};

    //# The instance whose pipeline, descriptor sets and push constants are bound and resolved.
    LMaterialInstance const* Instance{};
    vk::PipelineLayout Layout;
    vk::Pipeline Pipeline;
    std::array<vk::DescriptorSet, rhi::bound_descriptor_set_limit> Sets{};
    u32 SetCount{};

    std::optional<vk::PolygonMode> PolygonMode;
    vk::Buffer VertexBuffer;
    vk::Buffer IndexBuffer;

    //# Forgets everything that is bound. The tracking itself stays as it is.
    FORCEINLINE void Invalidate() noexcept { *this = LBoundMeshState{.bTrack = this->bTrack}; }
};

struct LActorRenderInfo: LRenderInfo
{
    //# The perspective eye.
    LWorldEye const& PerspectiveEye;

    //# RO buffers you should try to use. Do not modify.
    algo::transparent_unordered_string_map<vk::DescriptorSet> const& Sets;
    algo::transparent_unordered_string_map<rhi::mapped_device_buffer*> const& Buffers;

    //#
    //# The default perspective polygon mode. If rendering does not require a specific polygon mode,
    //# this one should be used.
    //# When it is your turn to draw. The rendering pipeline will be in this state. So do not set it explicitly.
    //# If your draw call requires something else; change it and then reset the command buffer to this polygon
    //# mode after your buffer submission.
    //#
    vk::PolygonMode DefaultPerspectivePolygonMode;

    LMaterialInstance* PreferredMaterial{};

    UBO::WorldData WorldData;

    //#
    //# The controller whose view is drawn. Null for draws that are not seen by a controller directly (e.g., shadow
    //# maps). E.g., to hide the inside of a body from the controller that looks out of it.
    //#
    APersonaController const* Viewer{};

    //# Delegates called after all employed renderables have been rendered.
    //# You may even add delegates here while already being in a post render delegate.
    mutable TArray<TFunction2<void(LActorRenderInfo const& Info)>> PostRenderDelegates;

    //#
    //# Whether translucent drawables should be queued into #TranslucentDraws instead of being drawn right away. Not
    //# for draws with a preferred material (e.g., shadows), which draw everything the same way.
    //#
    bool bDeferTranslucent{};
    //#
    //# Whether editor and debug overlays are drawn (billboards, debug shapes, gizmos). Not for captures of the world
    //# (e.g., a reflection probe): Overlays are not part of it, and they write resources of their own while drawn.
    //#
    bool bOverlays{ true };
    //# Drawn after everything opaque (and the skybox), from the farthest to the closest. @see LTranslucentDraw
    mutable TArray<LTranslucentDraw> TranslucentDraws;

    //# What the pass has bound so far. @see LBoundMeshState
    mutable LBoundMeshState Bound;

    //#
    //# Draws into several views at once only (see LWorld::DrawInfo::LMultiView): Every mesh draw is instanced over the
    //# views #FirstInstance up to #FirstInstance + #InstanceCount, which the material reads by the instance index. The
    //# viewport of a view is its index minus #ViewportBase. Else one instance and no base.
    //#
    mutable u32 FirstInstance{ 0u };
    mutable u32 InstanceCount{ 1u };
    mutable u32 ViewportBase{ 0u };

    //# Sets the polygon mode for the following draws. Skipped if it is already set while bindings are tracked.
    FORCEINLINE void SetPolygonMode(vk::PolygonMode Mode) const
    {
        if (!this->Bound.bTrack || this->Bound.PolygonMode != Mode)
        {
            this->CommandBuffer.setPolygonModeEXT(Mode);
            this->Bound.PolygonMode = Mode;
        }
    }
};

} /* ~Namespace Jafg */
