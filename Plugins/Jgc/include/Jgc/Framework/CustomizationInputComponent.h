// Copyright mzoesch. All rights reserved.

#pragma once

#include "Framework/ActorComponent.h"
#include "Nodes/UserWidget.h"
#include "Jgc/Framework/GimbalFreeLook.h"
#include "Jgc/User/Frontend/CustomizationPanel.h"
#include "CustomizationInputComponent.generated.h"

namespace Jafg
{

struct LInputActionValue;
class LLocalLackey;
class AGimbalComponent;

} /* ~Namespace Jafg */

namespace Jgc
{

class ACustomizationStationComponent;
class ACameraBoomComponent;
class LHumanoidHairPreviews;

//#
//# The controls of a customization station for a local human. Part of the station, next to its
//# #ACustomizationStationComponent. Active while a local controller possesses the station (see
//# #ACustomizationStationComponent::Enter).
//#
//# The occupant is shown in the right third of the view (see #OccupantViewX), and a panel in the space left of it,
//# from the top to the bottom of the view, changes its shape, skin, hair and eyes (see #OpenCustomizationPanel). The
//# panel applies or discards the changes, which also leaves the station. The mouse cursor is always shown. Over the
//# world:
//#   - Right mouse button held and the cursor dragged: Orbits the view around the occupant (the gimbal above the eye
//#     of the station, see #LGimbalFreeLook).
//#   - Mouse wheel: Changes the distance to the occupant.
//#
//# While a tab about the head is shown (@see #IsHeadCustomizationTab), the view orbits around the head of the occupant
//# instead, closer to it (#HeadViewDistance). The pictures of the hairs in the panel are rendered from a copy of
//# the occupant (#LHumanoidHairPreviews) while the hair tab is shown, whenever the look of the occupant changed.
//#
DECLARE_JAFG_CLASS()
class JGC_API ACustomizationInputComponent : public Jafg::AActorComponent
{
    GENERATED_CLASS_BODY()

protected:

    DEFAULT_WORLD_CONSTRUCTORS_BODY(ACustomizationInputComponent)
    {
        this->bTick = true;
    }

public:

    virtual void OnGarbage(Jafg::EJxxRecordTearDownReason Reason) override;
    virtual void OnPossessionChanged(Jafg::APersonaController* Previous, Jafg::APersonaController* New) override;
    virtual void ParentTick(f32 Dt) override;

    //# @return Whether the context was activated successfully.
    bool ActivateUserInputContext() noexcept;

    //# The station of the owning actor.
    NODISCARD ACustomizationStationComponent* GetStation() const noexcept;
    //# The gimbal that orbiting turns: The first one above the eye of the station.
    NODISCARD Jafg::AGimbalComponent* GetOrbitGimbal() const noexcept;

    //# Starts orbiting only if the cursor is not over the panel. The motion of the cursor turns the view.
    void OnOrbitHeld() noexcept;
    //# Positive zooms in (closer to the occupant). Not over the panel.
    void OnOrbitZoom(Jafg::LInputActionValue const& Value) noexcept;

    //# Keeps the changes to the shape, the skin and the hair and leaves the station.
    void Apply();
    //# Takes the changes back and leaves the station.
    void Discard();

    NODISCARD bool IsPanelOpen() const noexcept;

    //# Radians per pixel that the cursor is dragged.
    CLASS_FIELD(EditorEditable)
    f32 OrbitSensitivity{ 0.005f };
    //# Moving the mouse up turns the view up (the eye orbits below the occupant), unless inverted.
    CLASS_FIELD(EditorEditable)
    bool bInvertOrbitPitch{};
    //# The factor of the distance per notch of the mouse wheel.
    CLASS_FIELD(EditorEditable)
    f32 OrbitZoomStep{ 1.1f };
    //#
    //# Where the occupant is shown across the view, from its left (0) to its right (1). Not less than a half. The
    //# panel takes the space left of the band around it (e.g., the left two thirds for the center of the right
    //# third). The eye stays in front of the occupant and is turned aside instead, wherever it orbits to.
    //#
    CLASS_FIELD(EditorEditable)
    f32 OccupantViewX{ 5.0f / 6.0f };
    //# How far the eye is from the head of the occupant while a tab about the head is shown, before zooming. In meters.
    CLASS_FIELD(EditorEditable)
    f32 HeadViewDistance{ 1.1f };
    //# How fast the view moves between the whole occupant and its head. In 1/s.
    CLASS_FIELD(EditorEditable)
    f32 FocusSpeed{ 6.0f };
    //#
    //# How long the look of the occupant has to stay as it is before the pictures of the hairs are rendered
    //# again (e.g., while a slider is dragged). In seconds.
    //#
    CLASS_FIELD(EditorEditable)
    f32 HairPicturesDelay{ 0.15f };

private:

    //# Turns the eye of the station aside, so that the occupant (at the pivot of the orbit) is at #OccupantViewX.
    void AimEye() noexcept;
    void OpenPanel(Jafg::LLocalLackey& Lackey);
    void ClosePanel() noexcept;
    NODISCARD bool IsCursorOverPanel() const noexcept;
    //# Where the shown cursor is on the surface of the controller. Empty if it is not over it.
    NODISCARD std::optional<LVec2F> GetCursorLocation() const noexcept;

    //# The arm that holds the eye of the station. Null if it has none.
    NODISCARD ACameraBoomComponent* GetBoom() const noexcept;
    //# Moves the pivot of the orbit and the distance of the eye towards the head or the whole occupant (see #Tab).
    void UpdateFocus(f32 Dt) noexcept;
    //# Puts the pivot and the distance back to where the station placed them, at once.
    void ResetFocus() noexcept;
    //# Renders the pictures of the hairs again if the hair tab is shown and the look changed.
    void UpdateHairPictures(f32 Dt);

    //# The tab that the panel shows.
    ECustomizationTab Tab{ ECustomizationTab::Dna };
    //# Where the view orbits around the whole occupant, and how far away the eye is: As the station placed them.
    std::optional<LWorldVec3> BodyPivot;
    std::optional<f32> BodyArmLength;

    //# What the pictures of the hairs show.
    struct LPicturedLook final
    {
        LHumanoidShape Shape;
        //# Without a hair: Every picture has its own.
        LHumanoidAppearance Appearance;
        NODISCARD bool operator==(LPicturedLook const&) const = default;
    };
    //# While the panel is open and the occupant has an appearance.
    std::shared_ptr<LHumanoidHairPreviews> HairPreviews;
    std::optional<LPicturedLook> PicturedLook;
    //# The look as it was last seen, and for how long it has been as it is.
    std::optional<LPicturedLook> SeenLook;
    f32 SeenLookAge{};

    LGimbalFreeLook Orbit;
    //# Of the previous frame. The motion of the cursor between frames orbits.
    std::optional<LVec2F> LastCursorLocation;
    //# Lives in the world viewport of the lackey, which may be destroyed before this component.
    TClassStorage<Jafg::WUserWidget> Panel;
};

} /* ~Namespace Jgc */
