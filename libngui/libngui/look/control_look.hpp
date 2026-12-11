/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string_view>

#include <libngui/export.hpp>
#include <libngui/flags.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/glyph_run.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/material.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/text/text_system.hpp>

namespace ngui {

class BControl;
namespace text {
class Font;
}
class WindowDecorator;

// The vocabulary shared by all looks (specification 18.3, L5): the meaning
// of Haiku's BControlLook constants, with names of their own.

/*! The state of a control, as a look sees it (Haiku's B_FOCUSED …). */
enum class ControlState : std::uint32_t {
  Focused = 1u << 0,            /*!< Has the keyboard focus. */
  Clicked = 1u << 1,            /*!< Pressed, before the mouse is released. */
  Activated = 1u << 2,          /*!< On (checked, selected). */
  Hover = 1u << 3,              /*!< Under the mouse. */
  Disabled = 1u << 4,           /*!< Not enabled. */
  DefaultButton = 1u << 5,      /*!< The default button of its window. */
  IgnoreOutline = 1u << 6,      /*!< Draw without the outer outline. */
  PartiallyActivated = 1u << 7, /*!< The third state of a tri-state control. */
  Flat = 1u << 8,               /*!< Flat appearance (e.g. a toolbar button). */
  Invalid = 1u << 9,        /*!< Invalid value; drawn with the failure color. */
  IsControl = 1u << 10,     /*!< Use the control colors. */
  LabelHalo = 1u << 11,     /*!< NewGUI: a label that must stay readable on a
                                 busy background (wallpaper, image), the base color
                                 the background's: drawn in black or white against
                                 it with a halo (a soft glow, or an outline and a
                                 shadow on dark backgrounds), unless
                                 IgnoreOutline. Haiku did this for labels in its
                                 desktop window. The controls never set it. */
  SelectedBelow = 1u << 12, /*!< NewGUI: a selected list row whose next row is
                                   selected as well (DrawListRow(), 18.17), so
                                 that the look can join them. */
  BlendFrame = 1u << 16     /*!< Blend the frame with the background. */
};
NGUI_FLAG_ENUM(ControlState)

/*! The sides of a rectangle (Haiku's B_LEFT_BORDER …). */
enum class Border : std::uint8_t {
  Left = 1u << 0,  /*!< Left side. */
  Right = 1u << 1, /*!< Right side. */
  Top = 1u << 2,   /*!< Top side. */
  Bottom = 1u << 3 /*!< Bottom side. */
};
NGUI_FLAG_ENUM(Border)

/*! A set of ControlState flags. */
using ControlStateFlags = Flags<ControlState>;

/*! A set of Border sides. */
using BorderFlags = Flags<Border>;

/*! All four sides (Haiku's B_ALL_BORDERS). */
inline constexpr BorderFlags kAllBorders =
    Border::Left | Border::Right | Border::Top | Border::Bottom;

/*! The frames a look draws (Haiku's frame_type). */
enum class FrameType : std::uint8_t {
  Button,     /*!< B_BUTTON_FRAME */
  Group,      /*!< B_GROUP_FRAME */
  MenuField,  /*!< B_MENU_FIELD_FRAME */
  ScrollView, /*!< B_SCROLL_VIEW_FRAME */
  TextControl /*!< B_TEXT_CONTROL_FRAME */
};

/*! The backgrounds a look draws (Haiku's background_type). */
enum class BackgroundType : std::uint8_t {
  Button,              /*!< B_BUTTON_BACKGROUND */
  ButtonWithPopUp,     /*!< B_BUTTON_WITH_POP_UP_BACKGROUND */
  Menu,                /*!< B_MENU_BACKGROUND */
  MenuBar,             /*!< B_MENU_BAR_BACKGROUND */
  MenuField,           /*!< B_MENU_FIELD_BACKGROUND */
  MenuItem,            /*!< B_MENU_ITEM_BACKGROUND */
  HorizontalScrollBar, /*!< B_HORIZONTAL_SCROLL_BAR_BACKGROUND */
  VerticalScrollBar    /*!< B_VERTICAL_SCROLL_BAR_BACKGROUND */
};

/*! The direction of an arrow (Haiku's B_LEFT_ARROW …). */
enum class ArrowDirection : std::uint8_t {
  Left,      /*!< B_LEFT_ARROW */
  Right,     /*!< B_RIGHT_ARROW */
  Up,        /*!< B_UP_ARROW */
  Down,      /*!< B_DOWN_ARROW */
  LeftUp,    /*!< B_LEFT_UP_ARROW */
  RightUp,   /*!< B_RIGHT_UP_ARROW */
  RightDown, /*!< B_RIGHT_DOWN_ARROW */
  LeftDown   /*!< B_LEFT_DOWN_ARROW */
};

/*! The grip on a scroll bar thumb (Haiku's B_KNOB_*). */
enum class KnobStyle : std::uint8_t {
  None, /*!< B_KNOB_NONE */
  Dots, /*!< B_KNOB_DOTS */
  Lines /*!< B_KNOB_LINES */
};

/*! Distances from the four sides of a rectangle, in logical pixels. */
struct Insets {
  float left;   /*!< From the left side. */
  float top;    /*!< From the top side. */
  float right;  /*!< From the right side. */
  float bottom; /*!< From the bottom side. */

