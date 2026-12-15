/*
 * Copyright 2001-2015, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief Label: a text that cannot be edited.

#include <optional>
#include <string>
#include <string_view>

#include <libngui/export.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>

namespace ngui::widgets {

/// A text that cannot be edited (Haiku's BStringView): one line or several
/// separated by '\\n', aligned left, right or centered, truncated with "…" if
/// asked to and too wide. It takes its parent's background color.
///
/// Sizes are pixel counts, one more than Haiku's; the text is measured and
/// drawn with the plain font of the text system.
class LIBNGUI_EXPORT Label : public View {
 public:
  /// A text at \a frame.
  Label(gfx::Rect frame, std::string_view name, std::string_view text,
        ResizingMode resizing_mode = follow_left_top,
        ViewFlags flags = ViewFlag::will_draw);
  /// A text for a layout.
  Label(std::string_view name, std::string_view text,
        ViewFlags flags = ViewFlag::will_draw);

  /// Sets the text.
  void set_text(std::string_view text);
  /// The text.
  [[nodiscard]] const std::string& text() const;
  /// Left, right or centered.
  void set_alignment(layout::HorizontalAlignment alignment);
  /// The alignment (left by default).
  [[nodiscard]] layout::HorizontalAlignment alignment() const;
  /// How too wide lines are shortened; none by default (B_NO_TRUNCATION).
  void set_truncation(std::optional<text::TruncationMode> truncation);
  /// How too wide lines are shortened.
  [[nodiscard]] std::optional<text::TruncationMode> truncation() const;
  /// As BView's; the preferred width follows the text in the new font.
  void set_font(const text::Font& font,
                text::FontModeFlags mode = text::font_all) override;

  /// Takes the parent's background color.
  void attached_to_window() override;

  /// The widest line and the height of all lines.
  void get_preferred_size(float* width, float* height) override;
  /// The preferred size unless set explicitly.
  gfx::Size min_size() override;
  /// The preferred size unless set explicitly.
  gfx::Size max_size() override;
  /// The widest line and the height of all lines.
  gfx::Size preferred_size() override;
  /// Keeps a larger width unless aligned left.
  void resize_to_preferred() override;
  /// Its alignment, vertically centered.
  layout::Alignment layout_alignment() override;

  /// Draws the lines in the panel text color.
  void draw(look::DrawContext& context) override;

  // Accessibility

  /// Role label, its text as name.
  void get_accessible_info(accessibility::AccessibleInfo* info) const override;

 protected:
  /// Drops the cached height.
  void layout_invalidated(bool descendants = false) override;

 private:
  gfx::Size validate_preferred_size();
  float label_width(std::string_view text);

  std::string text_;
  std::optional<text::TruncationMode> truncation_;
  layout::HorizontalAlignment align_ = layout::HorizontalAlignment::left;
  gfx::Size preferred_size_;
};

}  // namespace ngui::widgets
