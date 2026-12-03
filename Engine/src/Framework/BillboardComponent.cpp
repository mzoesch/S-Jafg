// Copyright mzoesch. All rights reserved.

#include "Framework/BillboardComponent.h"

void Jafg::ABillboardComponent::GatherDraws(LDrawGatherInfo const& Gather, LParentRenderInfo const& Parent) const
{
    LWorldTrans const Transform{this->GetWorldTransform(Parent)};
    /* Never culled. Billboards are few and face every pass. */
    Gather.List.Packets.push_back({
        .Transform = Transform,
        .Center = Transform.t,
        .Component = this,
        });
    this->GatherChildDraws(Gather, Transform);
}

void Jafg::ABillboardComponent::RecordCustomDraw(LActorRenderInfo const& Info, LDrawPacket const& Packet) const
{
    if (!Info.bOverlays)
    {
        return;
    }
    check(this->Billboard.GetTexture())

    Info.PostRenderDelegates.emplace_back([this, Translation=Packet.Transform.t](LActorRenderInfo const& Info)
    {
        this->Billboard.Render(Info, {
            Translation
            });
    });
}
