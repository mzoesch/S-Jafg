// Copyright mzoesch. All rights reserved.

#include "Jgc/User/InputSubsystem.h"
#include "User/LocalEgo.h"
#include "User/Input/CoreInputSubsystem.h"
#include "User/Input/UserInputRegistry.h"
#include "Framework/PersonaController.h"
#include "User/Input/UserInput.h"
#include "Jgc/Framework/Vehicle.h"
#include "Jgc/Framework/VehicleInputComponent.h"
#include "Jgc/Framework/CharacterInputComponent.h"
#include "Jgc/Framework/CustomizationInputComponent.h"

namespace
{

//# Calls #Functor with the character input component of the actor that the acting controller possesses.
Jafg::LOnUserInputActionResult ForCharacterInput(Jafg::LInputCallback const& Data, auto&& Functor)
{
    if (auto* Possessed{Data.Controller.GetPossessedActor()})
    {
        if (auto* Comp{Possessed->GetComponent<Jgc::ACharacterInputComponent>()})
        {
            Functor(*Comp);
        }
        else
        {
            LOG_WARNING(LogUserInput
                , "[{}]: Action was triggered but the possessed actor has no [{}]."
                , Possessed->GetNameAsString(), algo::type_name<Jgc::ACharacterInputComponent>()
                )
        }
    }
    else
    {
        LOG_WARNING(LogUserInput
            , "[{}]: Action was triggered but controller does not possess anything."
            , Data.Controller.GetNameAsString()
            )
    }
    return {};
}

//# Calls #Functor with the customization input component of the actor that the acting controller possesses.
Jafg::LOnUserInputActionResult ForCustomizationInput(Jafg::LInputCallback const& Data, auto&& Functor)
{
    if (auto* Possessed{Data.Controller.GetPossessedActor()})
    {
        if (auto* Comp{Possessed->GetComponent<Jgc::ACustomizationInputComponent>()})
        {
            Functor(*Comp);
        }
    }
    return {};
}

} /* ~Namespace <Anonymous> */

