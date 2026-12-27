// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

/// \file
/// \brief ControlLook: how a look draws controls, and the states it draws them
/// in.

#include <libngui/export.hpp>
#include <libngui/flags.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/glyph_run.hpp>
#include <libngui/gfx/insets.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/rrect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/material.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/text/text_system.hpp>

#include <cstdint>
#include <memory>
#include <optional>
#include <string_view>

namespace ngui::text {
class Font;
}  // namespace ngui::text

namespace ngui::look {

class WindowDecorator;

// The vocabulary shared by all looks (specification 18.3, L5): the meaning
// of Haiku's BControlLook constants, with names of their own.

/// The state of a control, as a look sees it (Haiku's B_FOCUSED …).
enum class ControlState : std::uint32_t {
  focused = 1U << 0,              ///< Has the keyboard focus.
  clicked = 1U << 1,              ///< Pressed, before the mouse is released.
  activated = 1U << 2,            ///< On (checked, selected).
  hover = 1U << 3,                ///< Under the mouse.
  disabled = 1U << 4,             ///< Not enabled.
  default_button = 1U << 5,       ///< The default button of its window.
  ignore_outline = 1U << 6,       ///< Draw without the outer outline.
  partially_activated = 1U << 7,  ///< The third state of a tri-state control.
  flat = 1U << 8,                 ///< Flat appearance (e.g. a toolbar button).
  invalid = 1U << 9,      ///< Invalid value; drawn with the failure color.
  is_control = 1U << 10,  ///< Use the control colors.
  /// NewGUI: a label that must stay readable on a busy background (wallpaper,
  /// image), the base color the background's: drawn in black or white against
  /// it with a halo (a soft glow, or an outline and a shadow on dark
  /// backgrounds), unless ignore_outline. Haiku did this for labels in its
  /// desktop window. The controls never set it.
  label_halo = 1U << 11,
  /// NewGUI: a selected list row whose next row is selected as well
  /// (draw_list_row(), 18.17), so that the look can join them.
  selected_below = 1U << 12,
  blend_frame = 1U << 16  ///< Blend the frame with the background.
};
LIBNGUI_FLAG_ENUM(ControlState)

/// The sides of a rectangle (Haiku's B_LEFT_BORDER …).
enum class Border : std::uint8_t {
  left = 1U << 0,   ///< Left side.
  right = 1U << 1,  ///< Right side.
  top = 1U << 2,    ///< Top side.
  bottom = 1U << 3  ///< Bottom side.
};
LIBNGUI_FLAG_ENUM(Border)

/// A set of ControlState flags.
using ControlStateFlags = Flags<ControlState>;

/// A set of Border sides.
using BorderFlags = Flags<Border>;

/// All four sides (Haiku's B_ALL_BORDERS).
inline constexpr BorderFlags all_borders =
    Border::left | Border::right | Border::top | Border::bottom;

/// The frames a look draws (Haiku's frame_type).
enum class FrameType : std::uint8_t {
  button,       ///< B_BUTTON_FRAME
  group,        ///< B_GROUP_FRAME
  menu_field,   ///< B_MENU_FIELD_FRAME
  scroll_view,  ///< B_SCROLL_VIEW_FRAME
  text_control  ///< B_TEXT_CONTROL_FRAME
};

/// The backgrounds a look draws (Haiku's background_type).
enum class BackgroundType : std::uint8_t {
  button,                 ///< B_BUTTON_BACKGROUND
  button_with_pop_up,     ///< B_BUTTON_WITH_POP_UP_BACKGROUND
  menu,                   ///< B_MENU_BACKGROUND
  menu_bar,               ///< B_MENU_BAR_BACKGROUND
  menu_field,             ///< B_MENU_FIELD_BACKGROUND
  menu_item,              ///< B_MENU_ITEM_BACKGROUND
  horizontal_scroll_bar,  ///< B_HORIZONTAL_SCROLL_BAR_BACKGROUND
  vertical_scroll_bar     ///< B_VERTICAL_SCROLL_BAR_BACKGROUND
};

/// The direction of an arrow (Haiku's B_LEFT_ARROW …).
enum class ArrowDirection : std::uint8_t {
  left,        ///< B_LEFT_ARROW
  right,       ///< B_RIGHT_ARROW
  up,          ///< B_UP_ARROW
  down,        ///< B_DOWN_ARROW
  left_up,     ///< B_LEFT_UP_ARROW
  right_up,    ///< B_RIGHT_UP_ARROW
  right_down,  ///< B_RIGHT_DOWN_ARROW
  left_down    ///< B_LEFT_DOWN_ARROW
};

/// The grip on a scroll bar thumb (Haiku's B_KNOB_*).
enum class KnobStyle : std::uint8_t {
  none,  ///< B_KNOB_NONE
  dots,  ///< B_KNOB_DOTS
  lines  ///< B_KNOB_LINES
};

/// Distances from the four sides of a rectangle, in logical pixels (in gfx,
/// since the layouts give them back too).
using gfx::Insets;

/// The conformance a look needs from the backend (specification 21.4).
enum class ConformanceLevel : std::uint8_t {
  c1,       ///< Core profile without gradients.
  c2,       ///< Full core profile, linear gradients included.
  extended  ///< Needs extended capabilities, see LookInfo::extended_caps.
};

/// A font of a look's role (NewGUI): family and style by name, as
/// FontFamilyStyle names them; an empty family leaves the role to the text
/// system. The views do not own their characters: see LookInfo for how long
/// they have to stay valid.
struct LookFont {
  std::string_view family;  ///< "Liberation Sans"; empty: the default.
  std::string_view style;   ///< "Regular", "Bold".
};

/// The fonts a look draws its text in (NewGUI, specification 24 point 9): the
/// families of be_plain_font, be_bold_font and be_fixed_font while it is the
/// current look. Only fonts the text system bundles count, so that every
/// machine shows the same; others leave the role to the text system.
struct LookFonts {
  LookFont plain;  ///< FontRole::plain.
  LookFont bold;   ///< FontRole::bold.
  LookFont fixed;  ///< FontRole::fixed.
};

/// The controls whose height a look may set (ControlLook::control_height(),
/// specification 18.13).
enum class ControlKind : std::uint8_t {
  button,        ///< Button.
  menu_field,    ///< MenuField: its menu bar with the frame around it.
  text_control,  ///< TextField: its text view with the frame around it.
  tab_bar,       ///< widgets::TabView: its tabs.
  check_box,     ///< CheckBox: the side of its box (interface version 8).
  radio_button   ///< RadioButton: the side of its knob (interface version 8).
};

/// The kinds of lists whose rows a look may draw (ControlLook::draw_list_row(),
/// specification 18.17; interface version 13).
enum class ListKind : std::uint8_t {
  list,     ///< ListView: a list of items.
  outline,  ///< OutlineListView: items with levels and latches.
  columns,  ///< ColumnListView: rows of fields in columns, with titles.
  /// A ListView marked as a sidebar (ListView::set_sidebar(), interface version
  /// 19).
  sidebar_list,
  /// An OutlineListView marked as a sidebar (interface version 19).
  sidebar_outline
};

/// How a color well (ColorWell) shows its color (specification 18.19); the look
/// draws each.
enum class ColorWellStyle : std::uint8_t {
  standard,  ///< The color in a frame.
  minimal,   ///< Only the color.
  expanded   ///< The color and a button beside it.
};

/// Where an outline list places a row's latch and the item's own drawing
/// (ControlLook::outline_row(), specification 18.17).
struct OutlineRowLayout {
  /// The latch's rectangle, where it is drawn and a click expands or collapses
  /// the item.
  gfx::Rect latch{};
  /// Where the item's frame begins, as ListItem::draw_item() gets it.
  float content_left = 0;
};

/// How a tab view places its tabs (ControlLook::tab_bar(), specification
/// 18.12). The default is Haiku's.
struct TabBarLayout {
  /// The tabs in the middle of their side; Haiku puts them at its start, after
  /// the window spacing.
  bool centered = false;
  /// The border of the content runs through the middle of the tabs, which are
  /// drawn over it; in Haiku it begins after them.
  bool over_content = false;

