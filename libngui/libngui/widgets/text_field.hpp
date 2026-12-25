// SPDX-FileCopyrightText: 2006-2015 Haiku, Inc. All rights reserved.
// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

/// \file
/// \brief TextField: a label and a one-line text field.

#include <libngui/export.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout_item.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/widgets/control.hpp>

#include <cstdint>
#include <expected>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace ngui::widgets::details {
template <class Owner>
class FieldLayoutItem;
template <class Owner>
class LabelLayoutItem;
class TextInput;
}  // namespace ngui::widgets::details

namespace ngui::widgets {

class TextView;

/// A label and a one-line text field (Haiku's BTextControl): the field is a
/// TextView without line breaks (typed or pasted line breaks become spaces).
/// Enter, or leaving the field with changed text, sends the control's message;
/// every change sends the modification message. Tab moves the focus on; a click
/// on the label focuses the field.
///
/// In a grid, label and field can take a column each
/// (create_label_layout_item(), create_text_view_layout_item(), or
/// layout::builder::Grid::add_text_control()).
///
/// Differences to Haiku: the layout items are handed out once while they live
/// (see MenuField::create_label_layout_item()); no archiving; the text's color
/// is set with TextView::set_text_color().
class LIBNGUI_EXPORT TextField : public Control {
 public:
  /// A text control at \a frame, as high as it needs.
  /// \param frame Its frame, in the future parent's coordinates; the height
  /// follows the font.
  /// \param name Its name, as find_view() and scripting look it up.
  /// \param label The label left of the field; empty for none.
  /// \param text The initial text.
  /// \param message The message sent on Enter or when the field is left with
  /// changed text; the control owns it. nullptr for none.
  /// \param resizing_mode How it follows its parent's size.
  /// \param flags What it asks of its window.
  TextField(gfx::Rect frame, std::string_view name, std::string_view label,
            std::string_view text, std::unique_ptr<Message> message,
            ResizingMode resizing_mode = follow_left_top,
            ViewFlags flags = ViewFlag::will_draw | ViewFlag::navigable);
  /// A text control for a layout.
  /// \param name Its name, as find_view() and scripting look it up.
  /// \param label The label left of the field; empty for none.
  /// \param text The initial text.
  /// \param message The message sent on Enter or when the field is left with
  /// changed text; the control owns it. nullptr for none.
  /// \param flags What it asks of its window.
  TextField(std::string_view name, std::string_view label,
            std::string_view text, std::unique_ptr<Message> message,
            ViewFlags flags = ViewFlag::will_draw | ViewFlag::navigable);
  /// An unnamed text control for a layout.
  /// \param label The label left of the field; empty for none.
  /// \param text The initial text.
  /// \param message The message sent on Enter or when the field is left with
  /// changed text; the control owns it. nullptr for none.
  TextField(std::string_view label, std::string_view text,
            std::unique_ptr<Message> message);
  /// Destroys the control and its text view.
  ~TextField() override;
  TextField(const TextField&) = delete;
  TextField& operator=(const TextField&) = delete;
  TextField(TextField&&) = delete;
  TextField& operator=(TextField&&) = delete;

  /// Replaces the text; while focused, it is selected. NewGUI: sends no
  /// modification message, which is for the user's typing (ADR-140); Haiku
  /// sent two.
  /// \param text The new text, UTF-8.
  virtual void set_text(std::string_view text);
  /// The text.
  /// \return The text, UTF-8; valid until the text changes.
  [[nodiscard]] std::string_view text() const;
  /// Its length in bytes.
  /// \return The number of bytes of text().
  [[nodiscard]] std::int32_t text_length() const;
  /// Shows the field in the failure color.
  /// \param invalid true to show the failure color, false to show the normal
  /// colors again.
  void mark_as_invalid(bool invalid);

  /// The text view of the field.
  /// \return The text view, owned by the control.
  [[nodiscard]] TextView* text_view();
  /// As above, for a field that is only read (ADR-162).
  /// \return The text view, owned by the control.
  [[nodiscard]] const TextView* text_view() const;

  /// Sent on every change of the text.
  /// \param message The message; the control owns it. nullptr for none.
  virtual void set_modification_message(std::unique_ptr<Message> message);
  /// The modification message, or nullptr.
  /// \return The message, owned by the control; nullptr if none is set.
  [[nodiscard]] Message* modification_message();
  /// As above, for a control that is only read (ADR-162).
  /// \return The message, owned by the control; nullptr if none is set.
  [[nodiscard]] const Message* modification_message() const;

  /// How the label and the text are aligned.
  /// \param label How the label is aligned.
  /// \param text How the text is aligned in the field.
  virtual void set_alignment(layout::HorizontalAlignment label,
                             layout::HorizontalAlignment text);
  /// The alignments; pointers may be nullptr.
  /// \param label Receives the label's alignment; may be nullptr.
  /// \param text Receives the text's alignment; may be nullptr.
  void get_alignment(layout::HorizontalAlignment* label,
                     layout::HorizontalAlignment* text) const;
  /// Where the field begins (without layout).
  /// \param position The field's left edge, in the control's coordinates
  /// (logical pixels); rounded to a whole pixel.
  virtual void set_divider(float position);
  /// Where the field begins.
  /// \return The field's left edge, in the control's coordinates (logical
  /// pixels).
  [[nodiscard]] float divider() const;

