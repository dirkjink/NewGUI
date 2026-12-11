/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <memory>
#include <string_view>

#include <libngui/export.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/widgets/control.hpp>

namespace ngui::widgets {

class ColorControl;

/*! A color well (NewGUI; Haiku has none, macOS's NSColorWell): it shows a
    color, and a click, Enter or space opens a picker below it, a popup with
    Haiku's BColorControl. Each color chosen there becomes the well's and
    invokes its message; a click outside the picker, on the well again,
    Escape, the window's deactivation or disabling the well closes it. Its
    value is the color as ColorControl's (red, green and blue in the upper
    three bytes). The look draws it (ControlLook::draw_color_well(),
    specification 18.19) at the look's size (ControlLook::color_well_size()) in
    one of three styles.
*/
class NGUI_EXPORT ColorWell : public Control {
 public:
  ColorWell(gfx::Rect frame, std::string_view name,
            std::unique_ptr<BMessage> message,
            look::ColorWellStyle style = look::ColorWellStyle::standard,
            BResizingMode resizing_mode = kFollowLeftTop,
            BViewFlags flags = BViewFlag::WillDraw | BViewFlag::Navigable);
  /*!< A well at \a frame. */
  ColorWell(std::string_view name, std::unique_ptr<BMessage> message,
            look::ColorWellStyle style = look::ColorWellStyle::standard,
            BViewFlags flags = BViewFlag::WillDraw | BViewFlag::Navigable);
  /*!< A well for a layout. */
  ~ColorWell() override;
  /*!< Destroys the well; its picker closes. */

  void set_color(const gfx::Color& color);
  /*!< Shows \a color (opaque), also in an open picker;
       invokes nothing. */
  gfx::Color color() const;
  /*!< The color shown, opaque. */
  void set_value(std::int32_t value) override;
  /*!< The color as ColorControl's value. */
  void set_style(look::ColorWellStyle style);
  /*!< Draws it in \a style and measures it anew. */
  look::ColorWellStyle style() const;
  /*!< The style it is drawn in. */

  void open_picker();
  /*!< Opens the picker below the well, if it is enabled
       and in a window; from the window's thread. */
  void close_picker();
  /*!< Closes the picker, if it is open. */
  bool is_picker_open() const;
  /*!< Whether the picker is open. */
  ColorControl* picker() const;
  /*!< The open picker's color control, or nullptr. */

  void Draw(look::DrawContext& context) override;
  /*!< The well by the look; Activated while the
       picker is open, Clicked while pressed. */
  void KeyDown(std::string_view bytes) override;
  /*!< Enter and space open or close the picker, Escape
       closes it. */
  void MouseDown(gfx::Point where) override;
  /*!< On the well: marks it pressed and opens or closes
       the picker. Elsewhere while the picker is open
       (the well hears every press then): outside the
       picker it closes it. */
  void MouseUp(gfx::Point where) override;
  /*!< Ends the press. */
  void MessageReceived(BMessage* message) override;
  /*!< Takes the picker's color and invokes the message;
       otherwise as Control's. */
  void set_enabled(bool enabled) override;
  /*!< Disabled, it closes the picker. */
  void WindowActivated(bool active) override;
  /*!< Inactive, it closes the picker. */
  void AttachedToWindow() override;
  /*!< Measures it anew with the window's look. */
  void DetachedFromWindow() override;
  /*!< Closes the picker. An override that does not
       call it leaves the picker open until the window
       closes it. */
  void GetPreferredSize(float* width, float* height) override;
  /*!< The look's size of the style. */
  gfx::Size MinSize() override;
  /*!< The preferred size unless set explicitly. */
  gfx::Size MaxSize() override;
  /*!< The preferred size unless set explicitly. */
  gfx::Size PreferredSize() override;
  /*!< The look's size of the style. */
  BAlignment LayoutAlignment() override;
  /*!< Left, vertically centered. */

  // Accessibility
  void GetAccessibleInfo(accessibility::AccessibleInfo* info) const override;
  /*!< Role color_well, the value "#rrggbb"; expanded while
       the picker is open. */
  std::expected<void, Error> PerformAccessibleAction(
      accessibility::AccessibleAction action, const BMessage& data) override;
  /*!< Click opens or closes the picker; SetValue
       ("#rrggbb" in "value") takes the color and invokes
       the message. */

 protected:
  void LayoutInvalidated(bool descendants = false) override;
  /*!< Drops the cached preferred size. */

 private:
  class PickerView;
  friend class PickerView;

  gfx::Rect well_frame() const;
  gfx::Size validate_preferred_size();
  void picker_gone();

  gfx::Size preferred_size_ = layout::unset_size;
  look::ColorWellStyle style_;
  PickerView* picker_ = nullptr;
  bool pressed_ = false;
};

}  // namespace ngui::widgets
