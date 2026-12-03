// Copyright mzoesch. All rights reserved.

#include "Jgc/Framework/HumanoidHairPreviews.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Framework/Actor.h"
#include "Framework/EyeComponent.h"
#include "Framework/Frontend.h"
#include "Framework/MaterialSubsystem.h"
#include "Framework/MeshSubsystem.h"
#include "Framework/SkeletalMeshComponent.h"
#include "Framework/Surface.h"
#include "Framework/WorldCapture.h"
#include "Jgc/Framework/HumanoidHair.h"

namespace
{

//# Behind the head in the portraits.
constexpr LLinearColor Backdrop{ 0.030f, 0.034f, 0.042f, 1.0f };
//# The vertical field of view of the portraits.
constexpr f32 PortraitFov{ maths::radians(26.0f) };
//# How far the eye is from the middle of the head, for a head of the authored size.
constexpr f32 PortraitDistance{ 0.8f };
//# How far the eye is turned from the front of the face towards its left, and how far it looks down at it.
constexpr f32 PortraitYaw{ maths::radians(28.0f) };
constexpr f32 PortraitPitch{ maths::radians(8.0f) };

//# A directional light that comes from #From (in the space of the head: +X its left, +Y up, +Z its front).
NODISCARD Jafg::LLight MakeStudioLight(LWorldQuat const& Space, LVec3F const& From, f32 const Intensity, LLinearColor3 const& Tint) noexcept
{
    /* As ALightComponent::SetDirection: An upright basis around the direction the light travels. */
    LVec3F const Forward{maths::normalize(Space * -From)};
    LVec3F const Reference{maths::abs(Forward.y) < 0.999f ? maths::up_vector<LVec3F> : maths::forward_vector<LVec3F>};
    LVec3F const Right{maths::normalize(maths::cross(Reference, Forward))};
    LVec3F const Up{maths::cross(Forward, Right)};

    Jafg::LLight Light;
    Light.Type = Jafg::ELight::Directional;
    Light.Rotation = glm::quat_cast(LMat3F{Right, Up, Forward});
    Light.Intensity = Intensity;
    Light.Tint = Tint;
    return Light;
}

} /* ~Namespace <Anonymous> */

Jgc::LHumanoidHairPreviews::LHumanoidHairPreviews(Jafg::LWorld& InWorld, LHumanoidBodyInfo const& Info /* = {} */)
    : World{InWorld}
    , HairMaterialName{Info.HairMaterial}
{
    Jafg::AActor& Spawned{*Jafg::SpawnDeferredObject(Jafg::TWorldStaticInit<Jafg::AActor>{this->World})([this, &Info](Jafg::AActor& Preview)
    {
        Preview.EditorName = "Hair previews";
        /* Only the portraits show it. */
        Preview.SetAllowRendering(false);
#if JAFG_WITH_EDITOR
        Preview.SetEditorHitTestable(false);
#endif /* JAFG_WITH_EDITOR */

        auto& Root{Preview.EmplaceRootComponent<Jafg::ASceneComponent>()};
        /* The head eye that a body expects. Nothing looks out of it. */
        Preview.EmplaceSceneComponentTo<Jafg::AEyeComponent>(Root);
        LHumanoidBodyInfo Body{Info};
        Body.Animations.clear();
        Body.bThirdPersonView = false;
        this->Body = EquipHumanoidBody(Preview, Body);
        if (!this->Body)
        {
            return;
        }

        /* Every hair of the file, built once. Only the look changes. */
        this->HairFile = LoadHumanoidHairs(*Preview.GetEngine().GetSubsystemChecked<Jafg::JMeshSubsystem>(), Info.HairFile);
        for (LHumanoidHairs::LHair const& Source: this->HairFile ? std::span{this->HairFile->Hairs} : std::span<LHumanoidHairs::LHair const>{})
        {
            auto& Hair{Preview.EmplaceSceneComponentTo<Jafg::ASkeletalMeshComponent>(*this->Body, [&Source](Jafg::ASkeletalMeshComponent& Comp)
            {
                Comp.EditorName = algo::sprintf("Hair ({})", Source.Name);
            })};
            Hair.SetMesh(BuildHumanoidHair(this->Body->GetMesh(), this->HairFile, Source.Name));
            Hair.SetFollowParentPose(true);
            this->Hairs.push_back(Source.Name);
            this->HairComponents.push_back(&Hair);
        }
    })};
    this->Actor = &Spawned;
}

Jgc::LHumanoidHairPreviews::~LHumanoidHairPreviews()
{
    /* The pending capture prepares its tiles with this. */
    if (std::shared_ptr<Jafg::LWorldCapture> const Shown{this->Pictures.lock()})
    {
        Shown->Cancel();
    }
    /* E.g., not if the world is torn down, and the actor with it. */
    if (Jafg::AActor* const Preview{this->GetActor()}; Preview && !Preview->_IsGarbage())
    {
        Preview->MarkAsGarbage_v2();
    }
}