  /// The same layout.
  /// \param other The layout to compare with.
  /// \return true if both members are equal.
  constexpr bool operator==(const TabBarLayout& other) const = default;
};

/// Who a look is and what it needs (specification 18.3).
///
/// The string views (#id, #display_name and the names in #fonts) do not own
/// their characters. The look that returns a LookInfo from ControlLook::info()
/// keeps the characters valid and unchanged as long as the look itself lives;
/// string literals do that, and the built-in looks use them. A copy, as
/// LookRegistry::available() hands out, is valid that long as well: a
/// LookRegistry keeps the looks it made until it is destroyed, the registry of
/// the process until the process ends.
struct LIBNGUI_EXPORT LookInfo {
  /// Stable key the look is registered and selected by (LookRegistry::add(),
  /// LookRegistry::set_current()), e.g. "be".
  std::string_view id;
  std::string_view display_name;  ///< Name for the settings.
  std::uint32_t version;          ///< Version of the look.
  /// Needed level; `requires` in the specification, a C++20 keyword.
  ConformanceLevel required;
  gfx::extension::Caps
      extended_caps;  ///< With extended: the capabilities needed.
  /// The fonts of its roles; empty: those of the text system (Noto Sans).
  LookFonts fonts = {};
  /// The look is made for the desktop's own interface font: where the platform
  /// names it (platform::extension::Platform::system_fonts()) and it is
  /// installed, it takes the place of #fonts, unless the application switches
  /// it off (Application::set_system_fonts()). Off by default. Since interface
  /// version 29.
  bool system_fonts = false;
};

/// Everything a look draws with (specification 18.3, L1).
///
/// The caller, in the library the view or the window being drawn, makes a
/// context for one drawing pass and never assigns it. A method of a ControlLook
/// or a WindowDecorator that gets one may use it during that call only: it
/// draws through it and keeps neither the context nor a pointer or reference to
/// anything in it. The references are never null. What they refer to, and the
/// font #font points to, is owned by the caller and lives at least until the
/// call returns.
struct DrawContext {
  // References, not pointers: made for one call, never assigned, never null.
  // NOLINTBEGIN(cppcoreguidelines-avoid-const-or-ref-data-members)
  gfx::Canvas& canvas;               ///< Core profile (specification 6).
  const gfx::extension::Caps& caps;  ///< Capabilities of the active backend.
  const Palette& palette;            ///< System colors.
  const text::TextSystem& text;      ///< Metrics and shaping.
  // NOLINTEND(cppcoreguidelines-avoid-const-or-ref-data-members)
  float scale{};  ///< Only informative, e.g. for icon sizes.
  /// The font of the view being drawn (View::set_font()), owned by that view;
  /// nullptr for the plain one. The looks draw labels in it.
  const text::Font* font = nullptr;
  /// NewGUI (18.20): the window system draws the look's materials
  /// (ControlLook::material_tint()) behind this surface; the look draws those
  /// backgrounds in the tint instead of opaquely.
  bool materials = false;
};

/// How the standard controls look and measure (specification 18): the successor
/// of Haiku's BControlLook. Controls delegate all their drawing to the look and
/// bring only their semantics: state, label, icon.
///
/// The methods from default_label_alignment() to scroll_bar_width() are
/// BControlLook's methods under the project's names (ADR-135), in the
/// order of Haiku's header, which helps when the two are compared; nothing
/// depends on that order. Not among them are Flags(), which interface version
/// 25 removed, ComposeSpacing(), which is
/// layout::LayoutUtils::compose_spacing(), and ComposeIconSize(),
/// SetBackgroundInfo(), ShouldDraw() and one of the DrawLabel() overloads,
/// which have no counterpart. info() and everything after scroll_bar_width() is
/// NewGUI's own.
///
/// The hooks are of two kinds, wherever they stand in the class: one that
/// returns a size, an inset, a spacing, a height or an alignment is a metric
/// and affects the layout; one that draws into a DrawContext affects only the
/// DisplayList the view records.
///
/// Differences to BControlLook:
/// - Drawing goes through a DrawContext, never to a backend (L1).
/// - All methods are const; a look has no mutable state after construction
///   (L4), because several window threads draw with it at once.
/// - Rectangles are half-open (specification 4.1). The draw_…_frame() methods
///   shrink the rectangle by the border they drew, so that the following
///   draw_…_background() draws into the rest (L6).
/// - No update rectangle: a View records its whole DisplayList.
/// - No global font or palette: the methods that measure or derive colors
///   get the TextSystem or the Palette as a parameter.
/// - Icons are ImageHandles, labels UTF-8 strings drawn with the
///   TextSystem.
/// - flags(const Control&) came with the controls, as a
///   method with a default implementation (L8, interface version 2).
/// - The window frame: a look may supply one with
///   create_window_decorator() (18.9, interface version 3); Haiku's
///   decorators are not part of BControlLook.
/// - The system colors: a look may supply its own palettes with colors()
///   (18.10, interface version 4), as it names its fonts (LookInfo::fonts).
/// - The surface of groups: a look may fill boxes and tab views with
///   group_background() (18.11, interface version 5); Haiku's draw only
///   their frame.
/// - The tab bar: a look may center the tabs and run the content's border
///   through them with tab_bar() (18.12, interface version 6).
/// - Sizes and parts: a look may set the height of some controls
///   (control_height()), the margin of a text control
///   (text_control_insets()), leave out the arrows of scroll bars
///   (has_scroll_bar_arrows()) and draw the frame of a tab view's pages
///   unlike a box (draw_tab_content_frame()); 18.13, interface version 7.
/// - Switch, stepper and sizes: a look draws Switch (draw_switch()), may
///   make a spinner's buttons a stepper (has_stepper(),
///   draw_stepper_button()) and set the size of switches (switch_size()),
///   check boxes, radio buttons (control_height()) and slider thumbs
///   (slider_thumb_size());
///   18.14, interface version 8.
/// - Overlay scroll bars: a look may have scroll bars over the content,
///   shown while it scrolls (scroll_bars_overlay(), draw_overlay_scroll_bar());
///   18.15, interface version 9.
/// - Rounded menus: a look may round an open menu's corners
///   (menu_corner_radius()); its window frame may cut the content to round
///   corners (WindowDecorator::content_shape()); 18.16, interface version 10.
/// - Menu shadows: a look may draw a shadow around an open menu
///   (menu_shadow_insets(), draw_menu_shadow()); 18.16, interface version 11.
/// - List rows: a look may draw the selected rows of lists itself, across
///   the whole row and depending on the list's focus and kind
///   (list_rows_by_look(), draw_list_row()); 18.17, interface version 13.
/// - List metrics and column titles: a look may raise the rows' height and
///   move their text (list_row_height(), list_row_text_inset()), and draw the
///   titles of a column list (column_title_height(),
///   draw_column_title_background(), draw_column_title_separator(),
///   sort_indicator_frame(), draw_sort_indicator(),
///   bold_sorted_column_title()); 18.17, interface version 14.
/// - Menu items: a look may set the margins of a menu's items
///   (menu_item_margins()) and draw the mark of a marked item
///   (draw_menu_item_mark()); 18.16, interface version 15.
/// - Resizing at the edges: a look's window frame may name where the
///   primary button resizes the window (WindowDecorator::resize_areas());
///   18.9, interface version 16.
/// - Row dividers: a look may leave out the lines between the rows of a
///   column list (column_row_dividers()); 18.17, interface version 17.
/// - Text selection and menu field labels: a look may fill a text view's
///   selection with a color of its own (text_selection_background()) and
///   leave a menu field's label unhighlighted while its menu is open
///   (highlights_menu_field_label()); 18.18, interface version 18.
/// - Sidebars: a list marked as a sidebar (ListView::set_sidebar()) is of
///   the kinds ListKind::sidebar_list and sidebar_outline; a look may give it
///   a background (list_background()), and its rows' text and latches may
///   differ by the kind of list (list_item_text_color(), draw_list_latch());
///   18.17, interface version 19.
/// - Outline rows: a look may place the latch and the item of an outline
///   list's row, by its level (outline_row()); 18.17, interface version 20.
/// - Color wells: a look draws ColorWell (draw_color_well()) at its size
///   (color_well_size()); 18.19, interface version 21.
/// - Materials: a look may have the window system draw a material behind a
///   menu, which it tints (material_tint()); 18.20, interface version 22.
/// - Focus room and joined rows: a look may keep room around the box of a
///   check box or radio button for its focus ring (mark_focus_insets(),
///   18.14), and learns which selected list rows the next one continues
///   (ControlState::selected_below, 18.17); interface version 23.
/// - Interface version 24 removed three methods of version 12 that only the
///   defaults of draw_list_row(), list_item_text_color() and draw_list_latch()
///   still called.
/// - Interface version 25 removed flags(): a control gives its state itself
///   (widgets::Control::look_state()).
/// - Interface version 26 made one virtual function of the overloads with and
///   without radii of a button's and a menu field's frame and background: a
///   look overrides do_draw_button_frame() and its neighbors, and the
///   overloads call them.
/// - Interface version 27 added no method: the Canvas of a DrawContext gives
///   the application's images (gfx::Canvas::images()), which changed its
///   layout. A look that draws icons itself asks it for their size.
/// - Parts that share a call or a place in Haiku: a look may draw the open
/// title
///   of a menu bar unlike a menu's item (draw_menu_bar_item_background(),
///   menu_bar_item_text_color(); 18.16), fill the content of a tab view unlike
///   a box (tab_background(); 18.11), put a box's label inside its frame
///   (group_label_insets(); 18.11) and a spinner's buttons inside the field's
///   (spinner_button_insets(), draw_spinner_button(); 18.14). Check boxes,
///   radio buttons, switches, block thumbs of sliders and tabs now say when the
///   mouse is over them (ControlState::hover); interface version 28.
/// - Text fields, fonts of labels and the focus ring of buttons: a look may
///   fill a text field unlike a document (text_control_background(); 18.13),
///   choose the font role of the labels of buttons (button_font_role()), boxes
///   (group_label_font_role()) and column titles (column_title_font_role(),
///   column_title_text_color()), draw a button's focus ring around it
///   (button_focus_insets(), draw_button_focus_ring(); 18.14) and ask for the
///   desktop's interface font (LookInfo::system_fonts); interface version 29.
///
/// Methods added later go to the end of the class with a default
/// implementation, and interface_version grows (L8, 18.6). Each of them states
/// the interface version it came with ("Since").
class LIBNGUI_EXPORT ControlLook {
 public:
  /// Version of this interface, checked by look plugins (L12).
  static constexpr std::uint32_t interface_version = 29;

  ControlLook() = default;
  virtual ~ControlLook() = default;
  ControlLook(const ControlLook&) = delete;
  ControlLook& operator=(const ControlLook&) = delete;
  ControlLook(ControlLook&&) = delete;
  ControlLook& operator=(ControlLook&&) = delete;

  /// Who this look is. For the implementer: the result is the same on every
  /// call, above all LookInfo::id (LookRegistry refuses a look whose id is not
  /// the one it was registered under); the string views in it stay valid as
  /// LookInfo asks; the call is thread-safe (\ref threads), as every method of
  /// a look; and it must not call into LookRegistry, which calls it while it
  /// holds its own lock.
  /// \return The look's id, name, version, required conformance level and
  /// fonts.
  [[nodiscard]] virtual LookInfo info() const = 0;

  /// Where labels go by default.
  /// \return The alignment draw_label() uses without one of its own.
  [[nodiscard]] virtual layout::Alignment default_label_alignment() const = 0;
  /// Space between a label and its control.
  /// \param text The text system whose plain font the look measures with.
  /// \return The space between a label and its control, in logical pixels.
  [[nodiscard]] virtual float default_label_spacing(
      const text::TextSystem& text) const = 0;
  /// Space between items, e.g. in a layout.
  /// \param text The text system whose plain font the look measures with.
  /// \return The space between items, in logical pixels; the base of the
  /// spacing constants (LayoutUtils::compose_spacing()).
  [[nodiscard]] virtual float default_item_spacing(
      const text::TextSystem& text) const = 0;

  /// The frame of a button, with the look's radius.
  /// \param context What to draw with (DrawContext), valid for this call only.
  /// \param rect The area of the frame, in the view's coordinates; on return
  /// the area inside the border drawn, for the background.
  /// \param base The base color the look derives its shades from, usually the
  /// panel background.
  /// \param background The color around the frame, which its outer edge blends
  /// into.
  /// \param flags The state to draw (ControlState), e.g. disabled, focused or
  /// clicked.
  /// \param borders The sides to draw; the others are left open.
  void draw_button_frame(DrawContext& context, gfx::Rect& rect,
                         const gfx::Color& base, const gfx::Color& background,
                         ControlStateFlags flags = {},
                         BorderFlags borders = all_borders) const;
  /// The frame of a button with corner \a radius.
  /// \param context What to draw with (DrawContext), valid for this call only.
  /// \param rect The area of the frame, in the view's coordinates; on return
  /// the area inside the border drawn, for the background.
  /// \param radius The radius of every corner, in logical pixels.
  /// \param base The base color the look derives its shades from, usually the
  /// panel background.
  /// \param background The color around the frame, which its outer edge blends
  /// into.
  /// \param flags The state to draw (ControlState), e.g. disabled, focused or
  /// clicked.
  /// \param borders The sides to draw; the others are left open.
  void draw_button_frame(DrawContext& context, gfx::Rect& rect, float radius,
                         const gfx::Color& base, const gfx::Color& background,
                         ControlStateFlags flags = {},
                         BorderFlags borders = all_borders) const;
  /// The frame of a button with a radius per corner.
  /// \param context What to draw with (DrawContext), valid for this call only.
  /// \param rect The area of the frame, in the view's coordinates; on return
  /// the area inside the border drawn, for the background.
  /// \param left_top_radius The radius of the left top corner, in logical
  /// pixels.
  /// \param right_top_radius The radius of the right top corner, in logical
  /// pixels.
  /// \param left_bottom_radius The radius of the left bottom corner, in logical
  /// pixels.
  /// \param right_bottom_radius The radius of the right bottom corner, in
  /// logical pixels.
  /// \param base The base color the look derives its shades from, usually the
  /// panel background.
  /// \param background The color around the frame, which its outer edge blends
  /// into.
  /// \param flags The state to draw (ControlState), e.g. disabled, focused or
  /// clicked.
  /// \param borders The sides to draw; the others are left open.
  void draw_button_frame(DrawContext& context, gfx::Rect& rect,
                         float left_top_radius, float right_top_radius,
                         float left_bottom_radius, float right_bottom_radius,
                         const gfx::Color& base, const gfx::Color& background,
                         ControlStateFlags flags = {},
                         BorderFlags borders = all_borders) const;

