/*
 * Copyright 2006-2010, Haiku Inc.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: headers/private/interface/SplitLayout.h (commit
 * b1d497bb69). Internal, as in Haiku: SplitView is its interface.
 */
#pragma once

#include <libngui/gfx/insets.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/abstract_layout.hpp>
#include <libngui/layout/private/layouter.hpp>

#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>

namespace ngui::layout::details {

// Items in a row or a column with a splitter between each two that the user
// can drag, collapsing items that become too small.
class SplitLayout : public AbstractLayout {
 public:
  explicit SplitLayout(layout::Orientation orientation, float spacing = 0.0F);
  ~SplitLayout() override;
  SplitLayout(const SplitLayout&) = delete;
  SplitLayout& operator=(const SplitLayout&) = delete;
  SplitLayout(SplitLayout&&) = delete;
  SplitLayout& operator=(SplitLayout&&) = delete;

  void set_insets(float left, float top, float right, float bottom);
  [[nodiscard]] gfx::Insets insets() const;

  float spacing() const;
  void set_spacing(float spacing);

  layout::Orientation orientation() const;
  void set_orientation(layout::Orientation orientation);

  float splitter_size() const;
  void set_splitter_size(float size);

  using Layout::add_item;
  using Layout::add_view;
  LayoutItem* add_view(std::unique_ptr<View> child, float weight);
  LayoutItem* add_view(std::int32_t index, std::unique_ptr<View> child,
                       float weight);
  LayoutItem* add_item(std::unique_ptr<LayoutItem> item, float weight);
  LayoutItem* add_item(std::int32_t index, std::unique_ptr<LayoutItem> item,
                       float weight);

  float item_weight(std::int32_t index) const;
  float item_weight(LayoutItem* item) const;
  void set_item_weight(std::int32_t index, float weight, bool invalidate);
  void set_item_weight(LayoutItem* item, float weight);

  bool is_collapsible(std::int32_t index) const;
  void set_collapsible(bool collapsible);
  void set_collapsible(std::int32_t index, bool collapsible);
  void set_collapsible(std::int32_t first, std::int32_t last, bool collapsible);

  bool is_item_collapsed(std::int32_t index) const;
  void set_item_collapsed(std::int32_t index, bool collapsed);

  gfx::Size base_min_size() override;
  gfx::Size base_max_size() override;
  gfx::Size base_preferred_size() override;
  layout::Alignment base_alignment() override;

  bool has_height_for_width() override;
  void get_height_for_width(float width, float* min, float* max,
                            float* preferred) override;

  void layout_invalidated(bool children) override;
  void do_layout() override;

  // interface for SplitView
  gfx::Rect splitter_item_frame(std::int32_t index) const;
  bool is_above_splitter(gfx::Point point) const;

  bool start_dragging_splitter(gfx::Point point);
  bool drag_splitter(gfx::Point point);
  bool stop_dragging_splitter();
  std::int32_t dragged_splitter() const;

 protected:
  bool item_added(LayoutItem* item, std::int32_t at_index) override;
  void item_removed(LayoutItem* item, std::int32_t from_index) override;

 private:
  class ItemLayoutInfo;
  class ValueRange;
  class SplitterItem;

  void invalidate_cached_height_for_width();

  bool place_items();

  SplitterItem* splitter_item_at(gfx::Point point,
                                 std::int32_t* index = nullptr) const;
  SplitterItem* splitter_item_at(std::int32_t index) const;

  void get_splitter_value_range(std::int32_t index, ValueRange& range);
  std::int32_t splitter_value(std::int32_t index) const;

  void layout_item(LayoutItem* item, gfx::Rect frame, bool visible);
  [[nodiscard]] bool layout_item(LayoutItem* item, ItemLayoutInfo* info);

  bool set_splitter_value(std::int32_t index, std::int32_t value);
  [[nodiscard]] bool place_dragged_items(LayoutItem* previous_item,
                                         LayoutItem* splitter_item,
                                         LayoutItem* next_item,
                                         bool height_for_width);

  ItemLayoutInfo* item_layout_info(const LayoutItem* item) const;

  void update_splitter_weights();

  void validate_min_max();

  void internal_get_height_for_width(float width, bool real_layout,
                                     float* min_height, float* max_height,
                                     float* preferred_height);

  float splitter_space() const;

  float left_inset() const;
  float top_inset() const;
  float right_inset() const;
  float bottom_inset() const;
  gfx::Size add_insets(gfx::Size size);
  void add_insets(float* min_height, float* max_height,
                  float* preferred_height);
  gfx::Size subtract_insets(gfx::Size size);

  layout::Orientation orientation_;
  float left_inset_ = 0;
  float right_inset_ = 0;
  float top_inset_ = 0;
  float bottom_inset_ = 0;
  float splitter_size_ = 6;
  float spacing_;

  std::vector<std::unique_ptr<SplitterItem>> splitter_items_;
  std::vector<LayoutItem*> visible_items_;
  std::unordered_map<const LayoutItem*, std::unique_ptr<ItemLayoutInfo>>
      item_infos_;

  gfx::Size min_{};
  gfx::Size max_{};
  gfx::Size preferred_{};

  std::unique_ptr<Layouter> horizontal_layouter_;
  std::unique_ptr<Layouter> vertical_layouter_;

  std::unique_ptr<LayoutInfo> horizontal_layout_info_;
  std::unique_ptr<LayoutInfo> vertical_layout_info_;

  std::vector<LayoutItem*> height_for_width_items_;
  // Incorporates the children's height for width constraints for a
  // concrete width. Cloned lazily from vertical_layouter_ when needed.
  std::unique_ptr<Layouter> height_for_width_vertical_layouter_;
  // for computing height for width info
  std::unique_ptr<LayoutInfo> height_for_width_horizontal_layout_info_;

  bool layout_valid_ = false;

  float cached_height_for_width_width_ = -2;
  float height_for_width_vertical_layouter_width_ = -2;
  float cached_min_height_for_width_ = -1;
  float cached_max_height_for_width_ = -1;
  float cached_preferred_height_for_width_ = -1;

  gfx::Point dragging_start_point_{};
  std::int32_t dragging_start_value_ = 0;
  std::int32_t dragging_current_value_ = 0;
  std::int32_t dragging_splitter_index_ = -1;

  // Counts every item added and removed: an item or an info fetched before
  // a hook ran may be gone when it differs. The count of items does not
  // tell, one item may replace another.
  std::uint32_t item_changes_ = 0;
};

}  // namespace ngui::layout::details
