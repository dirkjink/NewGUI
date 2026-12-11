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

namespace ngui::text {
class Font;
}  // namespace ngui::text

namespace ngui::widgets {
class Control;
}  // namespace ngui::widgets

namespace ngui::look {

class WindowDecorator;

// The vocabulary shared by all looks (specification 18.3, L5): the meaning
// of Haiku's BControlLook constants, with names of their own.

/*! The state of a control, as a look sees it (Haiku's B_FOCUSED …). */
enum class ControlState : std::uint32_t {
  focused = 1u << 0,             /*!< Has the keyboard focus. */
  clicked = 1u << 1,             /*!< Pressed, before the mouse is released. */
  activated = 1u << 2,           /*!< On (checked, selected). */
  hover = 1u << 3,               /*!< Under the mouse. */
  disabled = 1u << 4,            /*!< Not enabled. */
  default_button = 1u << 5,      /*!< The default button of its window. */
  ignore_outline = 1u << 6,      /*!< Draw without the outer outline. */
  partially_activated = 1u << 7, /*!< The third state of a tri-state control. */
  flat = 1u << 8,        /*!< Flat appearance (e.g. a toolbar button). */
  invalid = 1u << 9,     /*!< Invalid value; drawn with the failure color. */
  is_control = 1u << 10, /*!< Use the control colors. */
  label_halo = 1u << 11, /*!< NewGUI: a label that must stay readable on a
                             busy background (wallpaper, image), the base color
                             the background's: drawn in black or white against
                             it with a halo (a soft glow, or an outline and a
                             shadow on dark backgrounds), unless
                             ignore_outline. Haiku did this for labels in its
                             desktop window. The controls never set it. */
  selected_below = 1u << 12, /*!< NewGUI: a selected list row whose next row is
                                   selected as well (draw_list_row(), 18.17), so
                                 that the look can join them. */
  blend_frame = 1u << 16     /*!< Blend the frame with the background. */
};
NGUI_FLAG_ENUM(ControlState)

/*! The sides of a rectangle (Haiku's B_LEFT_BORDER …). */
enum class Border : std::uint8_t {
  left = 1u << 0,  /*!< Left side. */
  right = 1u << 1, /*!< Right side. */
  top = 1u << 2,   /*!< Top side. */
  bottom = 1u << 3 /*!< Bottom side. */
};
NGUI_FLAG_ENUM(Border)

/*! A set of ControlState flags. */
using ControlStateFlags = Flags<ControlState>;

/*! A set of Border sides. */
using BorderFlags = Flags<Border>;

/*! All four sides (Haiku's B_ALL_BORDERS). */
inline constexpr BorderFlags all_borders =
    Border::left | Border::right | Border::top | Border::bottom;

/*! The frames a look draws (Haiku's frame_type). */
enum class FrameType : std::uint8_t {
  button,      /*!< B_BUTTON_FRAME */
  group,       /*!< B_GROUP_FRAME */
  menu_field,  /*!< B_MENU_FIELD_FRAME */
  scroll_view, /*!< B_SCROLL_VIEW_FRAME */
  text_control /*!< B_TEXT_CONTROL_FRAME */
};

/*! The backgrounds a look draws (Haiku's background_type). */
enum class BackgroundType : std::uint8_t {
  button,                /*!< B_BUTTON_BACKGROUND */
  button_with_pop_up,    /*!< B_BUTTON_WITH_POP_UP_BACKGROUND */
  menu,                  /*!< B_MENU_BACKGROUND */
  menu_bar,              /*!< B_MENU_BAR_BACKGROUND */
  menu_field,            /*!< B_MENU_FIELD_BACKGROUND */
  menu_item,             /*!< B_MENU_ITEM_BACKGROUND */
  horizontal_scroll_bar, /*!< B_HORIZONTAL_SCROLL_BAR_BACKGROUND */
  vertical_scroll_bar    /*!< B_VERTICAL_SCROLL_BAR_BACKGROUND */
};

/*! The direction of an arrow (Haiku's B_LEFT_ARROW …). */
enum class ArrowDirection : std::uint8_t {
  left,       /*!< B_LEFT_ARROW */
  right,      /*!< B_RIGHT_ARROW */
  up,         /*!< B_UP_ARROW */
  down,       /*!< B_DOWN_ARROW */
  left_up,    /*!< B_LEFT_UP_ARROW */
  right_up,   /*!< B_RIGHT_UP_ARROW */
  right_down, /*!< B_RIGHT_DOWN_ARROW */
  left_down   /*!< B_LEFT_DOWN_ARROW */
};

/*! The grip on a scroll bar thumb (Haiku's B_KNOB_*). */
enum class KnobStyle : std::uint8_t {
  none, /*!< B_KNOB_NONE */
  dots, /*!< B_KNOB_DOTS */
  lines /*!< B_KNOB_LINES */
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
  c1,      /*!< Core profile without gradients. */
  c2,      /*!< Full core profile, linear gradients included. */
  extended /*!< Needs extended capabilities, see LookInfo::extended_caps. */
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

/*! The controls whose height a look may set (ControlLook::control_height(),
    specification 18.13). */
enum class ControlKind : std::uint8_t {
  button,       /*!< Button. */
  menu_field,   /*!< MenuField: its menu bar with the frame around it. */
  text_control, /*!< TextField: its text view with the frame around it. */
  tab_bar,      /*!< BTabView: its tabs. */
  check_box,    /*!< CheckBox: the side of its box (interface version 8). */
  radio_button  /*!< RadioButton: the side of its knob (interface version 8). */
};

/*! The kinds of lists whose rows a look may draw (ControlLook::draw_list_row(),
    specification 18.17; interface version 13). */
enum class ListKind : std::uint8_t {
  list,         /*!< ListView: a list of items. */
  outline,      /*!< OutlineListView: items with levels and latches. */
  columns,      /*!< ColumnListView: rows of fields in columns, with titles. */
  sidebar_list, /*!< A ListView marked as a sidebar (ListView::set_sidebar(),
                    interface version 19). */
  sidebar_outline /*!< A OutlineListView marked as a sidebar (interface
                      version 19). */
};

/*! How a color well (ColorWell) shows its color (specification 18.19); the
    look draws each. */
enum class ColorWellStyle : std::uint8_t {
  standard, /*!< The color in a frame. */
  minimal,  /*!< Only the color. */
  expanded  /*!< The color and a button beside it. */
};

/*! Where an outline list places a row's latch and the item's own drawing
    (ControlLook::outline_row(), specification 18.17). */
struct OutlineRowLayout {
  gfx::Rect latch; /*!< The latch's rectangle, where it is
                        drawn and a click expands or
                        collapses the item. */
  float content_left = 0;
  /*!< Where the item's frame begins, as
       ListItem::draw_item() gets it. */
};

/*! How a tab view places its tabs (ControlLook::tab_bar(), specification
    18.12). The default is Haiku's. */
struct TabBarLayout {
  bool centered = false;
  /*!< The tabs in the middle of their side; Haiku puts
       them at its start, after the window spacing. */
  bool over_content = false;
  /*!< The border of the content runs through the middle
       of the tabs, which are drawn over it; in Haiku it
       begins after them. */

