/*
 * Copyright 2009, Haiku, Inc. All rights reserved.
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
#include <libngui/view.hpp>

namespace ngui::widgets {

/*! A line that separates parts of a window, with an optional label in it
    (Haiku's BSeparatorView): the label in the bold font, or a label view,
    placed by the alignment between 5 pixels from each end; the line in the
    border style (plain: one pixel, fancy: two, none: no line) through the
    middle, interrupted by the label. Horizontal separators grow in width,
    vertical ones in height.

    Differences to Haiku: the label view is owned (std::unique_ptr) and
    set_label() gives the previous one back (Haiku's deletePrevious). A
    vertical separator draws its label upright (the Canvas cannot turn
    text; Haiku turned it by 90 degrees), so its size is not swapped
    either. The label string is drawn in the panel text color (Haiku: the
    parent's high color). Sizes are pixel counts, one more than Haiku's.
    No archiving.
*/
class LIBNGUI_EXPORT Separator : public View {
 public:
  explicit Separator(layout::Orientation orientation,
                     BorderStyle border = BorderStyle::plain);
  /*!< A line without a label. */
  Separator(std::string_view name, std::string_view label,
            layout::Orientation orientation = layout::Orientation::horizontal,
            BorderStyle border = BorderStyle::fancy,
            layout::Alignment alignment = {layout::HorizontalAlignment::center,
                                           layout::VerticalAlignment::middle});
  /*!< A line named \a name with \a label. */
  Separator(std::string_view name, std::unique_ptr<View> label_view,
            layout::Orientation orientation = layout::Orientation::horizontal,
            BorderStyle border = BorderStyle::fancy,
            layout::Alignment alignment = {layout::HorizontalAlignment::center,
                                           layout::VerticalAlignment::middle});
  /*!< A line named \a name with \a label_view in it. */
  explicit Separator(
      std::string_view label = {},
      layout::Orientation orientation = layout::Orientation::horizontal,
      BorderStyle border = BorderStyle::fancy,
      layout::Alignment alignment = {layout::HorizontalAlignment::center,
                                     layout::VerticalAlignment::middle});
  /*!< An unnamed line with \a label. */
  explicit Separator(
      std::unique_ptr<View> label_view,
      layout::Orientation orientation = layout::Orientation::horizontal,
      BorderStyle border = BorderStyle::fancy,
      layout::Alignment alignment = {layout::HorizontalAlignment::center,
                                     layout::VerticalAlignment::middle});
  /*!< An unnamed line with \a label_view in it. */
  ~Separator() override;
  /*!< Destroys it and its label view. */

  void draw(look::DrawContext& context) override;
  /*!< The line, interrupted by the label. */
  void get_preferred_size(float* width, float* height) override;
  /*!< The label's size plus 5 pixels at each end. */
  gfx::Size min_size() override;
  /*!< The preferred size. */
  gfx::Size max_size() override;
  /*!< Unlimited along the line. */
  gfx::Size preferred_size() override;
  /*!< The preferred size. */

  void set_orientation(layout::Orientation orientation);
  /*!< Horizontal or vertical. */
  layout::Orientation orientation() const;
  /*!< Its orientation. */
  void set_alignment(layout::Alignment alignment);
  /*!< Where the label goes: the horizontal part for a
       horizontal line, the vertical part for a vertical
       one. */
  layout::Alignment alignment() const;
  /*!< Where the label goes. */
  void set_border_style(BorderStyle border);
  /*!< Plain, fancy or no line. */
  BorderStyle border_style() const;
  /*!< The line's style. */
  void set_label(std::string_view label);
  /*!< A label string; empty for none. */
  std::unique_ptr<View> set_label(std::unique_ptr<View> label_view);
  /*!< A label view, placed at its maximum size by the
       alignment; nullptr for none. Returns the previous
       one. */
  const std::string& label() const;
  /*!< The label string, empty if there is none. */
  View* label_view() const;
  /*!< The label view, or nullptr. */

  // Accessibility
  void get_accessible_info(accessibility::AccessibleInfo* info) const override;
  /*!< With a label string: role label, named by it;
       otherwise not exposed (a line is decoration). */

 protected:
  void do_layout() override;
  /*!< Places the label view. */

 private:
  void init(std::string_view label, std::unique_ptr<View> label_view,
            layout::Orientation orientation, layout::Alignment alignment,
            BorderStyle border);
  float border_size() const;
  gfx::Rect max_label_bounds() const;
  gfx::Rect label_bounds() const;

  std::string label_;
  View* label_view_ = nullptr;
  layout::Orientation orientation_ = layout::Orientation::horizontal;
  layout::Alignment alignment_;
  BorderStyle border_ = BorderStyle::fancy;
};

}  // namespace ngui::widgets
