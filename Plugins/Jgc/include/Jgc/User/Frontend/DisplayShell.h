// Copyright mzoesch. All rights reserved.

#pragma once

#include "JgcMinimal.afx"
#include "Nodes/Font.h"
#include "Nodes/UserWidget.h"
#include "Jgc/Framework/DisplayComponent.h"
#include "DisplayShell.generated.h"

namespace Jafg
{

class WButton;
class WOverlay;
struct LStylePalette;
class WText;
class WVParent;

} /* ~Namespace Jafg */

namespace Jgc
{

class WDisplayShell;

//# What a screen is made for. @see LDisplayScreen::Create
struct LDisplayScreenContext final
{
    //# The display that shows the screen. E.g., to find the vehicle that it belongs to.
    ADisplayComponent& Display;
    //# The shell that hosts it. E.g., for its colors and sizes (@see WDisplayShell::LStyle).
    WDisplayShell& Shell;
};

//#
//# One of the screens that a display can show, e.g., the velocity of a ship. A display gets a list of them (@see
//# WDisplayShell::LInfo::Screens), and its user picks one from its menu.
//#
struct LDisplayScreen final
{
    //# Never changes, and is unique in a list (e.g., "Velocity"). What defaults and saves refer to.
    LString Id;
    //# In the bar above the screen and in the menu (e.g., "Velocity").
    LString Title;
    //# How often the display is drawn while it shows this screen, and someone sees it but does not point at it.
    EDisplayRefresh Refresh{ EDisplayRefresh::OnDemand };
    //#
    //# Makes what the screen shows, below the bar. It fills the space that it is given (e.g., anchored to fill) and lives
    //# until another screen is picked or the display goes away. Ticked right before the display draws it.
    //#
    TCopyableFunction<TJxxUnique<Jafg::WNode>(LDisplayScreenContext const& Context)> Create;
};

//#
//# What every display with more than one purpose shows: A bar on top, with the menu button on its left, the title of the
//# screen in its middle and the power button on its right. Below the bar is the current screen (@see LDisplayScreen),
//# or, while the menu is open, the list of the screens that the display can show. Picking one shows it and closes the
//# menu. The power button turns the display off (@see ADisplayComponent::SetOn), and clicking the dark display turns
//# it on again, showing the same screen.
//#
//# Long lists are split into pages, with buttons to turn them below the list. There is no scrolling: The mouse wheel
//# zooms the view while pointing at a display.
//#
//# The display draws it when something changes (a click, a picked screen) and as often as the screen asks for (@see
//# LDisplayScreen::Refresh).
//#
DECLARE_JAFG_WIDGET()
class JGC_API WDisplayShell : public Jafg::WUserWidget
{
    GENERATED_CLASS_BODY()

protected:

    DEFAULT_NODE_CONSTRUCTORS(WDisplayShell)

public:

    //# Sizes are in pixels of the display, colors are for its widgets.
    struct LStyle final
    {
        //# Around everything, and between the bar and the screen.
        f32 Margin{ 14.0f };
        f32 BarHeight{ 64.0f };
        //# Of the menu and the power button.
        f32 ButtonSize{ 50.0f };
        f32 TitleTextSize{ 28.0f };
        //# Of the entries of the menu.
        f32 EntryHeight{ 50.0f };
        f32 EntryTextSize{ 24.0f };
        f32 EntrySpace{ 8.0f };
        //# For screens: Large values, rows of values and the names of sections.
        f32 LargeTextSize{ 40.0f };
        f32 TextSize{ 22.0f };
        f32 SmallTextSize{ 18.0f };

        LColor Bar{ 0x111820FF_color };
        LColor Text{ 0xE6EDF3FF_color };
        //# Labels, units and notes.
        LColor DimText{ 0x8494A5FF_color };
        LColor Accent{ 0x38BDF8FF_color };
        LColor Button{ 0x1A232DFF_color };
        LColor ButtonOutline{ 0x2D3B4AFF_color };
    };

    struct LInfo final
    {
        //# What the display can show, in the order of its menu.
        TArray<LDisplayScreen> Screens;
        //# The id of the screen to show first. The first screen if empty or unknown.
        LString Screen;
        LStyle Style{};
    };

    virtual void Construct() override;
    //# Only right before the display draws it. Applies what was clicked.
    virtual void Tick(f32 Dt) override;

    //#
    //# Shows the shell on the screen of the display. Only after #ADisplayComponent::SetScreen. Nothing else may be in its
    //# viewport.
    //#
    static WDisplayShell& Open(ADisplayComponent& Display, LInfo Info);

