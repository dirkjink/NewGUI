/*
 * Copyright 2001-2015, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief CheckBox: a box that is checked, not checked or partially checked.

#include <libngui/export.hpp>
#include <libngui/widgets/control.hpp>

#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <string_view>

namespace ngui::widgets {

/// A box that is checked or not, or partially (Haiku's BCheckBox). A click,
/// Enter or space moves to the next state: off to on, on to off, partially on
/// to on (or to off, see set_partial_state_to_off()).
///
/// Differences to Haiku: the mouse is always followed asynchronously; sizes are
/// pixel counts, one more than Haiku's.
class LIBNGUI_EXPORT CheckBox : public Control {
 public:
  /// A check box at \a frame, at least as high as the font needs.
  /// \param frame Its frame, in the future parent's coordinates; made taller if
  /// the font needs more height.
  /// \param name Its name, as find_view() and scripting look it up.
  /// \param label The label beside the box; empty for none.
  /// \param message The message it sends when the user changes the state; the
  /// check box owns it. nullptr for none.
  /// \param resizing_mode How it follows its parent's size (resizing_mode()).
  /// \param flags What it asks of its window (flags()).
  CheckBox(gfx::Rect frame, std::string_view name, std::string_view label,
           std::unique_ptr<Message> message,
           ResizingMode resizing_mode = follow_left_top,
           ViewFlags flags = ViewFlag::will_draw | ViewFlag::navigable);
  /// A check box for a layout.
  /// \param name Its name, as find_view() and scripting look it up.
  /// \param label The label beside the box; empty for none.
  /// \param message The message it sends when the user changes the state; the
  /// check box owns it. nullptr for none.
  /// \param flags What it asks of its window (flags()); will_draw and navigable
  /// are always added.
  CheckBox(std::string_view name, std::string_view label,
           std::unique_ptr<Message> message,
           ViewFlags flags = ViewFlag::will_draw | ViewFlag::navigable);
  /// A check box for a layout, without a name.
  /// \param label The label beside the box; empty for none.
  /// \param message The message it sends when the user changes the state; the
  /// check box owns it. nullptr for none.
  explicit CheckBox(std::string_view label,
                    std::unique_ptr<Message> message = nullptr);

  /// The box and the label by the look.
  /// \param context The canvas, look and environment to draw with, valid for
  /// this call only.
  void draw(look::DrawContext& context) override;

  /// Enter and space move to the next state.
  /// \param bytes The text the key types, possibly empty; other keys go to
  /// View::key_down().
  void key_down(std::string_view bytes) override;
  /// NewGUI: when the look changes, a check box made with a frame takes the
  /// height its constructor gives it with the new look's font (specification
  /// 18.7).
  /// \param message The message to handle; owned by the looper, not nullptr.
  void message_received(Message* message) override;
  /// Outlines the box and follows the mouse.
  /// \param where The mouse position, in its coordinates.
  void mouse_down(gfx::Point where) override;
  /// Moves to the next state if released inside.
  /// \param where The mouse position, in its coordinates; inside its bounds,
  /// the state moves on and the message is sent.
  void mouse_up(gfx::Point where) override;
  /// Outlined while the mouse is inside.
  /// \param where The mouse position, in its coordinates.
  /// \param transit Whether the mouse entered, moved inside, left or moved
  /// outside the view.
  /// \param drag_message The dragged message, owned by the toolkit; nullptr if
  /// nothing is dragged.
  void mouse_moved(gfx::Point where, MouseTransit transit,
                   const Message* drag_message) override;

  /// The box, the label spacing and the label.
  /// \param width Receives the preferred width, in logical pixels; may be
  /// nullptr.
  /// \param height Receives the preferred height, in logical pixels; may be
  /// nullptr.
  void get_preferred_size(float* width, float* height) override;
  /// The preferred size unless set explicitly.
  /// \return The explicit minimum where set, else the preferred size, in
  /// logical pixels.
  gfx::Size min_size() override;
  /// The preferred size unless set explicitly.
  /// \return The explicit maximum where set, else the preferred size, in
  /// logical pixels.
  gfx::Size max_size() override;
  /// The box, the label spacing and the label.
  /// \return The explicit preferred size where set, else the measured one, in
  /// logical pixels.
  gfx::Size preferred_size() override;
  /// Left, vertically centered.
  /// \return The explicit alignment where set, else left and vertically
  /// centered.
  layout::Alignment layout_alignment() override;

  /// control_off, control_on or control_partially_on; other values are on.
  /// \param value The new state: control_off, control_on or
  /// control_partially_on; any other value counts as control_on. Drawn anew if
  /// it changes.
  void set_value(std::int32_t value) override;

  /// Whether partially on goes to off (not on).
  /// \return true if a partially on box goes to off when used, false if it goes
  /// to on (the default).
  [[nodiscard]] bool is_partial_state_to_off() const;
  /// Sets where partially on goes.
  /// \param partial_to_off true for partially on to go to off, false for it to
  /// go to on.
  void set_partial_state_to_off(bool partial_to_off);

  // Accessibility

  /// As Control's, with disabled ones made too (as in Haiku).
  /// \param bitmap The bitmap to copy, which stays the caller's; nullptr
  /// removes the icon.
  /// \param flags How the icon is prepared; a disabled bitmap is always derived
  /// as well.
  /// \return The result of Control::set_icon(): nothing on success,
  /// ErrorCode::invalid_argument for an invalid bitmap or, when trimmed, a
  /// fully transparent one, ErrorCode::out_of_memory if no bitmap for the icon
  /// can be made.
  [[nodiscard]] std::expected<void, Error> set_icon(
      const gfx::Bitmap* bitmap, IconFlags flags = {}) override;
  /// As the other set_icon(), for an icon drawn for the window's scale.
  /// \param icon The icon; the control keeps a copy.
  /// \param flags How the icon is prepared, with the same additions.
  /// \return Nothing on success; the error of Control::set_icon().
  [[nodiscard]] std::expected<void, Error> set_icon(
      const gfx::Icon& icon, IconFlags flags = {}) override;

  /// Role check_box, checked when on, mixed when partly on.
  /// \param info Filled in; nothing happens if it is nullptr.
  void get_accessible_info(accessibility::AccessibleInfo* info) const override;

 protected:
  /// Drops the cached preferred size.
  /// \param descendants Whether the descendants' layouts are invalidated too.
  void layout_invalidated(bool descendants) override;

 private:
  void cancel_press() override;
  [[nodiscard]] gfx::Rect check_box_frame(
      const text::FontHeight& font_height) const;
  [[nodiscard]] gfx::Rect check_box_frame() const;
  gfx::Size validate_preferred_size();
  [[nodiscard]] std::int32_t next_state() const;

  gfx::Size preferred_size_ = layout::unset_size;
  // the height the frame constructor was given
  std::optional<float> frame_height_;
  bool outlined_ = false;
  bool partial_to_off_ = false;
};

}  // namespace ngui::widgets
