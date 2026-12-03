// Copyright mzoesch. All rights reserved.

#pragma once

#include "Nodes/Node.h"
#include "WorldCaptureImage.generated.h"

namespace Jafg
{

class LWorldCapture;
struct LFactoryWorldCaptureImage;

//#
//# Shows a tile of a #LWorldCapture. It fills the node and keeps its aspect: What does not fit is cut off at the sides
//# (or the top and the bottom). Shows #Tint until the tile was captured. Size it with its anchor and its min desired
//# size.
//#
DECLARE_JAFG_WIDGET_WITH_FACTORY(LFactoryWorldCaptureImage)
class ENGINE_API WWorldCaptureImage final : public WNode
{
    GENERATED_CLASS_BODY()

protected:

    DEFAULT_NODE_CONSTRUCTORS(WWorldCaptureImage)

public:

    virtual void Draw(LNodeRenderInfo const& Info) const override;
    //# Nothing but the min desired size.
    virtual void UpdateDesiredSize() const override { this->SetDesiredSizeInSpt(maths::zero_vector<LVec2F>); }

    //# Null shows only #Tint.
    std::shared_ptr<LWorldCapture const> Capture;
    u32 Tile{};
    //# Behind the tile, and instead of it while it has not been captured.
    LColor Tint{ Colors::Transparent };
};

struct LFactoryWorldCaptureImage : NODE_FACTORY_PARENT(WWorldCaptureImage)
{
    NODE_FACTORY_BODY(WWorldCaptureImage)

    decltype(auto) Capture(this auto&& Self, std::shared_ptr<LWorldCapture const> Capture, u32 Tile) noexcept
    {
        NODE_FACTORY_SELF().Capture = std::move(Capture);
        NODE_FACTORY_SELF().Tile = Tile;
        return NODE_FACTORY_RESULT();
    }
    decltype(auto) Tint(this auto&& Self, LColor Tint) noexcept
    {
        NODE_FACTORY_SELF().Tint = Tint;
        return NODE_FACTORY_RESULT();
    }
};

} /* ~Namespace Jafg */
