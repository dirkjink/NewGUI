/*
 * Copyright 2001-2015, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief Control: the base of the controls.

#include <libngui/export.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/invoker.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/view.hpp>

#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace ngui::gfx {
class Bitmap;
class Icon;
}  // namespace ngui::gfx

namespace ngui::widgets::details {
class ControlIcon;
}  // namespace ngui::widgets::details

namespace ngui::widgets {

inline constexpr std::int32_t control_off = 0;  ///< B_CONTROL_OFF
inline constexpr std::int32_t control_on = 1;   ///< B_CONTROL_ON
inline constexpr std::int32_t control_partially_on =
    2;  ///< B_CONTROL_PARTIALLY_ON

/// The base of the controls, as Haiku's BControl: a view with a
/// label, a value and an enabled state that sends its message when the user
/// changes it (Invoker). Its target is its window unless set.
///
/// An icon (set_icon()) is drawn beside the label by Button, CheckBox and
/// RadioButton, as in Haiku.
///
/// Not ported: the notices to watchers, and the field "be:sender" of the
/// invocation message.
class LIBNGUI_EXPORT Control : public View, public Invoker {
 public:
  /// A control at \a frame that sends \a message.
  /// \param frame Its frame, in the future parent's coordinates.
  /// \param name Its name, as find_view() and scripting look it up.
  /// \param label The label; empty for none.
  /// \param message The message it sends when it is used; the control owns
  /// it. nullptr for none.
  /// \param resizing_mode How it follows its parent's size (resizing_mode()).
  /// \param flags What it asks of its window (flags()).
  Control(gfx::Rect frame, std::string_view name, std::string_view label,
          std::unique_ptr<Message> message, ResizingMode resizing_mode,
          ViewFlags flags);
  /// A control for a layout.
  /// \param name Its name, as find_view() and scripting look it up.
  /// \param label The label; empty for none.
  /// \param message The message it sends when it is used; the control owns
  /// it. nullptr for none.
  /// \param flags What it asks of its window (flags()).
  Control(std::string_view name, std::string_view label,
          std::unique_ptr<Message> message, ViewFlags flags);
  /// Destroys the control and its message.
  ~Control() override;
  Control(const Control&) = delete;
  Control& operator=(const Control&) = delete;
  Control(Control&&) = delete;
  Control& operator=(Control&&) = delete;

  /// Draws the focus anew.
  /// \param active Whether the window became active.
  void window_activated(bool active) override;
  /// Makes the window the target if none is set.
  void attached_to_window() override;
  /// NewGUI: a press ends here without a click; no release reaches a view that
  /// left its window. An override calls it.
  void detached_from_window() override;

  /// Draws the focus anew.
  /// \param focus true to take the keyboard focus, false to give it up.
  void make_focus(bool focus = true) override;
  /// Enter and space toggle the value and invoke.
  /// \param bytes The text the key types, possibly empty; other keys go to
  /// View::key_down().
  void key_down(std::string_view bytes) override;

  /// Sets the label; empty for none.
  /// \param label The new label; empty for none.
  virtual void set_label(std::string_view label);
  /// The label; empty if there is none.
  /// \return The label; empty if there is none.
  [[nodiscard]] const std::string& label() const;

  /// Sets the value (control_off, control_on ...).
  /// \param value The new value, e.g. control_off or control_on; the control
  /// is drawn anew if it changes.
  virtual void set_value(std::int32_t value);
  /// The value.
  /// \return The value, e.g. control_off (the default) or control_on.
  [[nodiscard]] std::int32_t value() const;

  /// Enables or disables it; a disabled control is not Navigable.
  /// \param enabled true to enable it, false to disable it.
  virtual void set_enabled(bool enabled);
  /// Whether it is enabled.
  /// \return Whether it is enabled; true by default.
  [[nodiscard]] bool is_enabled() const;

  /// Sends a copy of \a message (message() by default) with "when", "source"
  /// and "be:value".
  /// \param message The message to send a copy of, which stays the caller's;
  /// nullptr for message().
  /// \return Nothing on success; ErrorCode::invalid_argument if there is no
  /// message to send, or the error of Invoker::invoke().
  [[nodiscard]] std::expected<void, Error> invoke(
      const Message* message = nullptr) override;
  /// Scripting: gets and sets "Enabled", "Label" and "Value"; otherwise as
  /// View's.
  /// \param message The message to handle; owned by the looper, not nullptr.
  void message_received(Message* message) override;
  /// Its scripting properties; otherwise as View's.
  /// \param message The scripting message being resolved.
  /// \param index The index of the current specifier in \a message.
  /// \param specifier The current specifier itself.
  /// \param form Its form, e.g. direct_specifier.
  /// \param property The property it names.
  /// \return This control for "Enabled", "Label" and "Value"; otherwise the
  /// result of View::resolve_specifier().
  Handler* resolve_specifier(Message* message, std::int32_t index,
                             const Message& specifier, std::uint32_t form,
                             std::string_view property) override;
  /// "suite/vnd.Be-control" and View's.
  /// \param data The message to add the "suites" and "messages" fields to.
  /// \return Nothing on success; ErrorCode::invalid_argument if \a data is
  /// nullptr, or the error of adding a field.
  [[nodiscard]] std::expected<void, Error> get_supported_suites(
      Message* data) override;

  /// Haiku's SetIcon(): a copy of \a bitmap as the icon (nullptr: none),
  /// prepared by \a flags (trimmed, with derived active and disabled bitmaps);
  /// converted to rgba32. invalid_argument for an invalid bitmap.
  /// \param bitmap The bitmap to copy, which stays the caller's; nullptr
  /// removes the icon.
  /// \param flags How the icon is prepared: trimmed, with derived active and
  /// disabled bitmaps.
  /// \return Nothing on success; ErrorCode::invalid_argument for an invalid
  /// bitmap or, when trimmed, a fully transparent one;
  /// ErrorCode::out_of_memory if no bitmap for the icon can be made.
  [[nodiscard]] virtual std::expected<void, Error> set_icon(
      const gfx::Bitmap* bitmap, IconFlags flags = {});
  /// NewGUI: \a icon as the icon, drawn for the scale of the window and so
  /// sharp at any; prepared by \a flags as a bitmap is, but not trimmed.
  /// \param icon The icon; the control keeps a copy.
  /// \param flags How the icon is prepared: with derived active and disabled
  /// bitmaps.
  /// \return Nothing on success; the error of gfx::Icon::bitmap(), and then
  /// the icon stays as it was.
  [[nodiscard]] virtual std::expected<void, Error> set_icon(
      const gfx::Icon& icon, IconFlags flags = {});
  /// One of the icon's bitmaps: a copy of \a bitmap, converted to rgba32
  /// (nullptr: none).
  /// \param bitmap The bitmap to copy, which stays the caller's; nullptr
  /// removes this one bitmap (the icon goes when none is left).
  /// \param which The state the bitmap is drawn in; a value that is no
  /// enumerator is a programming error, asserted and refused (ADR-138).
  /// \param disabled true for the bitmap drawn while the control is disabled.
  /// \return Nothing on success; ErrorCode::invalid_argument for an invalid
  /// bitmap or state, ErrorCode::out_of_memory if the copy cannot be made.
  [[nodiscard]] std::expected<void, Error> set_icon_bitmap(
      const gfx::Bitmap* bitmap, IconState which, bool disabled = false);
  /// One of the icon's bitmaps, nullptr if there is none. That of a gfx::Icon
  /// has the pixels of the scale it was last drawn for; its size on the screen
  /// is Bitmap::logical_size().
  /// \param which The state the bitmap is drawn in; a value that is no
  /// enumerator is a programming error, asserted, and gives nullptr.
  /// \param disabled true for the bitmap drawn while the control is disabled.
  /// \return The bitmap, owned by the control; nullptr if there is none.
  [[nodiscard]] const gfx::Bitmap* icon_bitmap(IconState which,
                                               bool disabled = false) const;

  // Accessibility

  /// Its label as name, disabled, click while enabled.
  /// \param info Filled in; nothing happens if it is nullptr.
  void get_accessible_info(accessibility::AccessibleInfo* info) const override;
  /// AccessibleAction::click as Space does (key_down()), while enabled.
  /// \param action The action to do; others than click go to
  /// View::perform_accessible_action().
  /// \param data The action's data, as View::perform_accessible_action()
  /// takes it; unused for click.
  /// \return Nothing on success; ErrorCode::not_supported for click while the
  /// control is disabled, otherwise the result of
  /// View::perform_accessible_action().
  [[nodiscard]] std::expected<void, Error> perform_accessible_action(
      accessibility::AccessibleAction action, const Message& data) override;

  /// The state a look draws it with: ControlState::is_control;
  /// ControlState::disabled if it is not enabled; ControlState::focused if it
  /// has the focus of an active window; ControlState::activated or
  /// ControlState::partially_activated by its value; ControlState::blend_frame
  /// if its parent draws on its children. As Haiku's BControlLook::Flags().
  /// \return The flags to pass to the functions of look::ControlLook.
  [[nodiscard]] look::ControlStateFlags look_state() const;

 protected:
  /// Inside make_focus().
  /// \return true while make_focus() draws the focus change, false
  /// otherwise.
  [[nodiscard]] bool is_focus_changing() const;
  /// Whether it follows the mouse.
  /// \return Whether it follows the mouse; false by default.
  [[nodiscard]] bool is_tracking() const;
  /// Sets whether it follows the mouse.
  /// \param state true while it follows the mouse.
  void set_tracking(bool state);
  /// NewGUI: makes icon_bitmap() for the scale \a scale, if the icon is a
  /// gfx::Icon; a control that draws its icon calls it first.
  /// \param scale The scale of the drawing (look::DrawContext::scale).
  void prepare_icon(float scale);
  /// Sets the value without drawing.
  /// \param value The new value, e.g. control_off or control_on.
  void set_value_no_update(std::int32_t value);

 private:
  // The control left its window while it followed the mouse; it no longer
  // does. Overrides take back what the press shows and send nothing.
  virtual void cancel_press();
  void init_data();
  [[nodiscard]] std::optional<std::expected<void, Error>> script_property(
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
