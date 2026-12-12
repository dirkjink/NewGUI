/*
 * Copyright 2006-2015, Haiku, Inc. All rights reserved.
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
#include <libngui/layout/layout_item.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/widgets/control.hpp>

namespace ngui::widgets::details {
class TextInput;
}  // namespace ngui::widgets::details

namespace ngui::widgets {

class TextView;

/*! A label and a one-line text field (Haiku's BTextControl): the field is a
    TextView without line breaks (typed or pasted line breaks become
    spaces). Enter, or leaving the field with changed text, sends the
    control's message; every change sends the modification message. Tab
    moves the focus on; a click on the label focuses the field.

    In a grid, label and field can take a column each
    (create_label_layout_item(), create_text_view_layout_item(), or
    layout::builder::Grid::add_text_control()).

    Differences to Haiku: the layout items are handed out once while they
    live (see menu_field::create_label_layout_item()); no archiving and
    scripting; the text's color is set with TextView::set_text_color().
*/
class LIBNGUI_EXPORT TextField : public Control {
 public:
  TextField(gfx::Rect frame, std::string_view name, std::string_view label,
            std::string_view text, std::unique_ptr<Message> message,
            ResizingMode resizing_mode = follow_left_top,
            ViewFlags flags = ViewFlag::will_draw | ViewFlag::navigable);
  /*!< A text control at \a frame, as high as it needs. */
  TextField(std::string_view name, std::string_view label,
            std::string_view text, std::unique_ptr<Message> message,
            ViewFlags flags = ViewFlag::will_draw | ViewFlag::navigable);
  /*!< A text control for a layout. */
  TextField(std::string_view label, std::string_view text,
            std::unique_ptr<Message> message);
  /*!< An unnamed text control for a layout. */
  ~TextField() override;
  /*!< Destroys the control and its text view. */

  virtual void set_text(std::string_view text);
  /*!< Replaces the text; while focused, it is selected. */
  std::string_view text() const;
  /*!< The text. */
  std::int32_t text_length() const;
  /*!< Its length in bytes. */
  void mark_as_invalid(bool invalid);
  /*!< Shows the field in the failure color. */

  TextView* text_view() const;
  /*!< The text view of the field. */

  virtual void set_modification_message(std::unique_ptr<Message> message);
  /*!< Sent on every change of the text. */
  Message* modification_message() const;
  /*!< The modification message, or nullptr. */

  virtual void set_alignment(layout::HorizontalAlignment label,
                             layout::HorizontalAlignment text);
  /*!< How the label and the text are aligned. */
  void get_alignment(layout::HorizontalAlignment* label,
                     layout::HorizontalAlignment* text) const;
  /*!< The alignments; pointers may be nullptr. */
  virtual void set_divider(float position);
  /*!< Where the field begins (without layout). */
  float divider() const;
  /*!< Where the field begins. */

  void draw(look::DrawContext& context) override;
  /*!< The label and the field's frame. */
  void mouse_down(gfx::Point where) override;
  /*!< Focuses the field. */
  void attached_to_window() override;
  void make_focus(bool focus = true) override;
  /*!< Focuses the field and selects its text. */
  void set_enabled(bool enable) override;
  /*!< Enables or disables the field too. */
  void window_activated(bool active) override;
  void message_received(Message* message) override;
  /*!< Scripting: gets and sets the text as "Value"
       (Haiku) or "Text"; otherwise as Control's. */
  Handler* resolve_specifier(Message* message, std::int32_t index,
                             const Message& specifier, std::uint32_t form,
                             std::string_view property) override;
  /*!< Its scripting properties; otherwise as Control's. */
  std::expected<void, Error> get_supported_suites(Message* data) override;
  /*!< "suite/vnd.Be-text-control" and Control's. */

  void get_preferred_size(float* width, float* height) override;
  void resize_to_preferred() override;
  gfx::Size min_size() override;
  gfx::Size max_size() override;
  /*!< Unlimited width. */
  gfx::Size preferred_size() override;
  layout::Alignment layout_alignment() override;
  /*!< Left, vertically centered. */

  std::unique_ptr<layout::LayoutItem> create_label_layout_item();
  /*!< An item for the label, beside
       create_text_view_layout_item(); created once while it
       lives, else nullptr. */
  std::unique_ptr<layout::LayoutItem> create_text_view_layout_item();
  /*!< An item for the field, unlimited in width. */

  // Accessibility

  void get_accessible_info(accessibility::AccessibleInfo* info) const override;
  /*!< Role text_input, password_input if its text view hides
       typing; its label as name, its text as value (never
       a password), its text view's selection; read_only
       if it cannot be edited; focus, click, set_value,
       set_text_selection and replace_selected_text. */
  void get_accessible_items(
      std::vector<accessibility::AccessibleItem>* items) const override;
  /*!< Its text view's text runs. */
  std::expected<void, Error> perform_accessible_action(
      accessibility::AccessibleAction action, const Message& data) override;
  /*!< focus and click make its text view the focus; set_value
       ("value") sets the text as its text view's set_value
       (under its max_bytes() and disallow_char()) and invokes
       it; the text actions as its text view's. */

 protected:
  void layout_invalidated(bool descendants) override;
  void do_layout() override;

 private:
  friend class details::TextInput;

  class LabelLayoutItem;
  class TextViewLayoutItem;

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
  look::Insets margin() const;

  details::TextInput* text_ = nullptr;
  std::unique_ptr<Message> modification_message_;
  layout::HorizontalAlignment label_align_ = layout::HorizontalAlignment::left;
  float divider_ = 0;
  LayoutData layout_data_;
  look::ControlStateFlags look_;
};

}  // namespace ngui::widgets