  constexpr bool operator==(const TabBarLayout& other) const = default;
  /*!< The same layout. */
};

/*! Who a look is and what it needs (specification 18.3). */
struct NGUI_EXPORT LookInfo {
  std::string_view id;           /*!< Stable key: "be", "haiku", "flat". */
  std::string_view display_name; /*!< Name for the settings. */
  std::uint32_t version;         /*!< Version of the look. */
  ConformanceLevel required;     /*!< Needed level; `requires` in the
                                      specification, a C++20 keyword. */
  gfx::extension::Caps
      extended_caps;    /*!< With extended: the capabilities needed. */
  LookFonts fonts = {}; /*!< The fonts of its roles; empty: those of
                             the text system (Noto Sans). */
};

/*! Everything a look draws with (specification 18.3, L1): the Canvas, the
    capabilities of the active backend, the palette and the text system. */
struct DrawContext {
  gfx::Canvas& canvas;              /*!< Core profile (specification 6). */
  const gfx::extension::Caps& caps; /*!< Capabilities of the active backend. */
  const Palette& palette;           /*!< System colors. */
  const text::TextSystem& text;     /*!< Metrics and shaping. */
  float scale; /*!< Only informative, e.g. for icon sizes. */
  const text::Font* font = nullptr;
  /*!< The font of the view being drawn
       (BView::SetFont()); nullptr for the plain one. The
       looks draw labels in it. */
  bool materials = false;
  /*!< NewGUI (18.20): the window system draws the
       look's materials (ControlLook::material_tint())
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
    - Rectangles are half-open (specification 4.1). The draw_…_frame() methods
      shrink the rectangle by the border they drew, so that the following
      draw_…_background() draws into the rest (L6).
    - No update rectangle: a View records its whole DisplayList.
    - No global font or palette: the methods that measure or derive colors
      get the TextSystem or the Palette as a parameter.
    - Icons are ImageHandles, labels UTF-8 strings drawn with the
      TextSystem.
    - Flags(const Control&) came with the controls (module W2), as a
      method with a default implementation (L8, interface version 2).
    - The window frame: a look may supply one with
      create_window_decorator() (18.9, interface version 3); Haiku's
      decorators are not part of BControlLook.
    - The system colors: a look may supply its own palettes with colors()
      (18.10, interface version 4), as it names its fonts (LookInfo::fonts).
    - The surface of groups: a look may fill boxes and tab views with
      group_background() (18.11, interface version 5); Haiku's draw only
      their frame.
    - The tab bar: a look may center the tabs and run the content's border
      through them with tab_bar() (18.12, interface version 6).
    - Sizes and parts: a look may set the height of some controls
      (control_height()), the margin of a text control
      (text_control_insets()), leave out the arrows of scroll bars
      (has_scroll_bar_arrows()) and draw the frame of a tab view's pages
      unlike a box (draw_tab_content_frame()); 18.13, interface version 7.
    - Switch, stepper and sizes: a look draws Switch (draw_switch()), may
      make a spinner's buttons a stepper (has_stepper(),
      draw_stepper_button()) and set the size of switches (switch_size()),
      check boxes, radio buttons (control_height()) and slider thumbs
      (slider_thumb_size());
      18.14, interface version 8.
    - Overlay scroll bars: a look may have scroll bars over the content,
      shown while it scrolls (scroll_bars_overlay(), draw_overlay_scroll_bar());
      18.15, interface version 9.
    - Rounded menus: a look may round an open menu's corners
      (menu_corner_radius()); its window frame may cut the content to round
      corners (WindowDecorator::content_shape()); 18.16, interface version 10.
    - Menu shadows: a look may draw a shadow around an open menu
      (menu_shadow_insets(), draw_menu_shadow()); 18.16, interface version 11.
    - List rows: a look may draw the selected rows of lists itself, across
      the whole row and depending on the list's focus (list_rows_by_look(),
      draw_list_row_background(), list_row_text_color()), and the latches of
      outline lists (draw_disclosure()); 18.17, interface version 12; by the
      kind of list (draw_list_row()), interface version 13.
    - List metrics and column titles: a look may raise the rows' height and
      move their text (list_row_height(), list_row_text_inset()), and draw the
      titles of a column list (column_title_height(),
      draw_column_title_background(), draw_column_title_separator(),
      sort_indicator_frame(), draw_sort_indicator(),
      bold_sorted_column_title()); 18.17, interface version 14.
    - Menu items: a look may set the margins of a menu's items
      (menu_item_margins()) and draw the mark of a marked item
      (draw_menu_item_mark()); 18.16, interface version 15.
    - Resizing at the edges: a look's window frame may name where the
      primary button resizes the window (WindowDecorator::resize_areas());
      18.9, interface version 16.
    - Row dividers: a look may leave out the lines between the rows of a
      column list (column_row_dividers()); 18.17, interface version 17.
    - Text selection and menu field labels: a look may fill a text view's
      selection with a color of its own (text_selection_background()) and
      leave a menu field's label unhighlighted while its menu is open
      (highlights_menu_field_label()); 18.18, interface version 18.
    - Sidebars: a list marked as a sidebar (ListView::set_sidebar()) is of
      the kinds ListKind::sidebar_list and sidebar_outline; a look may give it
      a background (list_background()), and its rows' text and latches may
      differ by the kind of list (list_item_text_color(), draw_list_latch());
      18.17, interface version 19.
    - Outline rows: a look may place the latch and the item of an outline
      list's row, by its level (outline_row()); 18.17, interface version 20.
    - Color wells: a look draws ColorWell (draw_color_well()) at its size
      (color_well_size()); 18.19, interface version 21.
    - Materials: a look may have the window system draw a material behind a
      menu, which it tints (material_tint()); 18.20, interface version 22.
    - Focus room and joined rows: a look may keep room around the box of a
      check box or radio button for its focus ring (mark_focus_insets(),
      18.14), and learns which selected list rows the next one continues
      (ControlState::selected_below, 18.17); interface version 23.

    Methods added later go to the end of the class with a default
    implementation, and interface_version grows (L8, 18.6).
*/
class NGUI_EXPORT ControlLook {
 public:
  /*! Version of this interface, checked by look plugins (L12). */
  static constexpr std::uint32_t interface_version = 23;