  constexpr bool operator==(const Insets& other) const = default;
  /*!< All four equal. */
  constexpr Insets operator+(const Insets& other) const;
  /*!< Side-wise sum. */
};

/*! The conformance a look needs from the backend (specification 21.4). */
enum class ConformanceLevel : std::uint8_t {
  C1,      /*!< Core profile without gradients. */
  C2,      /*!< Full core profile, linear gradients included. */
  Extended /*!< Needs extended capabilities, see LookInfo::extendedCaps. */
};

/*! A font of a look's role (NewGUI): family and style by name, as
    FontFamilyStyle names them; an empty family leaves the role to the text
    system. */
struct LookFont {
  std::string_view family; /*!< "Liberation Sans"; empty: the default. */
  std::string_view style;  /*!< "Regular", "Bold". */
};

/*! The fonts a look draws its text in (NewGUI, specification 24 point 9):
    the families of be_plain_font, be_bold_font and be_fixed_font while it is
    the current look. Only fonts the text system bundles count, so that every
    machine shows the same; others leave the role to the text system. */
struct LookFonts {
  LookFont plain; /*!< FontRole::plain. */
  LookFont bold;  /*!< FontRole::bold. */
  LookFont fixed; /*!< FontRole::fixed. */
};

/*! The controls whose height a look may set (ControlLook::ControlHeight(),
    specification 18.13). */
enum class ControlKind : std::uint8_t {
  Button,      /*!< BButton. */
  MenuField,   /*!< BMenuField: its menu bar with the frame around it. */
  TextControl, /*!< BTextControl: its text view with the frame around it. */
  TabBar,      /*!< BTabView: its tabs. */
  CheckBox,    /*!< BCheckBox: the side of its box (interface version 8). */
  RadioButton  /*!< BRadioButton: the side of its knob (interface version 8). */
};

/*! The kinds of lists whose rows a look may draw (ControlLook::DrawListRow(),
    specification 18.17; interface version 13). */
enum class ListKind : std::uint8_t {
  List,        /*!< BListView: a list of items. */
  Outline,     /*!< BOutlineListView: items with levels and latches. */
  Columns,     /*!< BColumnListView: rows of fields in columns, with titles. */
  SidebarList, /*!< A BListView marked as a sidebar (BListView::SetSidebar(),
                    interface version 19). */
  SidebarOutline /*!< A BOutlineListView marked as a sidebar (interface
                      version 19). */
};

/*! How a color well (BColorWell) shows its color (specification 18.19); the
    look draws each. */
enum class ColorWellStyle : std::uint8_t {
  Default, /*!< The color in a frame. */
  Minimal, /*!< Only the color. */
  Expanded /*!< The color and a button beside it. */
};

/*! Where an outline list places a row's latch and the item's own drawing
    (ControlLook::OutlineRow(), specification 18.17). */
struct OutlineRowLayout {
  gfx::Rect latch; /*!< The latch's rectangle, where it is
                        drawn and a click expands or
                        collapses the item. */
  float contentLeft = 0;
  /*!< Where the item's frame begins, as
       BListItem::DrawItem() gets it. */
};

/*! How a tab view places its tabs (ControlLook::TabBar(), specification
    18.12). The default is Haiku's. */
struct TabBarLayout {
  bool centered = false;
  /*!< The tabs in the middle of their side; Haiku puts
       them at its start, after the window spacing. */
  bool overContent = false;
  /*!< The border of the content runs through the middle
       of the tabs, which are drawn over it; in Haiku it
       begins after them. */

