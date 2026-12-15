/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief ColorWell: shows a color and opens a picker for it.

#include <memory>
#include <string_view>

#include <libngui/export.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/widgets/control.hpp>

namespace ngui::widgets {

class ColorControl;

/// A color well (NewGUI; Haiku has none, macOS's NSColorWell): it shows a
/// color, and a click, Enter or space opens a picker below it, a popup with
/// Haiku's BColorControl. Each color chosen there becomes the well's and
/// invokes its message; a click outside the picker, on the well again, Escape,
/// the window's deactivation or disabling the well closes it. Its value is the
/// color as ColorControl's (red, green and blue in the upper three bytes). The
/// look draws it (ControlLook::draw_color_well(), specification 18.19) at the
/// look's size (ControlLook::color_well_size()) in one of three styles.
class LIBNGUI_EXPORT ColorWell : public Control {
 public:
  /// A well at \a frame.
  ColorWell(gfx::Rect frame, std::string_view name,
            std::unique_ptr<Message> message,
            look::ColorWellStyle style = look::ColorWellStyle::standard,
            ResizingMode resizing_mode = follow_left_top,
            ViewFlags flags = ViewFlag::will_draw | ViewFlag::navigable);
  /// A well for a layout.
  ColorWell(std::string_view name, std::unique_ptr<Message> message,
            look::ColorWellStyle style = look::ColorWellStyle::standard,
            ViewFlags flags = ViewFlag::will_draw | ViewFlag::navigable);
  /// Destroys the well; its picker closes.
  ~ColorWell() override;
  ColorWell(const ColorWell&) = delete;
  ColorWell& operator=(const ColorWell&) = delete;
  ColorWell(ColorWell&&) = delete;
  ColorWell& operator=(ColorWell&&) = delete;

  /// Shows \a color (opaque), also in an open picker; invokes nothing.
  void set_color(const gfx::Color& color);
  /// The color shown, opaque.
  [[nodiscard]] gfx::Color color() const;
  /// The color as ColorControl's value.
  void set_value(std::int32_t value) override;
  /// Draws it in \a style and measures it anew.
  void set_style(look::ColorWellStyle style);
  /// The style it is drawn in.
  [[nodiscard]] look::ColorWellStyle style() const;

  /// Opens the picker below the well, if it is enabled and in a window; from
  /// the window's thread.
  void open_picker();
  /// Closes the picker, if it is open.
  void close_picker();
  /// Whether the picker is open.
  [[nodiscard]] bool is_picker_open() const;
  /// The open picker's color control, or nullptr.
  [[nodiscard]] ColorControl* picker() const;

  /// The well by the look; Activated while the picker is open, Clicked while
  /// pressed.
  void draw(look::DrawContext& context) override;
  /// Enter and space open or close the picker, Escape closes it.
  void key_down(std::string_view bytes) override;
  /// On the well: marks it pressed and opens or closes the picker. Elsewhere
  /// while the picker is open (the well hears every press then): outside the
  /// picker it closes it.
  void mouse_down(gfx::Point where) override;
  /// Ends the press.
  void mouse_up(gfx::Point where) override;
  /// Takes the picker's color and invokes the message; otherwise as Control's.
  void message_received(Message* message) override;
  /// Disabled, it closes the picker.
  void set_enabled(bool enabled) override;
  /// Inactive, it closes the picker.
  void window_activated(bool active) override;
  /// Measures it anew with the window's look.
  void attached_to_window() override;
  /// Closes the picker. An override that does not call it leaves the picker
  /// open until the window closes it.
  void detached_from_window() override;
  /// The look's size of the style.
  void get_preferred_size(float* width, float* height) override;
  /// The preferred size unless set explicitly.
  gfx::Size min_size() override;
  /// The preferred size unless set explicitly.
  gfx::Size max_size() override;
  /// The look's size of the style.
  gfx::Size preferred_size() override;
  /// Left, vertically centered.
  layout::Alignment layout_alignment() override;

  // Accessibility
  /// Role color_well, the value "#rrggbb"; expanded while the picker is open.
  void get_accessible_info(accessibility::AccessibleInfo* info) const override;
  /// Click opens or closes the picker; SetValue ("#rrggbb" in "value") takes
  /// the color and invokes the message.
  std::expected<void, Error> perform_accessible_action(
      accessibility::AccessibleAction action, const Message& data) override;

 protected:
  /// Drops the cached preferred size.
  void layout_invalidated(bool descendants = false) override;

 private:
  class PickerView;
  friend class PickerView;

  [[nodiscard]] gfx::Rect well_frame() const;
  gfx::Size validate_preferred_size();
  void picker_gone();

  gfx::Size preferred_size_ = layout::unset_size;
  look::ColorWellStyle style_;
  PickerView* picker_ = nullptr;
  bool pressed_ = false;
};

}  // namespace ngui::widgets
