// SPDX-FileCopyrightText: 2004-2015 Haiku, Inc. All rights reserved.
// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

/// \file
/// \brief AbstractSpinner: the base of the spinners.

#include <libngui/export.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/widgets/control.hpp>

#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <string_view>

namespace ngui::widgets::details {
template <class Owner>
class FieldLayoutItem;
template <class Owner>
class LabelLayoutItem;
}  // namespace ngui::widgets::details

namespace ngui::widgets {

class TextView;

/// What the two buttons of a spinner show (Haiku's spinner_button_style).
enum class SpinnerButtonStyle : std::uint8_t {
  horizontal_arrows,  ///< SPINNER_BUTTON_HORIZONTAL_ARROWS: left and right
  vertical_arrows,    ///< SPINNER_BUTTON_VERTICAL_ARROWS: up and down
  plus_minus          ///< SPINNER_BUTTON_PLUS_MINUS: − and + (the default)
};

/// A text field with a label and two small buttons on its right that nudge its
/// value down and up (Haiku's BAbstractSpinner, a private class there).
/// Subclasses say what a step is (increment(), decrement()) and how the text
/// becomes the value (set_value_from_text()): Spinner for int32, DecimalSpinner
/// for decimal numbers.
///
/// The text field takes Enter and Space as "take the text", the up and down
/// arrows as steps (with horizontal arrow buttons: Control with the left and
/// right arrows, as the plain arrows move the caret); leaving it takes the text
/// too. A button steps when it is pressed and again every 200 ms while it stays
/// pressed.
///
/// Differences to Haiku: the text view, the buttons and the layout items are
/// owned (create_label_layout_item() and create_text_view_layout_item() hand
/// them out once while they live, as TextField's); Navigable given to the
/// constructor goes to the text field (View::set_flags() is no hook: Haiku
/// moved it there in set_flags() as well); sizes are pixel counts, one more
/// than Haiku's. The scripting properties are implemented: Haiku lists "Align",
/// "ButtonStyle" and "Divider" but answers only Control's; the "Message"
/// property is left out (a message is no scripting value here). No archiving.
class LIBNGUI_EXPORT AbstractSpinner : public Control {
 public:
  /// A spinner at \a frame that sends \a message.
  /// \param frame Its frame, in the future parent's coordinates.
  /// \param name Its name, as find_view() and scripting look it up.
  /// \param label The label left of the text field; empty for none.
  /// \param message The message it sends when the value changes; the spinner
  /// owns it. nullptr for none.
  /// \param resizing_mode How it follows its parent's size (resizing_mode()).
  /// \param flags What it asks of its window (flags()); will_draw and
  /// frame_events are always added, navigable goes to the text field.
  AbstractSpinner(gfx::Rect frame, std::string_view name,
                  std::string_view label, std::unique_ptr<Message> message,
                  ResizingMode resizing_mode = follow_left_top,
                  ViewFlags flags = ViewFlag::will_draw | ViewFlag::navigable);
  /// A spinner for a layout.
  /// \param name Its name, as find_view() and scripting look it up.
  /// \param label The label left of the text field; empty for none.
  /// \param message The message it sends when the value changes; the spinner
  /// owns it. nullptr for none.
  /// \param flags What it asks of its window (flags()); will_draw and
  /// frame_events are always added, navigable goes to the text field.
  AbstractSpinner(std::string_view name, std::string_view label,
                  std::unique_ptr<Message> message,
                  ViewFlags flags = ViewFlag::will_draw | ViewFlag::navigable);
  ~AbstractSpinner() override;
  AbstractSpinner(const AbstractSpinner&) = delete;
  AbstractSpinner& operator=(const AbstractSpinner&) = delete;
  AbstractSpinner(AbstractSpinner&&) = delete;
  AbstractSpinner& operator=(AbstractSpinner&&) = delete;