  constexpr bool operator==(const TabBarLayout& other) const = default;
  /*!< The same layout. */
};

/*! Who a look is and what it needs (specification 18.3). */
struct NGUI_EXPORT LookInfo {
  std::string_view id;          /*!< Stable key: "be", "haiku", "flat". */
  std::string_view displayName; /*!< Name for the settings. */
  std::uint32_t version;        /*!< Version of the look. */
  ConformanceLevel required;    /*!< Needed level; `requires` in the
                                     specification, a C++20 keyword. */
  gfx::Caps extendedCaps;       /*!< With Extended: the capabilities needed. */
  LookFonts fonts = {};         /*!< The fonts of its roles; empty: those of
                                     the text system (Noto Sans). */
};

/*! Everything a look draws with (specification 18.3, L1): the Canvas, the
    capabilities of the active backend, the palette and the text system. */
struct DrawContext {
  gfx::Canvas& canvas;          /*!< Core profile (specification 6). */
  const gfx::Caps& caps;        /*!< Capabilities of the active backend. */
  const Palette& palette;       /*!< System colors. */
  const text::TextSystem& text; /*!< Metrics and shaping. */
  float scale;                  /*!< Only informative, e.g. for icon sizes. */
  const text::Font* font = nullptr;
  /*!< The font of the view being drawn
       (BView::SetFont()); nullptr for the plain one. The
       looks draw labels in it. */
  bool materials = false;
  /*!< NewGUI (18.20): the window system draws the
       look's materials (ControlLook::MaterialTint())
       behind this surface; the look draws those
       backgrounds in the tint instead of opaquely. */
};

/*! How the standard controls look and measure (specification 18): the
    successor of Haiku's BControlLook, with the same methods in the same
    order. Controls delegate all their drawing to the look and bring only
    their semantics: state, label, icon.

    Differences to BControlLook:
    - Drawing goes through a DrawContext, never to a backend (L1).
    - All methods are const; a look has no mutable state after construction
      (L4), because several window threads draw with it at once.
    - Rectangles are half-open (specification 4.1). The Draw…Frame() methods
      shrink the rectangle by the border they drew, so that the following
      Draw…Background() draws into the rest (L6).
    - No update rectangle: a View records its whole DisplayList.
    - No global font or palette: the methods that measure or derive colors
      get the TextSystem or the Palette as a parameter.
    - Icons are ImageHandles, labels UTF-8 strings drawn with the
      TextSystem.
    - Flags(const BControl&) came with the controls (module W2), as a
      method with a default implementation (L8, interface version 2).
    - The window frame: a look may supply one with
      CreateWindowDecorator() (18.9, interface version 3); Haiku's
      decorators are not part of BControlLook.
    - The system colors: a look may supply its own palettes with Colors()
      (18.10, interface version 4), as it names its fonts (LookInfo::fonts).
    - The surface of groups: a look may fill boxes and tab views with
      GroupBackground() (18.11, interface version 5); Haiku's draw only
      their frame.
    - The tab bar: a look may center the tabs and run the content's border
      through them with TabBar() (18.12, interface version 6).
    - Sizes and parts: a look may set the height of some controls
      (ControlHeight()), the margin of a text control
      (TextControlInsets()), leave out the arrows of scroll bars
      (HasScrollBarArrows()) and draw the frame of a tab view's pages
      unlike a box (DrawTabContentFrame()); 18.13, interface version 7.
    - Switch, stepper and sizes: a look draws BSwitch (DrawSwitch()), may
      make a spinner's buttons a stepper (HasStepper(),
      DrawStepperButton()) and set the size of switches (SwitchSize()),
      check boxes, radio buttons (ControlHeight()) and slider thumbs
      (SliderThumbSize());
      18.14, interface version 8.
    - Overlay scroll bars: a look may have scroll bars over the content,
      shown while it scrolls (ScrollBarsOverlay(), DrawOverlayScrollBar());
      18.15, interface version 9.
    - Rounded menus: a look may round an open menu's corners
      (MenuCornerRadius()); its window frame may cut the content to round
      corners (WindowDecorator::ContentShape()); 18.16, interface version 10.
    - Menu shadows: a look may draw a shadow around an open menu
      (MenuShadowInsets(), DrawMenuShadow()); 18.16, interface version 11.
    - List rows: a look may draw the selected rows of lists itself, across
      the whole row and depending on the list's focus (ListRowsByLook(),
      DrawListRowBackground(), ListRowTextColor()), and the latches of
      outline lists (DrawDisclosure()); 18.17, interface version 12; by the
      kind of list (DrawListRow()), interface version 13.
    - List metrics and column titles: a look may raise the rows' height and
      move their text (ListRowHeight(), ListRowTextInset()), and draw the
      titles of a column list (ColumnTitleHeight(),
      DrawColumnTitleBackground(), DrawColumnTitleSeparator(),
      SortIndicatorFrame(), DrawSortIndicator(), BoldSortedColumnTitle());
      18.17, interface version 14.
    - Menu items: a look may set the margins of a menu's items
      (MenuItemMargins()) and draw the mark of a marked item
      (DrawMenuItemMark()); 18.16, interface version 15.
    - Resizing at the edges: a look's window frame may name where the
      primary button resizes the window (WindowDecorator::ResizeAreas());
      18.9, interface version 16.
    - Row dividers: a look may leave out the lines between the rows of a
      column list (ColumnRowDividers()); 18.17, interface version 17.
    - Text selection and menu field labels: a look may fill a text view's
      selection with a color of its own (TextSelectionBackground()) and
      leave a menu field's label unhighlighted while its menu is open
      (HighlightsMenuFieldLabel()); 18.18, interface version 18.
    - Sidebars: a list marked as a sidebar (BListView::SetSidebar()) is of
      the kinds ListKind::SidebarList and SidebarOutline; a look may give it
      a background (ListBackground()), and its rows' text and latches may
      differ by the kind of list (ListItemTextColor(), DrawListLatch());
      18.17, interface version 19.
    - Outline rows: a look may place the latch and the item of an outline
      list's row, by its level (OutlineRow()); 18.17, interface version 20.
    - Color wells: a look draws BColorWell (DrawColorWell()) at its size
      (ColorWellSize()); 18.19, interface version 21.
    - Materials: a look may have the window system draw a material behind a
      menu, which it tints (MaterialTint()); 18.20, interface version 22.
    - Focus room and joined rows: a look may keep room around the box of a
      check box or radio button for its focus ring (MarkFocusInsets(),
      18.14), and learns which selected list rows the next one continues
      (ControlState::SelectedBelow, 18.17); interface version 23.

    Methods added later go to the end of the class with a default
    implementation, and kInterfaceVersion grows (L8, 18.6).
*/
class NGUI_EXPORT ControlLook {
 public:
  /*! Version of this interface, checked by look plugins (L12). */
  static constexpr std::uint32_t kInterfaceVersion = 23;

  virtual ~ControlLook() = default;

  virtual LookInfo Info() const = 0;
  /*!< Who this look is. */

  // Metrics: they affect the layout.

  virtual BAlignment DefaultLabelAlignment() const = 0;
  /*!< Where labels go by default. */
  virtual float DefaultLabelSpacing(const text::TextSystem& text) const = 0;
  /*!< Space between a label and its control. */
  virtual float DefaultItemSpacing(const text::TextSystem& text) const = 0;
  /*!< Space between items, e.g. in a layout. */

  // Drawing: it affects only the DisplayList.

  virtual void DrawButtonFrame(DrawContext& context, gfx::Rect& rect,
                               const gfx::Color& base,
                               const gfx::Color& background,
                               ControlStateFlags flags = {},
                               BorderFlags borders = kAllBorders) const = 0;
  /*!< The frame of a button, with the look's radius. */
  virtual void DrawButtonFrame(DrawContext& context, gfx::Rect& rect,
                               float radius, const gfx::Color& base,
                               const gfx::Color& background,
                               ControlStateFlags flags = {},
                               BorderFlags borders = kAllBorders) const = 0;
  /*!< The frame of a button with corner \a radius. */
  virtual void DrawButtonFrame(DrawContext& context, gfx::Rect& rect,
                               float leftTopRadius, float rightTopRadius,
                               float leftBottomRadius, float rightBottomRadius,
                               const gfx::Color& base,
                               const gfx::Color& background,
                               ControlStateFlags flags = {},
                               BorderFlags borders = kAllBorders) const = 0;
  /*!< The frame of a button with a radius per corner. */

  virtual void DrawButtonBackground(
      DrawContext& context, gfx::Rect& rect, const gfx::Color& base,
      ControlStateFlags flags = {}, BorderFlags borders = kAllBorders,
      BOrientation orientation = BOrientation::Horizontal) const = 0;
  /*!< The background of a button. */
  virtual void DrawButtonBackground(
      DrawContext& context, gfx::Rect& rect, float radius,
      const gfx::Color& base, ControlStateFlags flags = {},
      BorderFlags borders = kAllBorders,
      BOrientation orientation = BOrientation::Horizontal) const = 0;
  /*!< The background of a button with corner \a radius. */
  virtual void DrawButtonBackground(
      DrawContext& context, gfx::Rect& rect, float leftTopRadius,
      float rightTopRadius, float leftBottomRadius, float rightBottomRadius,
      const gfx::Color& base, ControlStateFlags flags = {},
      BorderFlags borders = kAllBorders,
      BOrientation orientation = BOrientation::Horizontal) const = 0;
  /*!< The background of a button with a radius per corner. */

