// Copyright mzoesch. All rights reserved.

#pragma once

#include "JgcMinimal.afx"
#include "Jgc/Framework/HumanoidShapeComponent.h"
#include "Jgc/Framework/HumanoidAppearanceComponent.h"

namespace Jafg
{

class LViewport;
class WUserWidget;
class LWorldCapture;

} /* ~Namespace Jafg */

namespace Jgc
{

//# The tabs of the panel, from left to right. @see #OpenCustomizationPanel
enum struct ECustomizationTab : u8
{
    //# The skin: Its tone, its age and its marks.
    Dna,
    //# The proportions of the head and the neck.
    Head,
    //# The color and the glow of each eye.
    Eyes,
    //# The hair and its color.
    Hair,
    //# The proportions of the torso, the arms and the legs.
    Body,
};
inline constexpr std::array CustomizationTabs{
    ECustomizationTab::Dna, ECustomizationTab::Head, ECustomizationTab::Eyes, ECustomizationTab::Hair, ECustomizationTab::Body,
    };
NODISCARD JGC_API LStringView GetCustomizationTabName(ECustomizationTab Tab) noexcept;
//# Whether the tab changes something of the head, so that the view should show the head.
NODISCARD constexpr bool IsHeadCustomizationTab(ECustomizationTab const Tab) noexcept
{
    return Tab == ECustomizationTab::Head || Tab == ECustomizationTab::Eyes || Tab == ECustomizationTab::Hair;
}

struct LCustomizationPanelInfo final
{
    //# The values that the panel starts with.
    LHumanoidShape Shape;
    //# The part of the width of the viewport that the panel takes, from its left. It always spans its whole height.
    f32 Width{ 2.0f / 3.0f };
    //# After every change, with all values.
    TCopyableFunction<void(LHumanoidShape const& Shape)> OnChanged;
    //# The skin, the hair and the eyes that the panel starts with. Without, the panel changes only the shape.
    std::optional<LHumanoidAppearance> Appearance;
    //# After every change of the skin, the hair or the eyes, with all values.
    TCopyableFunction<void(LHumanoidAppearance const& Appearance)> OnAppearanceChanged;
    //# The hairs to choose from besides bald, by name (@see #LHumanoidAppearance::Hair).
    TArray<LString> Hairs;
    //#
    //# Pictures of the humanoid with each hair, to pick a hair from: Tile 0 shows it bald, tile i + 1 with Hairs[i]
    //# (e.g., #LHumanoidHairPreviews). Without, the hairs are buttons with their names.
    //#
    std::shared_ptr<Jafg::LWorldCapture const> HairPictures;
    //# After another tab was selected, and with the first one when the panel opens.
    TCopyableFunction<void(ECustomizationTab Tab)> OnTabChanged;
    //# The apply button.
    TCopyableFunction<void()> OnApply;
    //# The discard button.
    TCopyableFunction<void()> OnDiscard;
};

//#
//# Opens a panel that changes a #LHumanoidShape and a #LHumanoidAppearance. It is a top level widget at the left of the
//# viewport, from its top to its bottom, with a tab per part of the humanoid (#ECustomizationTab). Values are sliders,
//# in percent unless noted (@see #GetHumanoidShapeParameters and #GetHumanoidAppearanceParameters), in columns:
//#   - DNA: The skin: A column for its color, one for its complexion (its age in years, ...), one for its marks.
//#   - Head: The proportions of the head and the neck.
//#   - Eyes: A column per eye: The color of its iris, colors to pick from (@see #GetHumanoidEyeColorPresets), and
//#     sliders for its hue (in degrees), its saturation, its brightness and its glow.
//#   - Hair: A grid of pictures of the hairs to pick from (or buttons with their names), the random
//#     factor, and a column per color of the hair (@see #EHumanoidHairColor): Its color ramp from the root to the tip,
//#     with stops to add, remove and change, and the metalness, the roughness and the glow of the strands with it.
//#   - Body: The proportions of the torso, the arms and the legs.
//# Buttons to apply or discard the changes are at the bottom. Values that do not fit scroll. Without an appearance,
//# only the tabs of the shape are there.
//#
//# The callbacks are expected to close the panel (e.g., by leaving the customization station, whose owner closes
//# it). If they do not, the panel closes itself after apply or discard.
//#
JGC_API Jafg::WUserWidget& OpenCustomizationPanel(Jafg::LViewport& Viewport, LCustomizationPanelInfo Info);

} /* ~Namespace Jgc */
