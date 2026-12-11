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
class NGUI_EXPORT RadioButton : public Control {
 public:
  RadioButton(gfx::Rect frame, std::string_view name, std::string_view label,
              std::unique_ptr<BMessage> message,
              BResizingMode resizing_mode = kFollowLeftTop,
              BViewFlags flags = BViewFlag::WillDraw | BViewFlag::Navigable);
  /*!< A radio button at \a frame, at least as high as
       it needs. */
  RadioButton(std::string_view name, std::string_view label,
              std::unique_ptr<BMessage> message,
              BViewFlags flags = BViewFlag::WillDraw | BViewFlag::Navigable);
  /*!< A radio button for a layout. */
  RadioButton(std::string_view label,
              std::unique_ptr<BMessage> message = nullptr);
  /*!< A radio button for a layout, without a name. */
  ~RadioButton() override;
  /*!< Destroys the radio button. */

  void Draw(look::DrawContext& context) override;
  /*!< The knob and the label by the look. */

  void MouseDown(gfx::Point where) override;
  /*!< Outlines the knob and follows the mouse. */
  void MouseUp(gfx::Point where) override;
  /*!< Turns it on if released inside. */
  void MouseMoved(gfx::Point where, BMouseTransit transit,
                  const BMessage* drag_message) override;
  /*!< Outlined while the mouse is inside. */
  void KeyDown(std::string_view bytes) override;
  /*!< Enter and space turn it on. */
  void FrameResized(float new_width, float new_height) override;
  /*!< Draws it anew. */

  void set_value(std::int32_t value) override;
  /*!< Sets the value; on turns off its siblings. */

  void GetPreferredSize(float* width, float* height) override;
  /*!< The knob, the label spacing and the label. */
  gfx::Size MaxSize() override;
  /*!< The preferred size unless set explicitly. */
  BAlignment LayoutAlignment() override;
  /*!< Left, vertically centered. */

  // Accessibility

  std::expected<void, Error> set_icon(const gfx::Bitmap* bitmap,
                                      BIconFlags flags = {}) override;
  /*!< As Control's, with disabled ones made
       too (as in Haiku). */

  void GetAccessibleInfo(accessibility::AccessibleInfo* info) const override;
  /*!< Role radio_button, checked when on. */

 private:
  gfx::Rect knob_frame(const text::FontHeight& font_height) const;
  gfx::Rect knob_frame() const;

  bool outlined_ = false;
};

}  // namespace ngui::widgets