  virtual void DrawMenuBarBackground(
      DrawContext& context, gfx::Rect& rect, const gfx::Color& base,
      ControlStateFlags flags = {},
      BorderFlags borders = kAllBorders) const = 0;
  /*!< The background of a menu bar. */

  virtual void DrawMenuFieldFrame(DrawContext& context, gfx::Rect& rect,
                                  const gfx::Color& base,
                                  const gfx::Color& background,
                                  ControlStateFlags flags = {},
                                  BorderFlags borders = kAllBorders) const = 0;
  /*!< The frame of a menu field. */
  virtual void DrawMenuFieldFrame(DrawContext& context, gfx::Rect& rect,
                                  float radius, const gfx::Color& base,
                                  const gfx::Color& background,
                                  ControlStateFlags flags = {},
                                  BorderFlags borders = kAllBorders) const = 0;
  /*!< The frame of a menu field with corner \a radius. */
  virtual void DrawMenuFieldFrame(DrawContext& context, gfx::Rect& rect,
                                  float leftTopRadius, float rightTopRadius,
                                  float leftBottomRadius,
                                  float rightBottomRadius,
                                  const gfx::Color& base,
                                  const gfx::Color& background,
                                  ControlStateFlags flags = {},
                                  BorderFlags borders = kAllBorders) const = 0;
  /*!< The frame of a menu field with a radius per corner. */

  virtual void DrawMenuFieldBackground(DrawContext& context, gfx::Rect& rect,
                                       const gfx::Color& base,
                                       bool popupIndicator,
                                       ControlStateFlags flags = {}) const = 0;
  /*!< The background of a menu field, with a pop-up
       indicator if \a popupIndicator. */
  virtual void DrawMenuFieldBackground(DrawContext& context, gfx::Rect& rect,
                                       float radius, const gfx::Color& base,
                                       bool popupIndicator,
                                       ControlStateFlags flags = {}) const = 0;
  /*!< As above, with corner \a radius. */
  virtual void DrawMenuFieldBackground(
      DrawContext& context, gfx::Rect& rect, float leftTopRadius,
      float rightTopRadius, float leftBottomRadius, float rightBottomRadius,
      const gfx::Color& base, bool popupIndicator,
      ControlStateFlags flags = {}) const = 0;
  /*!< As above, with a radius per corner. */
  virtual void DrawMenuFieldBackground(
      DrawContext& context, gfx::Rect& rect, const gfx::Color& base,
      ControlStateFlags flags = {},
      BorderFlags borders = kAllBorders) const = 0;
  /*!< The background of a menu field without indicator. */

  virtual void DrawMenuBackground(DrawContext& context, gfx::Rect& rect,
                                  const gfx::Color& base,
                                  ControlStateFlags flags = {},
                                  BorderFlags borders = kAllBorders) const = 0;
  /*!< The background of a menu. */

  virtual void DrawMenuItemBackground(
      DrawContext& context, gfx::Rect& rect, const gfx::Color& base,
      ControlStateFlags flags = {},
      BorderFlags borders = kAllBorders) const = 0;
  /*!< The background of a menu item. */

  virtual void DrawStatusBar(DrawContext& context, gfx::Rect& rect,
                             const gfx::Color& base, const gfx::Color& barColor,
                             float progressPosition) const = 0;
  /*!< A progress bar filled up to \a progressPosition. */

  virtual void DrawCheckBox(DrawContext& context, gfx::Rect& rect,
                            const gfx::Color& base,
                            ControlStateFlags flags = {}) const = 0;
  /*!< The box of a check box. */

  virtual void DrawRadioButton(DrawContext& context, gfx::Rect& rect,
                               const gfx::Color& base,
                               ControlStateFlags flags = {}) const = 0;
  /*!< The circle of a radio button. */

  virtual void DrawScrollBarBackground(DrawContext& context, gfx::Rect& rect1,
                                       gfx::Rect& rect2, const gfx::Color& base,
                                       ControlStateFlags flags,
                                       BOrientation orientation) const = 0;
  /*!< The background of a scroll bar on both sides of the
       thumb. */
  virtual void DrawScrollBarBackground(DrawContext& context, gfx::Rect& rect,
                                       const gfx::Color& base,
                                       ControlStateFlags flags,
                                       BOrientation orientation) const = 0;
  /*!< The background of a scroll bar in one piece. */

  virtual void DrawScrollViewFrame(DrawContext& context, gfx::Rect& rect,
                                   gfx::Rect verticalScrollBarFrame,
                                   gfx::Rect horizontalScrollBarFrame,
                                   const gfx::Color& base,
                                   BBorderStyle borderStyle,
                                   ControlStateFlags flags = {},
                                   BorderFlags borders = kAllBorders) const = 0;
  /*!< The frame of a scroll view around its scroll bars. */

  virtual void DrawArrowShape(DrawContext& context, gfx::Rect& rect,
                              const gfx::Color& base, ArrowDirection direction,
                              ControlStateFlags flags = {},
                              float tint = kDarkenMaxTint) const = 0;
  /*!< An arrow pointing in \a direction. */

  virtual gfx::Color SliderBarColor(const Palette& palette,
                                    const gfx::Color& base) const = 0;
  /*!< The color of a slider bar for \a base; looks may
       derive it from \a palette, as Haiku's from
       ui_color(). */

  virtual void DrawSliderBar(DrawContext& context, gfx::Rect rect,
                             const gfx::Color& base, gfx::Color leftFillColor,
                             gfx::Color rightFillColor, float sliderScale,
                             ControlStateFlags flags,
                             BOrientation orientation) const = 0;
  /*!< A slider bar filled in two colors at \a sliderScale. */
  virtual void DrawSliderBar(DrawContext& context, gfx::Rect rect,
                             const gfx::Color& base, gfx::Color fillColor,
                             ControlStateFlags flags,
                             BOrientation orientation) const = 0;
  /*!< A slider bar in one fill color. */

