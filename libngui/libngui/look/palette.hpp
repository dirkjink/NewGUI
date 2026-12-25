// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

/// \file
/// \brief Palette: the system colors, by ColorRole, and tint_color().

#include <libngui/export.hpp>
#include <libngui/gfx/color.hpp>

#include <array>
#include <cstddef>
#include <cstdint>

namespace ngui::look {

/// The system colors (Haiku's color_which), the roles a Palette assigns colors
/// to. The order follows Haiku's table of default colors.
enum class ColorRole : std::uint8_t {
  panel_background,  ///< B_PANEL_BACKGROUND_COLOR
  menu_background,   ///< B_MENU_BACKGROUND_COLOR
  window_tab,        ///< B_WINDOW_TAB_COLOR
  /// B_KEYBOARD_NAVIGATION_COLOR
  /// * (B_NAVIGATION_BASE_COLOR)
  keyboard_navigation,
  desktop,                   ///< B_DESKTOP_COLOR
  menu_selected_background,  ///< B_MENU_SELECTED_BACKGROUND_COLOR
  menu_item_text,            ///< B_MENU_ITEM_TEXT_COLOR
  menu_selected_item_text,   ///< B_MENU_SELECTED_ITEM_TEXT_COLOR
  menu_selected_border,      ///< B_MENU_SELECTED_BORDER_COLOR
  panel_text,                ///< B_PANEL_TEXT_COLOR
  document_background,       ///< B_DOCUMENT_BACKGROUND_COLOR
  document_text,             ///< B_DOCUMENT_TEXT_COLOR
  control_background,        ///< B_CONTROL_BACKGROUND_COLOR
  control_text,              ///< B_CONTROL_TEXT_COLOR
  control_border,            ///< B_CONTROL_BORDER_COLOR
  control_highlight,         ///< B_CONTROL_HIGHLIGHT_COLOR
  navigation_pulse,          ///< B_NAVIGATION_PULSE_COLOR
  shine,                     ///< B_SHINE_COLOR
  shadow,                    ///< B_SHADOW_COLOR
  tool_tip_background,       ///< B_TOOL_TIP_BACKGROUND_COLOR
  tool_tip_text,             ///< B_TOOL_TIP_TEXT_COLOR
  window_text,               ///< B_WINDOW_TEXT_COLOR
  window_inactive_tab,       ///< B_WINDOW_INACTIVE_TAB_COLOR
  window_inactive_text,      ///< B_WINDOW_INACTIVE_TEXT_COLOR
  window_border,             ///< B_WINDOW_BORDER_COLOR
  window_inactive_border,    ///< B_WINDOW_INACTIVE_BORDER_COLOR
  control_mark,              ///< B_CONTROL_MARK_COLOR
  list_background,           ///< B_LIST_BACKGROUND_COLOR
  list_selected_background,  ///< B_LIST_SELECTED_BACKGROUND_COLOR
  list_item_text,            ///< B_LIST_ITEM_TEXT_COLOR
  list_selected_item_text,   ///< B_LIST_SELECTED_ITEM_TEXT_COLOR
  scroll_bar_thumb,          ///< B_SCROLL_BAR_THUMB_COLOR
  link_text,                 ///< B_LINK_TEXT_COLOR
  link_hover,                ///< B_LINK_HOVER_COLOR
  link_visited,              ///< B_LINK_VISITED_COLOR
  link_active,               ///< B_LINK_ACTIVE_COLOR
  status_bar,                ///< B_STATUS_BAR_COLOR
  success,                   ///< B_SUCCESS_COLOR
  failure                    ///< B_FAILURE_COLOR
};

/// The number of ColorRole values.
inline constexpr std::size_t color_role_count =
    static_cast<std::size_t>(ColorRole::failure) + 1;

/// The system colors a look and self-drawing views take their colors from
/// (specification 18.1, L3), the counterpart of Haiku's ui_color(). A value
/// type: a look gets the palette through its DrawContext, a view the colors of
/// its UI colors (View::set_view_color()) from the palette of the frame it is
/// drawn in. current() is what the application shows; a change sends
/// msg_colors_updated (B_COLORS_UPDATED) to every window.
class LIBNGUI_EXPORT Palette {
 public:
  /// Haiku's default light colors (not get_default(), which would read as the
  /// palette shown now, current(); the counterpart of dark(); API consistency
  /// analysis 2026-12-16T15-02-14, finding 69).
  /// \return The light palette, valid for the lifetime of the process.
  [[nodiscard]] static const Palette& light();
  /// Haiku's default dark colors (_kDefaultColorsDark).
  /// \return The dark palette, valid for the lifetime of the process.
  [[nodiscard]] static const Palette& dark();
  /// The application's colors now, Haiku's ui_color(): light or dark as
  /// Application::color_scheme() says, light() until set. From any
  /// thread.
  /// \return A copy of the application's palette.
  [[nodiscard]] static Palette current();
  /// Makes \a palette the application's colors; every window hears
  /// msg_colors_updated and draws anew. From any thread.
  /// \param palette The new colors; copied.
  static void set_current(const Palette& palette);

