/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief Switch: a switch that is on or off.

#include <libngui/export.hpp>
#include <libngui/widgets/control.hpp>

#include <cstdint>
#include <memory>
#include <string_view>

namespace ngui::widgets {

/// A switch that is on or off, with a label beside it (NewGUI; Haiku has none).
/// A click, Enter or space switches it and invokes its message, as CheckBox
/// does; its value is control_on or control_off. The look draws it
/// (ControlLook::draw_switch(), specification 18.14) at the look's size
/// (ControlLook::switch_size()), the label after it.
class LIBNGUI_EXPORT Switch : public Control {
 public:
  /// A switch at \a frame.
  /// \param frame Its frame, in the future parent's coordinates.
  /// \param name Its name, as find_view() and scripting look it up.
  /// \param label The label; empty for none.
  /// \param message The message it sends when it is switched; the switch owns
  /// it. nullptr for none.
  /// \param resizing_mode How it follows its parent's size (resizing_mode()).
  /// \param flags What it asks of its window (flags()).
  Switch(gfx::Rect frame, std::string_view name, std::string_view label,
         std::unique_ptr<Message> message,
         ResizingMode resizing_mode = follow_left_top,
         ViewFlags flags = ViewFlag::will_draw | ViewFlag::navigable);
  /// A switch for a layout.
  /// \param name Its name, as find_view() and scripting look it up.
  /// \param label The label; empty for none.
  /// \param message The message it sends when it is switched; the switch owns
  /// it. nullptr for none.
  /// \param flags What it asks of its window (flags()).
  Switch(std::string_view name, std::string_view label,
         std::unique_ptr<Message> message,
         ViewFlags flags = ViewFlag::will_draw | ViewFlag::navigable);
  /// A switch for a layout, without a name, as CheckBox has one (NewGUI: API
  /// consistency finding 82).
  /// \param label The label beside the switch; empty for none.
  /// \param message The message it sends when the user changes the state; the
  /// switch owns it. nullptr for none.
  explicit Switch(std::string_view label,
                  std::unique_ptr<Message> message = nullptr);

  /// The switch and the label by the look.
  /// \param context The canvas, look and environment to draw with, valid for
  /// this call only.
  void draw(look::DrawContext& context) override;
  /// Enter and space switch it.
  /// \param bytes The typed text, UTF-8; possibly empty. Other keys go to
  /// View::key_down().
  void key_down(std::string_view bytes) override;
  /// Marks it pressed and follows the mouse.
  /// \param where The mouse position, in its coordinates; unused.
  void mouse_down(gfx::Point where) override;
  /// Switches it if released inside.
  /// \param where The mouse position, in its coordinates.
  void mouse_up(gfx::Point where) override;
  /// Pressed while the mouse is inside.
  /// \param where The mouse position, in its coordinates.
  /// \param transit Whether the mouse entered, moved inside, left or moved
  /// outside the view; unused.
  /// \param drag_message The dragged message, valid during the call; nullptr if
  /// nothing is dragged. Unused.
  void mouse_moved(gfx::Point where, MouseTransit transit,
                   const Message* drag_message) override;
  /// Measures it anew with the window's look.
  void attached_to_window() override;

  /// The switch, the label spacing and the label.
  /// \param width Receives the preferred width, in logical pixels; may be
  /// nullptr.
  /// \param height Receives the preferred height, in logical pixels; may be
  /// nullptr.
  void get_preferred_size(float* width, float* height) override;
  /// The preferred size unless set explicitly.
  /// \return The minimum size, in logical pixels.
  gfx::Size min_size() override;
  /// The preferred size unless set explicitly.
  /// \return The maximum size, in logical pixels.
  gfx::Size max_size() override;
  /// The switch, the label spacing and the label.
  /// \return The preferred size, in logical pixels.
  gfx::Size preferred_size() override;
  /// Left, vertically centered.
  /// \return The explicit alignment where set, otherwise left and vertically
  /// centered.
  layout::Alignment layout_alignment() override;
  /// control_off, or on for any other value.
  /// \param value The new value; control_off switches it off, any other value
  /// on. It is drawn anew if it changes.
  void set_value(std::int32_t value) override;

  // Accessibility

  /// Role toggle_switch, checked when on.
  /// \param info Receives the description; nothing happens for nullptr.
  void get_accessible_info(accessibility::AccessibleInfo* info) const override;

 protected:
  /// Drops the cached preferred size.
  /// \param descendants Whether the descendants are invalidated as well;
  /// unused.
  void layout_invalidated(bool descendants = false) override;

 private:
  [[nodiscard]] gfx::Rect switch_frame() const;
  gfx::Size validate_preferred_size();
  void toggle();

  gfx::Size preferred_size_ = layout::unset_size;
  bool pressed_ = false;
};

}  // namespace ngui::widgets
