// Copyright mzoesch. All rights reserved.

#include "Nodes/WorldCaptureImage.h"
#include "Framework/WorldCapture.h"
#include "Rhi/NodeRenderInfo.h"

void Jafg::WWorldCaptureImage::Draw(LNodeRenderInfo const& Info) const
{
    Super::Draw(Info);

    LRect2F const Rect{
        .offset = this->GetAnchoredAndTranslatedTopLeftFromMostOuter(Info.Translation),
        .extent = this->GetAnchoredSize_v2(),
        };
    if (Rect.extent.x <= 0.0f || Rect.extent.y <= 0.0f)
    {
        return;
    }

    if (this->Tint.a > 0)
    {
        Info.AddInstance({.Rect = Rect, .Tint = this->Tint});
    }

    LWorldCapture const* const Source{this->Capture.get()};
    if (!Source || Source->GetCaptureCount() == 0 || Source->GetTextureIndex() == rhi::invalid_resource_index
        || this->Tile >= Source->GetTileCount())
    {
        return;
    }

    /* Cut off what does not fit, so that the tile keeps its aspect. Never more than the tile. */
    LVec4F TexCoords{Source->GetTileTexCoords(this->Tile)};
    LVec2F const TileExtent{Source->GetTileExtent().ToVec<f32>()};
    f32 const Keep{(Rect.extent.x / Rect.extent.y) / (TileExtent.x / TileExtent.y)};
    if (Keep > 1.0f)
    {
        f32 const Center{(TexCoords.y + TexCoords.w) * 0.5f};
        f32 const Half{(TexCoords.w - TexCoords.y) * 0.5f / Keep};
        TexCoords.y = Center - Half;
        TexCoords.w = Center + Half;
    }
    else
    {
        f32 const Center{(TexCoords.x + TexCoords.z) * 0.5f};
        f32 const Half{(TexCoords.z - TexCoords.x) * 0.5f * Keep};
        TexCoords.x = Center - Half;
        TexCoords.z = Center + Half;
    }

    Info.AddInstance({
        .Rect = Rect,
        .TexCoordRect = TexCoords,
        .Tint = Colors::White,
        .TextureIndex = Source->GetTextureIndex(),
        .SamplerIndex = UBO::Bindless::LinearClampToEdgeSamplerIdx,
        .Flags = SSBO::EVisualInstanceFlagBits::IgnoreAlpha,
        });
}