  virtual ~ControlLook() = default;

  virtual LookInfo info() const = 0;
  /*!< Who this look is. */

  // Metrics: they affect the layout.

  virtual BAlignment default_label_alignment() const = 0;
  /*!< Where labels go by default. */
  virtual float default_label_spacing(const text::TextSystem& text) const = 0;
  /*!< Space between a label and its control. */
  virtual float default_item_spacing(const text::TextSystem& text) const = 0;
  /*!< Space between items, e.g. in a layout. */

  // Drawing: it affects only the DisplayList.

  virtual void draw_button_frame(DrawContext& context, gfx::Rect& rect,
                                 const gfx::Color& base,
                                 const gfx::Color& background,
                                 ControlStateFlags flags = {},
                                 BorderFlags borders = all_borders) const = 0;
  /*!< The frame of a button, with the look's radius. */
  virtual void draw_button_frame(DrawContext& context, gfx::Rect& rect,
                                 float radius, const gfx::Color& base,
                                 const gfx::Color& background,
                                 ControlStateFlags flags = {},
                                 BorderFlags borders = all_borders) const = 0;
  /*!< The frame of a button with corner \a radius. */
  virtual void draw_button_frame(DrawContext& context, gfx::Rect& rect,
                                 float left_top_radius, float right_top_radius,
                                 float left_bottom_radius,
                                 float right_bottom_radius,
                                 const gfx::Color& base,
                                 const gfx::Color& background,
                                 ControlStateFlags flags = {},
                                 BorderFlags borders = all_borders) const = 0;
  /*!< The frame of a button with a radius per corner. */

  virtual void draw_button_background(
      DrawContext& context, gfx::Rect& rect, const gfx::Color& base,
      ControlStateFlags flags = {}, BorderFlags borders = all_borders,
      BOrientation orientation = BOrientation::Horizontal) const = 0;
  /*!< The background of a button. */
  virtual void draw_button_background(
      DrawContext& context, gfx::Rect& rect, float radius,
      const gfx::Color& base, ControlStateFlags flags = {},
      BorderFlags borders = all_borders,
      BOrientation orientation = BOrientation::Horizontal) const = 0;
  /*!< The background of a button with corner \a radius. */
  virtual void draw_button_background(
      DrawContext& context, gfx::Rect& rect, float left_top_radius,
      float right_top_radius, float left_bottom_radius,
      float right_bottom_radius, const gfx::Color& base,
      ControlStateFlags flags = {}, BorderFlags borders = all_borders,
      BOrientation orientation = BOrientation::Horizontal) const = 0;
  /*!< The background of a button with a radius per corner. */

  virtual void draw_menu_bar_background(
      DrawContext& context, gfx::Rect& rect, const gfx::Color& base,
      ControlStateFlags flags = {},
      BorderFlags borders = all_borders) const = 0;
  /*!< The background of a menu bar. */

  virtual void draw_menu_field_frame(
      DrawContext& context, gfx::Rect& rect, const gfx::Color& base,
      const gfx::Color& background, ControlStateFlags flags = {},
      BorderFlags borders = all_borders) const = 0;
  /*!< The frame of a menu field. */
  virtual void draw_menu_field_frame(
      DrawContext& context, gfx::Rect& rect, float radius,
      const gfx::Color& base, const gfx::Color& background,
      ControlStateFlags flags = {},
      BorderFlags borders = all_borders) const = 0;
  /*!< The frame of a menu field with corner \a radius. */
  virtual void draw_menu_field_frame(
      DrawContext& context, gfx::Rect& rect, float left_top_radius,
      float right_top_radius, float left_bottom_radius,
      float right_bottom_radius, const gfx::Color& base,
      const gfx::Color& background, ControlStateFlags flags = {},
      BorderFlags borders = all_borders) const = 0;
  /*!< The frame of a menu field with a radius per corner. */

