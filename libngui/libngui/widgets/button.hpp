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

/*! A push button (Haiku's BButton): sends its message when it is clicked,
    or when Enter or space is pressed while it has the focus; the default
    button of a window hears Enter as well. As a toggle button it keeps its
    value between clicks.

    Differences to Haiku: the mouse is always followed asynchronously, as
    with B_ASYNCHRONOUS_CONTROLS (the window thread never waits in a loop);
    the button does not pause (snooze()) before it sends its message; icons
    come with gfx::Bitmap (W7). Sizes are pixel counts, one more than Haiku's
    sizes.
*/
class LIBNGUI_EXPORT Button : public Control {
 public:
  /*! How the button behaves. */
  enum class Behavior : std::uint8_t {
    button, /*!< B_BUTTON_BEHAVIOR: on while pressed. */
    toggle, /*!< B_TOGGLE_BEHAVIOR: each click switches the value. */
    pop_up  /*!< B_POP_UP_BEHAVIOR: with a pop-up part at the right. */
  };

  Button(gfx::Rect frame, std::string_view name, std::string_view label,
         std::unique_ptr<Message> message,
         ResizingMode resizing_mode = follow_left_top,
         ViewFlags flags = ViewFlag::will_draw | ViewFlag::navigable |
                           ViewFlag::full_update_on_resize);
  /*!< A button at \a frame, at least as high as the font
       needs. */
  Button(std::string_view name, std::string_view label,
         std::unique_ptr<Message> message,
         ViewFlags flags = ViewFlag::will_draw | ViewFlag::navigable |
                           ViewFlag::full_update_on_resize);
  /*!< A button for a layout. */
  Button(std::string_view label, std::unique_ptr<Message> message = nullptr);
  /*!< A button for a layout, without a name. */
  ~Button() override;
  /*!< Destroys the button. */

  void draw(look::DrawContext& context) override;
  /*!< Frame, background and label by the look. */
  void mouse_down(gfx::Point where) override;
  /*!< Presses it and follows the mouse. */
  void attached_to_window() override;
  /*!< A default button tells its window. */
  void message_received(Message* message) override;
  /*!< NewGUI: when the look changes, a button made with a
       frame takes the height its constructor gives it
       with the new look's font (specification 18.7). */
  void key_down(std::string_view bytes) override;
  /*!< Enter and space press and invoke it. */

  virtual void make_default(bool flag);
  /*!< Makes it the default button of its window (or not);
       it gets larger by the look's default frame. */
  void set_label(std::string_view label) override;
  /*!< Sets the label. */

  bool is_default() const;
  /*!< Whether it is the default button. */
  bool is_flat() const;
  /*!< Whether it is drawn flat (as in a tool bar). */
  void set_flat(bool flat);
  /*!< Draws it flat unless pressed. */

  Behavior behavior() const;
  /*!< How it behaves. */
  void set_behavior(Behavior behavior);
  /*!< Sets how it behaves. */

  Message* pop_up_message() const;
  /*!< The message of the pop-up part, or nullptr. */
  void set_pop_up_message(std::unique_ptr<Message> message);
  /*!< Sets the message of the pop-up part. */

  void mouse_moved(gfx::Point where, MouseTransit transit,
                   const Message* drag_message) override;
  /*!< Hover, and pressed while the mouse is inside. */
  void mouse_up(gfx::Point where) override;
  /*!< Invokes if released inside. */

  void set_value(std::int32_t value) override;
  /*!< Sets the value. */
  void get_preferred_size(float* width, float* height) override;
  /*!< Room for the label and the look's frame. */
  std::expected<void, Error> invoke(const Message* message = nullptr) override;
  /*!< Sends the message; a push button is off again. */

  gfx::Size min_size() override;
  /*!< The preferred size unless set explicitly. */
  gfx::Size max_size() override;
  /*!< The preferred size unless set explicitly. */
  gfx::Size preferred_size() override;
  /*!< Room for the label and the look's frame. */

  // Accessibility

  std::expected<void, Error> set_icon(const gfx::Bitmap* bitmap,
                                      IconFlags flags = {}) override;
  /*!< As Control's, with an active one and disabled ones made
       too (as in Haiku). */

  void get_accessible_info(accessibility::AccessibleInfo* info) const override;
  /*!< Role button, is_default if it is the default button;
       a toggle button toggle_button, checked while on. */

 protected:
  void layout_invalidated(bool descendants = false) override;
  /*!< Drops the cached preferred size. */

 private:
  gfx::Size validate_preferred_size();
  gfx::Rect pop_up_rect() const;

  bool has_flag(std::uint32_t flag) const;
  bool set_flag(std::uint32_t flag, bool set);

  gfx::Size preferred_size_ = {-1, -1};
  // the height the frame constructor was given
  std::optional<float> frame_height_;
  std::uint32_t flags_ = 0;
  Behavior behavior_ = Behavior::button;
  std::unique_ptr<Message> pop_up_message_;
};

}  // namespace ngui::widgets