  virtual void DrawSliderThumb(DrawContext& context, gfx::Rect& rect,
                               const gfx::Color& base, ControlStateFlags flags,
                               BOrientation orientation) const = 0;
  /*!< A block thumb. */

  virtual void DrawSliderTriangle(DrawContext& context, gfx::Rect& rect,
                                  const gfx::Color& base,
                                  ControlStateFlags flags,
                                  BOrientation orientation) const = 0;
  /*!< A triangle thumb. */
  virtual void DrawSliderTriangle(DrawContext& context, gfx::Rect& rect,
                                  const gfx::Color& base,
                                  const gfx::Color& fill,
                                  ControlStateFlags flags,
                                  BOrientation orientation) const = 0;
  /*!< A triangle thumb filled with \a fill. */

  virtual void DrawSliderHashMarks(DrawContext& context, gfx::Rect& rect,
                                   const gfx::Color& base, std::int32_t count,
                                   BHashMarkLocation location,
                                   ControlStateFlags flags,
                                   BOrientation orientation) const = 0;
  /*!< \a count hash marks at \a location. */

  virtual void DrawActiveTab(DrawContext& context, gfx::Rect& rect,
                             const gfx::Color& base,
                             ControlStateFlags flags = {},
                             BorderFlags borders = kAllBorders,
                             Border side = Border::Top, std::int32_t index = 0,
                             std::int32_t selected = -1, std::int32_t first = 0,
                             std::int32_t last = 0) const = 0;
  /*!< The selected tab of a tab view. */
  virtual void DrawInactiveTab(
      DrawContext& context, gfx::Rect& rect, const gfx::Color& base,
      ControlStateFlags flags = {}, BorderFlags borders = kAllBorders,
      Border side = Border::Top, std::int32_t index = 0,
      std::int32_t selected = -1, std::int32_t first = 0,
      std::int32_t last = 0) const = 0;
  /*!< A tab that is not selected. */

  virtual void DrawSplitter(DrawContext& context, gfx::Rect& rect,
                            const gfx::Color& base, BOrientation orientation,
                            ControlStateFlags flags = {},
                            BorderFlags borders = kAllBorders) const = 0;
  /*!< The splitter between two panes. */

  // Various borders.

  virtual void DrawBorder(DrawContext& context, gfx::Rect& rect,
                          const gfx::Color& base, BBorderStyle borderStyle,
                          ControlStateFlags flags = {},
                          BorderFlags borders = kAllBorders) const = 0;
  /*!< A border in \a borderStyle. */

  virtual void DrawRaisedBorder(DrawContext& context, gfx::Rect& rect,
                                const gfx::Color& base,
                                ControlStateFlags flags = {},
                                BorderFlags borders = kAllBorders) const = 0;
  /*!< A raised border. */

  virtual void DrawGroupFrame(DrawContext& context, gfx::Rect& rect,
                              const gfx::Color& base,
                              BorderFlags borders = kAllBorders) const = 0;
  /*!< The frame of a group (a box). */

  virtual void DrawTextControlBorder(
      DrawContext& context, gfx::Rect& rect, const gfx::Color& base,
      ControlStateFlags flags = {},
      BorderFlags borders = kAllBorders) const = 0;
  /*!< The border of a text control. */

  // Aligned labels.

  virtual void DrawLabel(DrawContext& context, std::string_view label,
                         gfx::Rect rect, const gfx::Color& base,
                         ControlStateFlags flags,
                         const gfx::Color* textColor = nullptr) const = 0;
  /*!< \a label in \a rect with the default alignment. */
  virtual void DrawLabel(DrawContext& context, std::string_view label,
                         gfx::Rect rect, const gfx::Color& base,
                         ControlStateFlags flags, const BAlignment& alignment,
                         const gfx::Color* textColor = nullptr) const = 0;
  /*!< \a label in \a rect with \a alignment. */
  virtual void DrawLabel(DrawContext& context, std::string_view label,
                         const gfx::Color& base, ControlStateFlags flags,
                         const gfx::Point& where,
                         const gfx::Color* textColor = nullptr) const = 0;
  /*!< \a label with its baseline starting at \a where. */
  void DrawLabel(DrawContext& context, std::string_view label,
                 gfx::ImageHandle icon, gfx::Rect rect, const gfx::Color& base,
                 ControlStateFlags flags,
                 const gfx::Color* textColor = nullptr) const;
  /*!< \a label and \a icon (0 for none) with the default
       alignment. */
  virtual void DrawLabel(DrawContext& context, std::string_view label,
                         gfx::ImageHandle icon, gfx::Rect rect,
                         const gfx::Color& base, ControlStateFlags flags,
                         const BAlignment& alignment,
                         const gfx::Color* textColor = nullptr) const = 0;
  /*!< \a label and \a icon with \a alignment. */

  virtual Insets FrameInsets(const text::TextSystem& text, FrameType frameType,
                             ControlStateFlags flags) const = 0;
  /*!< The border a Draw…Frame() method consumes; a look
       may scale it with the plain font of \a text (Haiku's
       look does, with be_plain_font). */
  virtual Insets BackgroundInsets(const text::TextSystem& text,
                                  BackgroundType backgroundType,
                                  ControlStateFlags flags) const = 0;
  /*!< The border a Draw…Background() method consumes;
       may depend on the plain font of \a text. */
  Insets FrameAndBackgroundInsets(const text::TextSystem& text,
                                  FrameType frameType,
                                  BackgroundType backgroundType,
                                  ControlStateFlags flags) const;
  /*!< Both together, as Haiku's GetInsets(). */

