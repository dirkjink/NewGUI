/*
 * Copyright 2001-2022 Haiku, Inc. All rights reserved.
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

/*! A frame around a group of views (Haiku's BBox), with a label string or a
    label view (for instance a check box) in its top border. With one child
    and no layout of its own, it sizes itself to the child plus its border
    and label and places the child inside; a box one pixel high or wide is a
    separator line.

    Differences to Haiku: children and the label view are owned
    (std::unique_ptr); the label view is never an item of the box's layout
    (Haiku removed it from the layout during every layout pass and put it
    back at the end, so it still counted for the layout's size). Sizes are
    pixel counts, one more than Haiku's.
*/
class NGUI_EXPORT GroupBox : public BView {
 public:
  GroupBox(gfx::Rect frame, std::string_view name = {},
           BResizingMode resizing_mode = kFollowLeftTop,
           BViewFlags flags = BViewFlag::WillDraw | BViewFlag::FrameEvents |
                              BViewFlag::NavigableJump,
           BBorderStyle border = BBorderStyle::Fancy);
  /*!< A box at \a frame. */
  GroupBox(std::string_view name,
           BViewFlags flags = BViewFlag::WillDraw | BViewFlag::FrameEvents |
                              BViewFlag::NavigableJump,
           BBorderStyle border = BBorderStyle::Fancy,
           std::unique_ptr<BView> child = nullptr);
  /*!< A box for a layout around \a child. */
  explicit GroupBox(BBorderStyle border,
                    std::unique_ptr<BView> child = nullptr);
  /*!< An unnamed box for a layout around \a child. */
  ~GroupBox() override;
  /*!< Destroys the box, its label view and children. */

  virtual void set_border(BBorderStyle border);
  /*!< Plain, fancy or no border. */
  BBorderStyle border() const;
  /*!< The border style. */

  float top_border_offset();
  /*!< How far the top border is below the top: half the
       height of the label; on a surface (18.11) the whole
       height, the label above it. */
  gfx::Rect inner_frame();
  /*!< The bounds without the border and the label. */

  void set_label(std::string_view label);
  /*!< A label string (bold); empty for none. Removes a
       label view. */
  void set_label(std::unique_ptr<BView> label_view);
  /*!< A label view in the top border, at its preferred
       size; nullptr for none. Removes a label string. */
  const std::string& label() const;
  /*!< The label string, empty if there is none. */
  BView* label_view() const;
  /*!< The label view, or nullptr. */

  void Draw(look::DrawContext& context) override;
  /*!< The border, interrupted by the label. */
  void AttachedToWindow() override;
  /*!< Takes its parent's view color. */
  void FrameResized(float width, float height) override;
  /*!< Draws the border anew. */

  void ResizeToPreferred() override;
  /*!< Grows to its preferred size, never shrinks. */
  void GetPreferredSize(float* width, float* height) override;
  /*!< The preferred size. */

  gfx::Size MinSize() override;
  /*!< Its layout's, or the child's plus border and label;
       at least as wide as the label. */
  gfx::Size MaxSize() override;
  /*!< Its layout's, or the child's plus border and label. */
  gfx::Size PreferredSize() override;
  /*!< Its layout's, or the child's plus border and label. */
  BAlignment LayoutAlignment() override;
  /*!< Centered, or full width and height if the child
       wants them. */

  layout::Layout* SetLayout(std::unique_ptr<layout::Layout> layout) override;
  /*!< Sets a layout for its children; the label view stays
       out of it. */

  // Accessibility

  void GetAccessibleInfo(accessibility::AccessibleInfo* info) const override;
  /*!< Role group, its label as name. */

 protected:
  void LayoutInvalidated(bool descendants) override;
  /*!< Drops the cached sizes. */
  void DoLayout() override;
  /*!< Places the label view and lays out the child or the
       layout. */

 private:
  struct LayoutData {
    gfx::Rect label_box;   // label string or label view; for a
                           // string without its descent
    float inset_left = 0;  // insets of border and label
    float inset_top = 0;
    float inset_right = 0;
    float inset_bottom = 0;
    float label_height = 0;  // pixel count, 0 without label
    bool surface = false;    // the look fills the box (18.11)
    gfx::Size min;
    gfx::Size max;
    gfx::Size preferred;
    BAlignment alignment;
    bool valid = false;
  };

  void init_object();
  void draw_plain(look::DrawContext& context, gfx::Rect label_box);
  void draw_fancy(look::DrawContext& context, gfx::Rect label_box);
  void clear_label();

  BView* content_child() const;
  void validate_layout_data();
  std::optional<gfx::Color> _ChildSurface(
      const BView& child, const look::Palette& palette) const override;

  std::string label_;
  BView* label_view_ = nullptr;
  BBorderStyle style_;
  LayoutData layout_data_;
};

}  // namespace ngui::widgets
