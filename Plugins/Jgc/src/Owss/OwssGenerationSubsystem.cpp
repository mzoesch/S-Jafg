// Copyright mzoesch. All rights reserved.

#include "Jgc/Owss/OwssGenerationSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Framework/MaterialSubsystem.h"
#include "Framework/TextureSubsystem.h"
#include "Framework/Frontend.h"
#include "Framework/StaticMeshComponent.h"
#include "Framework/MeshSubsystem.h"
#include "Framework/MeshSceneProjection.h"
#include "Framework/MeshSceneAnimationComponent.h"
#include "Framework/Actor.h"
#include "Framework/LightComponent.h"
#include "Framework/RigidComponent.h"
#include "Framework/AvatarComponent.h"
#include "Framework/EyeComponent.h"
#include "Framework/GimbalComponent.h"
#include "Jgc/Framework/Vehicle.h"
#include "Jgc/Framework/DisplayComponent.h"
#include "Jgc/Framework/VehicleInputComponent.h"
#include "Jgc/Owss/OwssSupremePolicies.h"
#include "Jgc/User/Frontend/AnimationToggleDisplay.h"
#include "Jgc/User/Frontend/DisplayShell.h"
#include "Jgc/User/Frontend/VehicleDisplayScreens.h"
#include "Rhi/TextureCube.h"

void Jgc::JOwssGenerationSubsystem::Initialize(Jafg::LSubsystemCollection& Collection)
{
    Super::Initialize(Collection);

    auto& World{this->GetWorld()};

    if (!World.GetSkybox())
    {
        World.MakeSkybox(this->GetMutableEngine().GetLocalEgo().GetFrontend().GetSubsystemChecked<Jafg::JTextureSubsystem>()
            ->CubeFromFile(JgcInfo, "Textures/Skies/hiptyc_2020_16k_gal"));
    }

    this->MaterialInstance = World.GetMutableFrontend().GetSubsystemChecked<Jafg::JMaterialSubsystem>()
        ->GetPbrInstance(JgcInfo,"Materials/Scifi");

    auto& Light{*Jafg::SpawnObject(Jafg::TWorldStaticInit<Jafg::AActor>{World})};
    Light.EditorName = "Sun";
    Light.EmplaceRootComponent<Jafg::ALightComponent>([](Jafg::ALightComponent& Comp)
    {
        Comp.SetType(Jafg::ELight::Directional);
        Comp.SetCastShadows(true);
        Comp.SetDirection({-1.0f, -1.3f, 1.0f});
        Comp.SetTint({1.0f, 0.75f, 0.5f});
    });
}

void Jgc::JOwssGenerationSubsystem::GenerateAsteroids(LWorldVec3 const& Where)
{
    if (this->bGeneratedAsteroids)
    {
        return;
    }
    this->bGeneratedAsteroids = true;

    STAT_FUNCTION()

    check(!!this->MaterialInstance)

    auto PlaceAsteroid{[&](std::size_t Idx, LWorldTrans const& Trans)
    {
        auto& Asteroid{*Jafg::SpawnObject(Jafg::TWorldStaticInit<Jafg::AActor>{this->GetWorld()})};
        Asteroid.EditorName = algo::sprintf("Asteroid_{}", Idx);

        Jafg::ARigidComponent& Rigid{Asteroid.EmplaceRootComponent<Jafg::ARigidComponent>()};
        Jafg::AStaticMeshComponent& Mesh{Asteroid.EmplaceSceneComponentTo<Jafg::AStaticMeshComponent>(Rigid, [&](Jafg::AStaticMeshComponent& Comp)
        {
            Comp.SetMesh(JgcInfo, "Models/Asteroids/Object_16.glb", Jafg::EStaticMeshStateBits::PhysicsReady);
            Comp.SetPbrMaterialInstance(this->MaterialInstance);
        })};
        Rigid.SetLocalTransformByTeleport(Trans);
        Rigid.MakeConvex(Mesh.GetMutableMesh());
        Rigid.AddToSimulation(Jafg::ESimulationAddingBehavior::Preserve);
    }};

    auto Engine{std::default_random_engine{}};
    auto TransDistribution{std::uniform_real_distribution<LWorldReal>{-1'000.0f, 1'000.0f}};
    auto RotDistribution{std::uniform_real_distribution<LWorldReal>{0.0f, 360.0f}};
    auto ScaleDistribution{std::uniform_real_distribution<LWorldReal>{0.5f, 20.0f}};

    for (std::size_t Idx{0}; Idx < 5; ++Idx)
    {
        PlaceAsteroid(Idx, LWorldTrans{
            LWorldVec3{TransDistribution(Engine), TransDistribution(Engine), TransDistribution(Engine)} + Where,
            LWorldQuat{LWorldVec3{glm::radians(RotDistribution(Engine)), glm::radians(RotDistribution(Engine)), glm::radians(RotDistribution(Engine))}},
            LWorldVec3{ScaleDistribution(Engine)}
            });
    }
}