  virtual void DrawButtonWithPopUpBackground(
      DrawContext& context, gfx::Rect& rect, const gfx::Color& base,
      ControlStateFlags flags = {}, BorderFlags borders = kAllBorders,
      BOrientation orientation = BOrientation::Horizontal) const = 0;
  /*!< The background of a button with a pop-up marker. */
  virtual void DrawButtonWithPopUpBackground(
      DrawContext& context, gfx::Rect& rect, float radius,
      const gfx::Color& base, ControlStateFlags flags = {},
      BorderFlags borders = kAllBorders,
      BOrientation orientation = BOrientation::Horizontal) const = 0;
  /*!< As above, with corner \a radius. */
  virtual void DrawButtonWithPopUpBackground(
      DrawContext& context, gfx::Rect& rect, float leftTopRadius,
      float rightTopRadius, float leftBottomRadius, float rightBottomRadius,
      const gfx::Color& base, ControlStateFlags flags = {},
      BorderFlags borders = kAllBorders,
      BOrientation orientation = BOrientation::Horizontal) const = 0;
  /*!< As above, with a radius per corner. */

  virtual void DrawTabFrame(DrawContext& context, gfx::Rect& rect,
                            const gfx::Color& base,
                            ControlStateFlags flags = {},
                            BorderFlags borders = kAllBorders,
                            BBorderStyle borderStyle = BBorderStyle::Fancy,
                            Border side = Border::Top) const = 0;
  /*!< The frame around the tabs of a tab view. */

  virtual void DrawScrollBarButton(
      DrawContext& context, gfx::Rect rect, const gfx::Color& base,
      const gfx::Color& text, ControlStateFlags flags, ArrowDirection direction,
      BOrientation orientation, bool down = false) const = 0;
  /*!< An arrow button of a scroll bar. */
  virtual void DrawScrollBarThumb(
      DrawContext& context, gfx::Rect& rect, const gfx::Color& base,
      ControlStateFlags flags, BOrientation orientation,
      KnobStyle knobStyle = KnobStyle::None) const = 0;
  /*!< The thumb of a scroll bar. */
  virtual void DrawScrollBarBorder(DrawContext& context, gfx::Rect rect,
                                   const gfx::Color& base,
                                   ControlStateFlags flags,
                                   BOrientation orientation) const = 0;
  /*!< The border of a scroll bar. */
  virtual float ScrollBarWidth(const text::TextSystem& text,
                               BOrientation orientation) const = 0;
  /*!< Width of a vertical or height of a horizontal scroll
       bar; it grows with the font, as Haiku's. */

  // Added in interface version 2 (L8)

  virtual ControlStateFlags Flags(const BControl& control) const;
  /*!< The state flags \a control is drawn with: IsControl;
       Disabled; Focused if it has the focus of an active
       window; Activated or PartiallyActivated by its
       value; BlendFrame if its parent draws on its
       children. As Haiku's BeControlLook::Flags(). */

  // Added in interface version 3 (L8)

  virtual std::unique_ptr<WindowDecorator> CreateWindowDecorator(
      const text::TextSystem& text) const;
  /*!< A new frame for a window in this look, which
       measures with \a text (18.9); nullptr for a look
       without one, which leaves the window system's frame
       (the default). The frame must not outlive this look
       (BWindow keeps it while it has the frame). */

  // Added in interface version 4 (L8)

  virtual std::optional<Palette> Colors(
      bool dark, const std::optional<gfx::Color>& accent) const;
  /*!< The system colors of this look (18.10): light or
       \a dark, with the system's \a accent color if it
       has one. While it is the application's current
       look, they are the application's palette
       (Palette::Current()). std::nullopt by default:
       Haiku's colors (Palette::Default() or Dark(),
       Palette::WithAccent()). */

  // Added in interface version 5 (L8)

  virtual std::optional<gfx::Color> GroupBackground(
      const Palette& palette) const;
  /*!< The surface of a group (18.11): the color a box
       (BBox) and the content of a tab view (BTabView)
       fill their inside with, given the window's
       \a palette. The views in the group get it as their
       panel background, and a box with a label puts the
       label above it. std::nullopt by default: a group is
       only its frame, as in Haiku. */

  // Added in interface version 6 (L8)

  virtual TabBarLayout TabBar() const;
  /*!< How a tab view places its tabs (18.12). Haiku's by
       default: at the start of their side, the border of
       the content after them. */

  // Added in interface version 7 (L8)

  virtual std::optional<float> ControlHeight(
      ControlKind kind, const text::TextSystem& text) const;
  /*!< The height of a control of \a kind, a pixel count
       (18.13). std::nullopt by default: the control
       computes it from the font, as in Haiku. */
  virtual Insets TextControlInsets(const text::TextSystem& text) const;
  /*!< How far a text control's text view lies inside
       the border it draws (18.13). 2 on every side by
       default, Haiku's. */
  virtual bool HasScrollBarArrows() const;
  /*!< Whether scroll bars have arrow buttons (18.13);
       without, the thumb moves along the whole bar. True
       by default, as in Haiku. */
  virtual void DrawTabContentFrame(DrawContext& context, gfx::Rect& rect,
                                   const gfx::Color& base,
                                   BorderFlags borders = kAllBorders) const;
  /*!< The frame around the pages of a tab view (18.13).
       DrawGroupFrame() by default, as in Haiku. */

  // Added in interface version 8 (L8)

  virtual std::optional<gfx::Size> SliderThumbSize(
      const text::TextSystem& text, BOrientation orientation) const;
  /*!< The size of a slider's block thumb, pixel counts
       (18.14). std::nullopt by default: Haiku's, 18 along
       the bar and 8 more than the bar across it. */
  virtual gfx::Size SwitchSize(const text::TextSystem& text) const;
  /*!< The size of a switch without its label, pixel
       counts (18.14). By default as high as the plain
       font's line and twice as wide. */
  virtual void DrawSwitch(DrawContext& context, gfx::Rect& rect,
                          const gfx::Color& base,
                          ControlStateFlags flags) const;
  /*!< A switch (BSwitch, 18.14), on with
       ControlState::Activated. By default a slider's bar
       (DrawSliderBar(), filled when on) with its thumb
       (DrawSliderThumb()) at the end. */
  virtual bool HasStepper() const;
  /*!< Whether a spinner's two buttons are one stepper, up
       above down, instead of side by side (18.14). False
       by default, as in Haiku. */
  virtual void DrawStepperButton(DrawContext& context, gfx::Rect& rect,
                                 const gfx::Color& base,
                                 ControlStateFlags flags,
                                 ArrowDirection direction) const;
  /*!< One half of a stepper, \a direction Up or Down
       (18.14). By default a button's background
       (DrawButtonBackground()) with an arrow
       (DrawArrowShape()). */

