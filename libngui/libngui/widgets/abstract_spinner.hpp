/*
 * Copyright 2004-2015, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief AbstractSpinner: the base of the spinners.

#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <string_view>

#include <libngui/export.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/widgets/control.hpp>

namespace ngui::widgets {

class TextView;

/// What the two buttons of a spinner show (Haiku's spinner_button_style).
enum class SpinnerButtonStyle : std::uint8_t {
  horizontal_arrows,  ///< SPINNER_BUTTON_HORIZONTAL_ARROWS: left and right
  vertical_arrows,    ///< SPINNER_BUTTON_VERTICAL_ARROWS: up and down
  plus_minus          ///< SPINNER_BUTTON_PLUS_MINUS: − and + (the default)
};

/// A text field with a label and two small buttons on its right that nudge
///  its value down and up (Haiku's BAbstractSpinner, a private class there).
///  Subclasses say what a step is (increment(), decrement()) and how the
///  text becomes the value (set_value_from_text()): Spinner for int32,
///  DecimalSpinner for decimal numbers.
///
///  The text field takes Enter and Space as "take the text", the up and
///  down arrows as steps (with horizontal arrow buttons: Control with the
///  left and right arrows, as the plain arrows move the caret); leaving it
///  takes the text too. A button steps when it is pressed and again every
///  200 ms while it stays pressed.
///
///  Differences to Haiku: the text view, the buttons and the layout items
///  are owned (create_label_layout_item() and create_text_view_layout_item()
/// hand them over once, as TextField's); Navigable given to the constructor
/// goes to the text field (View::set_flags() is no hook: Haiku moved it there
/// in set_flags() as well); sizes are pixel counts, one more than Haiku's. The
/// scripting properties are implemented: Haiku lists "Align", "button_style"
/// and "Divider" but answers only Control's; the "Message" property is left out
/// (a message is no scripting value here). No archiving.
class LIBNGUI_EXPORT AbstractSpinner : public Control {
 public:
  /// A spinner at \a frame that sends \a message.
  AbstractSpinner(gfx::Rect frame, std::string_view name,
                  std::string_view label, std::unique_ptr<Message> message,
                  ResizingMode resizing_mode = follow_left_top,
                  ViewFlags flags = ViewFlag::will_draw | ViewFlag::navigable);
  /// A spinner for a layout.
  AbstractSpinner(std::string_view name, std::string_view label,
                  std::unique_ptr<Message> message,
                  ViewFlags flags = ViewFlag::will_draw | ViewFlag::navigable);
  ~AbstractSpinner() override;
  AbstractSpinner(const AbstractSpinner&) = delete;
  AbstractSpinner& operator=(const AbstractSpinner&) = delete;
  AbstractSpinner(AbstractSpinner&&) = delete;
  AbstractSpinner& operator=(AbstractSpinner&&) = delete;

  /// "suite/vnd.Haiku-spinner" and Control's.
  std::expected<void, Error> get_supported_suites(Message* message) override;
  /// Itself for "Align", "button_style" and "Divider".
  Handler* resolve_specifier(Message* message, std::int32_t index,
                             const Message& specifier, std::uint32_t form,
                             std::string_view property) override;

  /// Sets the text and the buttons from the value.
  void attached_to_window() override;
  /// The label and the frame of the text field.
  void draw(look::DrawContext& context) override;
  void frame_resized(float width, float height) override;
  /// Hook: the value changed (by a step or the text).
  virtual void value_changed();
  /// Scripting ("Align", "button_style", "Divider"); otherwise as Control's.
  void message_received(Message* message) override;

  /// One step down.
  virtual void decrement() = 0;
  /// One step up.
  virtual void increment() = 0;

  /// Focuses the text field.
  void make_focus(bool focus = true) override;
  /// Also puts the divider after the label.
  void resize_to_preferred() override;
  /// Draws the focus anew.
  void window_activated(bool active) override;

  /// How the label is aligned left of the divider.
  [[nodiscard]] layout::HorizontalAlignment alignment() const;
  /// Aligns the label.
  virtual void set_alignment(layout::HorizontalAlignment align);
  /// What the buttons show.
  [[nodiscard]] SpinnerButtonStyle button_style() const;
  /// Arrows or plus and minus.
  virtual void set_button_style(SpinnerButtonStyle button_style);
  /// Where the text field begins.
  [[nodiscard]] float divider() const;
  /// Moves the text field's left edge.
  virtual void set_divider(float position);

  /// Also the text field (editable, navigable) and its colors.
  void set_enabled(bool enable) override;
  void set_label(std::string_view label) override;

  /// Takes the text field's text as the value.
  virtual void set_value_from_text() = 0;

  /// Whether the down button works.
  [[nodiscard]] bool is_decrement_enabled() const;
  /// Enables or disables the down button.
  virtual void set_decrement_enabled(bool enable);
  /// Whether the up button works.
  [[nodiscard]] bool is_increment_enabled() const;
  /// Enables or disables the up button.
  virtual void set_increment_enabled(bool enable);

  /// Label, spacing and a field for "99999" with its two buttons.
  gfx::Size min_size() override;
  /// Unlimited in width.
  gfx::Size max_size() override;
  /// The minimum size.
  gfx::Size preferred_size() override;
  /// Left, vertically centered.
  layout::Alignment layout_alignment() override;

  /// The label's part, for a grid; nullptr after the first call.
  std::unique_ptr<layout::LayoutItem> create_label_layout_item();
  /// The field's part, with the buttons; nullptr after the first call.
  std::unique_ptr<layout::LayoutItem> create_text_view_layout_item();

  /// The text field.
  [[nodiscard]] TextView* text_view() const;

  // Accessibility
  /// Role spin_button, its label as name, its text as value; increment,
  /// decrement and set_value while enabled.
  void get_accessible_info(accessibility::AccessibleInfo* info) const override;
  /// Increment and Decrement step as the buttons do (if enabled); SetValue
  /// ("value") takes it as the text would be taken; Focus focuses the text
  /// field.
  std::expected<void, Error> perform_accessible_action(
      accessibility::AccessibleAction action, const Message& data) override;

 protected:
  void layout_invalidated(bool descendants) override;
  void do_layout() override;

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
  std::optional<std::expected<void, Error>> script_alignment(
      const Message& message, bool get, Message& reply);
  std::optional<std::expected<void, Error>> script_button_style(
      const Message& message, bool get, Message& reply);
  std::optional<std::expected<void, Error>> script_divider(
      const Message& message, bool get, Message& reply);

  layout::HorizontalAlignment alignment_ = layout::HorizontalAlignment::left;
  SpinnerButtonStyle button_style_ = SpinnerButtonStyle::plus_minus;
  float divider_ = 0;
  LayoutData layout_data_;
  Field* text_view_ = nullptr;
  Button* increment_ = nullptr;
  Button* decrement_ = nullptr;
};

}  // namespace ngui::widgets
