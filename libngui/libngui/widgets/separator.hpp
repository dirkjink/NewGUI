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

namespace ngui {

/*! A line that separates parts of a window, with an optional label in it
    (Haiku's BSeparatorView): the label in the bold font, or a label view,
    placed by the alignment between 5 pixels from each end; the line in the
    border style (plain: one pixel, fancy: two, none: no line) through the
    middle, interrupted by the label. Horizontal separators grow in width,
    vertical ones in height.

    Differences to Haiku: the label view is owned (std::unique_ptr) and
    SetLabel() gives the previous one back (Haiku's deletePrevious). A
    vertical separator draws its label upright (the Canvas cannot turn
    text; Haiku turned it by 90 degrees), so its size is not swapped
    either. The label string is drawn in the panel text color (Haiku: the
    parent's high color). Sizes are pixel counts, one more than Haiku's.
    No archiving.
*/
class NGUI_EXPORT BSeparatorView : public BView {
 public:
  explicit BSeparatorView(BOrientation orientation,
                          BBorderStyle border = BBorderStyle::Plain);
  /*!< A line without a label. */
  BSeparatorView(std::string_view name, std::string_view label,
                 BOrientation orientation = BOrientation::Horizontal,
                 BBorderStyle border = BBorderStyle::Fancy,
                 BAlignment alignment = {BHorizontalAlignment::Center,
                                         BVerticalAlignment::Middle});
  /*!< A line named \a name with \a label. */
  BSeparatorView(std::string_view name, std::unique_ptr<BView> labelView,
                 BOrientation orientation = BOrientation::Horizontal,
                 BBorderStyle border = BBorderStyle::Fancy,
                 BAlignment alignment = {BHorizontalAlignment::Center,
                                         BVerticalAlignment::Middle});
  /*!< A line named \a name with \a labelView in it. */
  explicit BSeparatorView(std::string_view label = {},
                          BOrientation orientation = BOrientation::Horizontal,
                          BBorderStyle border = BBorderStyle::Fancy,
                          BAlignment alignment = {BHorizontalAlignment::Center,
                                                  BVerticalAlignment::Middle});
  /*!< An unnamed line with \a label. */
  explicit BSeparatorView(std::unique_ptr<BView> labelView,
                          BOrientation orientation = BOrientation::Horizontal,
                          BBorderStyle border = BBorderStyle::Fancy,
                          BAlignment alignment = {BHorizontalAlignment::Center,
                                                  BVerticalAlignment::Middle});
  /*!< An unnamed line with \a labelView in it. */
  ~BSeparatorView() override;
  /*!< Destroys it and its label view. */

  void Draw(look::DrawContext& context) override;
  /*!< The line, interrupted by the label. */
  void GetPreferredSize(float* width, float* height) override;
  /*!< The label's size plus 5 pixels at each end. */
  gfx::Size MinSize() override;
  /*!< The preferred size. */
  gfx::Size MaxSize() override;
  /*!< Unlimited along the line. */
  gfx::Size PreferredSize() override;
  /*!< The preferred size. */

  void SetOrientation(BOrientation orientation);
  /*!< Horizontal or vertical. */
  BOrientation Orientation() const;
  /*!< Its orientation. */
  void SetAlignment(BAlignment alignment);
  /*!< Where the label goes: the horizontal part for a
       horizontal line, the vertical part for a vertical
       one. */
  BAlignment Alignment() const;
  /*!< Where the label goes. */
  void SetBorderStyle(BBorderStyle border);
  /*!< Plain, fancy or no line. */
  BBorderStyle BorderStyle() const;
  /*!< The line's style. */
  void SetLabel(std::string_view label);
  /*!< A label string; empty for none. */
  std::unique_ptr<BView> SetLabel(std::unique_ptr<BView> labelView);
  /*!< A label view, placed at its maximum size by the
       alignment; nullptr for none. Returns the previous
       one. */
  const std::string& Label() const;
  /*!< The label string, empty if there is none. */
  BView* LabelView() const;
  /*!< The label view, or nullptr. */

  // Accessibility
  void GetAccessibleInfo(accessibility::AccessibleInfo* info) const override;
  /*!< With a label string: role label, named by it;
       otherwise not exposed (a line is decoration). */

 protected:
  void DoLayout() override;
  /*!< Places the label view. */

 private:
  void _Init(std::string_view label, std::unique_ptr<BView> labelView,
             BOrientation orientation, BAlignment alignment,
             BBorderStyle border);
  float _BorderSize() const;
  gfx::Rect _MaxLabelBounds() const;
  gfx::Rect _LabelBounds() const;

  std::string fLabel;
  BView* fLabelView = nullptr;
  BOrientation fOrientation = BOrientation::Horizontal;
  BAlignment fAlignment;
  BBorderStyle fBorder = BBorderStyle::Fancy;
};

}  // namespace ngui