Jgc::AVehicleComponent& Jgc::JOwssGenerationSubsystem::SpawnShip(LWorldVec3 const& Where, LWorldQuat const& Orientation /* = maths::identity<LWorldQuat> */)
{
    STAT_FUNCTION()
    return Jafg::SpawnDeferredObject(Jafg::TWorldStaticInit<Jafg::AActor>{this->GetWorld()})([&](Jafg::AActor& Actor)
    {
        Actor.EditorName = "Ship";
        Actor.SetCanEverTick(true);
        Actor.SetCanEverPhysicsTick(true);
        auto& Rigid{Actor.EmplaceRootComponent<Jafg::ARigidComponent>()};
        Rigid.SetLocalTranslationByTeleport(Where);
        Rigid.SetLocalRotatorByTeleport(Orientation);

        /*
         * Every part gets a collider (characters walk inside), modeled ("JBX_", "JSP_", "JCX_" and "JTR_" nodes) or else
         * made of the triangles of its mesh. The hull (the convex hull of the vehicle, see AVehicleComponent) is what large
         * bodies hit. The parts are drawn with the materials that the file names, else with "Materials/Default".
         */
        Jafg::LMeshSceneProjection const Projection{this->GetMutableEngine().GetSubsystemChecked<Jafg::JMeshSubsystem>()->LoadAndProjectScene(
              JgcInfo
            , "Vehicles/SVS26/SVS26.glb"
            , Rigid
            , {.Collision = Jafg::LMeshSceneCollisionInfo{}}
            , Jafg::EStaticMeshStateBits::PhysicsReady | Jafg::EStaticMeshStateBits::Triangles
            )};
        auto* const PilotSeat{Projection.FindByName("PilotSeat")};
        check(PilotSeat)
        /*
         * The pads next to the ramp, one outside and one inside ("RampInputPad1", "RampInputPad2", ...), each with its
         * screen as a child ("Display...").
         */
        struct LRampPad final
        {
            LString Name;
            Jafg::AStaticMeshComponent* Display{};
        };
        TArray<LRampPad> RampPads;
        for (Jafg::LMeshSceneProjection::LNode const& Pad: Projection.Nodes)
        {
            if (!Pad.Name.starts_with("RampInputPad"))
            {
                continue;
            }
            Jafg::AStaticMeshComponent* PadDisplay{};
            for (Jafg::LMeshSceneProjection::LNode const& Node: Projection.Nodes)
            {
                if (Node.Component->GetParent() == Pad.Component && Node.Name.starts_with("Display"))
                {
                    PadDisplay = Jafg::DynamicCast<Jafg::AStaticMeshComponent>(Node.Component);
                    break;
                }
            }
            if (!PadDisplay)
            {
                LOG_WARNING(LogJgc, "[Ship]: The ramp pad [{}] has no display. It cannot open the ramp.", Pad.Name)
                continue;
            }
            RampPads.push_back(LRampPad{.Name = LString{Pad.Name}, .Display = PadDisplay});
        }
        if (RampPads.empty())
        {
            LOG_WARNING(LogJgc, "[Ship]: There is no ramp pad. Nothing opens the ramp.")
        }

        /* The ramps (clip "OpenRamp"). Their colliders move with them. */
        auto& Animation{Actor.EmplaceComponent<Jafg::AMeshSceneAnimationComponent>([&Projection](Jafg::AMeshSceneAnimationComponent& Comp)
        {
#if JAFG_WITH_EDITOR
            Comp.EditorName = "Animation";
#endif /* JAFG_WITH_EDITOR */
            Comp.SetTargets(Projection);
            Comp.AddAnimations(JgcInfo, "Vehicles/SVS26/SVS26.glb");
        })};
        /*
         * Each pad opens and closes the ramp, with the button on its screen (7 x 16 cm, 2.5 pixels per millimeter: about
         * as sharp as it is seen from an arm's length away). Drawn when the ramp changes and while someone points at it,
         * so all pads show the same state.
         */
        for (LRampPad const& Pad: RampPads)
        {
            Actor.EmplaceComponent<ADisplayComponent>([&Pad, &Animation](ADisplayComponent& Comp)
            {
#if JAFG_WITH_EDITOR
                Comp.EditorName = algo::sprintf("{}Display", Pad.Name);
#endif /* JAFG_WITH_EDITOR */
                Comp.MaxInteractionDistance = 6.0f;
                Comp.SetScreen(*Pad.Display, rhi::extent2{175, 400});
                if (Comp.HasViewport())
                {
                    WAnimationToggleDisplay::Open(Comp, {
                        .Animation = &Animation,
                        .Clip = "OpenRamp",
                        .Title = "Ramp",
                        .OnText = "Open ramp",
                        .OffText = "Close ramp",
                        });
                }
            });
        }

        /*
         * The displays of the cockpit, in front of the pilot below the windshield (each 18 x 18 cm, 2.5 pixels per
         * millimeter as the pad). Each can show every screen of a vehicle (picked in its menu) and starts with its own:
         * The velocity on top, the acceleration on the right, and the dampeners (buttons) at the bottom, nearest to
         * the hands.
         */
        TArray<ADisplayComponent*> CockpitDisplays;
        struct LCockpitDisplay final
        {
            LStringView Node;
            LStringView Screen;
        };
        for (LCockpitDisplay const& Cockpit: std::initializer_list<LCockpitDisplay>{
            {.Node = "DisplayUp", .Screen = "Velocity"},
            {.Node = "DisplayLeft", .Screen = "Power"},
            {.Node = "DisplayRight", .Screen = "Acceleration"},
            {.Node = "DisplayDown", .Screen = "Dampeners"},
            })
        {
            auto* const Screen{Jafg::DynamicCast<Jafg::AStaticMeshComponent>(Projection.FindByName(Cockpit.Node))};
            if (!Screen)
            {
                LOG_WARNING(LogJgc, "[Ship]: The cockpit has no display [{}].", Cockpit.Node)
                continue;
            }
            CockpitDisplays.push_back(&Actor.EmplaceComponent<ADisplayComponent>([Screen, &Cockpit](ADisplayComponent& Comp)
            {
#if JAFG_WITH_EDITOR
                Comp.EditorName = LString{Cockpit.Node};
#endif /* JAFG_WITH_EDITOR */
                Comp.SetScreen(*Screen, rhi::extent2{448, 448});
                if (Comp.HasViewport())
                {
                    WDisplayShell::Open(Comp, {
                        .Screens = VehicleDisplayScreens::All(),
                        .Screen = LString{Cockpit.Screen},
                        });
                }
            }));
        }

        /*
         * The view while driving. Behind and slightly above the ship. It hangs on a spring: Accelerations push it
         * away from where it belongs (at most by the maximums), so that speeding up, braking and strafing are felt.
         */
        /* The pivot that free look turns the eye around (see #AVehicleInputComponent). */
        auto& Gimbal{Actor.EmplaceSceneComponentTo<Jafg::AGimbalComponent>(Actor.GetRootComponent())};
        Actor.EmplaceSceneComponentTo<Jafg::AEyeComponent>(Gimbal, [](Jafg::AEyeComponent& Eye)
        {
            Eye.SetLocalTranslationByTeleport(maths::up_vector<LWorldVec3> * 2_r - maths::forward_vector<LWorldVec3> * 30_r);
            Eye.BlendInTime = 0.6f;
            Eye.SpringFrequency = 0.35f;
            Eye.SpringDampingRatio = 0.8f;
            Eye.SpringMaxLateral = 3.0f;
            Eye.SpringMaxVertical = 3.0f;
            Eye.SpringMaxLongitudinal = 6.0f;
            Eye.RotationLagSpeed = 5.0f;
            Eye.MaxRotationLag = 12.0f;
        });

        /*
         * Entered at the seat, and sat on it. The origin of the seat is on the floor below it. The feet of the driver
         * (its root) are a bit behind it, so that the back is against the backrest and the thighs lie on the cushion
         * (at 0.45 m, as in "Misc_Sitting").
         */
        auto& Vehicle{Actor.EmplaceComponent<AVehicleComponent>([PilotSeat](AVehicleComponent& Comp)
        {
            Comp.SetVehicleType(EVehicle::Dynamic3D);
            Comp.SetInteractionPart(PilotSeat);
            Comp.SetSeat(PilotSeat, LWorldVec3{0.0f, 0.0f, -0.13f});
            /* The seat turns around to the cabin to be sat on and left, and back to the front. */
            Comp.SeatClip = "ExitPilotSeat";
            Comp.MaxInteractionDistance = 6.0f;
        })};
        /* The screens show the dampeners (e.g., the dampener buttons, drawn on demand): Draw them when they change. */
        for (ADisplayComponent* Display: CockpitDisplays)
        {
            Display->MarkDirtyOn(Vehicle.OnDampenersChanged);
        }
        /* After the vehicle, so that a driver leaves before the avatar is torn down. */
        Actor.EmplaceComponent<Jafg::AAvatarComponent>();
        Actor.EmplaceComponent<AVehicleInputComponent>();
    })->GetComponentChecked<AVehicleComponent>();
}
