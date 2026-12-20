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

#include <libngui/export.hpp>
#include <libngui/gfx/insets.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/view.hpp>

#include <cstdint>
#include <memory>
#include <string_view>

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
/// The weights share only the room beyond the preferred sizes, as in Haiku:
/// each item gets its preferred size first. A view that prefers all of its
/// content, as a ColumnListView the width of all its columns, keeps that much
/// whatever its weight; give it an explicit preferred size
/// (View::set_explicit_preferred_size()) to let the weights decide.
///
/// Differences to Haiku: children are owned (add_child() takes them as
/// std::unique_ptr); insets and spacing may be spacing constants, resolved when
/// they are used. Sizes are pixel counts.
class LIBNGUI_EXPORT SplitView : public View {
 public:
  /// A row (Orientation::horizontal) or a column (Orientation::vertical) for a
  /// layout.
  /// \param orientation Orientation::horizontal for a row,
  /// Orientation::vertical for a column.
  /// \param spacing The space on both sides of a splitter, in logical pixels or
  /// a spacing constant; the look's default spacing by default. NaN counts as
  /// 0; pixels stop at size_unlimited in both directions.
  explicit SplitView(
      layout::Orientation orientation = layout::Orientation::horizontal,
      float spacing = use_default_spacing);

  /// The insets (pixels or spacing constants).
  /// \param left The left inset, in logical pixels or a spacing constant.
  /// \param top The top inset, in logical pixels or a spacing constant.
  /// \param right The right inset, in logical pixels or a spacing constant.
  /// \param bottom The bottom inset, in logical pixels or a spacing constant.
  void set_insets(float left, float top, float right, float bottom);
  /// The insets (pixels or spacing constants).
  /// \param horizontal The left and right inset, in logical pixels or a spacing
  /// constant.
  /// \param vertical The top and bottom inset, in logical pixels or a spacing
  /// constant.
  void set_insets(float horizontal, float vertical);
  /// The insets (pixels or spacing constants).
  /// \param insets All four insets, in logical pixels or a spacing constant.
  void set_insets(float insets);
  /// The insets, spacing constants resolved (NewGUI: returned, get_insets()
  /// wrote them into four out-parameters before, API consistency finding 71).
  /// \return The insets, in logical pixels.
  [[nodiscard]] gfx::Insets insets() const;

  /// The space on both sides of a splitter.
  /// \return The spacing in logical pixels, constants resolved.
  [[nodiscard]] float spacing() const;
  /// Sets the spacing (pixels or a spacing constant). NaN is ignored; pixels
  /// stop at size_unlimited in both directions.
  /// \param spacing The space on both sides of a splitter, in logical pixels or
  /// a spacing constant.
  void set_spacing(float spacing);

  /// Row or column.
  /// \return Orientation::horizontal for a row, Orientation::vertical for a
  /// column.
  [[nodiscard]] layout::Orientation orientation() const;
  /// Makes it a row or a column.
  /// \param orientation Orientation::horizontal for a row,
  /// Orientation::vertical for a column.
  void set_orientation(layout::Orientation orientation);

  /// The thickness of a splitter (6).
  /// \return The thickness of a splitter, in logical pixels.
  [[nodiscard]] float splitter_size() const;
  /// Sets the thickness of the splitters. NaN is ignored; a negative size is
  /// 0, and the size stops at size_unlimited.
  /// \param size The thickness of every splitter, in logical pixels.
  void set_splitter_size(float size);

  /// The number of items (not counting splitters).
  /// \return The number of items.
  [[nodiscard]] std::int32_t count_items() const;
  /// The weight of item \a index; 0 if there is none.
  /// \param index The item's index, from 0.
  /// \return The weight; 0 for an index out of range.
  [[nodiscard]] float item_weight(std::int32_t index) const;
  /// The weight of \a item.
  /// \param item An item of this view.
  /// \return The weight; 0 for an item that is not in this view.
  [[nodiscard]] float item_weight(LayoutItem* item) const;
  /// Sets the weight of item \a index.
  /// \param index The item's index, from 0; out of range is ignored.
  /// \param weight The item's share of the extra space.
  /// \param invalidate_layout Whether to lay the items out anew.
  void set_item_weight(std::int32_t index, float weight,
                       bool invalidate_layout);
  /// Sets the weight of \a item.
  /// \param item An item of this view; another item is ignored.
  /// \param weight The item's share of the extra space; a new weight lays the
  /// items out anew, as the index overload with invalidate_layout does.
  void set_item_weight(LayoutItem* item, float weight);