  virtual void draw_menu_field_background(
      DrawContext& context, gfx::Rect& rect, const gfx::Color& base,
      bool popup_indicator, ControlStateFlags flags = {}) const = 0;
  /*!< The background of a menu field, with a pop-up
       indicator if \a popup_indicator. */
  virtual void draw_menu_field_background(
      DrawContext& context, gfx::Rect& rect, float radius,
      const gfx::Color& base, bool popup_indicator,
      ControlStateFlags flags = {}) const = 0;
  /*!< As above, with corner \a radius. */
  virtual void draw_menu_field_background(
      DrawContext& context, gfx::Rect& rect, float left_top_radius,
      float right_top_radius, float left_bottom_radius,
      float right_bottom_radius, const gfx::Color& base, bool popup_indicator,
      ControlStateFlags flags = {}) const = 0;
  /*!< As above, with a radius per corner. */
  virtual void draw_menu_field_background(
      DrawContext& context, gfx::Rect& rect, const gfx::Color& base,
      ControlStateFlags flags = {},
      BorderFlags borders = all_borders) const = 0;
  /*!< The background of a menu field without indicator. */

  virtual void draw_menu_background(
      DrawContext& context, gfx::Rect& rect, const gfx::Color& base,
      ControlStateFlags flags = {},
      BorderFlags borders = all_borders) const = 0;
  /*!< The background of a menu. */

  virtual void draw_menu_item_background(
      DrawContext& context, gfx::Rect& rect, const gfx::Color& base,
      ControlStateFlags flags = {},
      BorderFlags borders = all_borders) const = 0;
  /*!< The background of a menu item. */

  virtual void draw_status_bar(DrawContext& context, gfx::Rect& rect,
                               const gfx::Color& base,
                               const gfx::Color& bar_color,
                               float progress_position) const = 0;
  /*!< A progress bar filled up to \a progress_position. */

  virtual void draw_check_box(DrawContext& context, gfx::Rect& rect,
                              const gfx::Color& base,
                              ControlStateFlags flags = {}) const = 0;
  /*!< The box of a check box. */

  virtual void draw_radio_button(DrawContext& context, gfx::Rect& rect,
                                 const gfx::Color& base,
                                 ControlStateFlags flags = {}) const = 0;
  /*!< The circle of a radio button. */

  virtual void draw_scroll_bar_background(DrawContext& context,
                                          gfx::Rect& rect1, gfx::Rect& rect2,
                                          const gfx::Color& base,
                                          ControlStateFlags flags,
                                          BOrientation orientation) const = 0;
  /*!< The background of a scroll bar on both sides of the
       thumb. */
  virtual void draw_scroll_bar_background(DrawContext& context, gfx::Rect& rect,
                                          const gfx::Color& base,
                                          ControlStateFlags flags,
                                          BOrientation orientation) const = 0;
  /*!< The background of a scroll bar in one piece. */

  virtual void draw_scroll_view_frame(
      DrawContext& context, gfx::Rect& rect,
      gfx::Rect vertical_scroll_bar_frame,
      gfx::Rect horizontal_scroll_bar_frame, const gfx::Color& base,
      BBorderStyle border_style, ControlStateFlags flags = {},
      BorderFlags borders = all_borders) const = 0;
  /*!< The frame of a scroll view around its scroll bars. */

  virtual void draw_arrow_shape(DrawContext& context, gfx::Rect& rect,
                                const gfx::Color& base,
                                ArrowDirection direction,
                                ControlStateFlags flags = {},
                                float tint = darken_max_tint) const = 0;
  /*!< An arrow pointing in \a direction. */

  virtual gfx::Color slider_bar_color(const Palette& palette,
                                      const gfx::Color& base) const = 0;
  /*!< The color of a slider bar for \a base; looks may
       derive it from \a palette, as Haiku's from
       ui_color(). */

  virtual void draw_slider_bar(DrawContext& context, gfx::Rect rect,
                               const gfx::Color& base,
                               gfx::Color left_fill_color,
                               gfx::Color right_fill_color, float slider_scale,
                               ControlStateFlags flags,
                               BOrientation orientation) const = 0;
  /*!< A slider bar filled in two colors at \a slider_scale. */
  virtual void draw_slider_bar(DrawContext& context, gfx::Rect rect,
                               const gfx::Color& base, gfx::Color fill_color,
                               ControlStateFlags flags,
                               BOrientation orientation) const = 0;
  /*!< A slider bar in one fill color. */

  virtual void draw_slider_thumb(DrawContext& context, gfx::Rect& rect,
                                 const gfx::Color& base,
                                 ControlStateFlags flags,
                                 BOrientation orientation) const = 0;
  /*!< A block thumb. */

  virtual void draw_slider_triangle(DrawContext& context, gfx::Rect& rect,
                                    const gfx::Color& base,
                                    ControlStateFlags flags,
                                    BOrientation orientation) const = 0;
  /*!< A triangle thumb. */
  virtual void draw_slider_triangle(DrawContext& context, gfx::Rect& rect,
                                    const gfx::Color& base,
                                    const gfx::Color& fill,
                                    ControlStateFlags flags,
                                    BOrientation orientation) const = 0;
  /*!< A triangle thumb filled with \a fill. */