  /// The label and the field's frame.
  /// \param context The canvas, look and environment to draw with, valid for
  /// this call only.
  void draw(look::DrawContext& context) override;
  /// Focuses the field.
  /// \param where The mouse position, in its coordinates.
  void mouse_down(gfx::Point where) override;
  void attached_to_window() override;
  /// Focuses the field and selects its text.
  /// \param state true to focus the field and select its text, false to give
  /// the focus up.
  void make_focus(bool state = true) override;
  /// Enables or disables the field too.
  /// \param enable true to enable the control and its field, false to disable
  /// them.
  void set_enabled(bool enable) override;
  void window_activated(bool active) override;
  /// Scripting: gets and sets the text as "Value" (Haiku) or "Text"; otherwise
  /// as Control's.
  /// \param message The message to handle; owned by the looper, not nullptr.
  void message_received(Message* message) override;
  /// Its scripting properties; otherwise as Control's.
  /// \param message The scripting message being resolved.
  /// \param index The index of the current specifier in \a message.
  /// \param specifier The current specifier itself.
  /// \param form Its form, e.g. direct_specifier.
  /// \param property The property it names.
  /// \return This control for its own properties; otherwise Control's result.
  Handler* resolve_specifier(Message* message, std::int32_t index,
                             const Message& specifier, std::uint32_t form,
                             std::string_view property) override;
  /// "suite/vnd.Be-text-control" and Control's.
  /// \param data The message to add the "suites" and "messages" fields to.
  /// \return Nothing on success; ErrorCode::invalid_argument if \a data is
  /// nullptr, or the error of adding a field.
  [[nodiscard]] std::expected<void, Error> get_supported_suites(
      Message* data) override;

  void get_preferred_size(float* width, float* height) override;
  void resize_to_preferred() override;
  gfx::Size min_size() override;
  /// Unlimited width.
  /// \return The maximum size, in logical pixels: unlimited width, unless set
  /// explicitly.
  gfx::Size max_size() override;
  gfx::Size preferred_size() override;
  /// Left, vertically centered.
  /// \return Left and vertically centered, unless set explicitly.
  layout::Alignment layout_alignment() override;

  /// An item for the label, beside create_text_view_layout_item(); created once
  /// while it lives, else nullptr.
  /// \return The item, owned by the caller; nullptr while an earlier one lives.
  [[nodiscard]] std::unique_ptr<layout::LayoutItem> create_label_layout_item();
  /// An item for the field, unlimited in width.
  /// \return The item, owned by the caller; nullptr while an earlier one lives.
  [[nodiscard]] std::unique_ptr<layout::LayoutItem>
  create_text_view_layout_item();

  // Accessibility

  /// Role text_input, password_input if its text view hides typing; its label
  /// as name, its text as value (never a password), its text view's selection;
  /// read_only if it cannot be edited; focus, click, set_value,
  /// set_text_selection and replace_selected_text.
  /// \param info Receives the description; nothing happens for nullptr.
  void get_accessible_info(accessibility::AccessibleInfo* info) const override;
  /// Its text view's text runs.
  /// \param items Receives the text runs, in the control's coordinates,
  /// appended; nothing happens for nullptr.
  void get_accessible_items(
      std::vector<accessibility::AccessibleItem>* items) const override;
  /// focus and click make its text view the focus; set_value ("value") sets the
  /// text as its text view's set_value (under its max_bytes() and
  /// disallow_char()) and invokes it; the text actions as its text view's.
  /// \param action The action asked for.
  /// \param data What the action needs: the string "value" for set_value, and
  /// as the text view needs for the text actions.
  /// \return Nothing on success; ErrorCode::not_supported while the control is
  /// disabled or for set_value if the text cannot be edited,
  /// ErrorCode::invalid_argument for set_value without "value", or the text
  /// view's error.
  [[nodiscard]] std::expected<void, Error> perform_accessible_action(
      accessibility::AccessibleAction action, const Message& data) override;

 protected:
  void layout_invalidated(bool descendants) override;
  void do_layout() override;

 private:
  friend class details::TextInput;

  friend class details::LabelLayoutItem<TextField>;
  using LabelLayoutItem = details::LabelLayoutItem<TextField>;
  friend class details::FieldLayoutItem<TextField>;
  using TextViewLayoutItem = details::FieldLayoutItem<TextField>;
  // The sizes of the field's layout item (details::FieldLayoutItem): the
  // minimum after validate_layout_data(), and the maximum and the preferred
  // size of that minimum.
  [[nodiscard]] gfx::Size field_min_size() const;
  [[nodiscard]] static gfx::Size field_max_size(gfx::Size min);
  [[nodiscard]] static gfx::Size field_preferred_size(gfx::Size min);

  struct LayoutData {
    LabelLayoutItem* label_layout_item = nullptr;
    TextViewLayoutItem* text_view_layout_item = nullptr;
    float label_width = 0;
    float label_height = 0;
    gfx::Size min = {0, 0};
    gfx::Size text_view_min = {0, 0};
    bool valid = false;
  };

  void update_text_view_colors(bool enable);
  void init_data(std::string_view label);
  void init_text(std::string_view initial_text);
  void validate_layout();
  void layout_text_view();
  void update_frame();
  void validate_layout_data();
  [[nodiscard]] look::Insets margin() const;

  details::TextInput* text_ = nullptr;
  std::unique_ptr<Message> modification_message_;
  layout::HorizontalAlignment label_align_ = layout::HorizontalAlignment::left;
  float divider_ = 0;
  LayoutData layout_data_;
  look::ControlStateFlags look_;
};

}  // namespace ngui::widgets
