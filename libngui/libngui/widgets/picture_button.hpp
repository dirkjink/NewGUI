/*
 * Copyright 2001-2013, Haiku, Inc. All rights reserved.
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
#include <libngui/gfx/picture.hpp>
#include <libngui/widgets/control.hpp>

namespace ngui::widgets {

/*! How a PictureButton keeps its value (Haiku's B_ONE_STATE_BUTTON and
    B_TWO_STATE_BUTTON). */
enum class PictureButtonBehavior : std::uint8_t {
  one_state, /*!< B_ONE_STATE_BUTTON: on while pressed, as a push button. */
  two_state  /*!< B_TWO_STATE_BUTTON: each click toggles it, as a switch. */
};

/*! A button that shows pictures instead of a label (Haiku's
    BPictureButton): one when it is off and one when it is on, and two of
    their own while it is disabled. A one-state button is on while it is
    pressed and sends its message when it is released over it; a two-state
    button toggles with each click. Enter and space do the same with the
    focus, which shows as a frame in the keyboard navigation color.

    Differences to Haiku: the pictures are Picture values (made from a
    recording or a bitmap, see Picture), copied as in Haiku; a picture
    that is not set draws nothing (Haiku stopped in the debugger without
    the disabled ones). The button does not pause (snooze()) when it is
    pressed by key or released. While a press is followed, leaving the
    button shows the value from before the press and coming back the new
    one, for both behaviors (Haiku set a two-state button on when the mouse
    came back, whatever the press had made of it, and kept a press that
    ended outside it); a disabled button ignores keys. get_preferred_size()
    gives the size of the larger enabled picture (Haiku: the control's
    size); a constructor for layouts. No archiving.
*/
class LIBNGUI_EXPORT PictureButton : public Control {
 public:
  PictureButton(
      gfx::Rect frame, std::string_view name, const gfx::Picture& off,
      const gfx::Picture& on, std::unique_ptr<Message> message,
      PictureButtonBehavior behavior = PictureButtonBehavior::one_state,
      ResizingMode resizing_mode = follow_left_top,
      ViewFlags flags = ViewFlag::will_draw | ViewFlag::navigable);
  /*!< A button at \a frame showing \a off and \a on while
       enabled. */
  PictureButton(
      std::string_view name, const gfx::Picture& off, const gfx::Picture& on,
      std::unique_ptr<Message> message,
      PictureButtonBehavior behavior = PictureButtonBehavior::one_state,
      ViewFlags flags = ViewFlag::will_draw | ViewFlag::navigable);
  /*!< NewGUI: a button for a layout. */
  ~PictureButton() override;

  void draw(look::DrawContext& context) override;
  /*!< The picture of its state, and the focus frame. */
  void key_down(std::string_view bytes) override;
  /*!< Enter and space press it (a one-state button goes
       on and off) and invoke. */
  void mouse_down(gfx::Point where) override;
  /*!< Presses it: on, or toggled for a two-state button. */
  void mouse_up(gfx::Point where) override;
  /*!< Over it: a one-state button off again, then it
       invokes. */
  void mouse_moved(gfx::Point where, MouseTransit transit,
                   const Message* drag_message) override;
  /*!< While pressed: the value from before the press
       outside it, the new one over it. */
  void get_preferred_size(float* width, float* height) override;
  /*!< NewGUI: the size of the larger enabled picture. */

  virtual void set_enabled_on(const gfx::Picture& picture);
  /*!< What it shows when on and enabled. */
  virtual void set_enabled_off(const gfx::Picture& picture);
  /*!< What it shows when off and enabled. */
  virtual void set_disabled_on(const gfx::Picture& picture);
  /*!< What it shows when on and disabled. */
  virtual void set_disabled_off(const gfx::Picture& picture);
  /*!< What it shows when off and disabled. */
  const gfx::Picture* enabled_on() const;
  /*!< The picture when on and enabled, nullptr if not
       set. */
  const gfx::Picture* enabled_off() const;
  /*!< The picture when off and enabled, nullptr if not
       set. */
  const gfx::Picture* disabled_on() const;
  /*!< The picture when on and disabled, nullptr if not
       set. */
  const gfx::Picture* disabled_off() const;
  /*!< The picture when off and disabled, nullptr if not
       set. */

  virtual void set_behavior(PictureButtonBehavior behavior);
  /*!< One-state or two-state. */
  PictureButtonBehavior behavior() const;
  /*!< One-state or two-state. */

  // Accessibility
  void get_accessible_info(accessibility::AccessibleInfo* info) const override;
  /*!< Role button; a two-state button toggle_button,
       checked while on. */

 private:
  const gfx::Picture* picture_now() const;

  std::optional<gfx::Picture> enabled_off_;
  std::optional<gfx::Picture> enabled_on_;
  std::optional<gfx::Picture> disabled_off_;
  std::optional<gfx::Picture> disabled_on_;
  PictureButtonBehavior behavior_;
  std::int32_t value_before_ = control_off;
  // while pressed: the value before the press
  std::int32_t value_pressed_ = control_on;
  // while pressed: the value the press gives
};

}  // namespace ngui::widgets