  /// "suite/vnd.Haiku-spinner" and Control's.
  /// \param message The message to add the "suites" and "messages" fields to.
  /// \return Nothing on success; ErrorCode::invalid_argument if \a message is
  /// nullptr, or the error of adding a field.
  [[nodiscard]] std::expected<void, Error> get_supported_suites(
      Message* message) override;
  /// Itself for "Align", "ButtonStyle" and "Divider".
  /// \param message The scripting message being resolved.
  /// \param index The index of the current specifier in \a message.
  /// \param specifier The current specifier itself.
  /// \param form Its form, e.g. direct_specifier or index_specifier.
  /// \param property The property it names.
  /// \return This spinner for its own properties, else Control's answer;
  /// nullptr after an error was replied to \a message.
  Handler* resolve_specifier(Message* message, std::int32_t index,
                             const Message& specifier, std::uint32_t form,
                             std::string_view property) override;

  /// Takes the parent's colors, makes the text field editable as the
  /// spinner is enabled, and lays out the text field again (the window's look
  /// may draw another stepper).
  void attached_to_window() override;
  /// The label and the frame of the text field.
  /// \param context The canvas, look and environment to draw with, valid for
  /// this call only.
  void draw(look::DrawContext& context) override;
  void frame_resized(float width, float height) override;
  /// Hook: the value changed, by a step, the text or set_value(). It is the
  /// last step of the change: the new value is shown and, for a change by
  /// the user, the message is sent before. The hook may remove the spinner
  /// from its parent and destroy it; the spinner and its parts do not touch
  /// themselves after it.
  virtual void value_changed();
  /// Scripting ("Align", "ButtonStyle", "Divider"); otherwise as Control's.
  /// \param message The message to handle; owned by the looper, not nullptr.
  void message_received(Message* message) override;

  /// One step down.
  virtual void decrement() = 0;
  /// One step up.
  virtual void increment() = 0;

  /// Focuses the text field.
  /// \param focus true to give the text field the focus, false to take it
  /// away.
  void make_focus(bool focus = true) override;
  /// Also puts the divider after the label.
  void resize_to_preferred() override;
  /// Draws the focus anew; an inactive window ends the press of a button.
  /// \param active true if the window became active, false if it became
  /// inactive.
  void window_activated(bool active) override;

  /// How the label is aligned left of the divider.
  /// \return The label's alignment; left by default.
  [[nodiscard]] layout::HorizontalAlignment alignment() const;
  /// Aligns the label.
  /// \param align The label's alignment left of the divider.
  virtual void set_alignment(layout::HorizontalAlignment align);
  /// What the buttons show.
  /// \return The button style; plus_minus by default.
  [[nodiscard]] SpinnerButtonStyle button_style() const;
  /// Arrows or plus and minus.
  /// \param button_style What the buttons show.
  virtual void set_button_style(SpinnerButtonStyle button_style);
  /// Where the text field begins.
  /// \return The divider's x, in the spinner's coordinates, in logical pixels.
  [[nodiscard]] float divider() const;
  /// Moves the text field's left edge.
  /// \param position The new divider's x, in the spinner's coordinates, in
  /// logical pixels; rounded to a whole pixel. A position that is no finite
  /// number keeps the divider.
  virtual void set_divider(float position);

  /// Also the text field (editable, navigable) and its colors.
  /// \param enable true to enable, false to disable.
  void set_enabled(bool enable) override;
  void set_label(std::string_view label) override;

  /// Takes the text field's text as the value.
  virtual void set_value_from_text() = 0;

  /// Whether the down button works.
  /// \return true if the down button is enabled.
  [[nodiscard]] bool is_decrement_enabled() const;
  /// Enables or disables the down button.
  /// \param enable true to enable, false to disable.
  virtual void set_decrement_enabled(bool enable);
  /// Whether the up button works.
  /// \return true if the up button is enabled.
  [[nodiscard]] bool is_increment_enabled() const;
  /// Enables or disables the up button.
  /// \param enable true to enable, false to disable.
  virtual void set_increment_enabled(bool enable);