  /// The background of a button.
  /// \param context What to draw with (DrawContext), valid for this call only.
  /// \param rect The area to draw in, in the view's coordinates; the look may
  /// change it, as Haiku's do.
  /// \param base The base color the look derives its shades from, usually the
  /// panel background.
  /// \param flags The state to draw (ControlState), e.g. disabled, focused or
  /// clicked.
  /// \param borders The sides to draw; the others are left open.
  /// \param orientation The direction of the button's gradient: horizontal for
  /// a button that is wider than high.
  void draw_button_background(
      DrawContext& context, gfx::Rect& rect, const gfx::Color& base,
      ControlStateFlags flags = {}, BorderFlags borders = all_borders,
      layout::Orientation orientation = layout::Orientation::horizontal) const;
  /// The background of a button with corner \a radius.
  /// \param context What to draw with (DrawContext), valid for this call only.
  /// \param rect The area to draw in, in the view's coordinates; the look may
  /// change it, as Haiku's do.
  /// \param radius The radius of every corner, in logical pixels.
  /// \param base The base color the look derives its shades from, usually the
  /// panel background.
  /// \param flags The state to draw (ControlState), e.g. disabled, focused or
  /// clicked.
  /// \param borders The sides to draw; the others are left open.
  /// \param orientation The direction of the button's gradient: horizontal for
  /// a button that is wider than high.
  void draw_button_background(
      DrawContext& context, gfx::Rect& rect, float radius,
      const gfx::Color& base, ControlStateFlags flags = {},
      BorderFlags borders = all_borders,
      layout::Orientation orientation = layout::Orientation::horizontal) const;
  /// The background of a button with a radius per corner.
  /// \param context What to draw with (DrawContext), valid for this call only.
  /// \param rect The area to draw in, in the view's coordinates; the look may
  /// change it, as Haiku's do.
  /// \param left_top_radius The radius of the left top corner, in logical
  /// pixels.
  /// \param right_top_radius The radius of the right top corner, in logical
  /// pixels.
  /// \param left_bottom_radius The radius of the left bottom corner, in logical
  /// pixels.
  /// \param right_bottom_radius The radius of the right bottom corner, in
  /// logical pixels.
  /// \param base The base color the look derives its shades from, usually the
  /// panel background.
  /// \param flags The state to draw (ControlState), e.g. disabled, focused or
  /// clicked.
  /// \param borders The sides to draw; the others are left open.
  /// \param orientation The direction of the button's gradient: horizontal for
  /// a button that is wider than high.
  void draw_button_background(
      DrawContext& context, gfx::Rect& rect, float left_top_radius,
      float right_top_radius, float left_bottom_radius,
      float right_bottom_radius, const gfx::Color& base,
      ControlStateFlags flags = {}, BorderFlags borders = all_borders,
      layout::Orientation orientation = layout::Orientation::horizontal) const;

  /// The background of a menu bar.
  /// \param context What to draw with (DrawContext), valid for this call only.
  /// \param rect The area to draw in, in the view's coordinates; the look may
  /// change it, as Haiku's do.
  /// \param base The base color the look derives its shades from, usually the
  /// panel background.
  /// \param flags The state to draw (ControlState), e.g. disabled, focused or
  /// clicked.
  /// \param borders The sides to draw; the others are left open.
  virtual void draw_menu_bar_background(
      DrawContext& context, gfx::Rect& rect, const gfx::Color& base,
      ControlStateFlags flags = {},
      BorderFlags borders = all_borders) const = 0;

  /// The frame of a menu field.
  /// \param context What to draw with (DrawContext), valid for this call only.
  /// \param rect The area of the frame, in the view's coordinates; on return
  /// the area inside the border drawn, for the background.
  /// \param base The base color the look derives its shades from, usually the
  /// panel background.
  /// \param background The color around the frame, which its outer edge blends
  /// into.
  /// \param flags The state to draw (ControlState), e.g. disabled, focused or
  /// clicked.
  /// \param borders The sides to draw; the others are left open.
  void draw_menu_field_frame(DrawContext& context, gfx::Rect& rect,
                             const gfx::Color& base,
                             const gfx::Color& background,
                             ControlStateFlags flags = {},
                             BorderFlags borders = all_borders) const;
  /// The frame of a menu field with corner \a radius.
  /// \param context What to draw with (DrawContext), valid for this call only.
  /// \param rect The area of the frame, in the view's coordinates; on return
  /// the area inside the border drawn, for the background.
  /// \param radius The radius of every corner, in logical pixels.
  /// \param base The base color the look derives its shades from, usually the
  /// panel background.
  /// \param background The color around the frame, which its outer edge blends
  /// into.
  /// \param flags The state to draw (ControlState), e.g. disabled, focused or
  /// clicked.
  /// \param borders The sides to draw; the others are left open.
  void draw_menu_field_frame(DrawContext& context, gfx::Rect& rect,
                             float radius, const gfx::Color& base,
                             const gfx::Color& background,
                             ControlStateFlags flags = {},
                             BorderFlags borders = all_borders) const;
  /// The frame of a menu field with a radius per corner.
  /// \param context What to draw with (DrawContext), valid for this call only.
  /// \param rect The area of the frame, in the view's coordinates; on return
  /// the area inside the border drawn, for the background.
  /// \param left_top_radius The radius of the left top corner, in logical
  /// pixels.
  /// \param right_top_radius The radius of the right top corner, in logical
  /// pixels.
  /// \param left_bottom_radius The radius of the left bottom corner, in logical
  /// pixels.
  /// \param right_bottom_radius The radius of the right bottom corner, in
  /// logical pixels.
  /// \param base The base color the look derives its shades from, usually the
  /// panel background.
  /// \param background The color around the frame, which its outer edge blends
  /// into.
  /// \param flags The state to draw (ControlState), e.g. disabled, focused or
  /// clicked.
  /// \param borders The sides to draw; the others are left open.
  void draw_menu_field_frame(DrawContext& context, gfx::Rect& rect,
                             float left_top_radius, float right_top_radius,
                             float left_bottom_radius,
                             float right_bottom_radius, const gfx::Color& base,
                             const gfx::Color& background,
                             ControlStateFlags flags = {},
                             BorderFlags borders = all_borders) const;

  /// The background of a menu field, with a pop-up indicator if
  /// \a popup_indicator.
  /// \param context What to draw with (DrawContext), valid for this call only.
  /// \param rect The area to draw in, in the view's coordinates; the look may
  /// change it, as Haiku's do.
  /// \param base The base color the look derives its shades from, usually the
  /// panel background.
  /// \param popup_indicator Whether to draw the pop-up indicator at the right.
  /// \param flags The state to draw (ControlState), e.g. disabled, focused or
  /// clicked.
  void draw_menu_field_background(DrawContext& context, gfx::Rect& rect,
                                  const gfx::Color& base, bool popup_indicator,
                                  ControlStateFlags flags = {}) const;
  /// As above, with corner \a radius.
  /// \param context What to draw with (DrawContext), valid for this call only.
  /// \param rect The area to draw in, in the view's coordinates; the look may
  /// change it, as Haiku's do.
  /// \param radius The radius of every corner, in logical pixels.
  /// \param base The base color the look derives its shades from, usually the
  /// panel background.
  /// \param popup_indicator Whether to draw the pop-up indicator at the right.
  /// \param flags The state to draw (ControlState), e.g. disabled, focused or
  /// clicked.
  void draw_menu_field_background(DrawContext& context, gfx::Rect& rect,
                                  float radius, const gfx::Color& base,
                                  bool popup_indicator,
                                  ControlStateFlags flags = {}) const;
  /// As above, with a radius per corner.
  /// \param context What to draw with (DrawContext), valid for this call only.
  /// \param rect The area to draw in, in the view's coordinates; the look may
  /// change it, as Haiku's do.
  /// \param left_top_radius The radius of the left top corner, in logical
  /// pixels.
  /// \param right_top_radius The radius of the right top corner, in logical
  /// pixels.
  /// \param left_bottom_radius The radius of the left bottom corner, in logical
  /// pixels.
  /// \param right_bottom_radius The radius of the right bottom corner, in
  /// logical pixels.
  /// \param base The base color the look derives its shades from, usually the
  /// panel background.
  /// \param popup_indicator Whether to draw the pop-up indicator at the right.
  /// \param flags The state to draw (ControlState), e.g. disabled, focused or
  /// clicked.
  void draw_menu_field_background(DrawContext& context, gfx::Rect& rect,
                                  float left_top_radius, float right_top_radius,
                                  float left_bottom_radius,
                                  float right_bottom_radius,
                                  const gfx::Color& base, bool popup_indicator,
                                  ControlStateFlags flags = {}) const;
  /// The background of a menu field without indicator.
  /// \param context What to draw with (DrawContext), valid for this call only.
  /// \param rect The area to draw in, in the view's coordinates; the look may
  /// change it, as Haiku's do.
  /// \param base The base color the look derives its shades from, usually the
  /// panel background.
  /// \param flags The state to draw (ControlState), e.g. disabled, focused or
  /// clicked.
  /// \param borders The sides to draw; the others are left open.
  void draw_menu_field_background(DrawContext& context, gfx::Rect& rect,
                                  const gfx::Color& base,
                                  ControlStateFlags flags = {},
                                  BorderFlags borders = all_borders) const;

  /// The background of a menu.
  /// \param context What to draw with (DrawContext), valid for this call only.
  /// \param rect The area to draw in, in the view's coordinates; the look may
  /// change it, as Haiku's do.
  /// \param base The base color the look derives its shades from, usually the
  /// panel background.
  /// \param flags The state to draw (ControlState), e.g. disabled, focused or
  /// clicked.
  /// \param borders The sides to draw; the others are left open.
  virtual void draw_menu_background(
      DrawContext& context, gfx::Rect& rect, const gfx::Color& base,
      ControlStateFlags flags = {},
      BorderFlags borders = all_borders) const = 0;

  /// The background of a menu item.
  /// \param context What to draw with (DrawContext), valid for this call only.
  /// \param rect The area to draw in, in the view's coordinates; the look may
  /// change it, as Haiku's do.
  /// \param base The base color the look derives its shades from, usually the
  /// panel background.
  /// \param flags The state to draw (ControlState), e.g. disabled, focused or
  /// clicked.
  /// \param borders The sides to draw; the others are left open.
  virtual void draw_menu_item_background(
      DrawContext& context, gfx::Rect& rect, const gfx::Color& base,
      ControlStateFlags flags = {},
      BorderFlags borders = all_borders) const = 0;

  /// A progress bar filled up to \a progress_position.
  /// \param context What to draw with (DrawContext), valid for this call only.
  /// \param rect The area to draw in, in the view's coordinates; the look may
  /// change it, as Haiku's do.
  /// \param base The base color the look derives its shades from, usually the
  /// panel background.
  /// \param bar_color The color of the filled part.
  /// \param progress_position Where the filled part ends, as an x coordinate in
  /// the view's coordinates.
  virtual void draw_status_bar(DrawContext& context, gfx::Rect& rect,
                               const gfx::Color& base,
                               const gfx::Color& bar_color,
                               float progress_position) const = 0;

  /// The box of a check box.
  /// \param context What to draw with (DrawContext), valid for this call only.
  /// \param rect The area of the box, in the view's coordinates; the look may
  /// change it, as Haiku's do.
  /// \param base The base color the look derives its shades from, usually the
  /// panel background.
  /// \param flags The state to draw (ControlState): activated for a checked
  /// box, partially_activated for a partly checked one, disabled, focused,
  /// clicked.
  virtual void draw_check_box(DrawContext& context, gfx::Rect& rect,
                              const gfx::Color& base,
                              ControlStateFlags flags = {}) const = 0;

  /// The circle of a radio button.
  /// \param context What to draw with (DrawContext), valid for this call only.
  /// \param rect The area of the circle, in the view's coordinates; the look
  /// may change it, as Haiku's do.
  /// \param base The base color the look derives its shades from, usually the
  /// panel background.
  /// \param flags The state to draw (ControlState): activated for a selected
  /// button, disabled, focused, clicked.
  virtual void draw_radio_button(DrawContext& context, gfx::Rect& rect,
                                 const gfx::Color& base,
                                 ControlStateFlags flags = {}) const = 0;

  /// The background of a scroll bar on both sides of the thumb.
  /// \param context What to draw with (DrawContext), valid for this call only.
  /// \param rect1 The part before the thumb (left or above), in the view's
  /// coordinates; the look may change it.
  /// \param rect2 The part after the thumb (right or below), in the view's
  /// coordinates; the look may change it.
  /// \param base The base color the look derives its shades from, usually the
  /// panel background.
  /// \param flags The state to draw (ControlState), e.g. disabled, focused or
  /// clicked.
  /// \param orientation Whether the scroll bar is horizontal or vertical.
  virtual void draw_scroll_bar_background(
      DrawContext& context, gfx::Rect& rect1, gfx::Rect& rect2,
      const gfx::Color& base, ControlStateFlags flags,
      layout::Orientation orientation) const = 0;
  /// The background of a scroll bar in one piece.
  /// \param context What to draw with (DrawContext), valid for this call only.
  /// \param rect The area to draw in, in the view's coordinates; the look may
  /// change it, as Haiku's do.
  /// \param base The base color the look derives its shades from, usually the
  /// panel background.
  /// \param flags The state to draw (ControlState), e.g. disabled, focused or
  /// clicked.
  /// \param orientation Whether the scroll bar is horizontal or vertical.
  virtual void draw_scroll_bar_background(
      DrawContext& context, gfx::Rect& rect, const gfx::Color& base,
      ControlStateFlags flags, layout::Orientation orientation) const = 0;

