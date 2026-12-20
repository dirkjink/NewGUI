/*
 * Copyright 2001-2015, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief Label: a text that cannot be edited.

#include <libngui/export.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>

#include <optional>
#include <string>
#include <string_view>

namespace ngui::widgets {

/// A text that cannot be edited (Haiku's BStringView): one line or several
/// separated by '\\n', aligned left, right or centered, truncated with "…" if
/// asked to and too wide. It takes its parent's background color.
///
/// Sizes are pixel counts, one more than Haiku's; the text is measured and
/// drawn with the view's font (View::font()), the plain one until
/// View::set_font().
class LIBNGUI_EXPORT Label : public View {
 public:
  /// A text at \a frame.
  /// \param frame Its frame, in the future parent's coordinates.
  /// \param name Its name, as find_view() and scripting look it up.
  /// \param text The text; lines separated by '\\n'.
  /// \param resizing_mode How it follows its parent's size.
  /// \param flags What it asks of its window; full_update_on_resize is always
  /// added.
  Label(gfx::Rect frame, std::string_view name, std::string_view text,
        ResizingMode resizing_mode = follow_left_top,
        ViewFlags flags = ViewFlag::will_draw);
  /// A text for a layout.
  /// \param name Its name, as find_view() and scripting look it up.
  /// \param text The text; lines separated by '\\n'.
  /// \param flags What it asks of its window; full_update_on_resize is always
  /// added.
  Label(std::string_view name, std::string_view text,
        ViewFlags flags = ViewFlag::will_draw);

  /// Sets the text.
  /// \param text The new text; lines separated by '\\n'. The preferred width
  /// follows it.
  void set_text(std::string_view text);
  /// The text.
  /// \return The text; empty if none was given.
  [[nodiscard]] const std::string& text() const;
  /// Left, right or centered.
  /// \param alignment How the lines are aligned horizontally.
  void set_alignment(layout::HorizontalAlignment alignment);
  /// The alignment (left by default).
  /// \return How the lines are aligned horizontally.
  [[nodiscard]] layout::HorizontalAlignment alignment() const;
  /// How too wide lines are shortened; none by default (B_NO_TRUNCATION).
  /// \param truncation Where "…" replaces the excess; std::nullopt to draw the
  /// lines whole.
  void set_truncation(std::optional<text::TruncationMode> truncation);
  /// How too wide lines are shortened.
  /// \return The truncation mode; std::nullopt if lines are not truncated.
  [[nodiscard]] std::optional<text::TruncationMode> truncation() const;
  /// As View's; the preferred width follows the text in the new font.
  /// \param font The font to take the parts from.
  /// \param mode Which parts of \a font to take; all by default.
  void set_font(const text::Font& font,
                text::FontModeFlags mode = text::font_all) override;

  /// Takes the parent's background color.
  void attached_to_window() override;

  /// The widest line and the height of all lines.
  /// \param width Receives the preferred width, in logical pixels; may be
  /// nullptr.
  /// \param height Receives the preferred height, in logical pixels; may be
  /// nullptr.
  void get_preferred_size(float* width, float* height) override;
  /// The preferred size unless set explicitly.
  /// \return The minimum size, in logical pixels.
  gfx::Size min_size() override;
  /// The preferred size unless set explicitly.
  /// \return The maximum size, in logical pixels.
  gfx::Size max_size() override;
  /// The widest line and the height of all lines.
  /// \return The preferred size, in logical pixels, unless set explicitly.
  gfx::Size preferred_size() override;
  /// Keeps a larger width unless aligned left.
  void resize_to_preferred() override;
  /// Its alignment, vertically centered.
  /// \return The horizontal alignment() and vertical middle, unless set
  /// explicitly.
  layout::Alignment layout_alignment() override;

  /// Draws the lines in the panel text color.
  /// \param context The canvas, look and environment to draw with, valid for
  /// this call only.
  void draw(look::DrawContext& context) override;

  // Accessibility

  /// Role label, its text as name.
  /// \param info Receives the description; nothing happens for nullptr.
  void get_accessible_info(accessibility::AccessibleInfo* info) const override;

 protected:
  /// Drops the cached height.
  /// \param descendants Whether the descendants' layouts are invalidated too;
  /// ignored.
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
