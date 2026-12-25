// SPDX-FileCopyrightText: 2009 Haiku, Inc. All rights reserved.
// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

/// \file
/// \brief Separator: a line that separates parts of a window.

#include <libngui/export.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/view.hpp>

#include <memory>
#include <string>
#include <string_view>

namespace ngui::widgets {

/// A line that separates parts of a window, with an optional label in it
/// (Haiku's BSeparatorView): the label in the view's font (bold until
/// View::set_font()), or a label view, placed by the alignment between 5
/// pixels from each end; the line in the border style (plain: one pixel,
/// fancy: two, none: no line) through the middle, interrupted by the label.
/// Horizontal separators grow in width, vertical ones in height.
///
/// Differences to Haiku: the label view is owned (std::unique_ptr) and
/// set_label() gives the previous one back (Haiku's deletePrevious). A vertical
/// separator draws its label upright (Haiku turns it by 90 degrees), so its
/// size is not swapped either. The label string is
/// drawn in the panel text color (Haiku: the parent's high color). Sizes are
/// pixel counts, one more than Haiku's. No archiving.
class LIBNGUI_EXPORT Separator : public View {
 public:
  /// A line without a label.
  /// \param orientation Horizontal or vertical.
  /// \param border The line's style; plain by default.
  explicit Separator(layout::Orientation orientation,
                     BorderStyle border = BorderStyle::plain);
  /// A line named \a name with \a label.
  /// \param name Its name, as find_view() and scripting look it up.
  /// \param label The label string, drawn in the view's font (bold by
  /// default); empty for none.
  /// \param orientation Horizontal or vertical.
  /// \param border The line's style.
  /// \param alignment Where the label goes, see set_alignment().
  Separator(std::string_view name, std::string_view label,
            layout::Orientation orientation = layout::Orientation::horizontal,
            BorderStyle border = BorderStyle::fancy,
            layout::Alignment alignment = {
                .horizontal = layout::HorizontalAlignment::center,
                .vertical = layout::VerticalAlignment::middle});
  /// A line named \a name with \a label_view in it.
  /// \param name Its name, as find_view() and scripting look it up.
  /// \param label_view The label view, taken over by the separator. May be
  /// nullptr.
  /// \param orientation Horizontal or vertical.
  /// \param border The line's style.
  /// \param alignment Where the label goes, see set_alignment().
  Separator(std::string_view name, std::unique_ptr<View> label_view,
            layout::Orientation orientation = layout::Orientation::horizontal,
            BorderStyle border = BorderStyle::fancy,
            layout::Alignment alignment = {
                .horizontal = layout::HorizontalAlignment::center,
                .vertical = layout::VerticalAlignment::middle});
  /// An unnamed line with \a label.
  /// \param label The label string, drawn in the view's font (bold by
  /// default); empty for none.
  /// \param orientation Horizontal or vertical.
  /// \param border The line's style.
  /// \param alignment Where the label goes, see set_alignment().
  explicit Separator(
      std::string_view label = {},
      layout::Orientation orientation = layout::Orientation::horizontal,
      BorderStyle border = BorderStyle::fancy,
      layout::Alignment alignment = {
          .horizontal = layout::HorizontalAlignment::center,
          .vertical = layout::VerticalAlignment::middle});
  /// An unnamed line with \a label_view in it.
  /// \param label_view The label view, taken over by the separator. May be
  /// nullptr.
  /// \param orientation Horizontal or vertical.
  /// \param border The line's style.
  /// \param alignment Where the label goes, see set_alignment().
  explicit Separator(
      std::unique_ptr<View> label_view,
      layout::Orientation orientation = layout::Orientation::horizontal,
      BorderStyle border = BorderStyle::fancy,
      layout::Alignment alignment = {
          .horizontal = layout::HorizontalAlignment::center,
          .vertical = layout::VerticalAlignment::middle});