  /// The color for \a which.
  /// \param which The role whose color to return.
  /// \return The color of \a which; for a value out of the enum, a
  /// programming error that asserts, transparent black.
  [[nodiscard]] gfx::Color get(ColorRole which) const;
  /// Changes the color for \a which.
  /// \param which The role whose color to change; a value out of the enum
  /// asserts and changes nothing.
  /// \param color The new color; its components are clamped to `[0, 1]`
  /// (gfx::Color::normalized()), and a color with a component that is not a
  /// number changes nothing.
  void set(ColorRole which, const gfx::Color& color);

  /// The same colors.
  /// \param other The palette to compare with.
  /// \return true if every role has exactly the same color in both.
  bool operator==(const Palette& other) const = default;
  /// Its panel background is dark, as Haiku's rgb_color::IsDark().
  /// \return true if the perceived brightness of the panel background is at
  /// most 127 of 255.
  [[nodiscard]] bool is_dark() const;
  /// These colors with \a accent as the status bar color and the colors Haiku's
  /// Appearance preferences derive from it: control highlight, control mark,
  /// keyboard navigation (the focus and selection of controls).
  /// \param accent The accent color, the new status bar color; normalized as
  /// by set().
  /// \return A copy of this palette with the accent and its derived colors,
  /// or a plain copy if a component of \a accent is not a number; this
  /// palette is unchanged.
  [[nodiscard]] Palette with_accent(const gfx::Color& accent) const;
  /// NewGUI: dark colors computed from light ones, or light from dark: each
  /// color gets the opposite perceived brightness (255 minus its own) and
  /// keeps its hue, so that text stays as readable on its background as it
  /// was. Unchanged are the roles whose meaning is not their brightness: shine
  /// and shadow (swapped, raised edges would look sunken), the desktop, success
  /// and failure, and the accent's roles, those that with_accent() sets.
  /// \return A copy of this palette with inverted brightness; this palette is
  /// unchanged.
  [[nodiscard]] Palette with_inverted_brightness() const;

 private:
  std::array<gfx::Color, color_role_count> colors_ = {};
};

// The tints of Haiku's InterfaceDefs.h, for tint_color(); the comments give
// the result of tint_color() for a component of 216. (Haiku's comments say
// 240 and 232 for the lighten tints, but tint_color() truncates.)
inline constexpr float lighten_max_tint =
    0.0F;  ///< B_LIGHTEN_MAX_TINT: 216 → 255
inline constexpr float lighten2_tint = 0.385F;  ///< B_LIGHTEN_2_TINT: 216 → 239
inline constexpr float lighten1_tint = 0.590F;  ///< B_LIGHTEN_1_TINT: 216 → 231
inline constexpr float no_tint = 1.0F;          ///< B_NO_TINT: 216 → 216
inline constexpr float darken1_tint = 1.147F;   ///< B_DARKEN_1_TINT: 216 → 184
inline constexpr float darken2_tint = 1.295F;   ///< B_DARKEN_2_TINT: 216 → 152
inline constexpr float darken3_tint = 1.407F;   ///< B_DARKEN_3_TINT: 216 → 128
inline constexpr float darken4_tint = 1.555F;   ///< B_DARKEN_4_TINT: 216 → 96
inline constexpr float darken_max_tint = 2.0F;  ///< B_DARKEN_MAX_TINT: 216 → 0
inline constexpr float disabled_label_tint =
    darken3_tint;  ///< B_DISABLED_LABEL_TINT
inline constexpr float highlight_background_tint =
    darken2_tint;  ///< B_HIGHLIGHT_BACKGROUND_TINT
inline constexpr float disabled_mark_tint =
    lighten2_tint;  ///< B_DISABLED_MARK_TINT

/// \a color lightened (tint < 1) or darkened (tint > 1) exactly like Haiku's
/// tint_color(): on 8-bit components, truncated, alpha unchanged. The 8-bit
/// steps are what makes the ported looks pixel-identical to Haiku.
/// \param color The color to tint; a component that is not a number counts
/// as 0.
/// \param tint The tint factor, such as darken1_tint: 1 leaves the color,
/// 0 gives white, 2 black. A tint that is not a number tints nothing, as
/// no_tint.
/// \return The tinted color, with the alpha of \a color.
[[nodiscard]] LIBNGUI_EXPORT gfx::Color tint_color(const gfx::Color& color,
                                                   float tint);

}  // namespace ngui::look
