/*
 * Copyright 2004-2015, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <cstdint>
#include <expected>
#include <memory>
#include <string_view>

#include <libngui/export.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/widgets/control.hpp>

namespace ngui::widgets {

class TextView;

/*! What the two buttons of a spinner show (Haiku's spinner_button_style). */
enum class SpinnerButtonStyle : std::uint8_t {
  horizontal_arrows, /*!< SPINNER_BUTTON_HORIZONTAL_ARROWS: left and right */
  vertical_arrows,   /*!< SPINNER_BUTTON_VERTICAL_ARROWS: up and down */
  plus_minus         /*!< SPINNER_BUTTON_PLUS_MINUS: − and + (the default) */
};

/*! A text field with a label and two small buttons on its right that nudge
    its value down and up (Haiku's BAbstractSpinner, a private class there).
    Subclasses say what a step is (increment(), decrement()) and how the
    text becomes the value (set_value_from_text()): Spinner for int32,
    DecimalSpinner for decimal numbers.

    The text field takes Enter and Space as "take the text", the up and
    down arrows as steps (with horizontal arrow buttons: Control with the
    left and right arrows, as the plain arrows move the caret); leaving it
    takes the text too. A button steps when it is pressed and again every
    200 ms while it stays pressed.

    Differences to Haiku: the text view, the buttons and the layout items
    are owned (create_label_layout_item() and create_text_view_layout_item()
   hand them over once, as TextField's); Navigable given to the constructor goes
   to the text field (BView::SetFlags() is no hook: Haiku moved it there in
   SetFlags() as well); sizes are pixel counts, one more than Haiku's. The
   scripting properties are implemented: Haiku lists "Align", "button_style" and
   "Divider" but answers only Control's; the "Message" property is left out (a
   message is no scripting value here). No archiving.
*/
class NGUI_EXPORT AbstractSpinner : public Control {
 public:
  AbstractSpinner(gfx::Rect frame, std::string_view name,
                  std::string_view label, std::unique_ptr<BMessage> message,
                  BResizingMode resizing_mode = kFollowLeftTop,
                  BViewFlags flags = BViewFlag::WillDraw |
                                     BViewFlag::Navigable);
  /*!< A spinner at \a frame that sends \a message. */
  AbstractSpinner(std::string_view name, std::string_view label,
                  std::unique_ptr<BMessage> message,
                  BViewFlags flags = BViewFlag::WillDraw |
                                     BViewFlag::Navigable);
  /*!< A spinner for a layout. */
  ~AbstractSpinner() override;

  std::expected<void, Error> GetSupportedSuites(BMessage* message) override;
  /*!< "suite/vnd.Haiku-spinner" and Control's. */
  BHandler* ResolveSpecifier(BMessage* message, std::int32_t index,
                             const BMessage& specifier, std::uint32_t form,
                             std::string_view property) override;
  /*!< Itself for "Align", "button_style" and "Divider". */

  void AttachedToWindow() override;
  /*!< Sets the text and the buttons from the value. */
  void Draw(look::DrawContext& context) override;
  /*!< The label and the frame of the text field. */
  void FrameResized(float width, float height) override;
  virtual void value_changed();
  /*!< Hook: the value changed (by a step or the text). */
  void MessageReceived(BMessage* message) override;
  /*!< Scripting ("Align", "button_style", "Divider");
       otherwise as Control's. */

  virtual void decrement() = 0;
  /*!< One step down. */
  virtual void increment() = 0;
  /*!< One step up. */

  void MakeFocus(bool focus = true) override;
  /*!< Focuses the text field. */
  void ResizeToPreferred() override;
  /*!< Also puts the divider after the label. */
  void WindowActivated(bool active) override;
  /*!< Draws the focus anew. */

  BHorizontalAlignment alignment() const;
  /*!< How the label is aligned left of the divider. */
  virtual void set_alignment(BHorizontalAlignment align);
  /*!< Aligns the label. */
  SpinnerButtonStyle button_style() const;
  /*!< What the buttons show. */
  virtual void set_button_style(SpinnerButtonStyle button_style);
  /*!< Arrows or plus and minus. */
  float divider() const;
  /*!< Where the text field begins. */
  virtual void set_divider(float position);
  /*!< Moves the text field's left edge. */

  void set_enabled(bool enable) override;
  /*!< Also the text field (editable, navigable) and its
       colors. */
  void set_label(std::string_view label) override;

  virtual void set_value_from_text() = 0;
  /*!< Takes the text field's text as the value. */

  bool is_decrement_enabled() const;
  /*!< Whether the down button works. */
  virtual void set_decrement_enabled(bool enable);
  /*!< Enables or disables the down button. */
  bool is_increment_enabled() const;
  /*!< Whether the up button works. */
  virtual void set_increment_enabled(bool enable);
  /*!< Enables or disables the up button. */

  gfx::Size MinSize() override;
  /*!< Label, spacing and a field for "99999" with its two
       buttons. */
  gfx::Size MaxSize() override;
  /*!< Unlimited in width. */
  gfx::Size PreferredSize() override;
  /*!< The minimum size. */
  BAlignment LayoutAlignment() override;
  /*!< Left, vertically centered. */

  std::unique_ptr<layout::LayoutItem> create_label_layout_item();
  /*!< The label's part, for a grid; nullptr after the
       first call. */
  std::unique_ptr<layout::LayoutItem> create_text_view_layout_item();
  /*!< The field's part, with the buttons; nullptr after
       the first call. */

  TextView* text_view() const;
  /*!< The text field. */

  // Accessibility
  void GetAccessibleInfo(accessibility::AccessibleInfo* info) const override;
  /*!< Role spin_button, its label as name, its text as
       value; increment, decrement and set_value while
       enabled. */
  std::expected<void, Error> PerformAccessibleAction(
      accessibility::AccessibleAction action, const BMessage& data) override;
  /*!< Increment and Decrement step as the buttons do (if
       enabled); SetValue ("value") takes it as the text
       would be taken; Focus focuses the text field. */

 protected:
  void LayoutInvalidated(bool descendants) override;
  void DoLayout() override;

 private:
  class Button;
  class Field;
  class LabelLayoutItem;
  class TextViewLayoutItem;
  friend class Button;
  friend class Field;

  struct LayoutData {
    LabelLayoutItem* label_layout_item = nullptr;
    TextViewLayoutItem* text_view_layout_item = nullptr;
    float label_width = 0;
    float label_height = 0;
    float text_view_width = 0;
    float text_view_height = 0;
    gfx::Size min = {0, 0};
    bool valid = false;
  };

  void draw_label(look::DrawContext& context);
  void draw_text_view(look::DrawContext& context);
  void geometry(const gfx::Rect& rect, gfx::Rect& text_frame,
                gfx::Rect& decrement_frame, gfx::Rect& increment_frame) const;
  void init_object();
  void layout_text_view();
  void update_frame();
  void update_text_view_colors(bool enable);
  void validate_layout_data();

  BHorizontalAlignment alignment_ = BHorizontalAlignment::Left;
  SpinnerButtonStyle button_style_ = SpinnerButtonStyle::plus_minus;
  float divider_ = 0;
  LayoutData layout_data_;
  Field* text_view_ = nullptr;
  Button* increment_ = nullptr;
  Button* decrement_ = nullptr;
};

}  // namespace ngui::widgets