  // Added in interface version 9 (L8)

  virtual bool ScrollBarsOverlay() const;
  /*!< Whether scroll bars lie over the content they
       scroll, shown only while it scrolls or the mouse is
       on them (18.15), unless the application chose a
       style (BScrollBarInfo::style). False by default:
       beside it, always shown, as in Haiku. */
  virtual void DrawOverlayScrollBar(DrawContext& context, gfx::Rect bar,
                                    gfx::Rect thumb, const gfx::Color& base,
                                    ControlStateFlags flags,
                                    BOrientation orientation,
                                    float opacity) const;
  /*!< A scroll bar over its content while it is shown
       (18.15): its \a bar, its \a thumb, at \a opacity
       (1 shown, less while it fades out); with
       ControlState::Hover while the mouse is on it. By
       default the thumb (DrawScrollBarThumb()). */

  // Added in interface version 10 (L8)

  virtual float MenuCornerRadius() const;
  /*!< The radius of an open menu's corners (18.16): its
       window is transparent there and the menu cut to
       them, where the platform has transparent windows.
       0 by default: square, as in Haiku. */

  // Added in interface version 11 (L8)

  virtual Insets MenuShadowInsets() const;
  /*!< How far an open menu's shadow reaches beyond the
       menu on each side (18.16): its window is that much
       larger, transparent, and takes the mouse only on
       the menu, where the platform has transparent
       windows. None by default: no shadow, as in
       Haiku. */
  virtual void DrawMenuShadow(DrawContext& context, gfx::Rect menu) const;
  /*!< The shadow around an open menu at \a menu, within
       MenuShadowInsets() of it, drawn before the menu.
       With DrawContext::materials the menu is a material
       (18.20) and the shadow must stay beside it: under
       it, it would show through. Nothing by default. */

  // Added in interface version 12 (L8)

  virtual bool ListRowsByLook() const;
  /*!< Whether the lists (BListView, BOutlineListView,
       BColumnListView) draw a selected row's background
       through the look (DrawListRow(), by default
       DrawListRowBackground()), across the whole row,
       and BStringItem no longer fills its own (18.17).
       False by default: the items and the column list
       fill their selection, as in Haiku. */
  virtual void DrawListRowBackground(DrawContext& context, gfx::Rect row,
                                     const gfx::Color& base,
                                     ControlStateFlags flags) const;
  /*!< The background of a list's \a row on \a base (the
       list's color) when ListRowsByLook(): with
       ControlState::Activated when it is selected,
       ControlState::Focused while the list has the
       focus in the active window; for every kind of
       list, unless the look overrides DrawListRow(). By
       default the selected row filled with
       BColorWhich::ListSelectedBackground. */
  virtual gfx::Color ListRowTextColor(const Palette& palette,
                                      ControlStateFlags flags) const;
  /*!< The text color of a list's row in the state
       \a flags (as for DrawListRowBackground(); the
       lists dim a disabled item's themselves). By
       default ListSelectedItemText when selected, else
       ListItemText, whatever the focus. */
  virtual void DrawDisclosure(DrawContext& context, gfx::Rect rect,
                              const gfx::Color& base, bool expanded,
                              ControlStateFlags flags) const;
  /*!< The latch of a row with children in \a rect, of an
       outline list or a column list (18.17): \a expanded
       or not, ControlState::Clicked while pressed. By
       default Haiku's arrow (DrawArrowShape()), right or
       down, darkened by kDarken4Tint on a light \a base
       (lightened by kLighten2Tint on a dark one), at the
       darkest (lightest) while pressed. */

  // Added in interface version 13 (L8)

  virtual void DrawListRow(DrawContext& context, gfx::Rect row,
                           const gfx::Color& base, ControlStateFlags flags,
                           ListKind kind) const;
  /*!< The background of a row of a list of \a kind,
       as DrawListRowBackground() (18.17): the lists call
       this one, so that a look may draw the rows of each
       kind differently. By default
       DrawListRowBackground(). */

  // Added in interface version 14 (L8)

