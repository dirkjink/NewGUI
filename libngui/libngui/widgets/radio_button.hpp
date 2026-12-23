/*
 * Copyright 2001-2008, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief RadioButton: one choice of several.

#include <libngui/export.hpp>
#include <libngui/widgets/control.hpp>

#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <string_view>

namespace ngui::widgets {

/// One choice of several (Haiku's BRadioButton): turned on, it turns off the
/// radio buttons among its siblings. A click, Enter or space turn it on; it
/// cannot be turned off by the user.
///
/// Differences to Haiku: the mouse is always followed asynchronously; it is
/// centered vertically in a layout (Haiku: vertically unset, which moves it
/// above its cell when the cell is higher); switching on turns off the sibling
/// radio buttons only, Haiku's cases for a parent BBox are not ported. Sizes
/// are pixel counts, one more than Haiku's.
class LIBNGUI_EXPORT RadioButton : public Control {
 public:
  /// A radio button at \a frame, at least as high as it needs.
  /// \param frame Its frame, in the future parent's coordinates; made higher
  /// if it is lower than the preferred height.
  /// \param name Its name, as find_view() and scripting look it up.
  /// \param label The label; empty for none.
  /// \param message The message it sends when it is turned on; the radio
  /// button owns it. nullptr for none.
  /// \param resizing_mode How it follows its parent's size (resizing_mode()).
  /// \param flags What it asks of its window (flags()).
  RadioButton(gfx::Rect frame, std::string_view name, std::string_view label,
              std::unique_ptr<Message> message,
              ResizingMode resizing_mode = follow_left_top,
              ViewFlags flags = ViewFlag::will_draw | ViewFlag::navigable);
  /// A radio button for a layout.
  /// \param name Its name, as find_view() and scripting look it up.
  /// \param label The label; empty for none.
  /// \param message The message it sends when it is turned on; the radio
  /// button owns it. nullptr for none.
  /// \param flags What it asks of its window (flags()).
  RadioButton(std::string_view name, std::string_view label,
              std::unique_ptr<Message> message,
              ViewFlags flags = ViewFlag::will_draw | ViewFlag::navigable);
  /// A radio button for a layout, without a name.
  /// \param label The label; empty for none.
  /// \param message The message it sends when it is turned on; the radio
  /// button owns it. nullptr for none.
  explicit RadioButton(std::string_view label,
                       std::unique_ptr<Message> message = nullptr);

  /// The knob and the label by the look.
  /// \param context The canvas, look and environment to draw with, valid for
  /// this call only.
  void draw(look::DrawContext& context) override;

  /// NewGUI: when the look changes, a radio button made with a frame takes the
  /// height its constructor gives it with the new look's font (specification
  /// 18.7).
  /// \param message The message to handle; owned by the looper, not nullptr.
  void message_received(Message* message) override;
  /// Outlines the knob and follows the mouse.
  /// \param where The mouse position, in its coordinates.
  void mouse_down(gfx::Point where) override;
  /// Turns it on if released inside.
  /// \param where The mouse position, in its coordinates.
  void mouse_up(gfx::Point where) override;
  /// Outlined while the mouse is inside.
  /// \param where The mouse position, in its coordinates.
  /// \param transit Whether the mouse entered, moved inside, left or moved
  /// outside the view.
  /// \param drag_message The dragged message, owned by the toolkit and valid
  /// during the call; nullptr if nothing is dragged.
  void mouse_moved(gfx::Point where, MouseTransit transit,
                   const Message* drag_message) override;
  /// Enter and space turn it on.
  /// \param bytes The typed text, UTF-8; possibly empty. Other keys go to
  /// Control::key_down().
  void key_down(std::string_view bytes) override;
  /// Draws it anew.
  /// \param new_width The frame's new width, in logical pixels.
  /// \param new_height The frame's new height, in logical pixels.
  void frame_resized(float new_width, float new_height) override;

  /// Sets the value; on turns off its siblings.
  /// \param value The new value; control_off is off, any other value is
  /// stored as control_on (NewGUI: Haiku stored it as given) and turns off the
  /// sibling radio buttons.
  void set_value(std::int32_t value) override;

  /// The knob, the label spacing and the label.
  /// \param width Receives the preferred width, in logical pixels; may be
  /// nullptr.
  /// \param height Receives the preferred height, in logical pixels; may be
  /// nullptr.
  void get_preferred_size(float* width, float* height) override;
  /// The preferred size unless set explicitly.
  /// \return The maximum size, in logical pixels.
  gfx::Size max_size() override;
  /// Left, vertically centered.
  /// \return How layouts align it in a larger cell.
  layout::Alignment layout_alignment() override;

  // Accessibility

  /// As Control's, with disabled ones made too (as in Haiku).
  /// \param bitmap The bitmap to copy, which stays the caller's; nullptr
  /// removes the icon.
  /// \param flags How the icon is prepared; create_disabled is always added.
  /// \return Nothing on success; Control::set_icon()'s errors.
  [[nodiscard]] std::expected<void, Error> set_icon(
      const gfx::Bitmap* bitmap, IconFlags flags = {}) override;
  /// As the other set_icon(), for an icon drawn for the window's scale.
  /// \param icon The icon; the control keeps a copy.
  /// \param flags How the icon is prepared, with the same additions.
  /// \return Nothing on success; the error of Control::set_icon().
  [[nodiscard]] std::expected<void, Error> set_icon(
      const gfx::Icon& icon, IconFlags flags = {}) override;

  /// Role radio_button, checked when on.
  /// \param info Receives the description; nothing happens for nullptr.
  void get_accessible_info(accessibility::AccessibleInfo* info) const override;

 private:
  void cancel_press() override;
  [[nodiscard]] gfx::Rect knob_frame(const text::FontHeight& font_height) const;

  // the height the frame constructor was given
  std::optional<float> frame_height_;
  bool outlined_ = false;
};

}  // namespace ngui::widgets
