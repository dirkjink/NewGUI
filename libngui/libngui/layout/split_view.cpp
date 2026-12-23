/*
 * Copyright 2006, Ingo Weinhold <bonefish@cs.tu-berlin.de>.
 * Copyright 2015, Haiku, Inc.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/SplitView.cpp (commit b1d497bb69),
 * without archiving (see the class block of SplitView).
 */

#include <libngui/layout/split_view.hpp>

#include <libngui/cursor.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/insets.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout.hpp>
#include <libngui/layout/layout_item.hpp>
#include <libngui/layout/private/split_layout.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/private/view_private.hpp>
#include <libngui/standard_cursor.hpp>
#include <libngui/view.hpp>

#include <cstdint>
#include <memory>
#include <utility>

namespace ngui::layout {

SplitView::SplitView(layout::Orientation orientation, float spacing)
    : View(std::string_view{}, ViewFlag::will_draw |
                                   ViewFlag::full_update_on_resize |
                                   ViewFlag::invalidate_after_layout) {
  set_view_color(look::ColorRole::panel_background);
  auto layout = std::make_unique<details::SplitLayout>(orientation, spacing);
  split_layout_ = layout.get();
  View::set_layout(std::move(layout));
}

void SplitView::set_insets(float left, float top, float right, float bottom) {
  // NewGUI: the layout resolves spacing constants when it uses them.
  split_layout_->set_insets(left, top, right, bottom);
}

void SplitView::set_insets(float horizontal, float vertical) {
  split_layout_->set_insets(horizontal, vertical, horizontal, vertical);
}

void SplitView::set_insets(float insets) {
  split_layout_->set_insets(insets, insets, insets, insets);
}

gfx::Insets SplitView::insets() const { return split_layout_->insets(); }

float SplitView::spacing() const { return split_layout_->spacing(); }

void SplitView::set_spacing(float spacing) {
  split_layout_->set_spacing(spacing);
}

layout::Orientation SplitView::orientation() const {
  return split_layout_->orientation();
}

void SplitView::set_orientation(layout::Orientation orientation) {
  split_layout_->set_orientation(orientation);
}

float SplitView::splitter_size() const {
  return split_layout_->splitter_size();
}

void SplitView::set_splitter_size(float size) {
  split_layout_->set_splitter_size(size);
}

std::int32_t SplitView::count_items() const {
  return split_layout_->count_items();
}

float SplitView::item_weight(std::int32_t index) const {
  return split_layout_->item_weight(index);
}

float SplitView::item_weight(LayoutItem* item) const {
  return split_layout_->item_weight(item);
}

void SplitView::set_item_weight(std::int32_t index, float weight,
                                bool invalidate_layout) {
  split_layout_->set_item_weight(index, weight, invalidate_layout);
}

void SplitView::set_item_weight(LayoutItem* item, float weight) {
  split_layout_->set_item_weight(item, weight);
}

bool SplitView::is_collapsible(std::int32_t index) const {
  return split_layout_->is_collapsible(index);
}

void SplitView::set_collapsible(bool collapsible) {
  split_layout_->set_collapsible(collapsible);
}

void SplitView::set_collapsible(std::int32_t index, bool collapsible) {
  split_layout_->set_collapsible(index, collapsible);
}

void SplitView::set_collapsible(std::int32_t first, std::int32_t last,
                                bool collapsible) {
  split_layout_->set_collapsible(first, last, collapsible);
}

bool SplitView::is_item_collapsed(std::int32_t index) const {
  return split_layout_->is_item_collapsed(index);
}

void SplitView::set_item_collapsed(std::int32_t index, bool collapsed) {
  split_layout_->set_item_collapsed(index, collapsed);
}

LayoutItem* SplitView::add_view(std::unique_ptr<View> child, float weight) {
  return split_layout_->add_view(std::move(child), weight);
}

LayoutItem* SplitView::add_view(std::int32_t index, std::unique_ptr<View> child,
                                float weight) {
  return split_layout_->add_view(index, std::move(child), weight);
}

LayoutItem* SplitView::add_item(std::unique_ptr<LayoutItem> child,
                                float weight) {
  return split_layout_->add_item(std::move(child), weight);
}

LayoutItem* SplitView::add_item(std::int32_t index,
                                std::unique_ptr<LayoutItem> child,
                                float weight) {
  return split_layout_->add_item(index, std::move(child), weight);
}

void SplitView::attached_to_window() {
  View::attached_to_window();

  // adopt_parent_colors()
  if (parent() != nullptr && parent()->view_color().has_value()) {
    adopt_parent_colors();
  }
}

void SplitView::draw(look::DrawContext& context) {
  // draw the splitters
  const std::int32_t dragged_splitter_index = split_layout_->dragged_splitter();
  const std::int32_t count = split_layout_->count_items();
  for (std::int32_t i = 0; i < count - 1; i++) {
    const gfx::Rect frame = split_layout_->splitter_item_frame(i);
    draw_splitter(context, frame, orientation(), dragged_splitter_index == i);
  }
}

void SplitView::mouse_down(gfx::Point where) {
  set_mouse_event_mask(EventMask::pointer);

  if (split_layout_->start_dragging_splitter(where)) {
    invalidate();
  }
}

void SplitView::mouse_up(gfx::Point /* where*/) {
  if (split_layout_->stop_dragging_splitter()) {
    // a frame hook of a pane may destroy the split view (ADR-150)
    const ngui::details::ViewWatch watch(this);
    relayout();
    if (!watch.destroyed()) {
      invalidate();
    }
  }
}

void SplitView::mouse_moved(gfx::Point where, MouseTransit /* transit*/,
                            const Message* /* message*/) {
  Cursor cursor(StandardCursor::system_default);

  const std::int32_t splitter_index = split_layout_->dragged_splitter();

  if (splitter_index >= 0 || split_layout_->is_above_splitter(where)) {
    if (orientation() == layout::Orientation::vertical) {
      cursor = Cursor(StandardCursor::resize_north_south);
    } else {
      cursor = Cursor(StandardCursor::resize_east_west);
    }
  }

  if (splitter_index >= 0) {
    // as in mouse_up()
    const ngui::details::ViewWatch watch(this);
    const bool moved = split_layout_->drag_splitter(where);
    if (watch.destroyed()) {
      return;
    }
    if (moved) {
      invalidate();
    }
  }

  set_view_cursor(cursor);
}

layout::Layout* SplitView::set_layout(
    std::unique_ptr<layout::Layout> /* layout*/) {
  // not allowed
  return nullptr;
}

void SplitView::draw_splitter(look::DrawContext& context, gfx::Rect frame,
                              layout::Orientation orientation, bool pressed) {
  // Haiku's _DrawDefaultSplitter()
  look::ControlStateFlags flags;
  if (pressed) {
    flags |= look::ControlState::activated;
  }
  const gfx::Color base = view_color().value_or(
      context.palette.get(look::ColorRole::panel_background));
  look().draw_splitter(context, frame, base, orientation, flags,
                       look::BorderFlags{});
}

}  // namespace ngui::layout