  virtual void draw_slider_hash_marks(DrawContext& context, gfx::Rect& rect,
                                      const gfx::Color& base,
                                      std::int32_t count,
                                      BHashMarkLocation location,
                                      ControlStateFlags flags,
                                      BOrientation orientation) const = 0;
  /*!< \a count hash marks at \a location. */

  virtual void draw_active_tab(
      DrawContext& context, gfx::Rect& rect, const gfx::Color& base,
      ControlStateFlags flags = {}, BorderFlags borders = all_borders,
      Border side = Border::top, std::int32_t index = 0,
      std::int32_t selected = -1, std::int32_t first = 0,
      std::int32_t last = 0) const = 0;
  /*!< The selected tab of a tab view. */
  virtual void draw_inactive_tab(
      DrawContext& context, gfx::Rect& rect, const gfx::Color& base,
      ControlStateFlags flags = {}, BorderFlags borders = all_borders,
      Border side = Border::top, std::int32_t index = 0,
      std::int32_t selected = -1, std::int32_t first = 0,
      std::int32_t last = 0) const = 0;
  /*!< A tab that is not selected. */

  virtual void draw_splitter(DrawContext& context, gfx::Rect& rect,
                             const gfx::Color& base, BOrientation orientation,
                             ControlStateFlags flags = {},
                             BorderFlags borders = all_borders) const = 0;
  /*!< The splitter between two panes. */

  // Various borders.

  virtual void draw_border(DrawContext& context, gfx::Rect& rect,
                           const gfx::Color& base, BBorderStyle border_style,
                           ControlStateFlags flags = {},
                           BorderFlags borders = all_borders) const = 0;
  /*!< A border in \a border_style. */

  virtual void draw_raised_border(DrawContext& context, gfx::Rect& rect,
                                  const gfx::Color& base,
                                  ControlStateFlags flags = {},
                                  BorderFlags borders = all_borders) const = 0;
  /*!< A raised border. */

  virtual void draw_group_frame(DrawContext& context, gfx::Rect& rect,
                                const gfx::Color& base,
                                BorderFlags borders = all_borders) const = 0;
  /*!< The frame of a group (a box). */

  virtual void draw_text_control_border(
      DrawContext& context, gfx::Rect& rect, const gfx::Color& base,
      ControlStateFlags flags = {},
      BorderFlags borders = all_borders) const = 0;
  /*!< The border of a text control. */

  // Aligned labels.

  virtual void draw_label(DrawContext& context, std::string_view label,
                          gfx::Rect rect, const gfx::Color& base,
                          ControlStateFlags flags,
                          const gfx::Color* text_color = nullptr) const = 0;
  /*!< \a label in \a rect with the default alignment. */
  virtual void draw_label(DrawContext& context, std::string_view label,
                          gfx::Rect rect, const gfx::Color& base,
                          ControlStateFlags flags, const BAlignment& alignment,
                          const gfx::Color* text_color = nullptr) const = 0;
  /*!< \a label in \a rect with \a alignment. */
  virtual void draw_label(DrawContext& context, std::string_view label,
                          const gfx::Color& base, ControlStateFlags flags,
                          const gfx::Point& where,
                          const gfx::Color* text_color = nullptr) const = 0;
  /*!< \a label with its baseline starting at \a where. */
  void draw_label(DrawContext& context, std::string_view label,
                  gfx::ImageHandle icon, gfx::Rect rect, const gfx::Color& base,
                  ControlStateFlags flags,
                  const gfx::Color* text_color = nullptr) const;
  /*!< \a label and \a icon (0 for none) with the default
       alignment. */
  virtual void draw_label(DrawContext& context, std::string_view label,
                          gfx::ImageHandle icon, gfx::Rect rect,
                          const gfx::Color& base, ControlStateFlags flags,
                          const BAlignment& alignment,
                          const gfx::Color* text_color = nullptr) const = 0;
  /*!< \a label and \a icon with \a alignment. */

  virtual Insets frame_insets(const text::TextSystem& text,
                              FrameType frame_type,
                              ControlStateFlags flags) const = 0;
  /*!< The border a draw_…_frame() method consumes; a look
       may scale it with the plain font of \a text (Haiku's
       look does, with be_plain_font). */
  virtual Insets background_insets(const text::TextSystem& text,
                                   BackgroundType background_type,
                                   ControlStateFlags flags) const = 0;
  /*!< The border a draw_…_background() method consumes;
       may depend on the plain font of \a text. */
  Insets frame_and_background_insets(const text::TextSystem& text,
                                     FrameType frame_type,
                                     BackgroundType background_type,
                                     ControlStateFlags flags) const;
  /*!< Both together, as Haiku's GetInsets(). */

  virtual void draw_button_with_pop_up_background(
      DrawContext& context, gfx::Rect& rect, const gfx::Color& base,
      ControlStateFlags flags = {}, BorderFlags borders = all_borders,
      BOrientation orientation = BOrientation::Horizontal) const = 0;
  /*!< The background of a button with a pop-up marker. */
  virtual void draw_button_with_pop_up_background(
      DrawContext& context, gfx::Rect& rect, float radius,
      const gfx::Color& base, ControlStateFlags flags = {},
      BorderFlags borders = all_borders,
      BOrientation orientation = BOrientation::Horizontal) const = 0;
  /*!< As above, with corner \a radius. */
  virtual void draw_button_with_pop_up_background(
      DrawContext& context, gfx::Rect& rect, float left_top_radius,
      float right_top_radius, float left_bottom_radius,
      float right_bottom_radius, const gfx::Color& base,
      ControlStateFlags flags = {}, BorderFlags borders = all_borders,
      BOrientation orientation = BOrientation::Horizontal) const = 0;
  /*!< As above, with a radius per corner. */