  virtual float ListRowHeight(float height) const;
  /*!< The height of a list's row whose content needs
       \a height (18.17): BStringItem, BListItem's
       Update() and BColumnListView's rows take it, and
       BStringItem centers its text in the extra space.
       By default \a height, as in Haiku. */
  virtual float ListRowTextInset(const text::TextSystem& text,
                                 ListKind kind) const;
  /*!< How far BStringItem's text begins from the left
       of its row in a list of \a kind (18.17). By
       default DefaultLabelSpacing(), as in Haiku. */
  virtual float ColumnTitleHeight(float height) const;
  /*!< The height of a column list's titles, whose
       text needs \a height with Haiku's space around
       it (18.17). By default \a height. */
  virtual void DrawColumnTitleBackground(DrawContext& context, gfx::Rect rect,
                                         const gfx::Color& base,
                                         ControlStateFlags flags) const;
  /*!< The background of a column list's titles on
       \a base (its HeaderBackground): first of all of
       them in \a rect, then of a pressed title's in its
       own with ControlState::Clicked (18.17). By default
       DrawButtonBackground(), as in Haiku. */
  virtual void DrawColumnTitleSeparator(DrawContext& context, gfx::Rect rect,
                                        const gfx::Color& line,
                                        const gfx::Color& light,
                                        BOrientation orientation) const;
  /*!< A line of a column list's titles, in the list's
       colors \a line (SeparatorLine) and \a light
       (SeparatorBorder), 18.17: BOrientation::Vertical
       after the title in \a rect, Horizontal below all
       titles in \a rect, drawn last. By default Haiku's:
       after a title a \a line and a \a light pixel wide
       line down to the last pixel row, below all titles a
       pixel high \a line. */
  virtual gfx::Rect SortIndicatorFrame(gfx::Rect title) const;
  /*!< Where in the column title \a rect the indicator
       of a sort column goes; the title's text ends left
       of it. Empty where the title has no room for it.
       By default 7 pixels square, 4 from the right,
       centered vertically, in titles wider than 15
       pixels, as in Haiku (18.17). */
  virtual void DrawSortIndicator(DrawContext& context, gfx::Rect rect,
                                 const gfx::Color& base, bool ascending,
                                 bool primary) const;
  /*!< The indicator of a sort column in \a rect, on
       \a base: \a ascending or not, \a primary for the
       column sorted by first (18.17). By default Haiku's
       arrow up or down (DrawArrowShape()), darkened by
       kDarken4Tint for the primary column, else by
       kDarken2Tint. */
  virtual bool BoldSortedColumnTitle() const;
  /*!< Whether the title of the column sorted by first
       is drawn in the bold face of the titles' font
       (18.17). False by default. */
  virtual Insets MenuItemMargins(const text::TextSystem& text) const;
  /*!< The margins around the label of an item in a
       menu (BMenu::SetItemMargins(), 18.16); the left
       one holds the item's mark. Haiku's by default:
       DefaultLabelSpacing() times 2.3 left, a third of
       it on top, ten thirds right, rounded up. */
  virtual void DrawMenuItemMark(DrawContext& context, const gfx::Rect& margin,
                                const gfx::Color& color,
                                ControlStateFlags flags) const;
  /*!< The mark of a marked menu item in \a margin, the
       item's left margin over its height, in \a color
       (the label's, tinted); \a flags has Disabled for
       a disabled item, Activated for a selected one
       (18.16). Haiku's check mark by default: a
       polyline of 2 in a square of the margin's middle
       part. */
  virtual bool ColumnRowDividers() const;
  /*!< Whether a column list draws a line below each
       row (BColumnListViewColor::RowDivider, 18.17).
       True by default, as Haiku. */
  virtual std::optional<gfx::Color> TextSelectionBackground(
      const Palette& palette, ControlStateFlags flags) const;
  /*!< The color a text view fills its selection with,
       the text keeping its colors, in \a palette;
       \a flags has Focused while the view has the
       focus in the active window. std::nullopt by
       default: Haiku's inversion of the background
       and the text (18.18). */
  virtual bool HighlightsMenuFieldLabel() const;
  /*!< Whether a menu field fills its label with
       MenuSelectedBackground while its menu is open,
       as BeOS R5 and Haiku do (18.18). True by
       default. */

  // Added in interface version 19 (L8)

  virtual std::optional<gfx::Color> ListBackground(const Palette& palette,
                                                   ListKind kind) const;
  /*!< The color a list of \a kind fills its whole
       area with before its rows, and on which the
       look draws them (18.17); std::nullopt by
       default: the list's view color, as in
       Haiku. */
  virtual gfx::Color ListItemTextColor(const Palette& palette,
                                       ControlStateFlags flags,
                                       ListKind kind) const;
  /*!< The text color of a row of a list of \a kind
       in the state \a flags, as ListRowTextColor()
       (18.17): the lists call this one, so that a
       look may color the text of each kind
       differently. By default
       ListRowTextColor(). */
  virtual void DrawListLatch(DrawContext& context, gfx::Rect rect,
                             const gfx::Color& base, bool expanded,
                             ControlStateFlags flags, ListKind kind) const;
  /*!< The latch of a row with children of a list of
       \a kind, as DrawDisclosure() (18.17): the
       outline lists call this one. By default
       DrawDisclosure(). */

  // Added in interface version 20 (L8)

  virtual OutlineRowLayout OutlineRow(const text::TextSystem& text,
                                      gfx::Rect row, std::int32_t level,
                                      ListKind kind) const;
  /*!< Where an outline list of \a kind
       (ListKind::Outline, SidebarOutline) places the
       latch and the item of a \a row at \a level
       (18.17), with or without children. By default
       Haiku's: the latch square, as wide as the
       plain font's size and one more, \a level times
       DefaultItemSpacing() in, in the row's middle;
       the item from its right edge (inclusive). */

  // Added in interface version 21 (L8)

  virtual gfx::Size ColorWellSize(const text::TextSystem& text,
                                  ColorWellStyle style) const;
  /*!< The size of a color well (BColorWell, 18.19) in
       \a style. By default a button's height
       (the plain font's line and 6), twice as wide; the
       expanded style a square button more. */
  virtual void DrawColorWell(DrawContext& context, gfx::Rect rect,
                             const gfx::Color& base, const gfx::Color& color,
                             ColorWellStyle style,
                             ControlStateFlags flags) const;
  /*!< A color well showing \a color in \a rect on
       \a base (18.19): ControlState::Activated while
       its picker is open, Clicked while pressed,
       Focused, Disabled. By default as Haiku's
       buttons: Default a button with the color inside
       its frame, Minimal the color with a line around
       it, Expanded the color in a button and a button
       with an arrow down beside it; pressed or
       activated the buttons are pressed. */

  // Added in interface version 22 (L8)

  virtual std::optional<gfx::Color> MaterialTint(Material material,
                                                 const Palette& palette) const;
  /*!< Whether the look wants \a material behind what it
       draws on it (18.20), and the color it draws over
       it then: where the platform has materials, a menu
       gets one, and DrawContext::materials while it and
       its shadow are drawn. std::nullopt (none) by
       default. */

  // Added in interface version 23 (L8)

  virtual Insets MarkFocusInsets(const text::TextSystem& text) const;
  /*!< The room a check box or radio button keeps
       around its box for the focus ring (18.14): the
       box lies that far in from the control's left and
       at least that far from its top, and the control
       grows to match. None by default (Haiku's box at
       the left edge, 2 from the top). */
};

constexpr Insets Insets::operator+(const Insets& other) const {
  return {left + other.left, top + other.top, right + other.right,
          bottom + other.bottom};
}

}  // namespace ngui
