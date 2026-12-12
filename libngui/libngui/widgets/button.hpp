/*
 * Copyright 2001-2015, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <memory>
#include <optional>
#include <string_view>

#include <libngui/export.hpp>
#include <libngui/widgets/control.hpp>

namespace ngui::widgets {

/// A push button (Haiku's BButton): sends its message when it is clicked, or
/// when Enter or space is pressed while it has the focus; the default button of
/// a window hears Enter as well. As a toggle button it keeps its value between
/// clicks.
///
/// Differences to Haiku: the mouse is always followed asynchronously, as with
/// B_ASYNCHRONOUS_CONTROLS (the window thread never waits in a loop); the
/// button does not pause (snooze()) before it sends its message; icons come
/// with gfx::Bitmap (W7). Sizes are pixel counts, one more than Haiku's sizes.
class LIBNGUI_EXPORT Button : public Control {
 public:
  /// How the button behaves.
  enum class Behavior : std::uint8_t {
    button,  ///< B_BUTTON_BEHAVIOR: on while pressed.
    toggle,  ///< B_TOGGLE_BEHAVIOR: each click switches the value.
    pop_up   ///< B_POP_UP_BEHAVIOR: with a pop-up part at the right.
  };

  /// A button at \a frame, at least as high as the font needs.
  Button(gfx::Rect frame, std::string_view name, std::string_view label,
         std::unique_ptr<Message> message,
         ResizingMode resizing_mode = follow_left_top,
         ViewFlags flags = ViewFlag::will_draw | ViewFlag::navigable |
                           ViewFlag::full_update_on_resize);
  /// A button for a layout.
  Button(std::string_view name, std::string_view label,
         std::unique_ptr<Message> message,
         ViewFlags flags = ViewFlag::will_draw | ViewFlag::navigable |
                           ViewFlag::full_update_on_resize);
  /// A button for a layout, without a name.
  Button(std::string_view label, std::unique_ptr<Message> message = nullptr);
  /// Destroys the button.
  ~Button() override;

  /// Frame, background and label by the look.
  void draw(look::DrawContext& context) override;
  /// Presses it and follows the mouse.
  void mouse_down(gfx::Point where) override;
  /// A default button tells its window.
  void attached_to_window() override;
  /// NewGUI: when the look changes, a button made with a frame takes the height
  /// its constructor gives it with the new look's font (specification 18.7).
  void message_received(Message* message) override;
  /// Enter and space press and invoke it.
  void key_down(std::string_view bytes) override;

  /// Makes it the default button of its window (or not); it gets larger by the
  /// look's default frame.
  virtual void make_default(bool flag);
  /// Sets the label.
  void set_label(std::string_view label) override;

  /// Whether it is the default button.
  [[nodiscard]] bool is_default() const;
  /// Whether it is drawn flat (as in a tool bar).
  [[nodiscard]] bool is_flat() const;
  /// Draws it flat unless pressed.
  void set_flat(bool flat);

  /// How it behaves.
  [[nodiscard]] Behavior behavior() const;
  /// Sets how it behaves.
  void set_behavior(Behavior behavior);

  /// The message of the pop-up part, or nullptr.
  [[nodiscard]] Message* pop_up_message() const;
  /// Sets the message of the pop-up part.
  void set_pop_up_message(std::unique_ptr<Message> message);

  /// Hover, and pressed while the mouse is inside.
  void mouse_moved(gfx::Point where, MouseTransit transit,
                   const Message* drag_message) override;
  /// Invokes if released inside.
  void mouse_up(gfx::Point where) override;

  /// Sets the value.
  void set_value(std::int32_t value) override;
  /// Room for the label and the look's frame.
  void get_preferred_size(float* width, float* height) override;
  /// Sends the message; a push button is off again.
  std::expected<void, Error> invoke(const Message* message = nullptr) override;

  /// The preferred size unless set explicitly.
  gfx::Size min_size() override;
  /// The preferred size unless set explicitly.
  gfx::Size max_size() override;
  /// Room for the label and the look's frame.
  gfx::Size preferred_size() override;

  // Accessibility

  /// As Control's, with an active one and disabled ones made too (as in Haiku).
  std::expected<void, Error> set_icon(const gfx::Bitmap* bitmap,
                                      IconFlags flags = {}) override;

  /// Role button, is_default if it is the default button; a toggle button
  /// toggle_button, checked while on.
  void get_accessible_info(accessibility::AccessibleInfo* info) const override;

 protected:
  /// Drops the cached preferred size.
  void layout_invalidated(bool descendants = false) override;

 private:
  gfx::Size validate_preferred_size();
  [[nodiscard]] gfx::Rect pop_up_rect() const;

  [[nodiscard]] bool has_flag(std::uint32_t flag) const;
  bool set_flag(std::uint32_t flag, bool set);

  gfx::Size preferred_size_ = {-1, -1};
  // the height the frame constructor was given
  std::optional<float> frame_height_;
  std::uint32_t flags_ = 0;
  Behavior behavior_ = Behavior::button;
  std::unique_ptr<Message> pop_up_message_;
};

}  // namespace ngui::widgets
