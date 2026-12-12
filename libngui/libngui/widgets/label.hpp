/*
 * Copyright 2001-2015, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <optional>
#include <string>
#include <string_view>

#include <libngui/export.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>

namespace ngui::widgets {

/*! A text that cannot be edited (Haiku's BStringView): one line or several
    separated by '\\n', aligned left, right or centered, truncated with "…"
    if asked to and too wide. It takes its parent's background color.

    Sizes are pixel counts, one more than Haiku's; the text is measured and
    drawn with the plain font of the text system.
*/
class LIBNGUI_EXPORT Label : public View {
 public:
  Label(gfx::Rect frame, std::string_view name, std::string_view text,
        ResizingMode resizing_mode = follow_left_top,
        ViewFlags flags = ViewFlag::will_draw);
  /*!< A text at \a frame. */
  Label(std::string_view name, std::string_view text,
        ViewFlags flags = ViewFlag::will_draw);
  /*!< A text for a layout. */
  ~Label() override;
  /*!< Destroys the view. */

  void set_text(std::string_view text);
  /*!< Sets the text. */
  const std::string& text() const;
  /*!< The text. */
  void set_alignment(layout::HorizontalAlignment alignment);
  /*!< Left, right or centered. */
  layout::HorizontalAlignment alignment() const;
  /*!< The alignment (left by default). */
  void set_truncation(std::optional<text::TruncationMode> truncation);
  /*!< How too wide lines are shortened; none by default
       (B_NO_TRUNCATION). */
  std::optional<text::TruncationMode> truncation() const;
  /*!< How too wide lines are shortened. */
  void set_font(const text::Font& font,
                text::FontModeFlags mode = text::font_all) override;
  /*!< As BView's; the preferred width follows the text in
       the new font. */

  void attached_to_window() override;
  /*!< Takes the parent's background color. */

  void get_preferred_size(float* width, float* height) override;
  /*!< The widest line and the height of all lines. */
  gfx::Size min_size() override;
  /*!< The preferred size unless set explicitly. */
  gfx::Size max_size() override;
  /*!< The preferred size unless set explicitly. */
  gfx::Size preferred_size() override;
  /*!< The widest line and the height of all lines. */
  void resize_to_preferred() override;
  /*!< Keeps a larger width unless aligned left. */
  layout::Alignment layout_alignment() override;
  /*!< Its alignment, vertically centered. */

  void draw(look::DrawContext& context) override;
  /*!< Draws the lines in the panel text color. */

  // Accessibility

  void get_accessible_info(accessibility::AccessibleInfo* info) const override;
  /*!< Role label, its text as name. */

 protected:
  void layout_invalidated(bool descendants = false) override;
  /*!< Drops the cached height. */

 private:
  gfx::Size validate_preferred_size();
  float label_width(std::string_view text);

  std::string text_;
  std::optional<text::TruncationMode> truncation_;
  layout::HorizontalAlignment align_ = layout::HorizontalAlignment::left;
  gfx::Size preferred_size_;
};

}  // namespace ngui::widgets
