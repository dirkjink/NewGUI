/*
 * Copyright 2001-2015, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief Control: the base of the controls.

#include <expected>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include <libngui/export.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/invoker.hpp>
#include <libngui/view.hpp>

namespace ngui::gfx {
class Bitmap;
}  // namespace ngui::gfx

namespace ngui::widgets::details {
class ControlIcon;
}  // namespace ngui::widgets::details

namespace ngui::widgets {

inline constexpr std::int32_t control_off = 0;  ///< B_CONTROL_OFF
inline constexpr std::int32_t control_on = 1;   ///< B_CONTROL_ON
inline constexpr std::int32_t control_partially_on =
    2;  ///< B_CONTROL_PARTIALLY_ON

/// The base of the controls (module W2), as Haiku's BControl: a view with a
/// label, a value and an enabled state that sends its message when the user
/// changes it (Invoker). Its target is its window unless set.
///
/// An icon (set_icon()) is drawn beside the label by Button, CheckBox and
/// RadioButton, as in Haiku.
///
/// Not ported (yet): the notices to watchers, and the field "be:sender" of the
/// invocation message (Message has no messenger fields).
class LIBNGUI_EXPORT Control : public View, public Invoker {
 public:
  /// A control at \a frame that sends \a message.
  Control(gfx::Rect frame, std::string_view name, std::string_view label,
          std::unique_ptr<Message> message, ResizingMode resizing_mode,
          ViewFlags flags);
  /// A control for a layout.
  Control(std::string_view name, std::string_view label,
          std::unique_ptr<Message> message, ViewFlags flags);
  /// Destroys the control and its message.
  ~Control() override;
  Control(const Control&) = delete;
  Control& operator=(const Control&) = delete;
  Control(Control&&) = delete;
  Control& operator=(Control&&) = delete;

  /// Draws the focus anew.
  void window_activated(bool active) override;
  /// Makes the window the target if none is set.
  void attached_to_window() override;

  /// Draws the focus anew.
  void make_focus(bool focus = true) override;
  /// Enter and space toggle the value and invoke.
  void key_down(std::string_view bytes) override;

  /// Sets the label; empty for none.
  virtual void set_label(std::string_view label);
  /// The label; empty if there is none.
  [[nodiscard]] const std::string& label() const;

  /// Sets the value (control_off, control_on ...).
  virtual void set_value(std::int32_t value);
  /// The value.
  [[nodiscard]] std::int32_t value() const;

  /// Enables or disables it; a disabled control is not Navigable.
  virtual void set_enabled(bool enabled);
  /// Whether it is enabled.
  [[nodiscard]] bool is_enabled() const;

  /// Sends a copy of \a message (message() by default) with "when", "source"
  /// and "be:value".
  std::expected<void, Error> invoke(const Message* message = nullptr) override;
  /// Scripting: gets and sets "Enabled", "Label" and "Value"; otherwise as
  /// BView's.
  void message_received(Message* message) override;
  /// Its scripting properties; otherwise as BView's.
  Handler* resolve_specifier(Message* message, std::int32_t index,
                             const Message& specifier, std::uint32_t form,
                             std::string_view property) override;
  /// "suite/vnd.Be-control" and BView's.
  std::expected<void, Error> get_supported_suites(Message* data) override;

  /// Haiku's SetIcon(): a copy of \a bitmap as the icon (nullptr: none),
  /// prepared by \a flags (trimmed, with derived active and disabled bitmaps);
  /// converted to rgba32. invalid_argument for an invalid bitmap.
  virtual std::expected<void, Error> set_icon(const gfx::Bitmap* bitmap,
                                              IconFlags flags = {});
  /// One of the icon's bitmaps: a copy of \a bitmap, converted to rgba32
  /// (nullptr: none).
  std::expected<void, Error> set_icon_bitmap(const gfx::Bitmap* bitmap,
                                             IconState which,
                                             bool disabled = false);
  /// One of the icon's bitmaps, nullptr if there is none.
  [[nodiscard]] const gfx::Bitmap* icon_bitmap(IconState which,
                                               bool disabled = false) const;

  // Accessibility

  /// Its label as name, disabled, click while enabled.
  void get_accessible_info(accessibility::AccessibleInfo* info) const override;
  /// Click as Space does (key_down()), while enabled.
  std::expected<void, Error> perform_accessible_action(
      accessibility::AccessibleAction action, const Message& data) override;

 protected:
  /// Inside make_focus().
  [[nodiscard]] bool is_focus_changing() const;
  /// Whether it follows the mouse.
  [[nodiscard]] bool is_tracking() const;
  /// Sets whether it follows the mouse.
  void set_tracking(bool state);
  /// Sets the value without drawing.
  void set_value_no_update(std::int32_t value);

 private:
  void init_data();
  std::optional<std::expected<void, Error>> script_property(
      const Message& message, std::string_view property, bool get,
      Message& reply);

  std::unique_ptr<details::ControlIcon> icon_;
  std::string label_;
  std::int32_t value_ = control_off;
  bool enabled_ = true;
  bool focus_changing_ = false;
  bool tracking_ = false;
  bool wants_nav_ = false;
};

}  // namespace ngui::widgets
