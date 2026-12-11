/*
 * Copyright 2001-2015, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <memory>
#include <string>
#include <string_view>

#include <libngui/export.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/invoker.hpp>
#include <libngui/view.hpp>

namespace ngui::gfx {
class Bitmap;
}  // namespace ngui::gfx

namespace ngui::widgets::details {
class ControlIcon;
}  // namespace ngui::widgets::details

namespace ngui::widgets {

inline constexpr std::int32_t control_off = 0; /*!< B_CONTROL_OFF */
inline constexpr std::int32_t control_on = 1;  /*!< B_CONTROL_ON */
inline constexpr std::int32_t control_partially_on =
    2; /*!< B_CONTROL_PARTIALLY_ON */

/*! The base of the controls (module W2), as Haiku's BControl: a view with a
    label, a value and an enabled state that sends its message when the
    user changes it (BInvoker). Its target is its window unless set.

    An icon (set_icon()) is drawn beside the label by Button, CheckBox and
    RadioButton, as in Haiku.

    Not ported (yet): the notices to watchers, and the field "be:sender" of
    the invocation message (BMessage has no messenger fields).
*/
class NGUI_EXPORT Control : public BView, public BInvoker {
 public:
  Control(gfx::Rect frame, std::string_view name, std::string_view label,
          std::unique_ptr<BMessage> message, BResizingMode resizing_mode,
          BViewFlags flags);
  /*!< A control at \a frame that sends \a message. */
  Control(std::string_view name, std::string_view label,
          std::unique_ptr<BMessage> message, BViewFlags flags);
  /*!< A control for a layout. */
  ~Control() override;
  /*!< Destroys the control and its message. */

  void WindowActivated(bool active) override;
  /*!< Draws the focus anew. */
  void AttachedToWindow() override;
  /*!< Makes the window the target if none is set. */

  void MakeFocus(bool focus = true) override;
  /*!< Draws the focus anew. */
  void KeyDown(std::string_view bytes) override;
  /*!< Enter and space toggle the value and invoke. */

  virtual void set_label(std::string_view label);
  /*!< Sets the label; empty for none. */
  const std::string& label() const;
  /*!< The label; empty if there is none. */

  virtual void set_value(std::int32_t value);
  /*!< Sets the value (control_off, control_on ...). */
  std::int32_t value() const;
  /*!< The value. */

  virtual void set_enabled(bool enabled);
  /*!< Enables or disables it; a disabled control is not
       Navigable. */
  bool is_enabled() const;
  /*!< Whether it is enabled. */

  std::expected<void, Error> Invoke(const BMessage* message = nullptr) override;
  /*!< Sends a copy of \a message (Message() by default)
       with "when", "source" and "be:value". */
  void MessageReceived(BMessage* message) override;
  /*!< Scripting: gets and sets "Enabled", "Label" and
       "Value"; otherwise as BView's. */
  BHandler* ResolveSpecifier(BMessage* message, std::int32_t index,
                             const BMessage& specifier, std::uint32_t form,
                             std::string_view property) override;
  /*!< Its scripting properties; otherwise as BView's. */
  std::expected<void, Error> GetSupportedSuites(BMessage* data) override;
  /*!< "suite/vnd.Be-control" and BView's. */

  virtual std::expected<void, Error> set_icon(const gfx::Bitmap* bitmap,
                                              BIconFlags flags = {});
  /*!< Haiku's SetIcon(): a copy of \a bitmap as the icon
       (nullptr: none), prepared by \a flags (trimmed, with
       derived active and disabled bitmaps); converted to
       rgba32. InvalidArgument for an invalid bitmap. */
  std::expected<void, Error> set_icon_bitmap(const gfx::Bitmap* bitmap,
                                             BIconState which,
                                             bool disabled = false);
  /*!< One of the icon's bitmaps: a copy of \a bitmap,
       converted to rgba32 (nullptr: none). */
  const gfx::Bitmap* icon_bitmap(BIconState which, bool disabled = false) const;
  /*!< One of the icon's bitmaps, nullptr if there is
       none. */

  // Accessibility

  void GetAccessibleInfo(accessibility::AccessibleInfo* info) const override;
  /*!< Its label as name, disabled, click while enabled. */
  std::expected<void, Error> PerformAccessibleAction(
      accessibility::AccessibleAction action, const BMessage& data) override;
  /*!< Click as Space does (KeyDown()), while enabled. */

 protected:
  bool is_focus_changing() const;
  /*!< Inside MakeFocus(). */
  bool is_tracking() const;
  /*!< Whether it follows the mouse. */
  void set_tracking(bool state);
  /*!< Sets whether it follows the mouse. */
  void set_value_no_update(std::int32_t value);
  /*!< Sets the value without drawing. */

 private:
  void init_data();

  std::unique_ptr<details::ControlIcon> icon_;
  std::string label_;
  std::int32_t value_ = control_off;
  bool enabled_ = true;
  bool focus_changing_ = false;
  bool tracking_ = false;
  bool wants_nav_ = false;
};

}  // namespace ngui::widgets