  virtual void draw_tab_frame(DrawContext& context, gfx::Rect& rect,
                              const gfx::Color& base,
                              ControlStateFlags flags = {},
                              BorderFlags borders = all_borders,
                              BBorderStyle border_style = BBorderStyle::Fancy,
                              Border side = Border::top) const = 0;
  /*!< The frame around the tabs of a tab view. */

  virtual void draw_scroll_bar_button(
      DrawContext& context, gfx::Rect rect, const gfx::Color& base,
      const gfx::Color& text, ControlStateFlags flags, ArrowDirection direction,
      BOrientation orientation, bool down = false) const = 0;
  /*!< An arrow button of a scroll bar. */
  virtual void draw_scroll_bar_thumb(
      DrawContext& context, gfx::Rect& rect, const gfx::Color& base,
      ControlStateFlags flags, BOrientation orientation,
      KnobStyle knob_style = KnobStyle::none) const = 0;
  /*!< The thumb of a scroll bar. */
  virtual void draw_scroll_bar_border(DrawContext& context, gfx::Rect rect,
                                      const gfx::Color& base,
                                      ControlStateFlags flags,
                                      BOrientation orientation) const = 0;
  /*!< The border of a scroll bar. */
  virtual float scroll_bar_width(const text::TextSystem& text,
                                 BOrientation orientation) const = 0;
  /*!< Width of a vertical or height of a horizontal scroll
       bar; it grows with the font, as Haiku's. */

  // Added in interface version 2 (L8)

  virtual ControlStateFlags flags(const widgets::Control& control) const;
  /*!< The state flags \a control is drawn with: is_control;
       Disabled; Focused if it has the focus of an active
       window; Activated or partially_activated by its
       value; blend_frame if its parent draws on its
       children. As Haiku's BeControlLook::Flags(). */

  // Added in interface version 3 (L8)

  virtual std::unique_ptr<WindowDecorator> create_window_decorator(
      const text::TextSystem& text) const;
  /*!< A new frame for a window in this look, which
       measures with \a text (18.9); nullptr for a look
       without one, which leaves the window system's frame
       (the default). The frame must not outlive this look
       (BWindow keeps it while it has the frame). */

  // Added in interface version 4 (L8)

  virtual std::optional<Palette> colors(
      bool dark, const std::optional<gfx::Color>& accent) const;
  /*!< The system colors of this look (18.10): light or
       \a dark, with the system's \a accent color if it
       has one. While it is the application's current
       look, they are the application's palette
       (Palette::current()). std::nullopt by default:
       Haiku's colors (Palette::get_default() or dark(),
       Palette::with_accent()). */

  // Added in interface version 5 (L8)

  virtual std::optional<gfx::Color> group_background(
      const Palette& palette) const;
  /*!< The surface of a group (18.11): the color a box
       (GroupBox) and the content of a tab view (BTabView)
       fill their inside with, given the window's
       \a palette. The views in the group get it as their
       panel background, and a box with a label puts the
       label above it. std::nullopt by default: a group is
       only its frame, as in Haiku. */

  // Added in interface version 6 (L8)

  virtual TabBarLayout tab_bar() const;
  /*!< How a tab view places its tabs (18.12). Haiku's by
       default: at the start of their side, the border of
       the content after them. */

  // Added in interface version 7 (L8)

  virtual std::optional<float> control_height(
      ControlKind kind, const text::TextSystem& text) const;
  /*!< The height of a control of \a kind, a pixel count
       (18.13). std::nullopt by default: the control
       computes it from the font, as in Haiku. */
  virtual Insets text_control_insets(const text::TextSystem& text) const;
  /*!< How far a text control's text view lies inside
       the border it draws (18.13). 2 on every side by
       default, Haiku's. */
  virtual bool has_scroll_bar_arrows() const;
  /*!< Whether scroll bars have arrow buttons (18.13);
       without, the thumb moves along the whole bar. True
       by default, as in Haiku. */
  virtual void draw_tab_content_frame(DrawContext& context, gfx::Rect& rect,
                                      const gfx::Color& base,
                                      BorderFlags borders = all_borders) const;
  /*!< The frame around the pages of a tab view (18.13).
       draw_group_frame() by default, as in Haiku. */

  // Added in interface version 8 (L8)

  virtual std::optional<gfx::Size> slider_thumb_size(
      const text::TextSystem& text, BOrientation orientation) const;
  /*!< The size of a slider's block thumb, pixel counts
       (18.14). std::nullopt by default: Haiku's, 18 along
       the bar and 8 more than the bar across it. */
  virtual gfx::Size switch_size(const text::TextSystem& text) const;
  /*!< The size of a switch without its label, pixel
       counts (18.14). By default as high as the plain
       font's line and twice as wide. */
  virtual void draw_switch(DrawContext& context, gfx::Rect& rect,
                           const gfx::Color& base,
                           ControlStateFlags flags) const;
  /*!< A switch (Switch, 18.14), on with
       ControlState::activated. By default a slider's bar
       (draw_slider_bar(), filled when on) with its thumb
       (draw_slider_thumb()) at the end. */
  virtual bool has_stepper() const;
  /*!< Whether a spinner's two buttons are one stepper, up
       above down, instead of side by side (18.14). False
       by default, as in Haiku. */
  virtual void draw_stepper_button(DrawContext& context, gfx::Rect& rect,
                                   const gfx::Color& base,
                                   ControlStateFlags flags,
                                   ArrowDirection direction) const;
  /*!< One half of a stepper, \a direction Up or Down
       (18.14). By default a button's background
       (draw_button_background()) with an arrow
       (draw_arrow_shape()). */

