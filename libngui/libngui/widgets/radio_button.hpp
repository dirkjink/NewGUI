/*
 * Copyright 2001-2008, Haiku, Inc. All rights reserved.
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

/*! One choice of several (Haiku's BRadioButton): turned on, it turns off
    the radio buttons among its siblings. A click, Enter or space turn it
    on; it cannot be turned off by the user.

    Differences to Haiku: the mouse is always followed asynchronously; it
    is centered vertically in a layout (Haiku: vertically unset, which
    moves it above its cell when the cell is higher); no icons (W7); the
    special cases of GroupBox come with GroupBox (W1). Sizes are pixel counts,
   one more than Haiku's.
*/
class LIBNGUI_EXPORT RadioButton : public Control {
 public:
  RadioButton(gfx::Rect frame, std::string_view name, std::string_view label,
              std::unique_ptr<Message> message,
              ResizingMode resizing_mode = follow_left_top,
              ViewFlags flags = ViewFlag::will_draw | ViewFlag::navigable);
  /*!< A radio button at \a frame, at least as high as
       it needs. */
  RadioButton(std::string_view name, std::string_view label,
              std::unique_ptr<Message> message,
              ViewFlags flags = ViewFlag::will_draw | ViewFlag::navigable);
  /*!< A radio button for a layout. */
  RadioButton(std::string_view label,
              std::unique_ptr<Message> message = nullptr);
  /*!< A radio button for a layout, without a name. */
  ~RadioButton() override;
  /*!< Destroys the radio button. */

  void draw(look::DrawContext& context) override;
  /*!< The knob and the label by the look. */

  void mouse_down(gfx::Point where) override;
  /*!< Outlines the knob and follows the mouse. */
  void mouse_up(gfx::Point where) override;
  /*!< Turns it on if released inside. */
  void mouse_moved(gfx::Point where, MouseTransit transit,
                   const Message* drag_message) override;
  /*!< Outlined while the mouse is inside. */
  void key_down(std::string_view bytes) override;
  /*!< Enter and space turn it on. */
  void frame_resized(float new_width, float new_height) override;
  /*!< Draws it anew. */

  void set_value(std::int32_t value) override;
  /*!< Sets the value; on turns off its siblings. */

  void get_preferred_size(float* width, float* height) override;
  /*!< The knob, the label spacing and the label. */
  gfx::Size max_size() override;
  /*!< The preferred size unless set explicitly. */
  layout::Alignment layout_alignment() override;
  /*!< Left, vertically centered. */

  // Accessibility

  std::expected<void, Error> set_icon(const gfx::Bitmap* bitmap,
                                      IconFlags flags = {}) override;
  /*!< As Control's, with disabled ones made
       too (as in Haiku). */

  void get_accessible_info(accessibility::AccessibleInfo* info) const override;
  /*!< Role radio_button, checked when on. */

 private:
  gfx::Rect knob_frame(const text::FontHeight& font_height) const;
  gfx::Rect knob_frame() const;

  bool outlined_ = false;
};

}  // namespace ngui::widgets