  /// The frame of a scroll view around its scroll bars.
  /// \param context What to draw with (DrawContext), valid for this call only.
  /// \param rect The area of the frame, in the view's coordinates; on return
  /// the area inside the border drawn, for the background.
  /// \param vertical_scroll_bar_frame The frame of the vertical scroll bar, in
  /// the view's coordinates; empty without one.
  /// \param horizontal_scroll_bar_frame The frame of the horizontal scroll bar,
  /// in the view's coordinates; empty without one.
  /// \param base The base color the look derives its shades from, usually the
  /// panel background.
  /// \param border_style The style of the border (BorderStyle).
  /// \param flags The state to draw (ControlState), e.g. disabled, focused or
  /// clicked.
  /// \param borders The sides to draw; the others are left open.
  virtual void draw_scroll_view_frame(
      DrawContext& context, gfx::Rect& rect,
      gfx::Rect vertical_scroll_bar_frame,
      gfx::Rect horizontal_scroll_bar_frame, const gfx::Color& base,
      BorderStyle border_style, ControlStateFlags flags = {},
      BorderFlags borders = all_borders) const = 0;

  /// An arrow pointing in \a direction.
  /// \param context What to draw with (DrawContext), valid for this call only.
  /// \param rect The area to draw in, in the view's coordinates; the look may
  /// change it, as Haiku's do.
  /// \param base The base color the look derives its shades from, usually the
  /// panel background.
  /// \param direction Where the arrow points.
  /// \param flags The state to draw (ControlState), e.g. disabled, focused or
  /// clicked.
  /// \param tint How far the arrow's color is darkened (or lightened) from
  /// \a base, as a tint (darken_max_tint by default).
  virtual void draw_arrow_shape(DrawContext& context, gfx::Rect& rect,
                                const gfx::Color& base,
                                ArrowDirection direction,
                                ControlStateFlags flags = {},
                                float tint = darken_max_tint) const = 0;

  /// The color of a slider bar for \a base; looks may derive it from
  /// \a palette, as Haiku's from ui_color().
  /// \param palette The palette to take the colors from.
  /// \param base The base color of the slider.
  /// \return The color of the slider's bar.
  [[nodiscard]] virtual gfx::Color slider_bar_color(
      const Palette& palette, const gfx::Color& base) const = 0;

  /// A slider bar filled in two colors at \a slider_scale.
  /// \param context What to draw with (DrawContext), valid for this call only.
  /// \param rect The area of the bar, in the view's coordinates.
  /// \param base The base color the look derives its shades from, usually the
  /// panel background.
  /// \param left_fill_color The color of the part before \a slider_scale (left
  /// or below).
  /// \param right_fill_color The color of the part after it.
  /// \param slider_scale Where the two colors meet, from 0 (the start) to 1
  /// (the end).
  /// \param flags The state to draw (ControlState), e.g. disabled, focused or
  /// clicked.
  /// \param orientation Whether the slider is horizontal or vertical.
  virtual void draw_slider_bar(DrawContext& context, gfx::Rect rect,
                               const gfx::Color& base,
                               gfx::Color left_fill_color,
                               gfx::Color right_fill_color, float slider_scale,
                               ControlStateFlags flags,
                               layout::Orientation orientation) const = 0;
  /// A slider bar in one fill color.
  /// \param context What to draw with (DrawContext), valid for this call only.
  /// \param rect The area of the bar, in the view's coordinates.
  /// \param base The base color the look derives its shades from, usually the
  /// panel background.
  /// \param fill_color The color of the whole bar.
  /// \param flags The state to draw (ControlState), e.g. disabled, focused or
  /// clicked.
  /// \param orientation Whether the slider is horizontal or vertical.
  virtual void draw_slider_bar(DrawContext& context, gfx::Rect rect,
                               const gfx::Color& base, gfx::Color fill_color,
                               ControlStateFlags flags,
                               layout::Orientation orientation) const = 0;

  /// A block thumb.
  /// \param context What to draw with (DrawContext), valid for this call only.
  /// \param rect The area of the thumb, in the view's coordinates; the look may
  /// change it, as Haiku's do.
  /// \param base The base color the look derives its shades from, usually the
  /// panel background.
  /// \param flags The state to draw (ControlState), e.g. disabled, focused or
  /// clicked.
  /// \param orientation Whether the slider is horizontal or vertical.
  virtual void draw_slider_thumb(DrawContext& context, gfx::Rect& rect,
                                 const gfx::Color& base,
                                 ControlStateFlags flags,
                                 layout::Orientation orientation) const = 0;

  /// A triangle thumb.
  /// \param context What to draw with (DrawContext), valid for this call only.
  /// \param rect The area of the thumb, in the view's coordinates; the look may
  /// change it, as Haiku's do.
  /// \param base The base color the look derives its shades from, usually the
  /// panel background.
  /// \param flags The state to draw (ControlState), e.g. disabled, focused or
  /// clicked.
  /// \param orientation Whether the slider is horizontal or vertical.
  virtual void draw_slider_triangle(DrawContext& context, gfx::Rect& rect,
                                    const gfx::Color& base,
                                    ControlStateFlags flags,
                                    layout::Orientation orientation) const = 0;
  /// A triangle thumb filled with \a fill.
  /// \param context What to draw with (DrawContext), valid for this call only.
  /// \param rect The area of the thumb, in the view's coordinates; the look may
  /// change it, as Haiku's do.
  /// \param base The base color the look derives its shades from, usually the
  /// panel background.
  /// \param fill The color to fill the triangle with.
  /// \param flags The state to draw (ControlState), e.g. disabled, focused or
  /// clicked.
  /// \param orientation Whether the slider is horizontal or vertical.
  virtual void draw_slider_triangle(DrawContext& context, gfx::Rect& rect,
                                    const gfx::Color& base,
                                    const gfx::Color& fill,
                                    ControlStateFlags flags,
                                    layout::Orientation orientation) const = 0;

  /// \a count hash marks at \a location.
  /// \param context What to draw with (DrawContext), valid for this call only.
  /// \param rect The area along the bar the marks spread over, in the view's
  /// coordinates; the look may change it.
  /// \param base The base color the look derives its shades from, usually the
  /// panel background.
  /// \param count The number of marks; at least the two at the ends and at most
  /// one for each pixel along \a rect are drawn.
  /// \param location On which sides of the bar the marks go.
  /// \param flags The state to draw (ControlState), e.g. disabled, focused or
  /// clicked.
  /// \param orientation Whether the slider is horizontal or vertical.
  virtual void draw_slider_hash_marks(
      DrawContext& context, gfx::Rect& rect, const gfx::Color& base,
      std::int32_t count, HashMarkLocation location, ControlStateFlags flags,
      layout::Orientation orientation) const = 0;

  /// The selected tab of a tab view.
  /// \param context What to draw with (DrawContext), valid for this call only.
  /// \param rect The area of the tab, in the view's coordinates; the look may
  /// change it, as Haiku's do.
  /// \param base The base color the look derives its shades from, usually the
  /// panel background.
  /// \param flags The state to draw (ControlState), e.g. disabled, focused or
  /// clicked.
  /// \param borders The sides to draw; the others are left open.
  /// \param side The side of the tab view the tabs are on.
  /// \param index The tab's index, from 0.
  /// \param selected The index of the selected tab; -1 for none.
  /// \param first The index of the first tab, 0 for TabView.
  /// \param last The index of the last tab.
  virtual void draw_active_tab(
      DrawContext& context, gfx::Rect& rect, const gfx::Color& base,
      ControlStateFlags flags = {}, BorderFlags borders = all_borders,
      Border side = Border::top, std::int32_t index = 0,
      std::int32_t selected = -1, std::int32_t first = 0,
      std::int32_t last = 0) const = 0;
  /// A tab that is not selected.
  /// \param context What to draw with (DrawContext), valid for this call only.
  /// \param rect The area of the tab, in the view's coordinates; the look may
  /// change it, as Haiku's do.
  /// \param base The base color the look derives its shades from, usually the
  /// panel background.
  /// \param flags The state to draw (ControlState), e.g. disabled, focused or
  /// clicked.
  /// \param borders The sides to draw; the others are left open.
  /// \param side The side of the tab view the tabs are on.
  /// \param index The tab's index, from 0.
  /// \param selected The index of the selected tab; -1 for none.
  /// \param first The index of the first tab, 0 for TabView.
  /// \param last The index of the last tab.
  virtual void draw_inactive_tab(
      DrawContext& context, gfx::Rect& rect, const gfx::Color& base,
      ControlStateFlags flags = {}, BorderFlags borders = all_borders,
      Border side = Border::top, std::int32_t index = 0,
      std::int32_t selected = -1, std::int32_t first = 0,
      std::int32_t last = 0) const = 0;

  /// The splitter between two panes.
  /// \param context What to draw with (DrawContext), valid for this call only.
  /// \param rect The area of the splitter, in the view's coordinates; the look
  /// may change it.
  /// \param base The base color the look derives its shades from, usually the
  /// panel background.
  /// \param orientation The orientation of the split view: horizontal for panes
  /// side by side, whose splitter runs vertically.
  /// \param flags The state to draw (ControlState), e.g. disabled, focused or
  /// clicked.
  /// \param borders The sides to draw; the others are left open.
  virtual void draw_splitter(DrawContext& context, gfx::Rect& rect,
                             const gfx::Color& base,
                             layout::Orientation orientation,
                             ControlStateFlags flags = {},
                             BorderFlags borders = all_borders) const = 0;

  /// A border in \a border_style.
  /// \param context What to draw with (DrawContext), valid for this call only.
  /// \param rect The area of the frame, in the view's coordinates; on return
  /// the area inside the border drawn, for the background.
  /// \param base The base color the look derives its shades from, usually the
  /// panel background.
  /// \param border_style The style of the border (BorderStyle).
  /// \param flags The state to draw (ControlState), e.g. disabled, focused or
  /// clicked.
  /// \param borders The sides to draw; the others are left open.
  virtual void draw_border(DrawContext& context, gfx::Rect& rect,
                           const gfx::Color& base, BorderStyle border_style,
                           ControlStateFlags flags = {},
                           BorderFlags borders = all_borders) const = 0;

  /// A raised border.
  /// \param context What to draw with (DrawContext), valid for this call only.
  /// \param rect The area of the frame, in the view's coordinates; on return
  /// the area inside the border drawn, for the background.
  /// \param base The base color the look derives its shades from, usually the
  /// panel background.
  /// \param flags The state to draw (ControlState), e.g. disabled, focused or
  /// clicked.
  /// \param borders The sides to draw; the others are left open.
  virtual void draw_raised_border(DrawContext& context, gfx::Rect& rect,
                                  const gfx::Color& base,
                                  ControlStateFlags flags = {},
                                  BorderFlags borders = all_borders) const = 0;

  /// The frame of a group (a box).
  /// \param context What to draw with (DrawContext), valid for this call only.
  /// \param rect The area of the frame, in the view's coordinates; on return
  /// the area inside the border drawn, for the background.
  /// \param base The base color the look derives its shades from, usually the
  /// panel background.
  /// \param borders The sides to draw; the others are left open.
  virtual void draw_group_frame(DrawContext& context, gfx::Rect& rect,
                                const gfx::Color& base,
                                BorderFlags borders = all_borders) const = 0;

