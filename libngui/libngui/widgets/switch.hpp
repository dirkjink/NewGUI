/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <memory>
#include <string_view>

#include <libngui/export.hpp>
#include <libngui/widgets/control.hpp>

namespace ngui::widgets {

/*! A switch that is on or off, with a label beside it (NewGUI; Haiku has
    none). A click, Enter or space switches it and invokes its message, as
    CheckBox does; its value is control_on or control_off. The look draws it
    (ControlLook::draw_switch(), specification 18.14) at the look's size
    (ControlLook::switch_size()), the label after it.
*/
class LIBNGUI_EXPORT Switch : public Control {
 public:
  Switch(gfx::Rect frame, std::string_view name, std::string_view label,
         std::unique_ptr<Message> message,
         ResizingMode resizing_mode = follow_left_top,
         ViewFlags flags = ViewFlag::will_draw | ViewFlag::navigable);
  /*!< A switch at \a frame. */
  Switch(std::string_view name, std::string_view label,
         std::unique_ptr<Message> message,
         ViewFlags flags = ViewFlag::will_draw | ViewFlag::navigable);
  /*!< A switch for a layout. */
  ~Switch() override;
  /*!< Destroys the switch. */

  void draw(look::DrawContext& context) override;
  /*!< The switch and the label by the look. */
  void key_down(std::string_view bytes) override;
  /*!< Enter and space switch it. */
  void mouse_down(gfx::Point where) override;
  /*!< Marks it pressed and follows the mouse. */
  void mouse_up(gfx::Point where) override;
  /*!< Switches it if released inside. */
  void mouse_moved(gfx::Point where, MouseTransit transit,
                   const Message* drag_message) override;
  /*!< Pressed while the mouse is inside. */
  void attached_to_window() override;
  /*!< Measures it anew with the window's look. */

  void get_preferred_size(float* width, float* height) override;
  /*!< The switch, the label spacing and the label. */
  gfx::Size min_size() override;
  /*!< The preferred size unless set explicitly. */
  gfx::Size max_size() override;
  /*!< The preferred size unless set explicitly. */
  gfx::Size preferred_size() override;
  /*!< The switch, the label spacing and the label. */
  layout::Alignment layout_alignment() override;
  /*!< Left, vertically centered. */
  void set_value(std::int32_t value) override;
  /*!< control_off, or on for any other value. */

  // Accessibility

  void get_accessible_info(accessibility::AccessibleInfo* info) const override;
  /*!< Role toggle_switch, checked when on. */

 protected:
  void layout_invalidated(bool descendants = false) override;
  /*!< Drops the cached preferred size. */

 private:
  gfx::Rect switch_frame() const;
  gfx::Size validate_preferred_size();
  void toggle();

  gfx::Size preferred_size_ = layout::unset_size;
  bool pressed_ = false;
};

}  // namespace ngui::widgets