  // Added in interface version 9 (L8)

  virtual bool scroll_bars_overlay() const;
  /*!< Whether scroll bars lie over the content they
       scroll, shown only while it scrolls or the mouse is
       on them (18.15), unless the application chose a
       style (ScrollBarInfo::style). False by default:
       beside it, always shown, as in Haiku. */
  virtual void draw_overlay_scroll_bar(DrawContext& context, gfx::Rect bar,
                                       gfx::Rect thumb, const gfx::Color& base,
                                       ControlStateFlags flags,
                                       BOrientation orientation,
                                       float opacity) const;
  /*!< A scroll bar over its content while it is shown
       (18.15): its \a bar, its \a thumb, at \a opacity
       (1 shown, less while it fades out); with
       ControlState::hover while the mouse is on it. By
       default the thumb (draw_scroll_bar_thumb()). */

  // Added in interface version 10 (L8)

  virtual float menu_corner_radius() const;
  /*!< The radius of an open menu's corners (18.16): its
       window is transparent there and the menu cut to
       them, where the platform has transparent windows.
       0 by default: square, as in Haiku. */

  // Added in interface version 11 (L8)

  virtual Insets menu_shadow_insets() const;
  /*!< How far an open menu's shadow reaches beyond the
       menu on each side (18.16): its window is that much
       larger, transparent, and takes the mouse only on
       the menu, where the platform has transparent
       windows. None by default: no shadow, as in
       Haiku. */
  virtual void draw_menu_shadow(DrawContext& context, gfx::Rect menu) const;
  /*!< The shadow around an open menu at \a menu, within
       menu_shadow_insets() of it, drawn before the menu.
       With DrawContext::materials the menu is a material
       (18.20) and the shadow must stay beside it: under
       it, it would show through. Nothing by default. */

  // Added in interface version 12 (L8)

  virtual bool list_rows_by_look() const;
  /*!< Whether the lists (ListView, OutlineListView,
       ColumnListView) draw a selected row's background
       through the look (draw_list_row(), by default
       draw_list_row_background()), across the whole row,
       and StringItem no longer fills its own (18.17).
       False by default: the items and the column list
       fill their selection, as in Haiku. */
  virtual void draw_list_row_background(DrawContext& context, gfx::Rect row,
                                        const gfx::Color& base,
                                        ControlStateFlags flags) const;
  /*!< The background of a list's \a row on \a base (the
       list's color) when list_rows_by_look(): with
       ControlState::activated when it is selected,
       ControlState::focused while the list has the
       focus in the active window; for every kind of
       list, unless the look overrides draw_list_row(). By
       default the selected row filled with
       ColorRole::list_selected_background. */
  virtual gfx::Color list_row_text_color(const Palette& palette,
                                         ControlStateFlags flags) const;
  /*!< The text color of a list's row in the state
       \a flags (as for draw_list_row_background(); the
       lists dim a disabled item's themselves). By
       default list_selected_item_text when selected, else
       list_item_text, whatever the focus. */
  virtual void draw_disclosure(DrawContext& context, gfx::Rect rect,
                               const gfx::Color& base, bool expanded,
                               ControlStateFlags flags) const;
  /*!< The latch of a row with children in \a rect, of an
       outline list or a column list (18.17): \a expanded
       or not, ControlState::clicked while pressed. By
       default Haiku's arrow (draw_arrow_shape()), right or
       down, darkened by darken4_tint on a light \a base
       (lightened by lighten2_tint on a dark one), at the
       darkest (lightest) while pressed. */

  // Added in interface version 13 (L8)

  virtual void draw_list_row(DrawContext& context, gfx::Rect row,
                             const gfx::Color& base, ControlStateFlags flags,
                             ListKind kind) const;
  /*!< The background of a row of a list of \a kind,
       as draw_list_row_background() (18.17): the lists call
       this one, so that a look may draw the rows of each
       kind differently. By default
       draw_list_row_background(). */

  // Added in interface version 14 (L8)