  /// The border of a text control.
  /// \param context What to draw with (DrawContext), valid for this call only.
  /// \param rect The area of the frame, in the view's coordinates; on return
  /// the area inside the border drawn, for the background.
  /// \param base The base color the look derives its shades from, usually the
  /// panel background.
  /// \param flags The state to draw (ControlState), e.g. disabled, focused or
  /// clicked.
  /// \param borders The sides to draw; the others are left open.
  virtual void draw_text_control_border(
      DrawContext& context, gfx::Rect& rect, const gfx::Color& base,
      ControlStateFlags flags = {},
      BorderFlags borders = all_borders) const = 0;

  /// \a label in \a rect with the default alignment.
  /// \param context What to draw with (DrawContext), valid for this call only.
  /// \param label The text to draw, UTF-8.
  /// \param rect The area to place the label in, in the view's coordinates.
  /// \param base The color behind the label, which the look derives the text
  /// color from.
  /// \param flags The state to draw (ControlState); disabled dims the text.
  /// \param text_color The color of the text; nullptr for the look's color by
  /// \a base and \a flags.
  virtual void draw_label(DrawContext& context, std::string_view label,
                          gfx::Rect rect, const gfx::Color& base,
                          ControlStateFlags flags,
                          const gfx::Color* text_color = nullptr) const = 0;
  /// \a label in \a rect with \a alignment.
  /// \param context What to draw with (DrawContext), valid for this call only.
  /// \param label The text to draw, UTF-8.
  /// \param rect The area to place the label in, in the view's coordinates.
  /// \param base The color behind the label, which the look derives the text
  /// color from.
  /// \param flags The state to draw (ControlState); disabled dims the text.
  /// \param alignment Where in \a rect the label goes.
  /// \param text_color The color of the text; nullptr for the look's color by
  /// \a base and \a flags.
  virtual void draw_label(DrawContext& context, std::string_view label,
                          gfx::Rect rect, const gfx::Color& base,
                          ControlStateFlags flags,
                          const layout::Alignment& alignment,
                          const gfx::Color* text_color = nullptr) const = 0;
  /// \a label with its baseline starting at \a where.
  /// \param context What to draw with (DrawContext), valid for this call only.
  /// \param label The text to draw, UTF-8.
  /// \param base The color behind the label, which the look derives the text
  /// color from.
  /// \param flags The state to draw (ControlState); disabled dims the text.
  /// \param where The start of the label's baseline, in the view's coordinates.
  /// \param text_color The color of the text; nullptr for the look's color by
  /// \a base and \a flags.
  virtual void draw_label(DrawContext& context, std::string_view label,
                          const gfx::Color& base, ControlStateFlags flags,
                          const gfx::Point& where,
                          const gfx::Color* text_color = nullptr) const = 0;
  /// \a label and \a icon (0 for none) with the default alignment.
  /// \param context What to draw with (DrawContext), valid for this call only.
  /// \param label The text to draw, UTF-8.
  /// \param icon The icon drawn before the label; 0 for none.
  /// \param rect The area to place the icon and the label in, in the view's
  /// coordinates.
  /// \param base The color behind the label, which the look derives the text
  /// color from.
  /// \param flags The state to draw (ControlState); disabled dims the text.
  /// \param text_color The color of the text; nullptr for the look's color by
  /// \a base and \a flags.
  void draw_label(DrawContext& context, std::string_view label,
                  gfx::ImageHandle icon, gfx::Rect rect, const gfx::Color& base,
                  ControlStateFlags flags,
                  const gfx::Color* text_color = nullptr) const;
  /// \a label and \a icon with \a alignment.
  /// \param context What to draw with (DrawContext), valid for this call only.
  /// \param label The text to draw, UTF-8.
  /// \param icon The icon drawn before the label; 0 for none.
  /// \param rect The area to place the icon and the label in, in the view's
  /// coordinates.
  /// \param base The color behind the label, which the look derives the text
  /// color from.
  /// \param flags The state to draw (ControlState); disabled dims the text.
  /// \param alignment Where in \a rect the label goes.
  /// \param text_color The color of the text; nullptr for the look's color by
  /// \a base and \a flags.
  virtual void draw_label(DrawContext& context, std::string_view label,
                          gfx::ImageHandle icon, gfx::Rect rect,
                          const gfx::Color& base, ControlStateFlags flags,
                          const layout::Alignment& alignment,
                          const gfx::Color* text_color = nullptr) const = 0;

  /// The border a draw_…_frame() method consumes; a look may scale it with the
  /// plain font of \a text (Haiku's look does, with be_plain_font).
  /// \param text The text system whose plain font the look measures with.
  /// \param frame_type The kind of frame.
  /// \param flags The state the frame is drawn in.
  /// \return The width of the frame on each side, in logical pixels.
  [[nodiscard]] virtual Insets frame_insets(const text::TextSystem& text,
                                            FrameType frame_type,
                                            ControlStateFlags flags) const = 0;
  /// The border a draw_…_background() method consumes; may depend on the plain
  /// font of \a text.
  /// \param text The text system whose plain font the look measures with.
  /// \param background_type The kind of background.
  /// \param flags The state the background is drawn in.
  /// \return The width of the background's edge on each side, in logical
  /// pixels.
  [[nodiscard]] virtual Insets background_insets(
      const text::TextSystem& text, BackgroundType background_type,
      ControlStateFlags flags) const = 0;
  /// Both together, as Haiku's GetInsets().
  /// \param text The text system whose plain font the look measures with.
  /// \param frame_type The kind of frame.
  /// \param background_type The kind of background.
  /// \param flags The state they are drawn in.
  /// \return frame_insets() plus background_insets(), side by side, in logical
  /// pixels.
  [[nodiscard]] Insets frame_and_background_insets(
      const text::TextSystem& text, FrameType frame_type,
      BackgroundType background_type, ControlStateFlags flags) const;

  /// The background of a button with a pop-up marker.
  /// \param context What to draw with (DrawContext), valid for this call only.
  /// \param rect The area to draw in, in the view's coordinates; the look may
  /// change it, as Haiku's do.
  /// \param base The base color the look derives its shades from, usually the
  /// panel background.
  /// \param flags The state to draw (ControlState), e.g. disabled, focused or
  /// clicked.
  /// \param borders The sides to draw; the others are left open.
  /// \param orientation The direction of the button's gradient: horizontal for
  /// a button that is wider than high.
  void draw_button_with_pop_up_background(
      DrawContext& context, gfx::Rect& rect, const gfx::Color& base,
      ControlStateFlags flags = {}, BorderFlags borders = all_borders,
      layout::Orientation orientation = layout::Orientation::horizontal) const;
  /// As above, with corner \a radius.
  /// \param context What to draw with (DrawContext), valid for this call only.
  /// \param rect The area to draw in, in the view's coordinates; the look may
  /// change it, as Haiku's do.
  /// \param radius The radius of every corner, in logical pixels.
  /// \param base The base color the look derives its shades from, usually the
  /// panel background.
  /// \param flags The state to draw (ControlState), e.g. disabled, focused or
  /// clicked.
  /// \param borders The sides to draw; the others are left open.
  /// \param orientation The direction of the button's gradient: horizontal for
  /// a button that is wider than high.
  void draw_button_with_pop_up_background(
      DrawContext& context, gfx::Rect& rect, float radius,
      const gfx::Color& base, ControlStateFlags flags = {},
      BorderFlags borders = all_borders,
      layout::Orientation orientation = layout::Orientation::horizontal) const;
  /// As above, with a radius per corner.
  /// \param context What to draw with (DrawContext), valid for this call only.
  /// \param rect The area to draw in, in the view's coordinates; the look may
  /// change it, as Haiku's do.
  /// \param left_top_radius The radius of the left top corner, in logical
  /// pixels.
  /// \param right_top_radius The radius of the right top corner, in logical
  /// pixels.
  /// \param left_bottom_radius The radius of the left bottom corner, in logical
  /// pixels.
  /// \param right_bottom_radius The radius of the right bottom corner, in
  /// logical pixels.
  /// \param base The base color the look derives its shades from, usually the
  /// panel background.
  /// \param flags The state to draw (ControlState), e.g. disabled, focused or
  /// clicked.
  /// \param borders The sides to draw; the others are left open.
  /// \param orientation The direction of the button's gradient: horizontal for
  /// a button that is wider than high.
  void draw_button_with_pop_up_background(
      DrawContext& context, gfx::Rect& rect, float left_top_radius,
      float right_top_radius, float left_bottom_radius,
      float right_bottom_radius, const gfx::Color& base,
      ControlStateFlags flags = {}, BorderFlags borders = all_borders,
      layout::Orientation orientation = layout::Orientation::horizontal) const;

  /// The frame around the tabs of a tab view.
  /// \param context What to draw with (DrawContext), valid for this call only.
  /// \param rect The area of the tab bar, in the view's coordinates; the look
  /// may change it, as Haiku's do.
  /// \param base The base color the look derives its shades from, usually the
  /// panel background.
  /// \param flags The state to draw (ControlState), e.g. disabled, focused or
  /// clicked.
  /// \param borders The sides to draw; the others are left open.
  /// \param border_style The style of the border (BorderStyle).
  /// \param side The side of the tab view the tabs are on.
  virtual void draw_tab_frame(DrawContext& context, gfx::Rect& rect,
                              const gfx::Color& base,
                              ControlStateFlags flags = {},
                              BorderFlags borders = all_borders,
                              BorderStyle border_style = BorderStyle::fancy,
                              Border side = Border::top) const = 0;

  /// An arrow button of a scroll bar.
  /// \param context What to draw with (DrawContext), valid for this call only.
  /// \param rect The area of the button, in the view's coordinates.
  /// \param base The base color the look derives its shades from, usually the
  /// panel background.
  /// \param text The color of the arrow.
  /// \param flags The state to draw (ControlState), e.g. disabled, focused or
  /// clicked.
  /// \param direction Where the arrow points.
  /// \param orientation Whether the scroll bar is horizontal or vertical.
  /// \param down Whether the button is pressed.
  virtual void draw_scroll_bar_button(
      DrawContext& context, gfx::Rect rect, const gfx::Color& base,
      const gfx::Color& text, ControlStateFlags flags, ArrowDirection direction,
      layout::Orientation orientation, bool down = false) const = 0;
  /// The thumb of a scroll bar.
  /// \param context What to draw with (DrawContext), valid for this call only.
  /// \param rect The area of the thumb, in the view's coordinates; the look may
  /// change it, as Haiku's do.
  /// \param base The base color the look derives its shades from, usually the
  /// panel background.
  /// \param flags The state to draw (ControlState), e.g. disabled, focused or
  /// clicked.
  /// \param orientation Whether the scroll bar is horizontal or vertical.
  /// \param knob_style The grip drawn on the thumb.
  virtual void draw_scroll_bar_thumb(
      DrawContext& context, gfx::Rect& rect, const gfx::Color& base,
      ControlStateFlags flags, layout::Orientation orientation,
      KnobStyle knob_style = KnobStyle::none) const = 0;
  /// The border of a scroll bar.
  /// \param context What to draw with (DrawContext), valid for this call only.
  /// \param rect The area of the scroll bar, in the view's coordinates.
  /// \param base The base color the look derives its shades from, usually the
  /// panel background.
  /// \param flags The state to draw (ControlState), e.g. disabled, focused or
  /// clicked.
  /// \param orientation Whether the scroll bar is horizontal or vertical.
  virtual void draw_scroll_bar_border(
      DrawContext& context, gfx::Rect rect, const gfx::Color& base,
      ControlStateFlags flags, layout::Orientation orientation) const = 0;
  /// Width of a vertical or height of a horizontal scroll bar; it grows with
  /// the font, as Haiku's.
  /// \param text The text system whose plain font the look measures with.
  /// \param orientation Whether the scroll bar is horizontal (its height is
  /// asked for) or vertical (its width).
  /// \return The width of a vertical or the height of a horizontal scroll bar
  /// as Haiku counts it, the distance between its first and last pixel: one
  /// less than the logical pixels a widgets::ScrollBar takes.
  [[nodiscard]] virtual float scroll_bar_width(
      const text::TextSystem& text, layout::Orientation orientation) const = 0;