void Jgc::JInputSubsystem::Initialize(Jafg::LSubsystemCollection& Collection)
{
    Super::Initialize(Collection);
    Collection.InitializeDependency<Jafg::JCoreInputSubsystem>(this);

    LOG_VERBOSE(LogJgc, "Initializing jgc core inputs contexts.")

    auto& Frontend{this->GetFrontend()};
    Jafg::LUserInputRegistry& Registry{this->GetMutableLocalEgo().GetUserInputRegistry()};

    if (auto* Context{Registry.RegisterContext("Jgc.Vehicle", "Vehicle")})
    {
        Context->MapAction({
            .Tag = Jafg::LUserInputTag::ToTag("Strafing"),
            .Category = Jafg::EInputActionCategory::Axis3D,
            .Triggers = TArray<Jafg::LInputTrigger>{}
                .reflexive_emplace_back(Jafg::LInputTrigger::CreateInfo{
                    .DisplayName = "Forward",
                    .TriggerFlags = Jafg::EInputActionTriggerBits::Ongoing,
                    .DefaultKeys = {Frontend.GetPhysicalKey(Jafg::ELogicalKey::W).value()},
                    .Modifiers = Jafg::LInputActionMappedTriggerModifiers{}
                        .reflexive_emplace_back(Jafg::MakeInputModifier<Jafg::LInputActionMappedKeySwizzleXZModifier>())
                    })
                .reflexive_emplace_back(Jafg::LInputTrigger::CreateInfo{
                    .DisplayName = "Left",
                    .TriggerFlags = Jafg::EInputActionTriggerBits::Ongoing,
                    .DefaultKeys = {Frontend.GetPhysicalKey(Jafg::ELogicalKey::A).value()},
                    })
                .reflexive_emplace_back(Jafg::LInputTrigger::CreateInfo{
                    .DisplayName = "Backward",
                    .TriggerFlags = Jafg::EInputActionTriggerBits::Ongoing,
                    .DefaultKeys = {Frontend.GetPhysicalKey(Jafg::ELogicalKey::S).value()},
                    .Modifiers = Jafg::LInputActionMappedTriggerModifiers{}
                        .reflexive_emplace_back(Jafg::MakeInputModifier<Jafg::LInputActionMappedKeySwizzleXZModifier>())
                        .reflexive_emplace_back(Jafg::MakeInputModifier<Jafg::LInputActionMappedKeyNegateModifier>())
                    })
                .reflexive_emplace_back(Jafg::LInputTrigger::CreateInfo{
                    .DisplayName = "Right",
                    .TriggerFlags = Jafg::EInputActionTriggerBits::Ongoing,
                    .DefaultKeys = {Frontend.GetPhysicalKey(Jafg::ELogicalKey::D).value()},
                    .Modifiers = Jafg::LInputActionMappedTriggerModifiers{}
                        .reflexive_emplace_back(Jafg::MakeInputModifier<Jafg::LInputActionMappedKeyNegateModifier>())
                    })
                .reflexive_emplace_back(Jafg::LInputTrigger::CreateInfo{
                    .DisplayName = "Up",
                    .TriggerFlags = Jafg::EInputActionTriggerBits::Ongoing,
                    .DefaultKeys = {Frontend.GetPhysicalKey(Jafg::ELogicalKey::E).value()},
                    .Modifiers = Jafg::LInputActionMappedTriggerModifiers{}
                        .reflexive_emplace_back(Jafg::MakeInputModifier<Jafg::LInputActionMappedKeySwizzleXYModifier>())
                    })
                .reflexive_emplace_back(Jafg::LInputTrigger::CreateInfo{
                    .DisplayName = "Down",
                    .TriggerFlags = Jafg::EInputActionTriggerBits::Ongoing,
                    .DefaultKeys = {Frontend.GetPhysicalKey(Jafg::ELogicalKey::Q).value()},
                    .Modifiers = Jafg::LInputActionMappedTriggerModifiers{}
                        .reflexive_emplace_back(Jafg::MakeInputModifier<Jafg::LInputActionMappedKeySwizzleXYModifier>())
                        .reflexive_emplace_back(Jafg::MakeInputModifier<Jafg::LInputActionMappedKeyNegateModifier>())
                    }),
            .Callback = [](Jafg::LInputCallback const& Data, Jafg::LInputActionValue& Value) -> Jafg::LOnUserInputActionResult
            {
                if (auto* Possessed{Data.Controller.GetPossessedActor()})
                {
                    if (auto* Comp{Possessed->GetComponent<AVehicleInputComponent>()})
                    {
                        Comp->OnVehicleStrafe(Value);
                    }
                    else
                    {
                        LOG_WARNING(LogUserInput
                            , "[{}]: Action was triggered but the possessed actor has no [{}]."
                            , Possessed->GetNameAsString(), algo::type_name<AVehicleInputComponent>()
                            )
                    }
                }
                else
                {
                    LOG_WARNING(LogUserInput
                        , "[{}]: Action was triggered but controller does not possess anything."
                        , Data.Controller.GetNameAsString()
                        )
                }
                return {};
            },});

        /*
         * Turning, as the velocity display shows it: Pitch up turns the nose up, yaw right turns it right, and roll right
         * turns the top right. The order of the triggers is what saved key bindings refer to.
         */
        Context->MapAction({
            .Tag = Jafg::LUserInputTag::ToTag("Torque"),
            .DisplayName = "Turn",
            .Category = Jafg::EInputActionCategory::Axis3D,
            .Triggers = TArray<Jafg::LInputTrigger>{}
                .reflexive_emplace_back(Jafg::LInputTrigger::CreateInfo{
                    .DisplayName = "Pitch Up",
                    .TriggerFlags = Jafg::EInputActionTriggerBits::Ongoing,
                    .DefaultKeys = {Frontend.GetPhysicalKey(Jafg::ELogicalKey::NumPadEight).value()},
                    })
                .reflexive_emplace_back(Jafg::LInputTrigger::CreateInfo{
                    .DisplayName = "Pitch Down",
                    .TriggerFlags = Jafg::EInputActionTriggerBits::Ongoing,
                    .DefaultKeys = {Frontend.GetPhysicalKey(Jafg::ELogicalKey::NumPadFive).value()},
                    .Modifiers = Jafg::LInputActionMappedTriggerModifiers{}
                        .reflexive_emplace_back(Jafg::MakeInputModifier<Jafg::LInputActionMappedKeyNegateModifier>())
                    })
                .reflexive_emplace_back(Jafg::LInputTrigger::CreateInfo{
                    .DisplayName = "Yaw Right",
                    .TriggerFlags = Jafg::EInputActionTriggerBits::Ongoing,
                    .DefaultKeys = {Frontend.GetPhysicalKey(Jafg::ELogicalKey::NumPadSix).value()},
                    .Modifiers = Jafg::LInputActionMappedTriggerModifiers{}
                        .reflexive_emplace_back(Jafg::MakeInputModifier<Jafg::LInputActionMappedKeySwizzleXYModifier>())
                    })
                .reflexive_emplace_back(Jafg::LInputTrigger::CreateInfo{
                    .DisplayName = "Yaw Left",
                    .TriggerFlags = Jafg::EInputActionTriggerBits::Ongoing,
                    .DefaultKeys = {Frontend.GetPhysicalKey(Jafg::ELogicalKey::NumPadFour).value()},
                    .Modifiers = Jafg::LInputActionMappedTriggerModifiers{}
                        .reflexive_emplace_back(Jafg::MakeInputModifier<Jafg::LInputActionMappedKeySwizzleXYModifier>())
                        .reflexive_emplace_back(Jafg::MakeInputModifier<Jafg::LInputActionMappedKeyNegateModifier>())
                    })
                .reflexive_emplace_back(Jafg::LInputTrigger::CreateInfo{
                    .DisplayName = "Roll Right",
                    .TriggerFlags = Jafg::EInputActionTriggerBits::Ongoing,
                    .DefaultKeys = {Frontend.GetPhysicalKey(Jafg::ELogicalKey::NumPadNine).value()},
                    .Modifiers = Jafg::LInputActionMappedTriggerModifiers{}
                        .reflexive_emplace_back(Jafg::MakeInputModifier<Jafg::LInputActionMappedKeySwizzleXZModifier>())
                    })
                .reflexive_emplace_back(Jafg::LInputTrigger::CreateInfo{
                    .DisplayName = "Roll Left",
                    .TriggerFlags = Jafg::EInputActionTriggerBits::Ongoing,
                    .DefaultKeys = {Frontend.GetPhysicalKey(Jafg::ELogicalKey::NumPadSeven).value()},
                    .Modifiers = Jafg::LInputActionMappedTriggerModifiers{}
                        .reflexive_emplace_back(Jafg::MakeInputModifier<Jafg::LInputActionMappedKeySwizzleXZModifier>())
                        .reflexive_emplace_back(Jafg::MakeInputModifier<Jafg::LInputActionMappedKeyNegateModifier>())
                    }),
            .Callback = [](Jafg::LInputCallback const& Data, Jafg::LInputActionValue& Value) -> Jafg::LOnUserInputActionResult
            {
                if (auto* Possessed{Data.Controller.GetPossessedActor()})
                {
                    if (auto* Comp{Possessed->GetComponent<AVehicleInputComponent>()})
                    {
                        Comp->OnVehicleTurn(Value);
                    }
                    else
                    {
                        LOG_WARNING(LogUserInput
                            , "[{}]: Action was triggered but the possessed actor has no [{}]."
                            , Possessed->GetNameAsString(), algo::type_name<AVehicleInputComponent>()
                            )
                    }
                }
                else
                {
                    LOG_WARNING(LogUserInput
                        , "[{}]: Action was triggered but controller does not possess anything."
                        , Data.Controller.GetNameAsString()
                        )
                }
                return {};
            },});

        /*
         * Hold to look around with the mouse: Around the vehicle from outside, or with the head of the driver in first
         * person. Only tapping it centers the view again.
         */
        Context->MapAction({
            .Tag = Jafg::LUserInputTag::ToTag("FreeLook"),
            .Category = Jafg::EInputActionCategory::Boolean,
            .Triggers = TArray<Jafg::LInputTrigger>{}
                .reflexive_emplace_back(Jafg::LInputTrigger::CreateInfo{
                    .TriggerFlags = Jafg::EInputActionTriggerBits::Triggered | Jafg::EInputActionTriggerBits::Ongoing,
                    .DefaultKeys = {Frontend.GetPhysicalKey(Jafg::ELogicalKey::LeftAlt).value()},
                    }),
            .Callback = [](Jafg::LInputCallback const& Data, Jafg::LInputActionValue&) -> Jafg::LOnUserInputActionResult
            {
                if (auto* Possessed{Data.Controller.GetPossessedActor()})
                {
                    if (auto* Comp{Possessed->GetComponent<AVehicleInputComponent>()})
                    {
                        Comp->OnFreeLookHeld();
                    }
                }
                return {};
            },});

        Context->MapAction({
            .Tag = Jafg::LUserInputTag::ToTag("Look"),
            .Category = Jafg::EInputActionCategory::Axis2D,
            .Triggers = TArray<Jafg::LInputTrigger>{}
                .reflexive_emplace_back(Jafg::LInputTrigger::CreateInfo{
                    .TriggerFlags = Jafg::EInputActionTriggerBits::Triggered,
                    .DefaultKeys = {Jafg::LPhysicalKey::FromLogical(Jafg::ELogicalKey::MouseXY)},
                    }),
            .Callback = [](Jafg::LInputCallback const& Data, Jafg::LInputActionValue& Value) -> Jafg::LOnUserInputActionResult
            {
                if (auto* Possessed{Data.Controller.GetPossessedActor()})
                {
                    if (auto* Comp{Possessed->GetComponent<AVehicleInputComponent>()})
                    {
                        Comp->OnVehicleLook(Value);
                    }
                }
                return {};
            },});

        /* While free looking: Pan the center of the view with the mouse. */
        Context->MapAction({
            .Tag = Jafg::LUserInputTag::ToTag("FreeLookPan"),
            .Category = Jafg::EInputActionCategory::Boolean,
            .Triggers = TArray<Jafg::LInputTrigger>{}
                .reflexive_emplace_back(Jafg::LInputTrigger::CreateInfo{
                    .TriggerFlags = Jafg::EInputActionTriggerBits::Triggered | Jafg::EInputActionTriggerBits::Ongoing,
                    .DefaultKeys = {Jafg::LPhysicalKey::FromLogical(Jafg::ELogicalKey::RightMouseButton)},
                    }),
            .Callback = [](Jafg::LInputCallback const& Data, Jafg::LInputActionValue&) -> Jafg::LOnUserInputActionResult
            {
                if (auto* Possessed{Data.Controller.GetPossessedActor()})
                {
                    if (auto* Comp{Possessed->GetComponent<AVehicleInputComponent>()})
                    {
                        Comp->OnFreeLookPanHeld();
                    }
                }
                return {};
            },});

        /*
         * While the cursor is shown: Zoom in on what is under it. While free looking: Change the distance to the
         * vehicle. Up is positive, down negative.
         */
        Context->MapAction({
            .Tag = Jafg::LUserInputTag::ToTag("Zoom"),
            .Category = Jafg::EInputActionCategory::Axis1D,
            .Triggers = TArray<Jafg::LInputTrigger>{}
                .reflexive_emplace_back(Jafg::LInputTrigger::CreateInfo{
                    .DisplayName = "Closer",
                    .TriggerFlags = Jafg::EInputActionTriggerBits::Triggered,
                    .DefaultKeys = {Jafg::LPhysicalKey::FromLogical(Jafg::ELogicalKey::MouseWheelUp)},
                    })
                .reflexive_emplace_back(Jafg::LInputTrigger::CreateInfo{
                    .DisplayName = "Farther",
                    .TriggerFlags = Jafg::EInputActionTriggerBits::Triggered,
                    .DefaultKeys = {Jafg::LPhysicalKey::FromLogical(Jafg::ELogicalKey::MouseWheelDown)},
                    }),
            .Callback = [](Jafg::LInputCallback const& Data, Jafg::LInputActionValue& Value) -> Jafg::LOnUserInputActionResult
            {
                if (auto* Possessed{Data.Controller.GetPossessedActor()})
                {
                    if (auto* Comp{Possessed->GetComponent<AVehicleInputComponent>()})
                    {
                        Comp->OnVehicleZoom(Value);
                    }
                }
                return {};
            },});

        /* Every dampener at once: On if any is off, else off. */
        Context->MapAction({
            .Tag = Jafg::LUserInputTag::ToTag("ToggleDampeners"),
            .DisplayName = "Toggle All Dampeners",
            .Category = Jafg::EInputActionCategory::Boolean,
            .Triggers = TArray<Jafg::LInputTrigger>{}
                .reflexive_emplace_back(Jafg::LInputTrigger::CreateInfo{
                    .TriggerFlags = Jafg::EInputActionTriggerBits::Triggered,
                    .DefaultKeys = {Frontend.GetPhysicalKey(Jafg::ELogicalKey::Z).value()},
                    }),
            .Callback = [](Jafg::LInputCallback const& Data, Jafg::LInputActionValue&) -> Jafg::LOnUserInputActionResult
            {
                if (auto* Possessed{Data.Controller.GetPossessedActor()})
                {
                    if (auto* Comp{Possessed->GetComponent<AVehicleInputComponent>()})
                    {
                        Comp->ToggleDampeners();
                    }
                }
                return {};
            },});

        /* The dampener of each axis on its own. Not bound by default. */
        struct LDampenerAction final
        {
            LStringView Tag;
            LStringView DisplayName;
            EVehicleAxis Axis;
        };
        for (LDampenerAction const& Dampener: std::initializer_list<LDampenerAction>{
            {.Tag = "ToggleDampenerX", .DisplayName = "Toggle Left/Right Dampener", .Axis = EVehicleAxis::X},
            {.Tag = "ToggleDampenerY", .DisplayName = "Toggle Up/Down Dampener", .Axis = EVehicleAxis::Y},
            {.Tag = "ToggleDampenerZ", .DisplayName = "Toggle Forward/Back Dampener", .Axis = EVehicleAxis::Z},
            {.Tag = "ToggleDampenerPitch", .DisplayName = "Toggle Pitch Dampener", .Axis = EVehicleAxis::Pitch},
            {.Tag = "ToggleDampenerYaw", .DisplayName = "Toggle Yaw Dampener", .Axis = EVehicleAxis::Yaw},
            {.Tag = "ToggleDampenerRoll", .DisplayName = "Toggle Roll Dampener", .Axis = EVehicleAxis::Roll},
            })
        {
            Context->MapAction({
                .Tag = Jafg::LUserInputTag::ToTag(Dampener.Tag),
                .DisplayName = LString{Dampener.DisplayName},
                .Category = Jafg::EInputActionCategory::Boolean,
                .Triggers = TArray<Jafg::LInputTrigger>{}
                    .reflexive_emplace_back(Jafg::LInputTrigger::CreateInfo{
                        .TriggerFlags = Jafg::EInputActionTriggerBits::Triggered,
                        .DefaultKeys = {},
                        }),
                .Callback = [Axis = Dampener.Axis](Jafg::LInputCallback const& Data, Jafg::LInputActionValue&) -> Jafg::LOnUserInputActionResult
                {
                    if (auto* Possessed{Data.Controller.GetPossessedActor()})
                    {
                        if (auto* Comp{Possessed->GetComponent<AVehicleInputComponent>()})
                        {
                            Comp->ToggleDampener(Axis);
                        }
                    }
                    return {};
                },});
        }

        /* Hold to show the cursor instead of looking around. Also on the press, so that nothing else takes it. */
        Context->MapAction({
            .Tag = Jafg::LUserInputTag::ToTag("Cursor"),
            .Category = Jafg::EInputActionCategory::Boolean,
            .Triggers = TArray<Jafg::LInputTrigger>{}
                .reflexive_emplace_back(Jafg::LInputTrigger::CreateInfo{
                    .TriggerFlags = Jafg::EInputActionTriggerBits::Triggered | Jafg::EInputActionTriggerBits::Ongoing,
                    .DefaultKeys = {Frontend.GetPhysicalKey(Jafg::ELogicalKey::F).value()},
                    }),
            .Callback = [](Jafg::LInputCallback const& Data, Jafg::LInputActionValue&) -> Jafg::LOnUserInputActionResult
            {
                if (auto* Possessed{Data.Controller.GetPossessedActor()})
                {
                    if (auto* Comp{Possessed->GetComponent<AVehicleInputComponent>()})
                    {
                        Comp->OnCursorHeld();
                    }
                }
                return {};
            },});

        /* Interact with whatever is under the cursor (as the driver). Only while the cursor is shown. */
        Context->MapAction({
            .Tag = Jafg::LUserInputTag::ToTag("Interact"),
            .Category = Jafg::EInputActionCategory::Boolean,
            .Triggers = TArray<Jafg::LInputTrigger>{}
                .reflexive_emplace_back(Jafg::LInputTrigger::CreateInfo{
                    .TriggerFlags = Jafg::EInputActionTriggerBits::Triggered,
                    .DefaultKeys = {Jafg::LPhysicalKey::FromLogical(Jafg::ELogicalKey::LeftMouseButton)},
                    }),
            .Callback = [](Jafg::LInputCallback const& Data, Jafg::LInputActionValue&) -> Jafg::LOnUserInputActionResult
            {
                if (auto* Possessed{Data.Controller.GetPossessedActor()})
                {
                    if (auto* Comp{Possessed->GetComponent<AVehicleInputComponent>()})
                    {
                        /* Interactions may swap the active contexts. */
                        return {.bDirty = Comp->OnInteractPressed()};
                    }
                }
                return {};
            },});

        /* Between the head of the driver and the view from outside. */
        Context->MapAction({
            .Tag = Jafg::LUserInputTag::ToTag("ToggleView"),
            .Category = Jafg::EInputActionCategory::Boolean,
            .Triggers = TArray<Jafg::LInputTrigger>{}
                .reflexive_emplace_back(Jafg::LInputTrigger::CreateInfo{
                    .TriggerFlags = Jafg::EInputActionTriggerBits::Triggered,
                    .DefaultKeys = {Frontend.GetPhysicalKey(Jafg::ELogicalKey::F4).value()},
                    }),
            .Callback = [](Jafg::LInputCallback const& Data, Jafg::LInputActionValue&) -> Jafg::LOnUserInputActionResult
            {
                if (auto* Possessed{Data.Controller.GetPossessedActor()})
                {
                    if (auto* Comp{Possessed->GetComponent<AVehicleInputComponent>()})
                    {
                        Comp->ToggleView();
                    }
                }
                return {};
            },});

        Context->MapAction({
            .Tag = Jafg::LUserInputTag::ToTag("VehicleExit"),
            .Category = Jafg::EInputActionCategory::Boolean,
            .Triggers = TArray<Jafg::LInputTrigger>{}
                .reflexive_emplace_back(Jafg::LInputTrigger::CreateInfo{
                    .TriggerFlags = Jafg::EInputActionTriggerBits::Triggered,
                    .DefaultKeys = {Frontend.GetPhysicalKey(Jafg::ELogicalKey::G).value()},
                    }),
            .Callback = [](Jafg::LInputCallback const& Data, Jafg::LInputActionValue&) -> Jafg::LOnUserInputActionResult
            {
                if (auto* Possessed{Data.Controller.GetPossessedActor()})
                {
                    if (auto* Comp{Possessed->GetComponent<AVehicleInputComponent>()})
                    {
                        /* Leaving gives the input back to the character. */
                        return {.bDirty = Comp->OnVehicleExit()};
                    }
                }
                return {};
            },});
    }
    else
    {
        LOG_WARNING(LogJgc, "[Jgc.Vehicle]: Failed to register user input context.")
    }

    if (auto* Context{Registry.RegisterContext("Jgc.Customization", "Customization")})
    {
        /*
         * Hold to orbit the view around the customized character by dragging the cursor. No look action: The cursor
         * is shown, and the surface does not report the motion of a shown cursor.
         */
        Context->MapAction({
            .Tag = Jafg::LUserInputTag::ToTag("Orbit"),
            .Category = Jafg::EInputActionCategory::Boolean,
            .Triggers = TArray<Jafg::LInputTrigger>{}
                .reflexive_emplace_back(Jafg::LInputTrigger::CreateInfo{
                    .TriggerFlags = Jafg::EInputActionTriggerBits::Triggered | Jafg::EInputActionTriggerBits::Ongoing,
                    .DefaultKeys = {Jafg::LPhysicalKey::FromLogical(Jafg::ELogicalKey::RightMouseButton)},
                    }),
            .Callback = [](Jafg::LInputCallback const& Data, Jafg::LInputActionValue&) -> Jafg::LOnUserInputActionResult
            {
                return ::ForCustomizationInput(Data, [](ACustomizationInputComponent& Comp) { Comp.OnOrbitHeld(); });
            },});

        /* Closer to or farther from the character. Up is positive, down negative. */
        Context->MapAction({
            .Tag = Jafg::LUserInputTag::ToTag("Zoom"),
            .Category = Jafg::EInputActionCategory::Axis1D,
            .Triggers = TArray<Jafg::LInputTrigger>{}
                .reflexive_emplace_back(Jafg::LInputTrigger::CreateInfo{
                    .DisplayName = "Closer",
                    .TriggerFlags = Jafg::EInputActionTriggerBits::Triggered,
                    .DefaultKeys = {Jafg::LPhysicalKey::FromLogical(Jafg::ELogicalKey::MouseWheelUp)},
                    })
                .reflexive_emplace_back(Jafg::LInputTrigger::CreateInfo{
                    .DisplayName = "Farther",
                    .TriggerFlags = Jafg::EInputActionTriggerBits::Triggered,
                    .DefaultKeys = {Jafg::LPhysicalKey::FromLogical(Jafg::ELogicalKey::MouseWheelDown)},
                    }),
            .Callback = [](Jafg::LInputCallback const& Data, Jafg::LInputActionValue& Value) -> Jafg::LOnUserInputActionResult
            {
                return ::ForCustomizationInput(Data, [&Value](ACustomizationInputComponent& Comp) { Comp.OnOrbitZoom(Value); });
            },});
    }
    else
    {
        LOG_WARNING(LogJgc, "[Jgc.Customization]: Failed to register user input context.")
    }

    if (auto* Context{Registry.RegisterContext("Jgc.Character", "Character")})
    {
        Context->MapAction({
            .Tag = Jafg::LUserInputTag::ToTag("Move"),
            .Category = Jafg::EInputActionCategory::Axis3D,
            .Triggers = TArray<Jafg::LInputTrigger>{}
                .reflexive_emplace_back(Jafg::LInputTrigger::CreateInfo{
                    .DisplayName = "Forward",
                    .TriggerFlags = Jafg::EInputActionTriggerBits::Ongoing,
                    .DefaultKeys = {Frontend.GetPhysicalKey(Jafg::ELogicalKey::W).value()},
                    .Modifiers = Jafg::LInputActionMappedTriggerModifiers{}
                        .reflexive_emplace_back(Jafg::MakeInputModifier<Jafg::LInputActionMappedKeySwizzleXZModifier>())
                    })
                .reflexive_emplace_back(Jafg::LInputTrigger::CreateInfo{
                    .DisplayName = "Backward",
                    .TriggerFlags = Jafg::EInputActionTriggerBits::Ongoing,
                    .DefaultKeys = {Frontend.GetPhysicalKey(Jafg::ELogicalKey::S).value()},
                    .Modifiers = Jafg::LInputActionMappedTriggerModifiers{}
                        .reflexive_emplace_back(Jafg::MakeInputModifier<Jafg::LInputActionMappedKeySwizzleXZModifier>())
                        .reflexive_emplace_back(Jafg::MakeInputModifier<Jafg::LInputActionMappedKeyNegateModifier>())
                    })
                .reflexive_emplace_back(Jafg::LInputTrigger::CreateInfo{
                    .DisplayName = "Right",
                    .TriggerFlags = Jafg::EInputActionTriggerBits::Ongoing,
                    .DefaultKeys = {Frontend.GetPhysicalKey(Jafg::ELogicalKey::D).value()},
                    })
                .reflexive_emplace_back(Jafg::LInputTrigger::CreateInfo{
                    .DisplayName = "Left",
                    .TriggerFlags = Jafg::EInputActionTriggerBits::Ongoing,
                    .DefaultKeys = {Frontend.GetPhysicalKey(Jafg::ELogicalKey::A).value()},
                    .Modifiers = Jafg::LInputActionMappedTriggerModifiers{}
                        .reflexive_emplace_back(Jafg::MakeInputModifier<Jafg::LInputActionMappedKeyNegateModifier>())
                    }),
            .Callback = [](Jafg::LInputCallback const& Data, Jafg::LInputActionValue& Value) -> Jafg::LOnUserInputActionResult
            {
                return ::ForCharacterInput(Data, [&Value](ACharacterInputComponent& Comp) { Comp.OnMove(Value); });
            },});

        Context->MapAction({
            .Tag = Jafg::LUserInputTag::ToTag("Look"),
            .Category = Jafg::EInputActionCategory::Axis2D,
            .Triggers = TArray<Jafg::LInputTrigger>{}
                .reflexive_emplace_back(Jafg::LInputTrigger::CreateInfo{
                    .TriggerFlags = Jafg::EInputActionTriggerBits::Triggered,
                    .DefaultKeys = {Jafg::LPhysicalKey::FromLogical(Jafg::ELogicalKey::MouseXY)},
                    }),
            .Callback = [](Jafg::LInputCallback const& Data, Jafg::LInputActionValue& Value) -> Jafg::LOnUserInputActionResult
            {
                return ::ForCharacterInput(Data, [&Value](ACharacterInputComponent& Comp) { Comp.OnLook(Value); });
            },});

        /* Only has an effect while weightless. */
        Context->MapAction({
            .Tag = Jafg::LUserInputTag::ToTag("Roll"),
            .Category = Jafg::EInputActionCategory::Axis1D,
            .Triggers = TArray<Jafg::LInputTrigger>{}
                .reflexive_emplace_back(Jafg::LInputTrigger::CreateInfo{
                    .DisplayName = "Roll Right",
                    .TriggerFlags = Jafg::EInputActionTriggerBits::Ongoing,
                    .DefaultKeys = {Frontend.GetPhysicalKey(Jafg::ELogicalKey::E).value()},
                    })
                .reflexive_emplace_back(Jafg::LInputTrigger::CreateInfo{
                    .DisplayName = "Roll Left",
                    .TriggerFlags = Jafg::EInputActionTriggerBits::Ongoing,
                    .DefaultKeys = {Frontend.GetPhysicalKey(Jafg::ELogicalKey::Q).value()},
                    .Modifiers = Jafg::LInputActionMappedTriggerModifiers{}
                        .reflexive_emplace_back(Jafg::MakeInputModifier<Jafg::LInputActionMappedKeyNegateModifier>())
                    }),
            .Callback = [](Jafg::LInputCallback const& Data, Jafg::LInputActionValue& Value) -> Jafg::LOnUserInputActionResult
            {
                return ::ForCharacterInput(Data, [&Value](ACharacterInputComponent& Comp) { Comp.OnRoll(Value); });
            },});

        /* Jump when grounded, thrust up when flying or weightless. */
        Context->MapAction({
            .Tag = Jafg::LUserInputTag::ToTag("Jump"),
            .Category = Jafg::EInputActionCategory::Boolean,
            .Triggers = TArray<Jafg::LInputTrigger>{}
                .reflexive_emplace_back(Jafg::LInputTrigger::CreateInfo{
                    .TriggerFlags = Jafg::EInputActionTriggerBits::Triggered,
                    .DefaultKeys = {Frontend.GetPhysicalKey(Jafg::ELogicalKey::Space).value()},
                    }),
            .Callback = [](Jafg::LInputCallback const& Data, Jafg::LInputActionValue&) -> Jafg::LOnUserInputActionResult
            {
                return ::ForCharacterInput(Data, [](ACharacterInputComponent& Comp) { Comp.OnJumpPressed(); });
            },});
        Context->MapAction({
            .Tag = Jafg::LUserInputTag::ToTag("JumpHeld"),
            .Category = Jafg::EInputActionCategory::Boolean,
            .Triggers = TArray<Jafg::LInputTrigger>{}
                .reflexive_emplace_back(Jafg::LInputTrigger::CreateInfo{
                    .TriggerFlags = Jafg::EInputActionTriggerBits::Ongoing,
                    .DefaultKeys = {Frontend.GetPhysicalKey(Jafg::ELogicalKey::Space).value()},
                    }),
            .Callback = [](Jafg::LInputCallback const& Data, Jafg::LInputActionValue&) -> Jafg::LOnUserInputActionResult
            {
                return ::ForCharacterInput(Data, [](ACharacterInputComponent& Comp) { Comp.OnJumpHeld(); });
            },});

        /* Crouch when grounded, thrust down when flying or weightless. */
        Context->MapAction({
            .Tag = Jafg::LUserInputTag::ToTag("Crouch"),
            .Category = Jafg::EInputActionCategory::Boolean,
            .Triggers = TArray<Jafg::LInputTrigger>{}
                .reflexive_emplace_back(Jafg::LInputTrigger::CreateInfo{
                    .TriggerFlags = Jafg::EInputActionTriggerBits::Ongoing,
                    .DefaultKeys = {Frontend.GetPhysicalKey(Jafg::ELogicalKey::LeftControl).value()},
                    }),
            .Callback = [](Jafg::LInputCallback const& Data, Jafg::LInputActionValue&) -> Jafg::LOnUserInputActionResult
            {
                return ::ForCharacterInput(Data, [](ACharacterInputComponent& Comp) { Comp.OnCrouchHeld(); });
            },});

        Context->MapAction({
            .Tag = Jafg::LUserInputTag::ToTag("Sprint"),
            .Category = Jafg::EInputActionCategory::Boolean,
            .Triggers = TArray<Jafg::LInputTrigger>{}
                .reflexive_emplace_back(Jafg::LInputTrigger::CreateInfo{
                    .TriggerFlags = Jafg::EInputActionTriggerBits::Ongoing,
                    .DefaultKeys = {Frontend.GetPhysicalKey(Jafg::ELogicalKey::LeftShift).value()},
                    }),
            .Callback = [](Jafg::LInputCallback const& Data, Jafg::LInputActionValue&) -> Jafg::LOnUserInputActionResult
            {
                return ::ForCharacterInput(Data, [](ACharacterInputComponent& Comp) { Comp.OnSprintHeld(); });
            },});

        Context->MapAction({
            .Tag = Jafg::LUserInputTag::ToTag("ToggleJetpack"),
            .Category = Jafg::EInputActionCategory::Boolean,
            .Triggers = TArray<Jafg::LInputTrigger>{}
                .reflexive_emplace_back(Jafg::LInputTrigger::CreateInfo{
                    .TriggerFlags = Jafg::EInputActionTriggerBits::Triggered,
                    .DefaultKeys = {Frontend.GetPhysicalKey(Jafg::ELogicalKey::X).value()},
                    }),
            .Callback = [](Jafg::LInputCallback const& Data, Jafg::LInputActionValue&) -> Jafg::LOnUserInputActionResult
            {
                return ::ForCharacterInput(Data, [](ACharacterInputComponent& Comp) { Comp.ToggleJetpack(); });
            },});

        /* Every dampener at once: On if any is off, else off. */
        Context->MapAction({
            .Tag = Jafg::LUserInputTag::ToTag("ToggleDampeners"),
            .DisplayName = "Toggle All Dampeners",
            .Category = Jafg::EInputActionCategory::Boolean,
            .Triggers = TArray<Jafg::LInputTrigger>{}
                .reflexive_emplace_back(Jafg::LInputTrigger::CreateInfo{
                    .TriggerFlags = Jafg::EInputActionTriggerBits::Triggered,
                    .DefaultKeys = {Frontend.GetPhysicalKey(Jafg::ELogicalKey::Z).value()},
                    }),
            .Callback = [](Jafg::LInputCallback const& Data, Jafg::LInputActionValue&) -> Jafg::LOnUserInputActionResult
            {
                return ::ForCharacterInput(Data, [](ACharacterInputComponent& Comp) { Comp.ToggleDampeners(); });
            },});

        Context->MapAction({
            .Tag = Jafg::LUserInputTag::ToTag("ToggleMagBoots"),
            .Category = Jafg::EInputActionCategory::Boolean,
            .Triggers = TArray<Jafg::LInputTrigger>{}
                .reflexive_emplace_back(Jafg::LInputTrigger::CreateInfo{
                    .TriggerFlags = Jafg::EInputActionTriggerBits::Triggered,
                    .DefaultKeys = {Frontend.GetPhysicalKey(Jafg::ELogicalKey::B).value()},
                    }),
            .Callback = [](Jafg::LInputCallback const& Data, Jafg::LInputActionValue&) -> Jafg::LOnUserInputActionResult
            {
                return ::ForCharacterInput(Data, [](ACharacterInputComponent& Comp) { Comp.ToggleMagBoots(); });
            },});

        /* Between the head and the view from behind. */
        Context->MapAction({
            .Tag = Jafg::LUserInputTag::ToTag("ToggleView"),
            .Category = Jafg::EInputActionCategory::Boolean,
            .Triggers = TArray<Jafg::LInputTrigger>{}
                .reflexive_emplace_back(Jafg::LInputTrigger::CreateInfo{
                    .TriggerFlags = Jafg::EInputActionTriggerBits::Triggered,
                    .DefaultKeys = {Frontend.GetPhysicalKey(Jafg::ELogicalKey::F4).value()},
                    }),
            .Callback = [](Jafg::LInputCallback const& Data, Jafg::LInputActionValue&) -> Jafg::LOnUserInputActionResult
            {
                return ::ForCharacterInput(Data, [](ACharacterInputComponent& Comp) { Comp.ToggleView(); });
            },});

        /*
         * Hold to orbit the view from behind around the character with the mouse. Only tapping it centers it again.
         * Nothing in first person.
         */
        Context->MapAction({
            .Tag = Jafg::LUserInputTag::ToTag("FreeLook"),
            .Category = Jafg::EInputActionCategory::Boolean,
            .Triggers = TArray<Jafg::LInputTrigger>{}
                .reflexive_emplace_back(Jafg::LInputTrigger::CreateInfo{
                    .TriggerFlags = Jafg::EInputActionTriggerBits::Triggered | Jafg::EInputActionTriggerBits::Ongoing,
                    .DefaultKeys = {Frontend.GetPhysicalKey(Jafg::ELogicalKey::LeftAlt).value()},
                    }),
            .Callback = [](Jafg::LInputCallback const& Data, Jafg::LInputActionValue&) -> Jafg::LOnUserInputActionResult
            {
                return ::ForCharacterInput(Data, [](ACharacterInputComponent& Comp) { Comp.OnFreeLookHeld(); });
            },});

        /*
         * While the cursor is shown: Zoom in on what is under it. While free looking: Change the distance to the
         * character. Up is positive, down negative.
         */
        Context->MapAction({
            .Tag = Jafg::LUserInputTag::ToTag("Zoom"),
            .Category = Jafg::EInputActionCategory::Axis1D,
            .Triggers = TArray<Jafg::LInputTrigger>{}
                .reflexive_emplace_back(Jafg::LInputTrigger::CreateInfo{
                    .DisplayName = "Closer",
                    .TriggerFlags = Jafg::EInputActionTriggerBits::Triggered,
                    .DefaultKeys = {Jafg::LPhysicalKey::FromLogical(Jafg::ELogicalKey::MouseWheelUp)},
                    })
                .reflexive_emplace_back(Jafg::LInputTrigger::CreateInfo{
                    .DisplayName = "Farther",
                    .TriggerFlags = Jafg::EInputActionTriggerBits::Triggered,
                    .DefaultKeys = {Jafg::LPhysicalKey::FromLogical(Jafg::ELogicalKey::MouseWheelDown)},
                    }),
            .Callback = [](Jafg::LInputCallback const& Data, Jafg::LInputActionValue& Value) -> Jafg::LOnUserInputActionResult
            {
                return ::ForCharacterInput(Data, [&Value](ACharacterInputComponent& Comp) { Comp.OnZoom(Value); });
            },});

        /* The dampener of each axis on its own. Not bound by default. */
        struct LDampenerAction final
        {
            LStringView Tag;
            LStringView DisplayName;
            EVehicleAxis Axis;
        };
        for (LDampenerAction const& Dampener: std::initializer_list<LDampenerAction>{
            {.Tag = "ToggleDampenerX", .DisplayName = "Toggle Left/Right Dampener", .Axis = EVehicleAxis::X},
            {.Tag = "ToggleDampenerY", .DisplayName = "Toggle Up/Down Dampener", .Axis = EVehicleAxis::Y},
            {.Tag = "ToggleDampenerZ", .DisplayName = "Toggle Forward/Back Dampener", .Axis = EVehicleAxis::Z},
            {.Tag = "ToggleDampenerPitch", .DisplayName = "Toggle Pitch Dampener", .Axis = EVehicleAxis::Pitch},
            {.Tag = "ToggleDampenerYaw", .DisplayName = "Toggle Yaw Dampener", .Axis = EVehicleAxis::Yaw},
            {.Tag = "ToggleDampenerRoll", .DisplayName = "Toggle Roll Dampener", .Axis = EVehicleAxis::Roll},
            })
        {
            Context->MapAction({
                .Tag = Jafg::LUserInputTag::ToTag(Dampener.Tag),
                .DisplayName = LString{Dampener.DisplayName},
                .Category = Jafg::EInputActionCategory::Boolean,
                .Triggers = TArray<Jafg::LInputTrigger>{}
                    .reflexive_emplace_back(Jafg::LInputTrigger::CreateInfo{
                        .TriggerFlags = Jafg::EInputActionTriggerBits::Triggered,
                        .DefaultKeys = {},
                        }),
                .Callback = [Axis = Dampener.Axis](Jafg::LInputCallback const& Data, Jafg::LInputActionValue&) -> Jafg::LOnUserInputActionResult
                {
                    if (auto* Possessed{Data.Controller.GetPossessedActor()})
                    {
                        if (auto* Comp{Possessed->GetComponent<AVehicleInputComponent>()})
                        {
                            Comp->ToggleDampener(Axis);
                        }
                    }
                    return {};
                },});
        }

        /* Hold to show the cursor instead of looking around. Also on the press, so that nothing else takes it. */
        Context->MapAction({
            .Tag = Jafg::LUserInputTag::ToTag("Cursor"),
            .Category = Jafg::EInputActionCategory::Boolean,
            .Triggers = TArray<Jafg::LInputTrigger>{}
                .reflexive_emplace_back(Jafg::LInputTrigger::CreateInfo{
                    .TriggerFlags = Jafg::EInputActionTriggerBits::Triggered | Jafg::EInputActionTriggerBits::Ongoing,
                    .DefaultKeys = {Frontend.GetPhysicalKey(Jafg::ELogicalKey::F).value()},
                    }),
            .Callback = [](Jafg::LInputCallback const& Data, Jafg::LInputActionValue&) -> Jafg::LOnUserInputActionResult
            {
                return ::ForCharacterInput(Data, [](ACharacterInputComponent& Comp) { Comp.OnCursorHeld(); });
            },});

        /* Interact with whatever is under the cursor. Only while the cursor is shown. */
        Context->MapAction({
            .Tag = Jafg::LUserInputTag::ToTag("Interact"),
            .Category = Jafg::EInputActionCategory::Boolean,
            .Triggers = TArray<Jafg::LInputTrigger>{}
                .reflexive_emplace_back(Jafg::LInputTrigger::CreateInfo{
                    .TriggerFlags = Jafg::EInputActionTriggerBits::Triggered,
                    .DefaultKeys = {Jafg::LPhysicalKey::FromLogical(Jafg::ELogicalKey::LeftMouseButton)},
                    }),
            .Callback = [](Jafg::LInputCallback const& Data, Jafg::LInputActionValue&) -> Jafg::LOnUserInputActionResult
            {
                bool bInteracted{};
                (void)::ForCharacterInput(Data, [&bInteracted](ACharacterInputComponent& Comp)
                {
                    bInteracted = Comp.OnInteractPressed();
                });
                /* Interactions (e.g., entering a vehicle) may swap the active contexts. */
                return {.bDirty = bInteracted};
            },});
    }
    else
    {
        LOG_WARNING(LogJgc, "[Jgc.Character] Failed to register user input context.")
    }
}
