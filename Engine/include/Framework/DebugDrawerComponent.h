// Copyright mzoesch. All rights reserved.

#pragma once

#include "Framework/PersonaControllerComponent.h"
#include "Rhi/Material.h"
#include "DebugDrawerComponent.generated.h"

namespace Jafg
{

#if JAFG_WITH_EDITOR

namespace SSBO
{

struct Ray: rhi::ssbo_template<Ray>
{
    constexpr Ray(LVec3F Origin, LVec3F End, LColor Tint) noexcept: Origin{Origin}, End{End}, Tint{Tint} {}

    LVec3F Origin;
    f32 _pad0{1.0f};
    LVec3F End;
    LColor Tint;
};
static_assert(rhi::ssbo<Ray>);

} /* ~Namespace SSBO */

DECLARE_JAFG_CLASS()
class ENGINE_API ADebugDrawerComponent : public APersonaControllerComponent
{
    GENERATED_CLASS_BODY()

protected:

    DEFAULT_WORLD_CONSTRUCTORS_BODY(ADebugDrawerComponent)
    {
        this->bTick = true;
        this->SetShouldRender(true);
    }

public:

    static constexpr u64 MaxLineCount{16'384};
    static constexpr f32 OneTimeDraw{0.0f};

    static constexpr u64 ShaderSpace{0uz};
    static constexpr u64 DebugLinesIndex{0uz};
    static constexpr u64 ViewProjIndex{1uz};

    virtual void OnAttach(AActor& InOwner) override;
    virtual void ParentTick(f32 Dt) override;
    //# Adds a custom draw that is never culled.
    virtual void GatherDraws(LDrawGatherInfo const& Gather, LParentRenderInfo const& Parent) const override;
    virtual void RecordCustomDraw(LActorRenderInfo const& Info, LDrawPacket const& Packet) const override;

    virtual void OnDeferredRender(LActorRenderInfo const& Info) const;

    struct LineCreateInfo final
    {
        LColor Tint;
        f32 Duration{ OneTimeDraw };
        LWorldLine3 Value;
        LWorldLine3 const* operator->() const noexcept { return &this->Value; }
    };
    //# Lines over #MaxLineCount are dropped (and logged), e.g., the triangles of dense meshes in physics visualization.
    void AddLine(LineCreateInfo Line) noexcept
    {
        if (this->IncomingLines.size() >= MaxLineCount)
        {
            ++this->DroppedLineCount;
            return;
        }
        this->IncomingLines.emplace_back(std::move(Line));
    }

    struct RayCreateInfo final
    {
        LColor Tint;
        f32 Duration{ OneTimeDraw };
        LWorldMagRay3 Value;
        LWorldMagRay3 const* operator->() const noexcept { return &this->Value; }
    };
    void AddRay(RayCreateInfo Ray) noexcept { this->IncomingRays.emplace_back(std::move(Ray)); }

    struct AabbCreateInfo final
    {
        LColor Tint;
        f32 Duration{ OneTimeDraw };
        LWorldAabb3 Value;
        LWorldAabb3 const* operator->() const noexcept { return &this->Value; }
    };
    void AddAabb(AabbCreateInfo Aabb) noexcept { this->IncomingAabbs.emplace_back(std::move(Aabb)); }

    struct SphereCreateInfo final
    {
        LColor Tint;
        f32 Duration{ OneTimeDraw };
        LWorldVec3 Center;
        f32 Radius;

        //# Wireframe resolution of debug spheres. Segments around the equator, rings from pole to pole.
        u32 Segments{16};
        u32 Rings{8};

        NODISCARD FORCEINLINE constexpr u64 RayCount() const noexcept
        {
            return this->Segments * this->Rings + this->Segments * (this->Rings - 1);
        }
    };
    void AddSphere(SphereCreateInfo Sphere) noexcept { this->IncomingSpheres.emplace_back(std::move(Sphere)); }

    struct TextCreateInfo final
    {
        LColor Tint;
        f32 Duration{ OneTimeDraw };
        f32 Height;
        LWorldVec3 Location;
        LString Text;
        LWorldVec3 const* operator->() const noexcept { return &this->Location; }
    };
    void AddText(TextCreateInfo Text) noexcept { this->IncomingTexts.emplace_back(std::move(Text)); }

private:

    void RenderRays(LActorRenderInfo const& Info) const;
    void RenderTexts(LActorRenderInfo const& Info) const;

    mutable TArray<LineCreateInfo> IncomingLines;
    mutable TArray<RayCreateInfo> IncomingRays;
    mutable TArray<AabbCreateInfo> IncomingAabbs;
    mutable TArray<SphereCreateInfo> IncomingSpheres;
    mutable TArray<TextCreateInfo> IncomingTexts;

    mutable TArray<LineCreateInfo> Lines;
    mutable TArray<RayCreateInfo> Rays;
    mutable TArray<AabbCreateInfo> Aabbs;
    mutable TArray<SphereCreateInfo> Spheres;
    mutable TArray<TextCreateInfo> Texts;

    //# Lines that did not fit since the last render. @see #AddLine
    mutable u64 DroppedLineCount{};
    //# Whether dropped lines were logged. Only once until everything fits again.
    mutable bool bLoggedDroppedLines{};

    LMaterialInstanceRef RayInstance;
    rhi::frame_array<rhi::mapped_device_buffer> RayBuffers;
    rhi::frame_array<rhi::mapped_device_buffer> RayViewBuffers;

    LMaterialInstanceRef TextMaterialInstance;
};

#endif /* JAFG_WITH_EDITOR */

} /* ~Namespace Jafg */