  /// A new frame for a window in this look, which measures with \a text (18.9);
  /// nullptr for a look without one, which leaves the window system's frame
  /// (the default). The frame must not outlive this look (Window keeps it while
  /// it has the frame).
  /// \since Interface version 3.
  /// \param text The text system the frame measures its title with; must
  /// outlive the frame.
  /// \return The new frame, owned by the caller; nullptr by default.
  [[nodiscard]] virtual std::unique_ptr<WindowDecorator>
  create_window_decorator(const text::TextSystem& text) const;

  /// The system colors of this look (18.10): light or \a dark, with the
  /// system's \a accent color if it has one. While it is the application's
  /// current look, they are the application's palette (Palette::current()).
  /// std::nullopt by default: Haiku's colors (Palette::light() or dark(),
  /// Palette::with_accent()).
  /// \since Interface version 4.
  /// \param dark true for the dark palette, false for the light one.
  /// \param accent The system's accent color; std::nullopt for none.
  /// \return The look's palette; std::nullopt for Haiku's colors (the default).
  [[nodiscard]] virtual std::optional<Palette> colors(
      bool dark, const std::optional<gfx::Color>& accent) const;

  /// The surface of a group (18.11): the color a box (widgets::GroupBox) and
  /// the content of a tab view (widgets::TabView) fill their inside with, given
  /// the window's \a palette. The views in the group get it as their panel
  /// background, and a box with a label puts the label above it. A look may
  /// choose another color for tab views (tab_background()) and another place
  /// for the label (group_label_insets()). std::nullopt by default: a group is
  /// only its frame, as in Haiku.
  /// \since Interface version 5.
  /// \param palette The window's palette.
  /// \return The color to fill groups with; std::nullopt for none (the
  /// default).
  [[nodiscard]] virtual std::optional<gfx::Color> group_background(
      const Palette& palette) const;

  /// How a tab view places its tabs (18.12). Haiku's by default: at the start
  /// of their side, the border of the content after them.
  /// \since Interface version 6.
  /// \return The layout of the tabs; a default TabBarLayout (Haiku's) by
  /// default.
  [[nodiscard]] virtual TabBarLayout tab_bar() const;

  /// The height of a control of \a kind, a pixel count (18.13). std::nullopt by
  /// default: the control computes it from the font, as in Haiku.
  /// \since Interface version 7.
  /// \param kind The kind of control.
  /// \param text The text system whose plain font the look measures with.
  /// \return The height in pixels; std::nullopt to let the control compute it
  /// (the default).
  [[nodiscard]] virtual std::optional<float> control_height(
      ControlKind kind, const text::TextSystem& text) const;
  /// How far a text control's text view lies inside the border it draws
  /// (18.13). 2 on every side by default, Haiku's.
  /// \since Interface version 7.
  /// \param text The text system whose plain font the look measures with.
  /// \return The distance of the text view from the border on each side, in
  /// logical pixels; 2 on every side by default.
  [[nodiscard]] virtual Insets text_control_insets(
      const text::TextSystem& text) const;
  /// Whether scroll bars have arrow buttons (18.13); without, the thumb moves
  /// along the whole bar. True by default, as in Haiku.
  /// \since Interface version 7.
  /// \return true if scroll bars have arrow buttons (the default), false if
  /// not.
  [[nodiscard]] virtual bool has_scroll_bar_arrows() const;
  /// The frame around the pages of a tab view (18.13). draw_group_frame() by
  /// default, as in Haiku.
  /// \since Interface version 7.
  /// \param context What to draw with (DrawContext), valid for this call only.
  /// \param rect The area of the frame, in the view's coordinates; on return
  /// the area inside the border drawn, for the background.
  /// \param base The base color the look derives its shades from, usually the
  /// panel background.
  /// \param borders The sides to draw; the others are left open.
  virtual void draw_tab_content_frame(DrawContext& context, gfx::Rect& rect,
                                      const gfx::Color& base,
                                      BorderFlags borders = all_borders) const;

  /// The size of a slider's block thumb, pixel counts (18.14). std::nullopt by
  /// default: Haiku's, 18 along the bar and 8 more than the bar across it.
  /// \since Interface version 8.
  /// \param text The text system whose plain font the look measures with.
  /// \param orientation Whether the slider is horizontal or vertical.
  /// \return The thumb's size in pixels; std::nullopt for Haiku's (the
  /// default).
  [[nodiscard]] virtual std::optional<gfx::Size> slider_thumb_size(
      const text::TextSystem& text, layout::Orientation orientation) const;
  /// The size of a switch without its label, pixel counts (18.14). By default
  /// 2 more than the plain font's line (ascent and descent, rounded up) high,
  /// and twice that wide.
  /// \since Interface version 8.
  /// \param text The text system whose plain font the look measures with.
  /// \return The size of the switch in pixels.
  [[nodiscard]] virtual gfx::Size switch_size(
      const text::TextSystem& text) const;
  /// A switch (Switch, 18.14), on with ControlState::activated. By default a
  /// slider's bar (draw_slider_bar(), filled when on) with its thumb
  /// (draw_slider_thumb()) at the end.
  /// \since Interface version 8.
  /// \param context What to draw with (DrawContext), valid for this call only.
  /// \param rect The area of the switch, in the view's coordinates; nothing is
  /// drawn if it is empty.
  /// \param base The base color the look derives its shades from, usually the
  /// panel background.
  /// \param flags The state to draw (ControlState): activated when on,
  /// disabled, focused, clicked.
  virtual void draw_switch(DrawContext& context, gfx::Rect& rect,
                           const gfx::Color& base,
                           ControlStateFlags flags) const;
  /// Whether a spinner's two buttons are one stepper, up above down, instead of
  /// side by side (18.14). False by default, as in Haiku.
  /// \since Interface version 8.
  /// \return true for a stepper, false for buttons side by side (the default).
  [[nodiscard]] virtual bool has_stepper() const;
  /// One half of a stepper, \a direction ArrowDirection::up or
  /// ArrowDirection::down (18.14). By default a button's background
  /// (draw_button_background()) with an arrow (draw_arrow_shape()).
  /// \since Interface version 8.
  /// \param context What to draw with (DrawContext), valid for this call only.
  /// \param rect The area of the half, in the view's coordinates; the look may
  /// change it.
  /// \param base The base color the look derives its shades from, usually the
  /// panel background.
  /// \param flags The state to draw (ControlState), e.g. disabled, focused or
  /// clicked.
  /// \param direction ArrowDirection::up for the upper half,
  /// ArrowDirection::down for the lower.
  virtual void draw_stepper_button(DrawContext& context, gfx::Rect& rect,
                                   const gfx::Color& base,
                                   ControlStateFlags flags,
                                   ArrowDirection direction) const;

  /// Whether scroll bars lie over the content they scroll, shown only while it
  /// scrolls or the mouse is on them (18.15), unless the application chose a
  /// style (ScrollBarInfo::style). False by default: beside it, always shown,
  /// as in Haiku.
  /// \since Interface version 9.
  /// \return true for scroll bars over the content, false for scroll bars
  /// beside it (the default).
  [[nodiscard]] virtual bool scroll_bars_overlay() const;
  /// A scroll bar over its content while it is shown (18.15): its \a bar, its
  /// \a thumb, at \a opacity (1 shown, less while it fades out); with
  /// ControlState::hover while the mouse is on it. By default the thumb
  /// (draw_scroll_bar_thumb()).
  /// \since Interface version 9.
  /// \param context What to draw with (DrawContext), valid for this call only.
  /// \param bar The scroll bar's whole area, in the view's coordinates; not
  /// drawn by default.
  /// \param thumb The thumb's area, in the view's coordinates.
  /// \param base The base color the look derives its shades from, usually the
  /// panel background.
  /// \param flags The state to draw (ControlState), e.g. disabled, focused or
  /// clicked.
  /// \param orientation Whether the scroll bar is horizontal or vertical.
  /// \param opacity How visible the scroll bar is, from 0 (hidden: nothing is
  /// drawn by default) to 1.
  virtual void draw_overlay_scroll_bar(DrawContext& context, gfx::Rect bar,
                                       gfx::Rect thumb, const gfx::Color& base,
                                       ControlStateFlags flags,
                                       layout::Orientation orientation,
                                       float opacity) const;

  /// The radius of an open menu's corners (18.16): its window is transparent
  /// there and the menu cut to them, where the platform has transparent
  /// windows. 0 by default: square, as in Haiku.
  /// \since Interface version 10.
  /// \return The radius in logical pixels; 0 (square) by default.
  [[nodiscard]] virtual float menu_corner_radius() const;

  /// How far an open menu's shadow reaches beyond the menu on each side
  /// (18.16): its window is that much larger, transparent, and takes the mouse
  /// only on the menu, where the platform has transparent windows. None by
  /// default: no shadow, as in Haiku.
  /// \since Interface version 11.
  /// \return How far the shadow reaches on each side, in logical pixels; 0 on
  /// every side by default.
  [[nodiscard]] virtual Insets menu_shadow_insets() const;
  /// The shadow around an open menu at \a menu, within menu_shadow_insets() of
  /// it, drawn before the menu. With DrawContext::materials the menu is a
  /// material (18.20) and the shadow must stay beside it: under it, it would
  /// show through. Nothing by default.
  /// \since Interface version 11.
  /// \param context What to draw with (DrawContext), valid for this call only.
  /// \param menu The menu's area, in the coordinates of its window, which is
  /// larger by menu_shadow_insets().
  virtual void draw_menu_shadow(DrawContext& context, gfx::Rect menu) const;

  /// Whether the lists (ListView, OutlineListView, ColumnListView) draw a
  /// selected row's background through the look (draw_list_row()),
  /// across the whole row, and StringItem no
  /// longer fills its own (18.17). False by default: the items and the column
  /// list fill their selection, as in Haiku.
  /// \since Interface version 12.
  /// \return true if the look draws the selected rows, false if the items do
  /// (the default).
  [[nodiscard]] virtual bool list_rows_by_look() const;

  /// The background of a list's \a row on \a base (the list's color) when
  /// list_rows_by_look() (18.17): with ControlState::activated when it is
  /// selected, ControlState::focused while the list has the focus in the active
  /// window; \a kind lets a look draw the rows of each kind of list
  /// differently. By default the selected row filled with
  /// ColorRole::list_selected_background.
  /// \since Interface version 13.
  /// \param context What to draw with (DrawContext), valid for this call only.
  /// \param row The row's area, as wide as the list, in the list's coordinates.
  /// \param base The list's background color.
  /// \param flags activated for a selected row, focused while the list has the
  /// focus in the active window, selected_below if the next row is selected
  /// too.
  /// \param kind The kind of list.
  virtual void draw_list_row(DrawContext& context, gfx::Rect row,
                             const gfx::Color& base, ControlStateFlags flags,
                             ListKind kind) const;

