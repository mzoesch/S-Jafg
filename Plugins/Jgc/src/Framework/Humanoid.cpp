// Copyright mzoesch. All rights reserved.

#include "Jgc/Framework/Humanoid.h"
#include "Framework/Actor.h"
#include "Framework/EyeComponent.h"
#include "Framework/GimbalComponent.h"
#include "Framework/MeshSubsystem.h"
#include "Framework/MaterialSubsystem.h"
#include "Framework/SkeletalMeshComponent.h"
#include "Framework/CharacterMovementComponent.h"
#include "Framework/Frontend.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Jgc/Framework/CharacterAnimationComponent.h"
#include "Jgc/Framework/CameraBoomComponent.h"
#include "Jgc/Framework/HumanoidShapeComponent.h"
#include "Jgc/Framework/HumanoidAppearanceComponent.h"
#include "Jgc/Framework/PatrolComponent.h"

Jafg::ASkeletalMeshComponent* Jgc::EquipHumanoidBody(Jafg::AActor& Character, LHumanoidBodyInfo const& Info /* = {} */)
{
    check(Character.HasRootComponent())
    auto& Root{Character.GetRootComponent()};

    Jafg::LSkeletalMeshRef Mesh{Character.GetEngine().GetSubsystemChecked<Jafg::JMeshSubsystem>()->LoadSkeletalMesh(JgcInfo, Info.Mesh)};
    if (!Mesh)
    {
        LOG_ERROR(LogJgc, "[{}]: Failed to load the body [{}]. The character has none.", Character.GetNameAsString(), Info.Mesh)
        return nullptr;
    }

    /* Scene components only draw their children if they draw themselves. A plain root draws nothing but them. */
    Root.SetShouldRender(true);

    auto& Body{Character.EmplaceSceneComponentTo<Jafg::ASkeletalMeshComponent>(Root, [&](Jafg::ASkeletalMeshComponent& Comp)
    {
        Comp.SetMesh(std::move(Mesh));
        for (LStringView const Animations: Info.Animations)
        {
            Comp.AddAnimations(JgcInfo, Animations);
        }
        Comp.SetPbrMaterialInstance(Character.GetWorld().GetMutableFrontend().GetSubsystemChecked<Jafg::JMaterialSubsystem>()
            ->GetPbrInstance(JgcInfo, Info.PbrMaterial));
        Comp.FirstPersonBody = Jafg::EFirstPersonBody::Partial;
        Comp.SetFirstPersonJoints(Info.FirstPersonJoints);
    })};

    Character.EmplaceComponent<ACharacterAnimationComponent>();
    /* The proportions of the body (e.g., changed at a customization station). */
    Character.EmplaceComponent<AHumanoidShapeComponent>();
    /* The skin, the hair and the eyes (e.g., changed at a customization station). */
    Character.EmplaceComponent<AHumanoidAppearanceComponent>([&](AHumanoidAppearanceComponent& Comp)
    {
        Comp.SkinMaterial = LString{Info.PbrMaterial};
        Comp.HairMaterial = LString{Info.HairMaterial};
        Comp.HairFile = LString{Info.HairFile};
        Comp.EyeMaterial = LString{Info.EyeMaterial};
        Comp.EyePrimitives = {LString{Info.LeftEyePrimitive}, LString{Info.RightEyePrimitive}};
    });

    /* The movement drives the first eye directly below the root (see #ACharacterMovementComponent::GetHeadEye). */
    Jafg::AEyeComponent* Head{};
    for (auto const& Child: Root.GetChildren())
    {
        if ((Head = Child->As<Jafg::AEyeComponent>()))
        {
            break;
        }
    }
    if (!Head)
    {
        LOG_WARNING(LogJgc, "[{}]: The character has no head eye. Its body is drawn from every eye.", Character.GetNameAsString())
        return &Body;
    }
    Head->bFirstPerson = true;

    if (Info.bThirdPersonView)
    {
        /* Orbits the view around the head (see #ACharacterInputComponent). The zoom scales the arm. */
        auto& Gimbal{Character.EmplaceSceneComponentTo<Jafg::AGimbalComponent>(*Head, [](Jafg::AGimbalComponent& Comp)
        {
            Comp.MinZoom = 0.3f;
            Comp.MaxZoom = 10.0f;
        })};
        auto& Boom{Character.EmplaceSceneComponentTo<ACameraBoomComponent>(Gimbal)};
        Character.EmplaceSceneComponentTo<Jafg::AEyeComponent>(Boom, [Head](Jafg::AEyeComponent& Eye)
        {
            Eye.VertFov = Head->VertFov;
            Eye.NearFrustum = Head->NearFrustum;
            Eye.FarFrustum = Head->FarFrustum;
            Eye.BlendInTime = 0.35f;
        });
    }

    return &Body;
}

std::optional<LWorldVec3> Jgc::FindHumanoidHeadCenter(Jafg::ASkeletalMeshComponent const& Body) noexcept
{
    std::optional<u32> const Joint{Body.FindJoint(HumanoidHeadJoint)};
    if (!Joint)
    {
        return std::nullopt;
    }
    /* About half the height of a head, up in the space of the body, which a reshaped head scales. */
    LWorldTrans const Head{Body.GetJointWorldTransform(*Joint)};
    LWorldTrans const Space{Body.GetWorldTransformSlow()};
    return Head.t + LWorldVec3{Space.r * maths::up_vector<LVec3F>} * static_cast<LWorldReal>(0.1f * maths::max(Head.s.y, 0.0f));
}

Jafg::AActor& Jgc::SpawnPatrollingHumanoid(Jafg::LWorld& World, TArray<LWorldVec3> Waypoints, LHumanoidBodyInfo const& Info /* = {} */)
{
    check(!Waypoints.empty())

    return *Jafg::SpawnDeferredObject(Jafg::TWorldStaticInit<Jafg::AActor>{World})([&](Jafg::AActor& Actor)
    {
        Actor.EditorName = "Patrolling humanoid";
        Actor.SetCanEverTick(true);
        Actor.SetCanEverPhysicsTick(true);

        auto& Root{Actor.EmplaceRootComponent<Jafg::ASceneComponent>()};
        Root.SetLocalTranslationByTeleport(Waypoints.front());
        Actor.EmplaceSceneComponentTo<Jafg::AEyeComponent>(Root);
        Actor.EmplaceComponent<Jafg::ACharacterMovementComponent>();

        EquipHumanoidBody(Actor, Info);

        Actor.EmplaceComponent<APatrolComponent>([&](APatrolComponent& Comp)
        {
            Comp.Waypoints = std::move(Waypoints);
        });
    });
}
