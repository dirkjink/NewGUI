/*
 * Copyright 2006-2015, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief SplitView: views in a row or a column with a splitter between each
/// two.

#include <memory>
#include <string_view>

#include <libngui/export.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/view.hpp>

namespace ngui::layout::details {
class SplitLayout;
}  // namespace ngui::layout::details

namespace ngui::layout {

/// Views or layout items in a row or a column with a splitter between each two
/// (Haiku's BSplitView). Dragging a splitter moves space from one neighbor to
/// the other; a collapsible item that would become smaller than half its
/// minimum collapses. The weights of the items follow their sizes after each
/// drag.
///
/// Differences to Haiku: children are owned (add_child() takes them as
/// std::unique_ptr); the mouse cursor does not change over a splitter yet (no
/// cursors); insets and spacing may be spacing constants, resolved when they
/// are used. Sizes are pixel counts.
class LIBNGUI_EXPORT SplitView : public View {
 public:
  /// A row (Horizontal) or a column (Vertical) for a layout.
  SplitView(layout::Orientation orientation = layout::Orientation::horizontal,
            float spacing = use_default_spacing);

  /// The insets (pixels or spacing constants).
  void set_insets(float left, float top, float right, float bottom);
  /// The insets (pixels or spacing constants).
  void set_insets(float horizontal, float vertical);
  /// The insets (pixels or spacing constants).
  void set_insets(float insets);
  /// The insets, constants resolved; each pointer may be nullptr.
  void get_insets(float* left, float* top, float* right, float* bottom) const;

  /// The space on both sides of a splitter.
  [[nodiscard]] float spacing() const;
  /// Sets the spacing (pixels or a spacing constant).
  void set_spacing(float spacing);

  /// Row or column.
  [[nodiscard]] layout::Orientation orientation() const;
  /// Makes it a row or a column.
  void set_orientation(layout::Orientation orientation);

  /// The thickness of a splitter (6).
  [[nodiscard]] float splitter_size() const;
  /// Sets the thickness of the splitters.
  void set_splitter_size(float size);

  /// The number of items (not counting splitters).
  [[nodiscard]] std::int32_t count_items() const;
  /// The weight of item \a index; 0 if there is none.
  [[nodiscard]] float item_weight(std::int32_t index) const;
  /// The weight of \a item.
  float item_weight(LayoutItem* item) const;
  /// Sets the weight of item \a index.
  void set_item_weight(std::int32_t index, float weight,
                       bool invalidate_layout);
  /// Sets the weight of \a item.
  void set_item_weight(LayoutItem* item, float weight);

  /// Whether item \a index may collapse.
  [[nodiscard]] bool is_collapsible(std::int32_t index) const;
  /// Whether all items may collapse (true by default).
  void set_collapsible(bool collapsible);
  /// Whether item \a index may collapse.
  void set_collapsible(std::int32_t index, bool collapsible);
  /// Whether items \a first to \a last may collapse.
  void set_collapsible(std::int32_t first, std::int32_t last, bool collapsible);

  /// Whether item \a index is collapsed.
  [[nodiscard]] bool is_item_collapsed(std::int32_t index) const;
  /// Collapses or shows item \a index.
  void set_item_collapsed(std::int32_t index, bool collapsed);

  using View::add_child;
  /// Adds \a child at the end with \a weight.
  LayoutItem* add_child(std::unique_ptr<View> child, float weight);
  /// Adds \a child at \a index with \a weight.
  LayoutItem* add_child(std::int32_t index, std::unique_ptr<View> child,
                        float weight);
  /// Adds \a child at the end with \a weight.
  LayoutItem* add_child(std::unique_ptr<LayoutItem> child, float weight);
  /// Adds \a child at \a index with \a weight.
  LayoutItem* add_child(std::int32_t index, std::unique_ptr<LayoutItem> child,
                        float weight);

  /// Takes its parent's view color.
  void attached_to_window() override;
  /// The splitters, the dragged one pressed.
  void draw(look::DrawContext& context) override;
  /// Starts dragging the splitter under the mouse.
  void mouse_down(gfx::Point where) override;
  /// Ends dragging and lays the items out anew.
  void mouse_up(gfx::Point where) override;
  /// Drags the splitter.
  void mouse_moved(gfx::Point where, MouseTransit transit,
                   const Message* drag_message) override;

  /// Not allowed: returns nullptr.
  layout::Layout* set_layout(std::unique_ptr<layout::Layout> layout) override;

 protected:
  /// Hook: draws one splitter in \a frame.
  virtual void draw_splitter(look::DrawContext& context, gfx::Rect frame,
                             layout::Orientation orientation, bool pressed);

 private:
  details::SplitLayout* split_layout_;
};

}  // namespace ngui::layout