  /// The height of a list's row whose content needs \a height (18.17):
  /// StringItem, ListItem's update() and ColumnListView's rows take it, and
  /// StringItem centers its text in the extra space. By default \a height, as
  /// in Haiku.
  /// \since Interface version 14.
  /// \param height The height the row's content needs, in logical pixels.
  /// \return The row's height in logical pixels; \a height by default.
  [[nodiscard]] virtual float list_row_height(float height) const;
  /// How far StringItem's text begins from the left of its row in a list of
  /// \a kind (18.17). By default default_label_spacing(), as in Haiku.
  /// \since Interface version 14.
  /// \param text The text system whose plain font the look measures with.
  /// \param kind The kind of list.
  /// \return The inset in logical pixels; default_label_spacing() by default.
  [[nodiscard]] virtual float list_row_text_inset(const text::TextSystem& text,
                                                  ListKind kind) const;
  /// The height of a column list's titles, whose text needs \a height with
  /// Haiku's space around it (18.17). By default \a height.
  /// \since Interface version 14.
  /// \param height The height the titles' text needs with Haiku's space around
  /// it, in logical pixels.
  /// \return The titles' height in logical pixels; \a height by default.
  [[nodiscard]] virtual float column_title_height(float height) const;
  /// The background of a column list's titles on \a base (its
  /// header_background): first of all of them in \a rect, then of a pressed
  /// title's in its own with ControlState::clicked (18.17). By default
  /// draw_button_background(), as in Haiku.
  /// \since Interface version 14.
  /// \param context What to draw with (DrawContext), valid for this call only.
  /// \param rect The area of all titles, or of the pressed title, in the title
  /// view's coordinates.
  /// \param base The list's header_background color.
  /// \param flags clicked for a pressed title.
  virtual void draw_column_title_background(DrawContext& context,
                                            gfx::Rect rect,
                                            const gfx::Color& base,
                                            ControlStateFlags flags) const;
  /// A line of a column list's titles, in the list's colors \a line
  /// (separator_line) and \a light (separator_border), 18.17:
  /// layout::Orientation::vertical after the title in \a rect,
  /// layout::Orientation::horizontal below all titles in \a rect, drawn last.
  /// By default Haiku's: after a title a \a line and a \a light pixel wide line
  /// down to the last pixel row, below all titles a pixel high \a line.
  /// \since Interface version 14.
  /// \param context What to draw with (DrawContext), valid for this call only.
  /// \param rect The area of a title (vertical) or of all titles (horizontal),
  /// in the title view's coordinates.
  /// \param line The color of the line, the list's separator_line.
  /// \param light The color of the light line beside it, the list's
  /// separator_border.
  /// \param orientation vertical for the line after a title, horizontal for the
  /// line below all titles.
  virtual void draw_column_title_separator(
      DrawContext& context, gfx::Rect rect, const gfx::Color& line,
      const gfx::Color& light, layout::Orientation orientation) const;
  /// Where in the column \a title the indicator of a sort column goes; the
  /// title's text ends left of it. Empty where the title has no room for it. By
  /// default 7 pixels square, 4 from the right, centered vertically, in titles
  /// wider than 15 pixels, as in Haiku (18.17).
  /// \since Interface version 14.
  /// \param title The column title's area, in the title view's coordinates.
  /// \return The indicator's area in the same coordinates; an empty rectangle
  /// if the title has no room for it.
  [[nodiscard]] virtual gfx::Rect sort_indicator_frame(gfx::Rect title) const;
  /// The indicator of a sort column in \a rect, on \a base: \a ascending or
  /// not, \a primary for the column sorted by first (18.17). By default Haiku's
  /// arrow up or down (draw_arrow_shape()), darkened by darken4_tint for the
  /// primary column, else by darken2_tint.
  /// \since Interface version 14.
  /// \param context What to draw with (DrawContext), valid for this call only.
  /// \param rect The indicator's area, from sort_indicator_frame().
  /// \param base The color behind the indicator.
  /// \param ascending true for an ascending sort, false for a descending one.
  /// \param primary true for the column sorted by first, false for a secondary
  /// one.
  virtual void draw_sort_indicator(DrawContext& context, gfx::Rect rect,
                                   const gfx::Color& base, bool ascending,
                                   bool primary) const;
  /// Whether the title of the column sorted by first is drawn in the bold face
  /// of the titles' font (18.17). False by default.
  /// \since Interface version 14.
  /// \return true to draw that title bold, false for the regular face (the
  /// default).
  [[nodiscard]] virtual bool bold_sorted_column_title() const;
  /// The margins around the label of an item in a menu
  /// (Menu::set_item_margins(), 18.16); the left one holds the item's mark.
  /// Haiku's by default: default_label_spacing() times 2.3 left, a third of it
  /// on top, ten thirds right, rounded up.
  /// \since Interface version 15.
  /// \param text The text system whose plain font the look measures with.
  /// \return The margins in logical pixels.
  [[nodiscard]] virtual Insets menu_item_margins(
      const text::TextSystem& text) const;
  /// The mark of a marked menu item in \a margin, the item's left margin over
  /// its height, in \a color (the label's, tinted); \a flags has
  /// ControlState::disabled for a disabled item, ControlState::activated for a
  /// selected one (18.16). Haiku's check mark by default: a polyline of 2 in a
  /// square of the margin's middle part.
  /// \since Interface version 15.
  /// \param context What to draw with (DrawContext), valid for this call only.
  /// \param margin The item's left margin over its height, in the menu's
  /// coordinates.
  /// \param color The color of the mark.
  /// \param flags disabled for a disabled item, activated for a selected one;
  /// not used by default.
  virtual void draw_menu_item_mark(DrawContext& context,
                                   const gfx::Rect& margin,
                                   const gfx::Color& color,
                                   ControlStateFlags flags) const;
  /// Whether a column list draws a line below each row
  /// (ColumnListViewColor::row_divider, 18.17). True by default, as Haiku.
  /// \since Interface version 17.
  /// \return true to draw a line below each row (the default), false for none.
  [[nodiscard]] virtual bool column_row_dividers() const;
  /// The color a text view fills its selection with, the text keeping its
  /// colors, in \a palette; \a flags has ControlState::focused while the view
  /// has the focus in the active window. std::nullopt by default: Haiku's
  /// inversion of the background and the text (18.18). A translucent color lies
  /// over the view's background (since interface version 29).
  /// \since Interface version 18.
  /// \param palette The text view's palette.
  /// \param flags focused while the text view has the focus in the active
  /// window.
  /// \return The selection's color; std::nullopt for Haiku's inversion (the
  /// default).
  [[nodiscard]] virtual std::optional<gfx::Color> text_selection_background(
      const Palette& palette, ControlStateFlags flags) const;
  /// Whether a menu field fills its label with menu_selected_background while
  /// its menu is open, as BeOS R5 and Haiku do (18.18). True by default.
  /// \since Interface version 18.
  /// \return true to highlight the label (the default), false to leave it as it
  /// is.
  [[nodiscard]] virtual bool highlights_menu_field_label() const;

  /// The color a list of \a kind fills its whole area with before its rows, and
  /// on which the look draws them (18.17); std::nullopt by default: the list's
  /// view color, as in Haiku. ListView and OutlineListView ask, the latter
  /// also for the base of its latches; ColumnListView does not ask and takes
  /// its background from its own colors, so ListKind::columns never comes.
  /// \since Interface version 19.
  /// \param palette The list's palette.
  /// \param kind The kind of list: ListKind::list, outline, sidebar_list or
  /// sidebar_outline.
  /// \return The background color; std::nullopt for the list's view color (the
  /// default).
  [[nodiscard]] virtual std::optional<gfx::Color> list_background(
      const Palette& palette, ListKind kind) const;
  /// The text color of a row of a list of \a kind in the state \a flags
  /// (18.17), as for draw_list_row(); the lists dim a disabled item's
  /// themselves. By default list_selected_item_text when selected, else
  /// list_item_text, whatever the focus.
  /// \since Interface version 19.
  /// \param palette The palette to take the colors from.
  /// \param flags The row's state, as for draw_list_row().
  /// \param kind The kind of list.
  /// \return The color of the row's text.
  [[nodiscard]] virtual gfx::Color list_item_text_color(const Palette& palette,
                                                        ControlStateFlags flags,
                                                        ListKind kind) const;
  /// The latch of a row with children in \a rect, of a list of \a kind
  /// (18.17): \a expanded or not, ControlState::clicked while pressed. By
  /// default Haiku's arrow (draw_arrow_shape()), right or down, darkened by
  /// darken4_tint on a light \a base (lightened by lighten2_tint on a dark
  /// one), at the darkest (lightest) while pressed.
  /// \since Interface version 19.
  /// \param context What to draw with (DrawContext), valid for this call only.
  /// \param rect The latch's area, in the list's coordinates.
  /// \param base The list's background color.
  /// \param expanded true for an expanded row, false for a collapsed one.
  /// \param flags clicked while the latch is pressed; only ColumnListView
  /// passes it, the outline lists pass no flags.
  /// \param kind The kind of list: ListKind::outline, sidebar_outline or
  /// columns.
  virtual void draw_list_latch(DrawContext& context, gfx::Rect rect,
                               const gfx::Color& base, bool expanded,
                               ControlStateFlags flags, ListKind kind) const;

  /// Where an outline list of \a kind (ListKind::outline, sidebar_outline)
  /// places the latch and the item of a \a row at \a level (18.17), with or
  /// without children. By default Haiku's: the latch square, as wide as the
  /// plain font's size and one more, \a level times default_item_spacing() in,
  /// in the row's middle; the item from its right edge (inclusive).
  /// \since Interface version 20.
  /// \param text The text system whose plain font the look measures with.
  /// \param row The row's area, in the list's coordinates.
  /// \param level The row's outline level, 0 for the top level.
  /// \param kind ListKind::outline or ListKind::sidebar_outline.
  /// \return Where the latch goes and where the item's drawing begins, in the
  /// list's coordinates.
  [[nodiscard]] virtual OutlineRowLayout outline_row(
      const text::TextSystem& text, gfx::Rect row, std::int32_t level,
      ListKind kind) const;

  /// The size of a color well (ColorWell, 18.19) in \a style. By default a
  /// button's height (the plain font's line and 6), twice as wide; the expanded
  /// style a square button more.
  /// \since Interface version 21.
  /// \param text The text system whose plain font the look measures with.
  /// \param style The style of the color well.
  /// \return The size in logical pixels.
  [[nodiscard]] virtual gfx::Size color_well_size(const text::TextSystem& text,
                                                  ColorWellStyle style) const;
  /// A color well showing \a color in \a rect on \a base (18.19):
  /// ControlState::activated while its picker is open, clicked while pressed,
  /// focused, disabled. By default as Haiku's buttons: standard a button with
  /// the color inside its frame, minimal the color with a line around it,
  /// expanded the color in a button and a button with an arrow down beside it;
  /// pressed or activated the buttons are pressed.
  /// \since Interface version 21.
  /// \param context What to draw with (DrawContext), valid for this call only.
  /// \param rect The color well's area, in the view's coordinates; nothing is
  /// drawn if it is empty or not finite.
  /// \param base The base color the look derives its shades from, usually the
  /// panel background.
  /// \param color The color to show; drawn at half its opacity while disabled
  /// by default.
  /// \param style The style of the color well.
  /// \param flags activated while the picker is open, clicked while pressed,
  /// focused, disabled.
  virtual void draw_color_well(DrawContext& context, gfx::Rect rect,
                               const gfx::Color& base, const gfx::Color& color,
                               ColorWellStyle style,
                               ControlStateFlags flags) const;

  /// Whether the look wants \a material behind what it draws on it (18.20), and
  /// the color it draws over it then: where the platform has materials, a menu
  /// gets one, and DrawContext::materials while it and its shadow are drawn.
  /// std::nullopt (none) by default.
  /// \since Interface version 22.
  /// \param material The material the platform can draw, e.g. behind a menu.
  /// \param palette The palette to take the tint from.
  /// \return The color to draw over the material; std::nullopt for no material
  /// (the default).
  [[nodiscard]] virtual std::optional<gfx::Color> material_tint(
      Material material, const Palette& palette) const;

  /// The room a check box or radio button keeps around its box for the focus
  /// ring (18.14): the box lies that far in from the control's left and at
  /// least that far from its top, and the control grows to match. None by
  /// default (Haiku's box at the left edge, 2 from the top).
  /// \since Interface version 23.
  /// \param text The text system whose plain font the look measures with.
  /// \return The room on each side, in logical pixels; 0 on every side by
  /// default.
  [[nodiscard]] virtual Insets mark_focus_insets(
      const text::TextSystem& text) const;

