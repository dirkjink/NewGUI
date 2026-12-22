/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief Shared definitions of the interface kit: orientation, alignment,
/// borders, modifier keys, key codes and icon states.

#include <libngui/export.hpp>
#include <libngui/flags.hpp>

#include <cstdint>

namespace ngui {

// Enumerations of Haiku's InterfaceDefs.h, Alignment.h and Slider.h with the
// same meaning, as enum class (CONVENTION.md, section N2.5).

namespace layout {

/// Horizontal or vertical (Haiku's orientation).
enum class Orientation : std::uint8_t {
  horizontal,  ///< B_HORIZONTAL
  vertical     ///< B_VERTICAL
};

}  // namespace layout

/// The border of a view (Haiku's border_style).
enum class BorderStyle : std::uint8_t {
  plain,  ///< B_PLAIN_BORDER
  fancy,  ///< B_FANCY_BORDER
  none    ///< B_NO_BORDER
};

namespace layout {

/// Horizontal alignment (Haiku's alignment).
enum class HorizontalAlignment : std::int8_t {
  left,           ///< B_ALIGN_LEFT
  right,          ///< B_ALIGN_RIGHT
  center,         ///< B_ALIGN_CENTER
  unset,          ///< B_ALIGN_HORIZONTAL_UNSET
  use_full_width  ///< B_ALIGN_USE_FULL_WIDTH
};

/// Vertical alignment (Haiku's vertical_alignment).
enum class VerticalAlignment : std::int8_t {
  top,             ///< B_ALIGN_TOP
  middle,          ///< B_ALIGN_MIDDLE
  bottom,          ///< B_ALIGN_BOTTOM
  unset,           ///< B_ALIGN_VERTICAL_UNSET
  use_full_height  ///< B_ALIGN_USE_FULL_HEIGHT
};

/// A size that is not set, as Haiku's B_SIZE_UNSET.
inline constexpr float size_unset = -2;

/// A size without limit, as Haiku's B_SIZE_UNLIMITED: 2^30 pixels. Sums that
/// reach it stay at it.
inline constexpr float size_unlimited = static_cast<float>(1024 * 1024 * 1024);

}  // namespace layout

// The bytes of keys that type no text. The namespace is documented with the
// other namespaces, in libngui/docs/libngui.dox.
namespace keys {
inline constexpr char backspace = 0x08;     ///< B_BACKSPACE
inline constexpr char tab = 0x09;           ///< B_TAB
inline constexpr char enter = 0x0a;         ///< B_ENTER, B_RETURN
inline constexpr char space = 0x20;         ///< B_SPACE
inline constexpr char escape = 0x1b;        ///< B_ESCAPE
inline constexpr char left_arrow = 0x1c;    ///< B_LEFT_ARROW
inline constexpr char right_arrow = 0x1d;   ///< B_RIGHT_ARROW
inline constexpr char up_arrow = 0x1e;      ///< B_UP_ARROW
inline constexpr char down_arrow = 0x1f;    ///< B_DOWN_ARROW
inline constexpr char insert = 0x05;        ///< B_INSERT
inline constexpr char del = 0x7f;           ///< B_DELETE
inline constexpr char home = 0x01;          ///< B_HOME
inline constexpr char end = 0x04;           ///< B_END
inline constexpr char page_up = 0x0b;       ///< B_PAGE_UP
inline constexpr char page_down = 0x0c;     ///< B_PAGE_DOWN
inline constexpr char function_key = 0x10;  ///< B_FUNCTION_KEY: F1 to F12

// NewGUI: the key codes in the "key" field of key events are the keys'
// USB HID usage IDs (keyboard page), as SDL's scancodes; independent of
// the keyboard layout.
inline constexpr std::int32_t f10_key_code = 0x43;  ///< F10
/// The Menu (Application) key of PC keyboards.
inline constexpr std::int32_t menu_key_code = 0x65;
}  // namespace keys

namespace layout {

/// Horizontal and vertical alignment together, like Haiku's BAlignment.
struct LIBNGUI_EXPORT Alignment {
  /// Horizontal part.
  layout::HorizontalAlignment horizontal = layout::HorizontalAlignment::unset;
  /// Vertical part.
  layout::VerticalAlignment vertical = layout::VerticalAlignment::unset;

  /// Sets the horizontal part.
  /// \param value The new horizontal part; HorizontalAlignment::unset to unset
  /// it.
  constexpr void set_horizontal(layout::HorizontalAlignment value) {
    horizontal = value;
  }
  /// Sets the vertical part.
  /// \param value The new vertical part; VerticalAlignment::unset to unset it.
  constexpr void set_vertical(layout::VerticalAlignment value) {
    vertical = value;
  }
  /// Whether the horizontal part is set.
  /// \return true unless the horizontal part is HorizontalAlignment::unset.
  [[nodiscard]] constexpr bool is_horizontal_set() const {
    return horizontal != layout::HorizontalAlignment::unset;
  }
  /// Whether the vertical part is set.
  /// \return true unless the vertical part is VerticalAlignment::unset.
  [[nodiscard]] constexpr bool is_vertical_set() const {
    return vertical != layout::VerticalAlignment::unset;
  }
  /// 0 left, 1 right, 0.5 center; -1 unset, -2 full width (Haiku's values of
  /// the enum).
  /// \return The horizontal part as a fraction: 0 left, 1 right, 0.5 center; -1
  /// unset, -2 full width.
  [[nodiscard]] float relative_horizontal() const;
  /// 0 top, 1 bottom, 0.5 middle; -1 unset, -2 full height.
  /// \return The vertical part as a fraction: 0 top, 1 bottom, 0.5 middle; -1
  /// unset, -2 full height.
  [[nodiscard]] float relative_vertical() const;

