// Copyright mzoesch. All rights reserved.

#include "Framework/Surface.h"
#include "Nodes/Viewport.h"
#include "Engine/Engine.h"

void Jafg::LSurfaceBase::BeginNewFrame()
{
    this->PlatformInput.clear();
    this->DecayInputs();

    this->TransientLastMouseLocation = this->MouseLocation;
}

void Jafg::LSurfaceBase::Poll()
{
    this->AsSurface()->PollPlatformEvents();

    if (!this->IsShowMouseCursor() && this->TransientLastMouseLocation && this->MouseLocation)
    {
        LVec2D Offset{this->MouseLocation->x - this->TransientLastMouseLocation->x, this->TransientLastMouseLocation->y - this->MouseLocation->y};
        if (Offset.x != 0.0f)
        {
            check(!algo::contains(this->GetRawInputs(), LPhysicalKey::FromLogical(ELogicalKey::MouseX), &LRawInput::PhysicalKey))
            this->UpdateKeyState({
                .PhysicalKey = LPhysicalKey::FromLogical(ELogicalKey::MouseX),
                .Value = static_cast<f32>(Offset.x),
                .State = ERawInputStateBits::Press,
                });
        }
        if (Offset.y != 0.0f)
        {
            check(!algo::contains(this->GetRawInputs(), LPhysicalKey::FromLogical(ELogicalKey::MouseY), &LRawInput::PhysicalKey))
            this->UpdateKeyState({
                .PhysicalKey = LPhysicalKey::FromLogical(ELogicalKey::MouseY),
                .Value = static_cast<f32>(Offset.y),
                .State = ERawInputStateBits::Press,
                });
        }
    }

    for (auto const& Input: this->VirtualInput)
    {
        if (!algo::contains(this->RawInputs, Input.PhysicalKey, &LRawInput::PhysicalKey))
        {
            this->UpdateKeyState(Input);
        }
    }
    this->VirtualInput.clear();

    this->UnconsumedInputs = this->RawInputs;

    this->TransientLastMouseLocation.reset();
}

void Jafg::LSurfaceBase::Tick(f32 Dt)
{
    this->SurfaceViewport.Tick(Dt);
}

void Jafg::LSurfaceBase::UpdateKeyState(LRawInput const& InRawInput)
{
    check(Tasks::IsOnMasterThread())

    check(InRawInput.PhysicalKey != LPhysicalKey{})
    // This is not allowed.
    // If an action requires XY then it will be built on the spot from X and Y respectively.
    check(InRawInput.PhysicalKey != LPhysicalKey::FromLogical(ELogicalKey::MouseXY))
    // Same as above.
    // check(InRawInput.PhysicalKey != LPhysicalKey::FromLogical(ENamedPhysicalKey::MouseWheelAxis))
    checkCode
    (
        if (   InRawInput.PhysicalKey == LPhysicalKey::FromLogical(ELogicalKey::MouseWheelUp)
            || InRawInput.PhysicalKey == LPhysicalKey::FromLogical(ELogicalKey::MouseWheelDown)
            || InRawInput.PhysicalKey == LPhysicalKey::FromLogical(ELogicalKey::MouseX)
            || InRawInput.PhysicalKey == LPhysicalKey::FromLogical(ELogicalKey::MouseY)
            )
        {
            check(InRawInput.State == ERawInputStateBits::Press)
        }
    )

    if (auto It{algo::find(this->RawInputs, InRawInput.PhysicalKey, &LRawInput::PhysicalKey)}; It != this->RawInputs.end())
    {
        /* Whether the key is down after this event decides whether it survives the decay. @see #PressedAgainKeys */
        if ((InRawInput.State & (ERawInputStateBits::Press|ERawInputStateBits::Repeat)) != ERawInputStateBits::Identity
            && (It->State & ERawInputStateBits::Release) != ERawInputStateBits::Identity)
        {
            if (!algo::contains(this->PressedAgainKeys, InRawInput.PhysicalKey))
            {
                this->PressedAgainKeys.push_back(InRawInput.PhysicalKey);
            }
        }
        else if ((InRawInput.State & ERawInputStateBits::Release) != ERawInputStateBits::Identity)
        {
            std::erase(this->PressedAgainKeys, InRawInput.PhysicalKey);
        }

        It->Mods = InRawInput.Mods;
        It->Value = InRawInput.Value;
        It->State |= InRawInput.State;
    }
    else
    {
        LRawInput& Added{this->RawInputs.emplace_back(InRawInput)};
        /* The platform only repeats keys that are down, even if their press was not seen. */
        if (Added.State == ERawInputStateBits::Repeat)
        {
            Added.State |= ERawInputStateBits::Hold;
        }
    }

    return;
}

void Jafg::LSurfaceBase::DecayInputs()
{
    for (auto It{this->RawInputs.begin()}; It != this->RawInputs.end();)
    {
        auto& Input{*It};

        check(Input.PhysicalKey != LPhysicalKey{})
        check(Input.State != ERawInputStateBits::Identity)

        if (Input.PhysicalKey.IsAnyLogicalOf(
              ELogicalKey::MouseX, ELogicalKey::MouseY
            , ELogicalKey::MouseWheelLeft, ELogicalKey::MouseWheelUp, ELogicalKey::MouseWheelRight, ELogicalKey::MouseWheelDown
            ))
        {
            It = this->RawInputs.erase(It);
            continue;
        }

        if (Input.State & ERawInputStateBits::Press)
        {
#if JAFG_DO_CHECKS
            auto OldState{Input.State};
#endif /* JAFG_DO_CHECKS */
            Input.State &= ~ERawInputStateFlags{ERawInputStateBits::Press};
            check((Input.State & ERawInputStateBits::Press) == ERawInputStateBits::Identity)
            check((Input.State | ERawInputStateBits::Press) == OldState)
            Input.State |= ERawInputStateBits::Hold;
            check(Input.State != ERawInputStateBits::Identity)
        }

        if (Input.State & ERawInputStateBits::Repeat)
        {
#if JAFG_DO_CHECKS
            auto OldState{Input.State};
#endif /* JAFG_DO_CHECKS */
            Input.State &= ~ERawInputStateFlags{ERawInputStateBits::Repeat};
            check((Input.State & ERawInputStateBits::Repeat) == ERawInputStateBits::Identity)
            check((Input.State | ERawInputStateBits::Repeat) == OldState)
            check(Input.State != ERawInputStateBits::Identity)
        }

        if (Input.State & ERawInputStateBits::Release)
        {
            /* Released, but pressed again within the same frame. Still down. */
            if (algo::contains(this->PressedAgainKeys, Input.PhysicalKey))
            {
                Input.State &= ~ERawInputStateFlags{ERawInputStateBits::Release};
                Input.State |= ERawInputStateBits::Hold;
                ++It;
                continue;
            }

            It = this->RawInputs.erase(It);
            continue;
        }

        ++It;
    }
    this->PressedAgainKeys.clear();

    return;
}
