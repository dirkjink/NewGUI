// SPDX-FileCopyrightText: 2001-2015 Haiku, Inc. All rights reserved.
// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

/// \file
/// \brief Button: a push button.

#include <libngui/export.hpp>
#include <libngui/flags.hpp>
#include <libngui/widgets/control.hpp>

#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <string_view>

namespace ngui::widgets {

/// A push button (Haiku's BButton): sends its message when it is clicked, or
/// when Enter or space is pressed while it has the focus; the default button of
/// a window hears Enter as well. As a toggle button it keeps its value between
/// clicks.
///
/// Differences to Haiku: the mouse is always followed asynchronously, as with
/// B_ASYNCHRONOUS_CONTROLS (nothing on the window's thread waits in a loop);
/// the button does not pause (snooze()) before it sends its message; icons come
/// with gfx::Bitmap. Sizes are pixel counts, one more than Haiku's sizes.
class LIBNGUI_EXPORT Button : public Control {
 public:
  /// How the button behaves.
  enum class Behavior : std::uint8_t {
    button,  ///< B_BUTTON_BEHAVIOR: on while pressed.
    toggle,  ///< B_TOGGLE_BEHAVIOR: each click, Space or Enter switches the
             ///< value (Haiku: the keys switched it on only).
    pop_up   ///< B_POP_UP_BEHAVIOR: with a pop-up part at the right.
  };

  /// A button at \a frame, at least as high as the font needs.
  /// \param frame Its frame, in the future parent's coordinates; its height
  /// grows to what the font needs.
  /// \param name Its name, as find_view() and scripting look it up.
  /// \param label The label; empty for none.
  /// \param message The message it sends when it is clicked; the button owns
  /// it. nullptr for none.
  /// \param resizing_mode How it follows its parent's size (resizing_mode()).
  /// \param flags What it asks of its window (flags()); will_draw and
  /// full_update_on_resize are always added.
  Button(gfx::Rect frame, std::string_view name, std::string_view label,
         std::unique_ptr<Message> message,
         ResizingMode resizing_mode = follow_left_top,
         ViewFlags flags = ViewFlag::will_draw | ViewFlag::navigable |
                           ViewFlag::full_update_on_resize);
  /// A button for a layout.
  /// \param name Its name, as find_view() and scripting look it up.
  /// \param label The label; empty for none.
  /// \param message The message it sends when it is clicked; the button owns
  /// it. nullptr for none.
  /// \param flags What it asks of its window (flags()); will_draw and
  /// full_update_on_resize are always added.
  Button(std::string_view name, std::string_view label,
         std::unique_ptr<Message> message,
         ViewFlags flags = ViewFlag::will_draw | ViewFlag::navigable |
                           ViewFlag::full_update_on_resize);
  /// A button for a layout, without a name.
  /// \param label The label; empty for none.
  /// \param message The message it sends when it is clicked; the button owns
  /// it. nullptr for none.
  explicit Button(std::string_view label,
                  std::unique_ptr<Message> message = nullptr);

  /// Frame, background and label by the look.
  /// \param context The canvas, look and environment to draw with, valid for
  /// this call only.
  void draw(look::DrawContext& context) override;
  /// Presses it and follows the mouse.
  /// \param where The mouse position, in its coordinates; on the pop-up part of
  /// a pop-up button it sends pop_up_message() instead.
  void mouse_down(gfx::Point where) override;
  /// A default button tells its window.
  void attached_to_window() override;
  /// NewGUI: when the look changes, a button made with a frame takes the height
  /// its constructor gives it with the new look's font (specification 18.7).
  /// \param message The message to handle; owned by the looper, not nullptr.
  void message_received(Message* message) override;
  /// Enter and space press and invoke it.
  /// \param bytes The text the key types, possibly empty; other keys go to
  /// Control::key_down().
  void key_down(std::string_view bytes) override;

  /// Makes it the default button of its window (or not); it gets larger by the
  /// look's default frame.
  /// \param flag true to make it the default button, false to make it an
  /// ordinary one.
  virtual void make_default(bool flag);
  /// Sets the label.
  /// \param label The new label; empty for none.
  void set_label(std::string_view label) override;

  /// Whether it is the default button.
  /// \return Whether it is the default button.
  [[nodiscard]] bool is_default() const;
  /// Whether it is drawn flat (as in a tool bar).
  /// \return Whether it is drawn flat; false by default.
  [[nodiscard]] bool is_flat() const;
  /// Draws it flat unless pressed.
  /// \param flat true to draw it flat unless pressed.
  void set_flat(bool flat);

  /// How it behaves.
  /// \return How it behaves; Behavior::button by default.
  [[nodiscard]] Behavior behavior() const;
  /// Sets how it behaves.
  /// \param behavior How it behaves from now on.
  void set_behavior(Behavior behavior);