  /// The line, interrupted by the label.
  /// \param context The canvas, look and environment to draw with, valid for
  /// this call only.
  void draw(look::DrawContext& context) override;
  /// The label's size plus 5 pixels at each end.
  /// \param width Receives the preferred width, in logical pixels; may be
  /// nullptr.
  /// \param height Receives the preferred height, in logical pixels; may be
  /// nullptr.
  void get_preferred_size(float* width, float* height) override;
  /// The preferred size.
  /// \return The minimum size, in logical pixels, unless set explicitly.
  gfx::Size min_size() override;
  /// Unlimited along the line.
  /// \return The maximum size, in logical pixels: unlimited along the line,
  /// min_size() across it, unless set explicitly.
  gfx::Size max_size() override;
  /// The preferred size.
  /// \return The preferred size, in logical pixels, unless set explicitly.
  gfx::Size preferred_size() override;

  /// Horizontal or vertical.
  /// \param orientation The new orientation.
  void set_orientation(layout::Orientation orientation);
  /// Its orientation.
  /// \return Horizontal or vertical.
  [[nodiscard]] layout::Orientation orientation() const;
  /// Where the label goes: the horizontal part for a horizontal line, the
  /// vertical part for a vertical one.
  /// \param alignment The label's alignment. A label string uses only the part
  /// along the line; a label view is placed by both parts within the
  /// separator's bounds.
  void set_alignment(layout::Alignment alignment);
  /// Where the label goes.
  /// \return The alignment as set; centered by default.
  [[nodiscard]] layout::Alignment alignment() const;
  /// Plain, fancy or no line.
  /// \param border The line's style: plain (one pixel), fancy (two) or none.
  void set_border_style(BorderStyle border);
  /// The line's style.
  /// \return Plain, fancy or none.
  [[nodiscard]] BorderStyle border_style() const;
  /// A label string; empty for none. A label view, while there is one, is
  /// shown in its place; the string stays (GroupBox drops either for the
  /// other).
  /// \param label The label string, drawn in the view's font (bold by
  /// default); empty for none.
  void set_label(std::string_view label);
  /// A label view, placed at its maximum size by the alignment; nullptr for
  /// none. Returns the previous one.
  /// \param label_view The new label view, added as a child, taken over by the
  /// separator. nullptr for none.
  /// \return The previous label view, removed from the separator; nullptr if
  /// there was none. \a label_view itself if it is the current one.
  [[nodiscard]] std::unique_ptr<View> set_label(
      std::unique_ptr<View> label_view);
  /// The label string, empty if there is none.
  /// \return The label string; empty if there is none.
  [[nodiscard]] const std::string& label() const;
  /// The label view, or nullptr. It is a child and may also leave as one,
  /// with remove_child() or remove_self(): the separator then has no label
  /// view.
  /// \return The label view, owned by the separator, valid until set_label()
  /// replaces it or it is taken out as a child; nullptr if there is none.
  [[nodiscard]] View* label_view();
  /// As above, for a separator that is only read (ADR-162).
  /// \return The label view, owned by the separator, valid until set_label()
  /// replaces it or it is taken out as a child; nullptr if there is none.
  [[nodiscard]] const View* label_view() const;

  /// As View's; a label view that left through remove_child() or
  /// remove_self() is noticed here and is the label view no longer.
  /// \param descendants Whether the descendants' layouts are invalidated too.
  void invalidate_layout(bool descendants = false) override;

  // Accessibility
  /// With a label string: role label, named by it; otherwise not exposed (a
  /// line is decoration).
  /// \param info Receives the description; nothing happens for nullptr.
  void get_accessible_info(accessibility::AccessibleInfo* info) const override;

 protected:
  /// Places the label view.
  void do_layout() override;

 private:
  void init(std::string_view label, std::unique_ptr<View> label_view,
            layout::Orientation orientation, layout::Alignment alignment,
            BorderStyle border);
  [[nodiscard]] float border_size() const;
  [[nodiscard]] gfx::Rect max_label_bounds() const;
  [[nodiscard]] gfx::Rect label_bounds() const;

  std::string label_;
  View* label_view_ = nullptr;
  layout::Orientation orientation_ = layout::Orientation::horizontal;
  layout::Alignment alignment_;
  BorderStyle border_ = BorderStyle::fancy;
};

}  // namespace ngui::widgets