  /// Whether item \a index may collapse.
  /// \param index The item's index, from 0.
  /// \return true if it may collapse; false for an index out of range.
  [[nodiscard]] bool is_collapsible(std::int32_t index) const;
  /// Whether all items may collapse (true by default).
  /// \param collapsible Whether the items present now may collapse.
  void set_collapsible(bool collapsible);
  /// Whether item \a index may collapse.
  /// \param index The item's index, from 0; out of range is ignored.
  /// \param collapsible Whether it may collapse.
  void set_collapsible(std::int32_t index, bool collapsible);
  /// Whether items \a first to \a last may collapse.
  /// \param first The first item's index, from 0.
  /// \param last The last item's index, included; indexes out of range are
  /// skipped.
  /// \param collapsible Whether they may collapse.
  void set_collapsible(std::int32_t first, std::int32_t last, bool collapsible);

  /// Whether item \a index is collapsed: hidden by set_item_collapsed() or by
  /// a drag of a splitter, from that call on, also before the next layout
  /// pass.
  /// \param index The item's index, from 0.
  /// \return true if it is collapsed; false for an index out of range.
  [[nodiscard]] bool is_item_collapsed(std::int32_t index) const;
  /// Collapses or shows item \a index.
  /// \param index The item's index, from 0; out of range is ignored.
  /// \param collapsed true hides the item, false shows it.
  void set_item_collapsed(std::int32_t index, bool collapsed);

  /// Adds \a child at the end with \a weight, as GroupLayout::add_view() does
  /// (NewGUI: add_child() before, which View::add_child() hid and which
  /// returned a View* there; API consistency finding 70).
  /// \param child The view to add; this view takes ownership.
  /// \param weight Its share of the extra space.
  /// \return The new item, owned by the layout; nullptr if it was not added.
  LayoutItem* add_view(std::unique_ptr<View> child, float weight);
  /// Adds \a child at \a index with \a weight.
  /// \param index Where to insert it, from 0 to the number of items; out of
  /// range refuses it (then \a child is destroyed).
  /// \param child The view to add; this view takes ownership.
  /// \param weight Its share of the extra space.
  /// \return The new item, owned by the layout; nullptr if it was not added.
  LayoutItem* add_view(std::int32_t index, std::unique_ptr<View> child,
                       float weight);
  /// Adds \a child at the end with \a weight.
  /// \param child The item to add; the layout takes ownership.
  /// \param weight Its share of the extra space.
  /// \return The item, owned by the layout; nullptr if it was not added.
  LayoutItem* add_item(std::unique_ptr<LayoutItem> child, float weight);
  /// Adds \a child at \a index with \a weight.
  /// \param index Where to insert it, from 0 to the number of items; out of
  /// range refuses it (then \a child is destroyed).
  /// \param child The item to add; the layout takes ownership.
  /// \param weight Its share of the extra space.
  /// \return The item, owned by the layout; nullptr if it was not added.
  LayoutItem* add_item(std::int32_t index, std::unique_ptr<LayoutItem> child,
                       float weight);

  /// Takes its parent's view color.
  void attached_to_window() override;
  /// The splitters, the dragged one pressed.
  /// \param context The canvas, look and environment to draw with, valid for
  /// this call only.
  void draw(look::DrawContext& context) override;
  /// Starts dragging the splitter under the mouse.
  /// \param where The mouse position, in the view's coordinates.
  void mouse_down(gfx::Point where) override;
  /// Ends dragging and lays the items out anew.
  /// \param where The mouse position; unused.
  void mouse_up(gfx::Point where) override;
  /// Drags the splitter.
  /// \param where The mouse position, in the view's coordinates.
  /// \param transit Whether the mouse entered, moved inside or left; unused.
  /// \param drag_message The dragged message; unused.
  void mouse_moved(gfx::Point where, MouseTransit transit,
                   const Message* drag_message) override;

  /// Not allowed: returns nullptr.
  /// \param layout Ignored and destroyed; the view keeps its own layout.
  /// \return Always nullptr.
  layout::Layout* set_layout(std::unique_ptr<layout::Layout> layout) override;

 protected:
  /// Hook: draws one splitter in \a frame.
  /// \param context The canvas, look and environment to draw with.
  /// \param frame The splitter's frame, in the view's coordinates.
  /// \param orientation The view's orientation.
  /// \param pressed Whether the splitter is being dragged.
  virtual void draw_splitter(look::DrawContext& context, gfx::Rect frame,
                             layout::Orientation orientation, bool pressed);

 private:
  details::SplitLayout* split_layout_;
};

}  // namespace ngui::layout