std::shared_ptr<Jafg::LWorldCapture const> Jgc::LHumanoidHairPreviews::GetPictures(Jafg::LSurface& Surface)
{
    if (std::shared_ptr<Jafg::LWorldCapture> Existing{this->Pictures.lock()})
    {
        return Existing;
    }
    auto Created{std::make_shared<Jafg::LWorldCapture>(Surface, Jafg::LWorldCapture::LCreateInfo{
        .TileExtent = {PortraitExtent, PortraitExtent},
        .TileCount = static_cast<u32>(this->Hairs.size() + 1),
        .Columns = 3,
        .ClearColor = Backdrop,
        })};
    this->Pictures = Created;
    return Created;
}

Jafg::AActor* Jgc::LHumanoidHairPreviews::GetActor() const noexcept
{
    return this->Actor.IsValidSlow() ? const_cast<Jafg::AActor*>(this->Actor.get()) : nullptr;
}

void Jgc::LHumanoidHairPreviews::Capture(LHumanoidShape const& Shape, LHumanoidAppearance const& Appearance)
{
    Jafg::AActor* const Preview{this->GetActor()};
    std::shared_ptr<Jafg::LWorldCapture> const Shown{this->Pictures.lock()};
    if (!Preview || !this->Body || !Shown)
    {
        return;
    }

    /* The look of the humanoid, without hair of its own: The portraits each add theirs. */
    if (auto* ShapeComp{Preview->GetComponent<AHumanoidShapeComponent>()})
    {
        ShapeComp->SetShape(Shape);
    }
    if (auto* AppearanceComp{Preview->GetComponent<AHumanoidAppearanceComponent>()})
    {
        LHumanoidAppearance Bald{Appearance};
        Bald.Hair.clear();
        AppearanceComp->SetAppearance(Bald);
    }

    auto& Materials{*this->World.GetMutableFrontend().GetSubsystemChecked<Jafg::JMaterialSubsystem>()};
    if (!this->HairMaterial)
    {
        this->HairMaterial = Materials.CreateUniquePbrInstance(JgcInfo, this->HairMaterialName);
    }
    MakeHairParameters(this->HairMaterial->Template, Appearance).ToDevice(this->HairMaterial->MakeDirty());
    for (Jafg::ASkeletalMeshComponent* const Hair: this->HairComponents)
    {
        if (Hair->GetPbrMaterialInstance() != this->HairMaterial)
        {
            Hair->SetPbrMaterialInstance(this->HairMaterial);
        }
    }

    /* The same view of the head for every hair. */
    std::optional<LWorldVec3> const Head{FindHumanoidHeadCenter(*this->Body)};
    if (!Head)
    {
        return;
    }
    LWorldQuat const Space{Preview->GetRootComponent().GetWorldRotationSlow()};
    LVec3F const ToEye{Space * (maths::angle_axis(PortraitYaw, maths::up_vector<LVec3F>)
        * maths::angle_axis(-PortraitPitch, maths::right_vector<LVec3F>) * maths::forward_vector<LVec3F>)};
    f32 const Distance{PortraitDistance * maths::clamp(Shape.HeadSize, 0.5f, 2.0f)};
    LWorldEye const Eye{
        .vert_fov = PortraitFov,
        .near_frustum = 0.05f,
        .far_frustum = 10.0f,
        .translation = *Head + LWorldVec3{ToEye * Distance},
        .front = -ToEye,
        .up = Space * maths::up_vector<LVec3F>,
        };

    /* A warm key light from the side of the eye, a cool fill from the other one and a light from behind for the edges of the hair. */
    TArray<Jafg::LLight> Lights{
        ::MakeStudioLight(Space, LVec3F{0.55f, 0.55f, 0.65f}, 2.6f, LLinearColor3{1.0f, 0.94f, 0.86f}),
        ::MakeStudioLight(Space, LVec3F{-0.75f, 0.05f, 0.65f}, 0.9f, LLinearColor3{0.80f, 0.88f, 1.0f}),
        ::MakeStudioLight(Space, LVec3F{-0.25f, 0.6f, -0.75f}, 2.0f, LLinearColor3{1.0f, 1.0f, 1.0f}),
        };

    Shown->Capture(this->World, std::move(Lights), [this, Eye](u32 const Tile) -> std::optional<Jafg::LWorldCapture::LTileView>
    {
        Jafg::AActor* const Shown{this->GetActor()};
        if (!Shown || Tile > this->HairComponents.size())
        {
            return std::nullopt;
        }
        /* Tile 0 is bald. */
        for (auto Idx{0uz}; Idx < this->HairComponents.size(); ++Idx)
        {
            this->HairComponents[Idx]->SetShouldRender(Idx + 1 == Tile);
        }
        return Jafg::LWorldCapture::LTileView{.Eye = Eye, .Actors = {Shown}};
    });
}