  /// Label, spacing and a field for "99999" with its two buttons.
  /// \return The minimum size, in logical pixels.
  gfx::Size min_size() override;
  /// Unlimited in width.
  /// \return The maximum size, in logical pixels.
  gfx::Size max_size() override;
  /// The minimum size.
  /// \return The preferred size, in logical pixels.
  gfx::Size preferred_size() override;
  /// Left, vertically centered.
  /// \return The alignment in a larger layout cell.
  layout::Alignment layout_alignment() override;

  /// The label's part, for a grid; nullptr while an earlier one still exists.
  /// \return The layout item, owned by the caller; nullptr while the item of
  /// an earlier call exists (destroying it allows a new one).
  [[nodiscard]] std::unique_ptr<layout::LayoutItem> create_label_layout_item();
  /// The field's part, with the buttons; nullptr while an earlier one still
  /// exists.
  /// \return The layout item, owned by the caller; nullptr while the item of
  /// an earlier call exists (destroying it allows a new one).
  [[nodiscard]] std::unique_ptr<layout::LayoutItem>
  create_text_view_layout_item();

  /// The text field.
  /// \return The text field, owned by the spinner.
  [[nodiscard]] TextView* text_view();
  /// As above, for a spinner that is only read (ADR-162).
  /// \return The text field, owned by the spinner.
  [[nodiscard]] const TextView* text_view() const;

  // Accessibility
  /// Role spin_button, its label as name, its text as value; increment,
  /// decrement and set_value while enabled.
  /// \param info Receives the description; nothing happens for nullptr.
  void get_accessible_info(accessibility::AccessibleInfo* info) const override;
  /// AccessibleAction::increment and AccessibleAction::decrement step as the
  /// buttons do (if enabled); AccessibleAction::set_value ("value") takes it as
  /// the text would be taken; AccessibleAction::focus focuses the text field.
  /// \param action The action asked for.
  /// \param data What the action needs: the string "value" for set_value;
  /// unused by the others.
  /// \return Nothing on success; ErrorCode::not_supported while disabled,
  /// ErrorCode::out_of_range if the button of the step is disabled,
  /// ErrorCode::invalid_argument for set_value without "value", else
  /// Control's errors.
  [[nodiscard]] std::expected<void, Error> perform_accessible_action(
      accessibility::AccessibleAction action, const Message& data) override;

 protected:
  void layout_invalidated(bool descendants) override;
  void do_layout() override;

 private:
  class Button;
  class Field;
  friend class details::LabelLayoutItem<AbstractSpinner>;
  using LabelLayoutItem = details::LabelLayoutItem<AbstractSpinner>;
  friend class details::FieldLayoutItem<AbstractSpinner>;
  using TextViewLayoutItem = details::FieldLayoutItem<AbstractSpinner>;
  // The sizes of the field's layout item (details::FieldLayoutItem): the
  // minimum after validate_layout_data(), and the maximum and the preferred
  // size of that minimum.
  [[nodiscard]] gfx::Size field_min_size() const;
  [[nodiscard]] static gfx::Size field_max_size(gfx::Size min);
  [[nodiscard]] static gfx::Size field_preferred_size(gfx::Size min);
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
  // The room around the buttons inside the field's frame; none for buttons
  // beside it (18.14).
  [[nodiscard]] std::optional<look::Insets> inner_buttons() const;
  void init_object();
  void invalidate_inner_buttons();
  void layout_text_view();
  void update_frame();
  void update_text_view_colors(bool enable);
  void validate_layout_data();
  [[nodiscard]] std::optional<std::expected<void, Error>> script_alignment(
      const Message& message, bool get, Message& reply);
  [[nodiscard]] std::optional<std::expected<void, Error>> script_button_style(
      const Message& message, bool get, Message& reply);
  [[nodiscard]] std::optional<std::expected<void, Error>> script_divider(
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