  virtual float list_row_height(float height) const;
  /*!< The height of a list's row whose content needs
       \a height (18.17): StringItem, ListItem's
       update() and ColumnListView's rows take it, and
       StringItem centers its text in the extra space.
       By default \a height, as in Haiku. */
  virtual float list_row_text_inset(const text::TextSystem& text,
                                    ListKind kind) const;
  /*!< How far StringItem's text begins from the left
       of its row in a list of \a kind (18.17). By
       default default_label_spacing(), as in Haiku. */
  virtual float column_title_height(float height) const;
  /*!< The height of a column list's titles, whose
       text needs \a height with Haiku's space around
       it (18.17). By default \a height. */
  virtual void draw_column_title_background(DrawContext& context,
                                            gfx::Rect rect,
                                            const gfx::Color& base,
                                            ControlStateFlags flags) const;
  /*!< The background of a column list's titles on
       \a base (its header_background): first of all of
       them in \a rect, then of a pressed title's in its
       own with ControlState::clicked (18.17). By default
       draw_button_background(), as in Haiku. */
  virtual void draw_column_title_separator(DrawContext& context, gfx::Rect rect,
                                           const gfx::Color& line,
                                           const gfx::Color& light,
                                           BOrientation orientation) const;
  /*!< A line of a column list's titles, in the list's
       colors \a line (separator_line) and \a light
       (separator_border), 18.17: BOrientation::Vertical
       after the title in \a rect, Horizontal below all
       titles in \a rect, drawn last. By default Haiku's:
       after a title a \a line and a \a light pixel wide
       line down to the last pixel row, below all titles a
       pixel high \a line. */
  virtual gfx::Rect sort_indicator_frame(gfx::Rect title) const;
  /*!< Where in the column title \a rect the indicator
       of a sort column goes; the title's text ends left
       of it. Empty where the title has no room for it.
       By default 7 pixels square, 4 from the right,
       centered vertically, in titles wider than 15
       pixels, as in Haiku (18.17). */
  virtual void draw_sort_indicator(DrawContext& context, gfx::Rect rect,
                                   const gfx::Color& base, bool ascending,
                                   bool primary) const;
  /*!< The indicator of a sort column in \a rect, on
       \a base: \a ascending or not, \a primary for the
       column sorted by first (18.17). By default Haiku's
       arrow up or down (draw_arrow_shape()), darkened by
       darken4_tint for the primary column, else by
       darken2_tint. */
  virtual bool bold_sorted_column_title() const;
  /*!< Whether the title of the column sorted by first
       is drawn in the bold face of the titles' font
       (18.17). False by default. */
  virtual Insets menu_item_margins(const text::TextSystem& text) const;
  /*!< The margins around the label of an item in a
       menu (Menu::set_item_margins(), 18.16); the left
       one holds the item's mark. Haiku's by default:
       default_label_spacing() times 2.3 left, a third of
       it on top, ten thirds right, rounded up. */
  virtual void draw_menu_item_mark(DrawContext& context,
                                   const gfx::Rect& margin,
                                   const gfx::Color& color,
                                   ControlStateFlags flags) const;
  /*!< The mark of a marked menu item in \a margin, the
       item's left margin over its height, in \a color
       (the label's, tinted); \a flags has Disabled for
       a disabled item, Activated for a selected one
       (18.16). Haiku's check mark by default: a
       polyline of 2 in a square of the margin's middle
       part. */
  virtual bool column_row_dividers() const;
  /*!< Whether a column list draws a line below each
       row (ColumnListViewColor::row_divider, 18.17).
       True by default, as Haiku. */
  virtual std::optional<gfx::Color> text_selection_background(
      const Palette& palette, ControlStateFlags flags) const;
  /*!< The color a text view fills its selection with,
       the text keeping its colors, in \a palette;
       \a flags has Focused while the view has the
       focus in the active window. std::nullopt by
       default: Haiku's inversion of the background
       and the text (18.18). */
  virtual bool highlights_menu_field_label() const;
  /*!< Whether a menu field fills its label with
       menu_selected_background while its menu is open,
       as BeOS R5 and Haiku do (18.18). True by
       default. */

  // Added in interface version 19 (L8)

  virtual std::optional<gfx::Color> list_background(const Palette& palette,
                                                    ListKind kind) const;
  /*!< The color a list of \a kind fills its whole
       area with before its rows, and on which the
       look draws them (18.17); std::nullopt by
       default: the list's view color, as in
       Haiku. */
  virtual gfx::Color list_item_text_color(const Palette& palette,
                                          ControlStateFlags flags,
                                          ListKind kind) const;
  /*!< The text color of a row of a list of \a kind
       in the state \a flags, as list_row_text_color()
       (18.17): the lists call this one, so that a
       look may color the text of each kind
       differently. By default
       list_row_text_color(). */
  virtual void draw_list_latch(DrawContext& context, gfx::Rect rect,
                               const gfx::Color& base, bool expanded,
                               ControlStateFlags flags, ListKind kind) const;
  /*!< The latch of a row with children of a list of
       \a kind, as draw_disclosure() (18.17): the
       outline lists call this one. By default
       draw_disclosure(). */

  // Added in interface version 20 (L8)

  virtual OutlineRowLayout outline_row(const text::TextSystem& text,
                                       gfx::Rect row, std::int32_t level,
                                       ListKind kind) const;
  /*!< Where an outline list of \a kind
       (ListKind::outline, sidebar_outline) places the
       latch and the item of a \a row at \a level
       (18.17), with or without children. By default
       Haiku's: the latch square, as wide as the
       plain font's size and one more, \a level times
       default_item_spacing() in, in the row's middle;
       the item from its right edge (inclusive). */

  // Added in interface version 21 (L8)

  virtual gfx::Size color_well_size(const text::TextSystem& text,
                                    ColorWellStyle style) const;
  /*!< The size of a color well (ColorWell, 18.19) in
       \a style. By default a button's height
       (the plain font's line and 6), twice as wide; the
       expanded style a square button more. */
  virtual void draw_color_well(DrawContext& context, gfx::Rect rect,
                               const gfx::Color& base, const gfx::Color& color,
                               ColorWellStyle style,
                               ControlStateFlags flags) const;
  /*!< A color well showing \a color in \a rect on
       \a base (18.19): ControlState::activated while
       its picker is open, Clicked while pressed,
       Focused, Disabled. By default as Haiku's
       buttons: Default a button with the color inside
       its frame, Minimal the color with a line around
       it, Expanded the color in a button and a button
       with an arrow down beside it; pressed or
       activated the buttons are pressed. */

  // Added in interface version 22 (L8)

  virtual std::optional<gfx::Color> material_tint(Material material,
                                                  const Palette& palette) const;
  /*!< Whether the look wants \a material behind what it
       draws on it (18.20), and the color it draws over
       it then: where the platform has materials, a menu
       gets one, and DrawContext::materials while it and
       its shadow are drawn. std::nullopt (none) by
       default. */

  // Added in interface version 23 (L8)

  virtual Insets mark_focus_insets(const text::TextSystem& text) const;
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

}  // namespace ngui::look
