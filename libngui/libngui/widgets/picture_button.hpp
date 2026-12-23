/*
 * Copyright 2001-2013, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: headers/os/interface/PictureButton.h (commit b1d497bb69)
 */
#pragma once

/// \file
/// \brief PictureButton: a button drawn with pictures.

#include <libngui/export.hpp>
#include <libngui/gfx/picture.hpp>
#include <libngui/widgets/control.hpp>

#include <cstdint>
#include <memory>
#include <optional>
#include <string_view>

namespace ngui::widgets {

/// How a PictureButton keeps its value (Haiku's B_ONE_STATE_BUTTON and
/// B_TWO_STATE_BUTTON).
enum class PictureButtonBehavior : std::uint8_t {
  one_state,  ///< B_ONE_STATE_BUTTON: on while pressed, as a push button.
  two_state   ///< B_TWO_STATE_BUTTON: each click toggles it, as a switch.
};

/// A button that shows pictures instead of a label (Haiku's BPictureButton):
/// one when it is off and one when it is on, and two of their own while it is
/// disabled. A one-state button is on while it is pressed and sends its message
/// when it is released over it; a two-state button toggles with each click.
/// Enter and space do the same with the focus, which shows as a frame in the
/// keyboard navigation color.
///
/// Differences to Haiku: the pictures are Picture values (made from a recording
/// or a bitmap, see Picture), copied as in Haiku; a picture that is not set
/// draws nothing (Haiku stopped in the debugger without the disabled ones). The
/// button does not pause (snooze()) when it is pressed by key or released.
/// While a press is followed, leaving the button shows the value from before
/// the press and coming back the new one, for both behaviors (Haiku set a
/// two-state button on when the mouse came back, whatever the press had made of
/// it, and kept a press that ended outside it); a disabled button ignores keys.
/// get_preferred_size() gives the size of the larger enabled picture (Haiku:
/// the control's size); a constructor for layouts. No archiving.
class LIBNGUI_EXPORT PictureButton : public Control {
 public:
  /// A button at \a frame showing \a off and \a on while enabled.
  /// \param frame Its frame, in the future parent's coordinates.
  /// \param name Its name, as find_view() and scripting look it up.
  /// \param off The picture while off and enabled; the button keeps it.
  /// \param on The picture while on and enabled; the button keeps it.
  /// \param message The message it sends when it is used; the button owns it.
  /// nullptr for none.
  /// \param behavior One-state or two-state.
  /// \param resizing_mode How it follows its parent's size (resizing_mode()).
  /// \param flags What it asks of its window (flags()).
  PictureButton(
      gfx::Rect frame, std::string_view name, gfx::Picture off, gfx::Picture on,
      std::unique_ptr<Message> message,
      PictureButtonBehavior behavior = PictureButtonBehavior::one_state,
      ResizingMode resizing_mode = follow_left_top,
      ViewFlags flags = ViewFlag::will_draw | ViewFlag::navigable);
  /// NewGUI: a button for a layout.
  /// \param name Its name, as find_view() and scripting look it up.
  /// \param off The picture while off and enabled; the button keeps it.
  /// \param on The picture while on and enabled; the button keeps it.
  /// \param message The message it sends when it is used; the button owns it.
  /// nullptr for none.
  /// \param behavior One-state or two-state.
  /// \param flags What it asks of its window (flags()).
  PictureButton(
      std::string_view name, gfx::Picture off, gfx::Picture on,
      std::unique_ptr<Message> message,
      PictureButtonBehavior behavior = PictureButtonBehavior::one_state,
      ViewFlags flags = ViewFlag::will_draw | ViewFlag::navigable);