  /// Both parts equal.
  /// \param other The alignment to compare with.
  /// \return Whether both parts are equal.
  constexpr bool operator==(const layout::Alignment& other) const = default;
};

}  // namespace layout

/// How the width of each button or tab in a row is chosen (Haiku's
/// button_width). What the usual width is, and whether it is a fixed width or
/// a minimum that a wider label exceeds, says the function that takes the
/// value.
enum class ButtonWidth : std::uint8_t {
  as_usual,     ///< B_WIDTH_AS_USUAL: the usual width of such a button or tab.
  from_widest,  ///< B_WIDTH_FROM_WIDEST: all as wide as the widest label.
  from_label    ///< B_WIDTH_FROM_LABEL: each as wide as its label.
};

/// Where a slider draws its hash marks (Haiku's hash_mark_location).
enum class HashMarkLocation : std::uint8_t {
  none = 0,             ///< B_HASH_MARKS_NONE
  top_or_left = 1,      ///< B_HASH_MARKS_TOP, B_HASH_MARKS_LEFT
  bottom_or_right = 2,  ///< B_HASH_MARKS_BOTTOM, B_HASH_MARKS_RIGHT
  both = 3              ///< B_HASH_MARKS_BOTH
};

/// The modifier keys in the "modifiers" field of mouse and key events
/// (AppDefs.h), as Haiku's B_SHIFT_KEY ... On PC keyboards Alt is Command
/// (Haiku's default), Ctrl is Control and the Windows or Super key is Option;
/// Application::set_command_key() swaps Alt and Ctrl, so that Ctrl is Command.
/// On Mac keyboards Cmd is Command, Option is Option and Ctrl is Control.
enum class Modifier : std::uint32_t {
  shift = 1U << 0,        ///< B_SHIFT_KEY
  command = 1U << 1,      ///< B_COMMAND_KEY: Alt, or Cmd on a Mac.
  control = 1U << 2,      ///< B_CONTROL_KEY: Ctrl.
  caps_lock = 1U << 3,    ///< B_CAPS_LOCK
  scroll_lock = 1U << 4,  ///< B_SCROLL_LOCK
  num_lock = 1U << 5,     ///< B_NUM_LOCK
  option = 1U << 6,  ///< B_OPTION_KEY: Windows or Super key, Option on a Mac.
  /// B_NO_COMMAND_KEY: only for shortcuts (Window:: add_shortcut(), MenuItem),
  /// which otherwise always need Command.
  no_command = 1U << 30
};
LIBNGUI_FLAG_ENUM(Modifier)

/// Which key of a PC keyboard is the Command key (Modifier::command), the key
/// of the shortcuts: Command+C copies, Command+Q quits.
enum class CommandKey : std::uint8_t {
  /// Alt is Command and Ctrl is Control, as in Haiku's default keymap.
  alt,
  /// Ctrl is Command and Alt is Control, as usual under Windows and Linux
  /// (Haiku's keymap option for Windows/Linux shortcuts).
  control
};

/// Which of a control's icon bitmaps (Haiku's B_INACTIVE_ICON_BITMAP ...;
/// B_DISABLED_ICON_BITMAP is the extra argument of Control::icon_bitmap()).
enum class IconState : std::uint8_t {
  inactive = 0,         ///< B_INACTIVE_ICON_BITMAP: off, as drawn normally.
  active = 1,           ///< B_ACTIVE_ICON_BITMAP: on or pressed.
  partially_active = 2  ///< B_PARTIALLY_ACTIVATE_ICON_BITMAP
};

/// How Control::set_icon() prepares a control's icon (Haiku's flags of
/// set_icon()).
enum class IconFlag : std::uint32_t {
  /// B_TRIM_ICON_BITMAP: cut to the not fully transparent part (the icon may
  /// get smaller).
  trim = 0x0100,
  /// B_TRIM_ICON_BITMAP_KEEP_ASPECT: so, but by the same margin on every side.
  trim_keep_aspect = 0x0200,
  /// B_CREATE_ACTIVE_ICON_BITMAP: a darker one when on.
  create_active = 0x0400,
  create_partially_active = 0x0800,  ///< B_CREATE_PARTIALLY_ACTIVE_ICON_BITMAP
  /// B_CREATE_DISABLED_ICON_BITMAPS: paler ones while disabled.
  create_disabled = 0x1000
};
LIBNGUI_FLAG_ENUM(IconFlag)

/// A set of IconFlag values.
using IconFlags = Flags<IconFlag>;

/// A set of Modifier keys.
using ModifierFlags = Flags<Modifier>;

/// The mouse buttons in the "buttons" field of mouse events (Haiku's
/// B_PRIMARY_MOUSE_BUTTON ... and B_MOUSE_BUTTON(n), which are the same bits).
enum class MouseButton : std::uint32_t {
  primary = 1U << 0,    ///< B_PRIMARY_MOUSE_BUTTON: usually the left one.
  secondary = 1U << 1,  ///< B_SECONDARY_MOUSE_BUTTON: usually the right one.
  tertiary = 1U << 2,   ///< B_TERTIARY_MOUSE_BUTTON: usually the middle one.
  back = 1U << 3,       ///< B_MOUSE_BUTTON(4): "back", as TabView takes it.
  forward = 1U << 4     ///< B_MOUSE_BUTTON(5): "forward", as TabView takes it.
};
LIBNGUI_FLAG_ENUM(MouseButton)

/// A set of MouseButton values: the buttons held down.
using MouseButtons = Flags<MouseButton>;

}  // namespace ngui
