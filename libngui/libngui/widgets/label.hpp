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
class NGUI_EXPORT Label : public BView {
 public:
  Label(gfx::Rect frame, std::string_view name, std::string_view text,
        BResizingMode resizing_mode = kFollowLeftTop,
        BViewFlags flags = BViewFlag::WillDraw);
  /*!< A text at \a frame. */
  Label(std::string_view name, std::string_view text,
        BViewFlags flags = BViewFlag::WillDraw);
  /*!< A text for a layout. */
  ~Label() override;
  /*!< Destroys the view. */

  void set_text(std::string_view text);
  /*!< Sets the text. */
  const std::string& text() const;
  /*!< The text. */
  void set_alignment(BHorizontalAlignment alignment);
  /*!< Left, right or centered. */
  BHorizontalAlignment alignment() const;
  /*!< The alignment (left by default). */
  void set_truncation(std::optional<text::TruncationMode> truncation);
  /*!< How too wide lines are shortened; none by default
       (B_NO_TRUNCATION). */
  std::optional<text::TruncationMode> truncation() const;
  /*!< How too wide lines are shortened. */
  void SetFont(const text::Font& font,
               text::FontModeFlags mode = text::font_all) override;
  /*!< As BView's; the preferred width follows the text in
       the new font. */

  void AttachedToWindow() override;
  /*!< Takes the parent's background color. */

  void GetPreferredSize(float* width, float* height) override;
  /*!< The widest line and the height of all lines. */
  gfx::Size MinSize() override;
  /*!< The preferred size unless set explicitly. */
  gfx::Size MaxSize() override;
  /*!< The preferred size unless set explicitly. */
  gfx::Size PreferredSize() override;
  /*!< The widest line and the height of all lines. */
  void ResizeToPreferred() override;
  /*!< Keeps a larger width unless aligned left. */
  BAlignment LayoutAlignment() override;
  /*!< Its alignment, vertically centered. */

  void Draw(look::DrawContext& context) override;
  /*!< Draws the lines in the panel text color. */

  // Accessibility

  void GetAccessibleInfo(accessibility::AccessibleInfo* info) const override;
  /*!< Role label, its text as name. */

 protected:
  void LayoutInvalidated(bool descendants = false) override;
  /*!< Drops the cached height. */

 private:
  gfx::Size validate_preferred_size();
  float label_width(std::string_view text);

  std::string text_;
  std::optional<text::TruncationMode> truncation_;
  BHorizontalAlignment align_ = BHorizontalAlignment::Left;
  gfx::Size preferred_size_;
};

}  // namespace ngui::widgets