  /// The picture of its state, and the focus frame.
  /// \param context The canvas, look and environment to draw with, valid for
  /// this call only.
  void draw(look::DrawContext& context) override;
  /// Enter and space press it (a one-state button goes on and off) and invoke.
  /// \param bytes The typed text, UTF-8; possibly empty.
  void key_down(std::string_view bytes) override;
  /// Presses it: on, or toggled for a two-state button.
  /// \param where The mouse position, in its coordinates.
  void mouse_down(gfx::Point where) override;
  /// Ends the press. Over it: a one-state button off again, then it invokes.
  /// Outside it, or on a button disabled since the press: the value from
  /// before the press, nothing sent.
  /// \param where The mouse position, in its coordinates.
  void mouse_up(gfx::Point where) override;
  /// While pressed: the value from before the press outside it, the new one
  /// over it.
  /// \param where The mouse position, in its coordinates.
  /// \param transit Whether the mouse entered, moved inside, left or moved
  /// outside the view.
  /// \param drag_message The dragged message, valid during the call; nullptr if
  /// nothing is dragged.
  void mouse_moved(gfx::Point where, MouseTransit transit,
                   const Message* drag_message) override;
  /// NewGUI: the size of the larger enabled picture.
  /// \param width Receives the right edge of the wider enabled picture's
  /// bounds, in logical pixels; 0 without pictures. May be nullptr.
  /// \param height Receives the bottom edge of the higher enabled picture's
  /// bounds, in logical pixels; 0 without pictures. May be nullptr.
  void get_preferred_size(float* width, float* height) override;

  /// What it shows when on and enabled.
  /// \param picture The picture to show on and enabled; copied.
  virtual void set_enabled_on(const gfx::Picture& picture);
  /// What it shows when off and enabled.
  /// \param picture The picture to show off and enabled; copied.
  virtual void set_enabled_off(const gfx::Picture& picture);
  /// What it shows when on and disabled.
  /// \param picture The picture to show on and disabled; copied.
  virtual void set_disabled_on(const gfx::Picture& picture);
  /// What it shows when off and disabled.
  /// \param picture The picture to show off and disabled; copied.
  virtual void set_disabled_off(const gfx::Picture& picture);
  /// The picture when on and enabled; the constructor sets it.
  /// \return The picture, owned by the button and valid until it is set again;
  /// never nullptr.
  [[nodiscard]] const gfx::Picture* enabled_on() const;
  /// The picture when off and enabled; the constructor sets it.
  /// \return The picture, owned by the button and valid until it is set again;
  /// never nullptr.
  [[nodiscard]] const gfx::Picture* enabled_off() const;
  /// The picture when on and disabled, nullptr if not set.
  /// \return The picture, owned by the button and valid until it is set again;
  /// nullptr if not set.
  [[nodiscard]] const gfx::Picture* disabled_on() const;
  /// The picture when off and disabled, nullptr if not set.
  /// \return The picture, owned by the button and valid until it is set again;
  /// nullptr if not set.
  [[nodiscard]] const gfx::Picture* disabled_off() const;

  /// One-state or two-state.
  /// \param behavior One-state or two-state; the value stays as it is.
  virtual void set_behavior(PictureButtonBehavior behavior);
  /// One-state or two-state.
  /// \return one_state or two_state.
  [[nodiscard]] PictureButtonBehavior behavior() const;

  // Accessibility
  /// Role button; a two-state button toggle_button, checked while on.
  /// \param info Receives the description; nothing happens for nullptr.
  void get_accessible_info(accessibility::AccessibleInfo* info) const override;

 private:
  void cancel_press() override;
  [[nodiscard]] const gfx::Picture* picture_now() const;

  gfx::Picture enabled_off_;
  gfx::Picture enabled_on_;
  std::optional<gfx::Picture> disabled_off_;
  std::optional<gfx::Picture> disabled_on_;
  PictureButtonBehavior behavior_;
  // while pressed: the value before the press
  std::int32_t value_before_ = control_off;
  // while pressed: the value the press gives
  std::int32_t value_pressed_ = control_on;
};

}  // namespace ngui::widgets