  /// The background of a title in a menu bar whose menu is open or which is
  /// selected with the keys (widgets::MenuBar; 18.16). By default that of a
  /// menu's selected item (draw_menu_item_background()), as in Haiku. The items
  /// of a menu field are drawn as a menu's.
  /// \since Interface version 28.
  /// \param context What to draw with (DrawContext), valid for this call only.
  /// \param rect The area of the title, in the view's coordinates; the look may
  /// change it.
  /// \param base The base color the look derives its shades from, the
  /// background of selected menu items.
  /// \param flags The state to draw (ControlState): activated.
  virtual void draw_menu_bar_item_background(DrawContext& context,
                                             gfx::Rect& rect,
                                             const gfx::Color& base,
                                             ControlStateFlags flags) const;
  /// The color of the text of such a title (18.16). By default
  /// ColorRole::menu_selected_item_text.
  /// \since Interface version 28.
  /// \param palette The palette of the window the menu bar is in.
  /// \return The text color.
  [[nodiscard]] virtual gfx::Color menu_bar_item_text_color(
      const Palette& palette) const;
  /// The surface of the content of a tab view (18.11), as group_background() is
  /// a box's: the views on the tabs' pages get it as their panel background,
  /// and draw_tab_content_frame() draws it. By default group_background().
  /// \since Interface version 28.
  /// \param palette The window's palette.
  /// \return The color to fill the content with; std::nullopt for none.
  [[nodiscard]] virtual std::optional<gfx::Color> tab_background(
      const Palette& palette) const;
  /// Puts the label of a box with a surface (group_background()) inside the
  /// frame (18.11): the room left of, above and right of the label, from the
  /// box's edges, and below it, to the content. std::nullopt by default: the
  /// label is above the surface.
  /// \since Interface version 28.
  /// \param text The text system whose plain font the look measures with.
  /// \return The room around the label, in logical pixels; std::nullopt for a
  /// label above the surface.
  [[nodiscard]] virtual std::optional<Insets> group_label_insets(
      const text::TextSystem& text) const;
  /// Puts a spinner's two buttons inside the frame of its field (18.14): how
  /// far they lie from its top, right and bottom edge (left is not used). The
  /// frame (draw_text_control_border()) then goes around the text and the
  /// buttons, and draw_spinner_button() draws them. std::nullopt by default:
  /// the buttons are beside the field, as in Haiku. A look with a stepper
  /// (has_stepper()) is not asked.
  /// \since Interface version 28.
  /// \param text The text system whose plain font the look measures with.
  /// \return The room around the buttons, in logical pixels; std::nullopt for
  /// buttons beside the field.
  [[nodiscard]] virtual std::optional<Insets> spinner_button_insets(
      const text::TextSystem& text) const;
  /// The background of a spinner's button inside the field's frame
  /// (spinner_button_insets(); 18.14), over which the spinner draws the sign or
  /// arrow. By default a button's background (draw_button_background()).
  /// \since Interface version 28.
  /// \param context What to draw with (DrawContext), valid for this call only.
  /// \param rect The area of the button, in the view's coordinates; on return
  /// the area for the sign.
  /// \param base The base color the look derives its shades from, the
  /// background of controls.
  /// \param flags The state to draw (ControlState): is_control, activated while
  /// pressed, hover, disabled, and focused while the field has the focus, so
  /// that the look can go on with its focus ring where the button covers it.
  /// \param borders The sides at the field's frame: top and bottom, and right
  /// for the button at the end.
  virtual void draw_spinner_button(DrawContext& context, gfx::Rect& rect,
                                   const gfx::Color& base,
                                   ControlStateFlags flags,
                                   BorderFlags borders) const;

  /// The background of the text in a text field and a spinner (18.13): the
  /// text view fills itself with it, and the margin around it is the look's
  /// (draw_text_control_border()). std::nullopt by default, as in Haiku:
  /// ColorRole::document_background, mixed with \a panel while the field is
  /// disabled, and in the tone of ColorRole::failure while it is invalid.
  /// \since Interface version 29.
  /// \param palette The application's palette.
  /// \param panel The color around the field, for a look whose fields let it
  /// shine through.
  /// \param flags The field's state: disabled, invalid; nothing else.
  /// \return The color, opaque; std::nullopt for Haiku's.
  [[nodiscard]] virtual std::optional<gfx::Color> text_control_background(
      const Palette& palette, const gfx::Color& panel,
      ControlStateFlags flags) const;
  /// The role of the font a button (widgets::Button) measures and draws its
  /// label in, unless the program sets a font. text::FontRole::plain by
  /// default, as in Haiku.
  /// \since Interface version 29.
  /// \return The font role.
  [[nodiscard]] virtual text::FontRole button_font_role() const;
  /// The role of the font a box (widgets::GroupBox) measures and draws its
  /// label in, unless the program sets a font. text::FontRole::bold by default,
  /// as in Haiku.
  /// \since Interface version 29.
  /// \return The font role.
  [[nodiscard]] virtual text::FontRole group_label_font_role() const;
  /// The role of the font of the titles of a ColumnListView (18.17), unless
  /// the program sets a font. text::FontRole::plain by default, as in Haiku;
  /// bold_sorted_column_title() makes the title of the primary sort column bold
  /// in any case.
  /// \since Interface version 29.
  /// \return The font role.
  [[nodiscard]] virtual text::FontRole column_title_font_role() const;
  /// The color of the titles of a ColumnListView (18.17), unless the program
  /// sets ColumnListViewColor::header_text. ColorRole::panel_text by default.
  /// \since Interface version 29.
  /// \param palette The window's palette.
  /// \return The text color.
  [[nodiscard]] virtual gfx::Color column_title_text_color(
      const Palette& palette) const;
  /// The room a button (widgets::Button) keeps around its frame for a focus
  /// ring outside it (18.14), as mark_focus_insets() does for a check box: the
  /// button grows by it, and its frame, background and label lie inside. None
  /// by default. With room on any side the button calls
  /// draw_button_focus_ring() while it has the focus, and draws its frame and
  /// background without ControlState::focused.
  /// \since Interface version 29.
  /// \param text The text system whose plain font the look measures with.
  /// \param flags default_button for the window's default button, which may
  /// need more room than others; nothing else.
  /// \return The room on each side, in logical pixels; 0 on every side by
  /// default.
  [[nodiscard]] virtual Insets button_focus_insets(
      const text::TextSystem& text, ControlStateFlags flags) const;
  /// The focus ring of a button in the room of button_focus_insets() (18.14),
  /// drawn over its frame and background and under its label. Nothing by
  /// default.
  /// \since Interface version 29.
  /// \param context What to draw with (DrawContext), valid for this call only.
  /// \param rect The button's frame with the room around it, in the view's
  /// coordinates.
  /// \param base The base color the look derives its shades from, the
  /// background of controls.
  /// \param flags The state to draw (ControlState), with focused.
  virtual void draw_button_focus_ring(DrawContext& context,
                                      const gfx::Rect& rect,
                                      const gfx::Color& base,
                                      ControlStateFlags flags) const;

 protected:
  /// The frame of a button, for every overload of draw_button_frame(). A look
  /// whose corners have a fixed shape ignores \a radii.
  /// \param context What to draw with (DrawContext), valid for this call only.
  /// \param rect The area to draw in, in the view's coordinates; on return
  /// the area inside the border drawn, for the background.
  /// \param radii The radius of each corner, in logical pixels; std::nullopt
  /// for the look's own.
  /// \param base The base color the look derives its shades from, usually the
  /// panel background.
  /// \param background The color around the frame, which its outer edge blends
  /// into.
  /// \param flags The state to draw (ControlState), e.g. disabled, focused or
  /// clicked.
  /// \param borders The sides to draw; the others are left open.
  virtual void do_draw_button_frame(DrawContext& context, gfx::Rect& rect,
                                    const std::optional<gfx::Radii>& radii,
                                    const gfx::Color& base,
                                    const gfx::Color& background,
                                    ControlStateFlags flags,
                                    BorderFlags borders) const = 0;

  /// The background of a button, for every overload of
  /// draw_button_background().
  /// \param context What to draw with (DrawContext), valid for this call only.
  /// \param rect The area to draw in, in the view's coordinates; the look may
  /// change it, as Haiku's do.
  /// \param radii The radius of each corner, in logical pixels; std::nullopt
  /// for the look's own.
  /// \param base The base color the look derives its shades from, usually the
  /// panel background.
  /// \param flags The state to draw (ControlState), e.g. disabled, focused or
  /// clicked.
  /// \param borders The sides to draw; the others are left open.
  /// \param orientation The direction of the button's gradient: horizontal for
  /// a button that is wider than high.
  virtual void do_draw_button_background(
      DrawContext& context, gfx::Rect& rect,
      const std::optional<gfx::Radii>& radii, const gfx::Color& base,
      ControlStateFlags flags, BorderFlags borders,
      layout::Orientation orientation) const = 0;

  /// The background of a button with a pop-up marker, for every overload of
  /// draw_button_with_pop_up_background().
  /// \param context What to draw with (DrawContext), valid for this call only.
  /// \param rect The area to draw in, in the view's coordinates; the look may
  /// change it, as Haiku's do.
  /// \param radii The radius of each corner, in logical pixels; std::nullopt
  /// for the look's own.
  /// \param base The base color the look derives its shades from, usually the
  /// panel background.
  /// \param flags The state to draw (ControlState), e.g. disabled, focused or
  /// clicked.
  /// \param borders The sides to draw; the others are left open.
  /// \param orientation The direction of the button's gradient: horizontal for
  /// a button that is wider than high.
  virtual void do_draw_button_with_pop_up_background(
      DrawContext& context, gfx::Rect& rect,
      const std::optional<gfx::Radii>& radii, const gfx::Color& base,
      ControlStateFlags flags, BorderFlags borders,
      layout::Orientation orientation) const = 0;

  /// The frame of a menu field, for every overload of draw_menu_field_frame().
  /// \param context What to draw with (DrawContext), valid for this call only.
  /// \param rect The area to draw in, in the view's coordinates; on return
  /// the area inside the border drawn, for the background.
  /// \param radii The radius of each corner, in logical pixels; std::nullopt
  /// for the look's own.
  /// \param base The base color the look derives its shades from, usually the
  /// panel background.
  /// \param background The color around the frame, which its outer edge blends
  /// into.
  /// \param flags The state to draw (ControlState), e.g. disabled, focused or
  /// clicked.
  /// \param borders The sides to draw; the others are left open.
  virtual void do_draw_menu_field_frame(DrawContext& context, gfx::Rect& rect,
                                        const std::optional<gfx::Radii>& radii,
                                        const gfx::Color& base,
                                        const gfx::Color& background,
                                        ControlStateFlags flags,
                                        BorderFlags borders) const = 0;

  /// The background of a menu field, with a pop-up indicator if
  /// \a popup_indicator, for the overloads of draw_menu_field_background() that
  /// take one.
  /// \param context What to draw with (DrawContext), valid for this call only.
  /// \param rect The area to draw in, in the view's coordinates; the look may
  /// change it, as Haiku's do.
  /// \param radii The radius of each corner, in logical pixels; std::nullopt
  /// for the look's own.
  /// \param base The base color the look derives its shades from, usually the
  /// panel background.
  /// \param popup_indicator Whether to draw the pop-up indicator at the right.
  /// \param flags The state to draw (ControlState), e.g. disabled, focused or
  /// clicked.
  virtual void do_draw_menu_field_background(
      DrawContext& context, gfx::Rect& rect,
      const std::optional<gfx::Radii>& radii, const gfx::Color& base,
      bool popup_indicator, ControlStateFlags flags) const = 0;

  /// The background of a menu field without indicator, for the overload of
  /// draw_menu_field_background() that takes the sides to draw.
  /// \param context What to draw with (DrawContext), valid for this call only.
  /// \param rect The area to draw in, in the view's coordinates; the look may
  /// change it, as Haiku's do.
  /// \param base The base color the look derives its shades from, usually the
  /// panel background.
  /// \param flags The state to draw (ControlState), e.g. disabled, focused or
  /// clicked.
  /// \param borders The sides to draw; the others are left open.
  virtual void do_draw_plain_menu_field_background(
      DrawContext& context, gfx::Rect& rect, const gfx::Color& base,
      ControlStateFlags flags, BorderFlags borders) const = 0;
};

}  // namespace ngui::look