    //# Shows the screen with this id and closes the menu, in the next tick. Nothing happens if there is none.
    void ShowScreen(LStringView Id);
    //# The screen that is shown, or that is shown when the menu closes. Null if the display can show nothing.
    NODISCARD LDisplayScreen const* GetScreen() const noexcept;
    NODISCARD FORCEINLINE constexpr TArray<LDisplayScreen> const& GetScreens() const noexcept { return this->Info.Screens; }

    //# Opens or closes the list of screens, in the next tick.
    void SetMenuOpen(bool bOpen);
    NODISCARD FORCEINLINE constexpr bool IsMenuOpen() const noexcept { return this->bMenuOpen; }

    NODISCARD FORCEINLINE constexpr LStyle const& GetStyle() const noexcept { return this->Info.Style; }
    NODISCARD FORCEINLINE ADisplayComponent* GetDisplay() const noexcept { return this->Display; }

private:

    //# What a click asked for. Applied in the next tick, as the click comes from a button that this may remove.
    struct LPending final
    {
        std::optional<std::size_t> Screen;
        std::optional<bool> bMenuOpen;
        std::optional<std::size_t> Page;
        bool bPowerOff{};
    };

    void ApplyPending();
    //# Makes the widgets of the current screen anew.
    void RebuildScreen();
    //# Makes the entries of the current page of the menu anew.
    void RebuildMenu();
    //# Shows either the screen or the menu, with its title.
    void ShowState();
    //# How many entries fit on one page of the menu, leaving room for the buttons that turn the pages if needed.
    NODISCARD std::size_t GetEntriesPerPage() const noexcept;
    NODISCARD std::size_t GetPageCount() const noexcept;
    //# A button of the bar or of the menu, with what it shows inside.
    NODISCARD TJxxUnique<Jafg::WNode> CreateButton(LVec2F Size, TFunction2<void()> OnClick, Jafg::WButton** Out = nullptr);

    LInfo Info;
    ADisplayComponent* Display{};

    std::size_t Screen{};
    bool bMenuOpen{};
    std::size_t Page{};
    LPending Pending;

    Jafg::WText* TitleText{};
    Jafg::WButton* MenuButton{};
    //# Below the bar. Holds the screen and the menu, one of them shown.
    Jafg::WOverlay* ScreenHost{};
    Jafg::WVParent* MenuList{};
};

namespace DisplayShell
{

//# A text in the style of the shell.
NODISCARD JGC_API TJxxUnique<Jafg::WNode> CreateText(Jafg::LViewport& Viewport, LString Content, f32 Size, LColor Tint
    , Jafg::ETextHAlign Align = Jafg::ETextHAlign::Left, Jafg::WText** Out = nullptr);

//# The colors of the buttons of a shell: Selected ones (e.g., an engaged toggle) in the accent color.
NODISCARD JGC_API Jafg::LStylePalette MakePalette(WDisplayShell::LStyle const& Style) noexcept;
//#
//# A button in the style of the shell, #Size pixels large. #OnClick is called when the left mouse button is released
//# over it. Its children are not hit-tested (e.g., its texts).
//#
NODISCARD JGC_API TJxxUnique<Jafg::WNode> CreateButton(Jafg::LViewport& Viewport, WDisplayShell::LStyle const& Style, LVec2F Size
    , TFunction2<void()> OnClick, Jafg::WButton** Out = nullptr);

//# The menu symbol: Three bars.
NODISCARD JGC_API TJxxUnique<Jafg::WNode> CreateMenuGlyph(Jafg::LViewport& Viewport, LColor Tint);
//# The power symbol (IEC 60417-5010, a line within a circle), #Size pixels wide and high. Centered where it is put.
NODISCARD JGC_API TJxxUnique<Jafg::WNode> CreatePowerGlyph(Jafg::LViewport& Viewport, f32 Size, LColor Tint);

//#
//# A row of a screen: A label on the left and a value on the right, e.g., "Forward" and "12.0 m/s".
//# @param OutValue Gets the value, to change it later.
//#
NODISCARD JGC_API TJxxUnique<Jafg::WNode> CreateRow(Jafg::LViewport& Viewport, WDisplayShell::LStyle const& Style
    , LString Label, LString Value, Jafg::WText** OutValue = nullptr);

} /* ~Namespace DisplayShell */

} /* ~Namespace Jgc */