  /// The message of the pop-up part, or nullptr.
  /// \return The message, owned by the button; nullptr if none is set.
  [[nodiscard]] Message* pop_up_message();
  /// As above, for a button that is only read (ADR-162).
  /// \return The message, owned by the button; nullptr if none is set.
  [[nodiscard]] const Message* pop_up_message() const;
  /// Sets the message of the pop-up part.
  /// \param message The message sent when the pop-up part is clicked, taken
  /// over by the button. nullptr for none.
  void set_pop_up_message(std::unique_ptr<Message> message);

  /// Hover, and pressed while the mouse is inside.
  /// \param where The mouse position, in its coordinates.
  /// \param transit Whether the mouse entered, exited, stayed inside or
  /// outside.
  /// \param drag_message The dragged message, if something is dragged;
  /// unused.
  void mouse_moved(gfx::Point where, MouseTransit transit,
                   const Message* drag_message) override;
  /// Invokes if released inside.
  /// \param where The mouse position, in its coordinates.
  void mouse_up(gfx::Point where) override;

  /// Sets the value: control_off, or on for any other value (NewGUI: Haiku
  /// stored any value).
  /// \param value The new value; control_off is off, any other value on.
  void set_value(std::int32_t value) override;
  /// Room for the label and the look's frame.
  /// \param width Receives the preferred width, in logical pixels; may be
  /// nullptr.
  /// \param height Receives the preferred height, in logical pixels; may be
  /// nullptr.
  void get_preferred_size(float* width, float* height) override;
  /// Sends the message; a push button is off again.
  /// \param message The message to send a copy of, which stays the caller's;
  /// nullptr for message().
  /// \return Nothing on success; the error of Control::invoke(), such as
  /// ErrorCode::invalid_argument if there is no message.
  [[nodiscard]] std::expected<void, Error> invoke(
      const Message* message = nullptr) override;

  /// The preferred size unless set explicitly.
  /// \return The minimum size, in logical pixels.
  gfx::Size min_size() override;
  /// The preferred size unless set explicitly.
  /// \return The maximum size, in logical pixels.
  gfx::Size max_size() override;
  /// Room for the label and the look's frame.
  /// \return The preferred size, in logical pixels; the explicit one where
  /// set.
  gfx::Size preferred_size() override;

  // Accessibility

  /// As Control's, with an active one and disabled ones made too (as in Haiku).
  /// \param bitmap The bitmap to copy, which stays the caller's; nullptr
  /// removes the icon.
  /// \param flags How the icon is prepared; IconFlag::create_active and
  /// IconFlag::create_disabled are always added.
  /// \return Nothing on success; the error of Control::set_icon().
  [[nodiscard]] std::expected<void, Error> set_icon(
      const gfx::Bitmap* bitmap, IconFlags flags = {}) override;
  /// As the other set_icon(), for an icon drawn for the window's scale.
  /// \param icon The icon; the control keeps a copy.
  /// \param flags How the icon is prepared, with the same additions.
  /// \return Nothing on success; the error of Control::set_icon().
  [[nodiscard]] std::expected<void, Error> set_icon(
      const gfx::Icon& icon, IconFlags flags = {}) override;

  /// Role button, is_default if it is the default button; a toggle button
  /// toggle_button, checked while on.
  /// \param info Filled in; nothing happens if it is nullptr.
  void get_accessible_info(accessibility::AccessibleInfo* info) const override;

 protected:
  /// Drops the cached preferred size.
  /// \param descendants Whether the descendants' layouts are invalidated too;
  /// the button drops its size either way.
  void layout_invalidated(bool descendants) override;

 private:
  void cancel_press() override;
  bool grow_frame(float grown);
  void show_press(bool holds);
  gfx::Size validate_preferred_size();
  [[nodiscard]] gfx::Rect pop_up_rect() const;

  // The bits of flags_, defined with the functions that use them.
  enum class Flag : std::uint32_t;
  // Opts Flag into Flags (LIBNGUI_FLAG_ENUM(), which cannot stand in a
  // class); argument-dependent lookup finds it as a friend of Button.
  friend constexpr bool ngui_is_flag_enum(Flag /* flag*/) { return true; }

  [[nodiscard]] bool has_flag(Flag flag) const;
  bool set_flag(Flag flag, bool set);

  gfx::Size preferred_size_ = {-1, -1};
  // the height the frame constructor was given
  std::optional<float> frame_height_;
  Flags<Flag> flags_;
  Behavior behavior_ = Behavior::button;
  std::unique_ptr<Message> pop_up_message_;
};

}  // namespace ngui::widgets
