// SPDX-FileCopyrightText: 2006-2009 Ingo Weinhold <ingo_weinhold@gmx.de>
// SPDX-FileCopyrightText: 2015 Rene Gollent <rene@gollent.com>
// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

// Ported from Haiku: src/kits/interface/SplitLayout.cpp (commit
// b1d497bb69), without archiving. NewGUI:
// - Sizes are pixel counts: the "+ 1" and "- 1" of Haiku's distances are
//   gone; frames are half-open (an empty frame for a collapsed item).
// - The item infos are kept by the layout (Haiku: the items' layout data);
//   splitter items and layouters are owned by unique_ptr.
// - Spacing and insets are kept as given and resolved by
//   LayoutUtils::compose_spacing() when they are used.
// - do_layout() places the items in layout_area() including its origin;
//   Haiku started at the insets, which misplaced a split layout nested in
//   another layout.
// - set_splitter_value() adds the maxima of both items in 64 bits; two
//   unlimited maxima overflowed int32 in Haiku (undefined behavior).
// - do_layout() lays out anew when a frame hook of an item added or
//   removed items; the drag of a splitter ends when an item is added or
//   removed, also by a frame hook of an item that the drag moves.
// - Spacing and splitter size are limited to the layouters' range when they
//   are set, NaN is ignored; the splitter drag counts in 64 bits.

#include <libngui/layout/private/split_layout.hpp>

#include <libngui/gfx/insets.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout_item.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/layout/private/layouter.hpp>
#include <libngui/layout/private/one_element_layouter.hpp>
#include <libngui/layout/private/simple_layouter.hpp>
#include <libngui/layout/private/spacing.hpp>
#include <libngui/view.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <utility>

namespace ngui::layout::details {

class SplitLayout::ItemLayoutInfo {
 public:
  float weight = 1.0F;
  gfx::Rect layout_frame = {0, 0, 0, 0};
  gfx::Size min{};
  gfx::Size max{};
  bool is_visible = true;
  bool is_collapsible = true;
};

// NewGUI: the values of a splitter drag are 64 bits wide. Each size and
// each spacing may be as large as size_unlimited (2^30), and their sums left
// the 32 bits Haiku counted in (undefined).
class SplitLayout::ValueRange {
 public:
  std::int64_t sum_value;  // including spacing
  std::int64_t previous_min;
  std::int64_t previous_max;
  std::int64_t previous_size;
  std::int64_t next_min;
  std::int64_t next_max;
  std::int64_t next_size;
};

class SplitLayout::SplitterItem : public LayoutItem {
 public:
  explicit SplitterItem(SplitLayout* layout) : layout_(layout), frame_() {}

  gfx::Size min_size() override {
    // NewGUI: pixel counts
    if (layout_->orientation() == layout::Orientation::horizontal) {
      return {layout_->splitter_size(), 0};
    }
    return {0, layout_->splitter_size()};
  }

  gfx::Size max_size() override {
    if (layout_->orientation() == layout::Orientation::horizontal) {
      return {layout_->splitter_size(), size_unlimited};
    }
    return {size_unlimited, layout_->splitter_size()};
  }

  gfx::Size preferred_size() override { return min_size(); }

  layout::Alignment alignment() override {
    return {.horizontal = layout::HorizontalAlignment::center,
            .vertical = layout::VerticalAlignment::middle};
  }

  void set_explicit_min_size(gfx::Size /* size*/) override {
    // not allowed
  }

  void set_explicit_max_size(gfx::Size /* size*/) override {
    // not allowed
  }

  void set_explicit_preferred_size(gfx::Size /* size*/) override {
    // not allowed
  }

  void set_explicit_alignment(layout::Alignment /* alignment*/) override {
    // not allowed
  }

  [[nodiscard]] bool is_visible() const override { return true; }

  void set_visible(bool /* visible*/) override {
    // not allowed
  }

  gfx::Rect frame() override { return frame_; }

  void set_frame(gfx::Rect frame) override { frame_ = frame; }

 private:
  SplitLayout* layout_;
  gfx::Rect frame_;
};

SplitLayout::SplitLayout(layout::Orientation orientation, float spacing)
    : orientation_(orientation), spacing_(normalized_spacing(spacing, 0.0F)) {}

SplitLayout::~SplitLayout() = default;

void SplitLayout::set_insets(float left, float top, float right, float bottom) {
  // NewGUI: laid out anew only for new insets (ADR-140)
  if (left == left_inset_ && top == top_inset_ && right == right_inset_ &&
      bottom == bottom_inset_) {
    return;
  }
  left_inset_ = left;
  top_inset_ = top;
  right_inset_ = right;
  bottom_inset_ = bottom;

  invalidate_layout();
}

gfx::Insets SplitLayout::insets() const {
  return {.left = left_inset(),
          .top = top_inset(),
          .right = right_inset(),
          .bottom = bottom_inset()};
}

float SplitLayout::spacing() const {
  return LayoutUtils::compose_spacing(spacing_);
}

void SplitLayout::set_spacing(float spacing) {
  spacing = normalized_spacing(spacing, spacing_);
  if (spacing != spacing_) {
    spacing_ = spacing;

    invalidate_layout();
  }
}

layout::Orientation SplitLayout::orientation() const { return orientation_; }

void SplitLayout::set_orientation(layout::Orientation orientation) {
  if (orientation != orientation_) {
    orientation_ = orientation;

    invalidate_layout();
  }
}

float SplitLayout::splitter_size() const { return splitter_size_; }

void SplitLayout::set_splitter_size(float size) {
  // NewGUI: a size from 0 to size_unlimited; NaN keeps the old one
  // (ADR-138)
  size = std::isnan(size) ? splitter_size_
                          : std::clamp(size, 0.0F, size_unlimited);
  if (size != splitter_size_) {
    splitter_size_ = size;

    invalidate_layout();
  }
}

LayoutItem* SplitLayout::add_view(std::unique_ptr<View> child, float weight) {
  return add_view(count_items(), std::move(child), weight);
}

LayoutItem* SplitLayout::add_view(std::int32_t index,
                                  std::unique_ptr<View> child, float weight) {
  LayoutItem* item = add_view(index, std::move(child));
  if (item != nullptr) {
    set_item_weight(item, weight);
  }

  return item;
}

LayoutItem* SplitLayout::add_item(std::unique_ptr<LayoutItem> item,
                                  float weight) {
  return add_item(count_items(), std::move(item), weight);
}

LayoutItem* SplitLayout::add_item(std::int32_t index,
                                  std::unique_ptr<LayoutItem> item,
                                  float weight) {
  LayoutItem* added = add_item(index, std::move(item));
  if (added != nullptr) {
    set_item_weight(added, weight);
  }

  return added;
}

float SplitLayout::item_weight(std::int32_t index) const {
  if (index < 0 || index >= count_items()) {
    return 0;
  }

  return item_weight(item_at(index));
}

float SplitLayout::item_weight(const LayoutItem* item) const {
  if (const ItemLayoutInfo* info = item_layout_info(item)) {
    return info->weight;
  }
  return 0;
}

void SplitLayout::set_item_weight(std::int32_t index, float weight,
                                  bool invalidate) {
  if (index < 0 || index >= count_items()) {
    return;
  }

  LayoutItem* item = item_at(index);
  item_layout_info(item)->weight = weight;

  if (horizontal_layouter_) {
    const auto found = std::ranges::find(visible_items_, item);
    if (found != visible_items_.end()) {
      const auto visible_index =
          static_cast<std::int32_t>(found - visible_items_.begin());
      if (orientation_ == layout::Orientation::horizontal) {
        horizontal_layouter_->set_weight(visible_index, weight);
      } else {
        vertical_layouter_->set_weight(visible_index, weight);
      }
    }
  }

  if (invalidate) {
    invalidate_layout();
  }
}

// NewGUI: takes effect at once, as the index overload with invalidate does;
// Haiku's only stored the weight, which the layouters read when they were
// made anew.
void SplitLayout::set_item_weight(LayoutItem* item, float weight) {
  if (const ItemLayoutInfo* info = item_layout_info(item);
      info != nullptr && info->weight != weight) {
    set_item_weight(index_of_item(item), weight, true);
  }
}

bool SplitLayout::is_collapsible(std::int32_t index) const {
  // NewGUI: false for an invalid index (Haiku crashed)
  const ItemLayoutInfo* info = item_layout_info(item_at(index));
  return info != nullptr && info->is_collapsible;
}

void SplitLayout::set_collapsible(bool collapsible) {
  set_collapsible(0, count_items() - 1, collapsible);
}

void SplitLayout::set_collapsible(std::int32_t index, bool collapsible) {
  set_collapsible(index, index, collapsible);
}

void SplitLayout::set_collapsible(std::int32_t first, std::int32_t last,
                                  bool collapsible) {
  // the range clamped to the items first: last == INT32_MAX overflowed the
  // counter, and a huge range ran empty iterations (API consistency
  // analysis 2026-12-16T15-02-14, finding 66)
  first = std::max(first, 0);
  last = std::min(last, count_items() - 1);
  for (std::int32_t i = first; i <= last; i++) {
    if (ItemLayoutInfo* info = item_layout_info(item_at(i))) {
      info->is_collapsible = collapsible;
    }
  }
}

bool SplitLayout::is_item_collapsed(std::int32_t index) const {
  // NewGUI: what set_item_collapsed() or a drag made of the item, at once:
  // its visibility, which the next layout pass takes over. Haiku read the
  // state of the last pass, so the getter did not follow the setter until
  // the split view was laid out.
  const LayoutItem* item = item_at(index);
  return item != nullptr && !item->is_visible();
}

void SplitLayout::set_item_collapsed(std::int32_t index, bool collapsed) {
  if (LayoutItem* item = item_at(index)) {
    item->set_visible(!collapsed);

    invalidate_layout(true);
  }
}

gfx::Size SplitLayout::base_min_size() {
  validate_min_max();

  return add_insets(min_);
}

gfx::Size SplitLayout::base_max_size() {
  validate_min_max();

  return add_insets(max_);
}

gfx::Size SplitLayout::base_preferred_size() {
  validate_min_max();

  return add_insets(preferred_);
}

layout::Alignment SplitLayout::base_alignment() {
  return AbstractLayout::base_alignment();
}

bool SplitLayout::has_height_for_width() {
  validate_min_max();

  return !height_for_width_items_.empty();
}

void SplitLayout::get_height_for_width(float width, float* min, float* max,
                                       float* preferred) {
  if (!has_height_for_width()) {
    return;
  }

  const float inner_width = subtract_insets({width, 0}).w;
  internal_get_height_for_width(inner_width, false, min, max, preferred);
  add_insets(min, max, preferred);
}

void SplitLayout::layout_invalidated(bool /* children*/) {
  horizontal_layouter_.reset();
  vertical_layouter_.reset();
  horizontal_layout_info_.reset();
  vertical_layout_info_.reset();

  invalidate_cached_height_for_width();

  layout_valid_ = false;
}

void SplitLayout::do_layout() {
  // NewGUI: a frame hook (frame_moved(), frame_resized()) of an item may add
  // or remove items, also one for another so that their count stays, and a
  // layout in progress takes no invalidation. When the items changed, the
  // layout is computed anew and the items are placed again, in
  // max_layout_passes passes at most. A hook that destroys the owner takes
  // this layout along (ADR-150): nothing of it is touched then.
  const std::weak_ptr<const bool> alive = life_sign();
  for (std::int32_t pass = 0; pass < max_layout_passes; pass++) {
    if (pass > 0) {
      layout_invalidated(false);
    }
    const bool placed = place_items();
    if (alive.expired()) {
      return;
    }
    if (placed) {
      layout_valid_ = true;
      return;
    }
  }

  // The hooks changed the items in every pass: nothing that was computed
  // from the items of the last one is kept.
  layout_invalidated(false);
}

// NewGUI: do_layout()'s single pass (Haiku's DoLayout()); false if a frame
// hook added or removed items on the way, or destroyed this layout.
bool SplitLayout::place_items() {
  validate_min_max();

  // layout the elements
  const gfx::Rect area = layout_area();
  gfx::Size size = subtract_insets({area.width(), area.height()});
  horizontal_layouter_->layout(*horizontal_layout_info_, size.w);

  Layouter* vertical_layouter = nullptr;
  if (has_height_for_width()) {
    float min_height = 0.0F;
    float max_height = 0.0F;
    float preferred_height = 0.0F;
    internal_get_height_for_width(size.w, true, &min_height, &max_height,
                                  &preferred_height);
    size.h = std::max(size.h, min_height);
    vertical_layouter = height_for_width_vertical_layouter_.get();
  } else {
    vertical_layouter = vertical_layouter_.get();
  }

  vertical_layouter->layout(*vertical_layout_info_, size.h);

  // NewGUI: from the origin of the layout area
  float x_offset = area.x0 + left_inset();
  float y_offset = area.y0 + top_inset();
  float splitter_width = 0;   // pixel counts, no distances
  float splitter_height = 0;  //
  float x_spacing = 0;
  float y_spacing = 0;
  const float gap = spacing();
  if (orientation_ == layout::Orientation::horizontal) {
    splitter_width = splitter_size_;
    splitter_height = size.h;
    x_spacing = gap;
  } else {
    splitter_width = size.w;
    splitter_height = splitter_size_;
    y_spacing = gap;
  }

  // NewGUI: the placing stops when a frame hook added or removed items
  // (see do_layout())
  const std::weak_ptr<const bool> alive = life_sign();
  const std::uint32_t item_changes = item_changes_;
  const std::int32_t item_count = count_items();
  for (std::int32_t i = 0; i < item_count; i++) {
    if (item_changes_ != item_changes) {
      return false;
    }

    // layout the splitter
    if (i > 0) {
      SplitterItem* splitter_item = splitter_item_at(i - 1);

      layout_item(splitter_item,
                  {x_offset, y_offset, x_offset + splitter_width,
                   y_offset + splitter_height},
                  true);

      if (orientation_ == layout::Orientation::horizontal) {
        x_offset += splitter_width + x_spacing;
      } else {
        y_offset += splitter_height + y_spacing;
      }
    }

    // layout the item
    LayoutItem* item = item_at(i);
    const auto found = std::ranges::find(visible_items_, item);
    if (found == visible_items_.end()) {
      layout_item(item, gfx::Rect{}, false);
      continue;
    }
    const auto visible_index =
        static_cast<std::int32_t>(found - visible_items_.begin());

    // get the dimensions of the item
    const float width = horizontal_layout_info_->element_size(visible_index);
    const float height = vertical_layout_info_->element_size(visible_index);

    // place the component
    layout_item(item, {x_offset, y_offset, x_offset + width, y_offset + height},
                true);
    if (alive.expired()) {
      return false;
    }

    if (orientation_ == layout::Orientation::horizontal) {
      x_offset += width + x_spacing;
    } else {
      y_offset += height + y_spacing;
    }
  }

  return item_changes_ == item_changes;
}

gfx::Rect SplitLayout::splitter_item_frame(std::int32_t index) const {
  if (SplitterItem* item = splitter_item_at(index)) {
    return item->frame();
  }
  return {};
}

bool SplitLayout::is_above_splitter(gfx::Point point) const {
  return splitter_item_at(point) != nullptr;
}

bool SplitLayout::start_dragging_splitter(gfx::Point point) {
  stop_dragging_splitter();

  // Layout must be valid. Bail out, if it isn't.
  if (!layout_valid_) {
    return false;
  }

  // Things shouldn't be draggable, if we have a >= max layout.
  const gfx::Rect area = layout_area();
  const gfx::Size size = subtract_insets({area.width(), area.height()});
  if ((orientation_ == layout::Orientation::horizontal && size.w >= max_.w) ||
      (orientation_ == layout::Orientation::vertical && size.h >= max_.h)) {
    return false;
  }

  std::int32_t index = -1;
  if (splitter_item_at(point, &index) != nullptr) {
    dragging_start_point_ = owner()->convert_to_screen(point);
    dragging_start_value_ = splitter_value(index);
    dragging_current_value_ = dragging_start_value_;
    dragging_splitter_index_ = index;

    return true;
  }

  return false;
}

bool SplitLayout::drag_splitter(gfx::Point point) {
  if (dragging_splitter_index_ < 0) {
    return false;
  }

  point = owner()->convert_to_screen(point);

  // NewGUI: whole pixels within the layouters' range, 0 for NaN (Haiku
  // cast to int32, which is undefined outside it)
  std::int64_t value_diff = 0;
  if (orientation_ == layout::Orientation::horizontal) {
    value_diff = layouter_spacing(point.x - dragging_start_point_.x);
  } else {
    value_diff = layouter_spacing(point.y - dragging_start_point_.y);
  }

  return set_splitter_value(dragging_splitter_index_,
                            dragging_start_value_ + value_diff);
}

bool SplitLayout::stop_dragging_splitter() {
  if (dragging_splitter_index_ < 0) {
    return false;
  }

  // update the item weights
  update_splitter_weights();

  dragging_splitter_index_ = -1;

  return true;
}

std::int32_t SplitLayout::dragged_splitter() const {
  return dragging_splitter_index_;
}

bool SplitLayout::item_added(LayoutItem* item, std::int32_t /* at_index*/) {
  // NewGUI: the splitter being dragged may now be another one; the drag
  // ends (Haiku went on with the index)
  dragging_splitter_index_ = -1;
  item_changes_++;

  if (count_items() > 1) {
    auto splitter = std::make_unique<SplitterItem>(this);
    auto splitter_info = std::make_unique<ItemLayoutInfo>();
    splitter_info->weight = 0;
    item_infos_[splitter.get()] = std::move(splitter_info);
    splitter_items_.push_back(std::move(splitter));
  }

  item_infos_[item] = std::make_unique<ItemLayoutInfo>();

  return true;
}

void SplitLayout::item_removed(LayoutItem* item, std::int32_t /* from_index*/) {
  // NewGUI: the splitter being dragged or its neighbors may be gone; the
  // drag ends (Haiku went on with the index)
  dragging_splitter_index_ = -1;
  item_changes_++;

  if (!splitter_items_.empty()) {
    item_infos_.erase(splitter_items_.back().get());
    splitter_items_.pop_back();
  }

  item_infos_.erase(item);
}

void SplitLayout::invalidate_cached_height_for_width() {
  height_for_width_vertical_layouter_.reset();
  height_for_width_horizontal_layout_info_.reset();

  cached_height_for_width_width_ = -2;
  height_for_width_vertical_layouter_width_ = -2;
}

SplitLayout::SplitterItem* SplitLayout::splitter_item_at(
    gfx::Point point, std::int32_t* index) const {
  const auto splitter_count = static_cast<std::int32_t>(splitter_items_.size());
  for (std::int32_t i = 0; i < splitter_count; i++) {
    SplitterItem* split_item = splitter_item_at(i);
    const gfx::Rect frame = split_item->frame();
    if (frame.contains(point)) {
      if (index != nullptr) {
        *index = i;
      }
      return split_item;
    }
  }
  return nullptr;
}

SplitLayout::SplitterItem* SplitLayout::splitter_item_at(
    std::int32_t index) const {
  if (index < 0 || std::cmp_greater_equal(index, splitter_items_.size())) {
    return nullptr;
  }
  return splitter_items_[static_cast<std::size_t>(index)].get();
}

void SplitLayout::get_splitter_value_range(std::int32_t index,
                                           ValueRange& range) {
  const ItemLayoutInfo* previous_info = item_layout_info(item_at(index));
  const ItemLayoutInfo* next_info = item_layout_info(item_at(index + 1));

  // NewGUI: pixel counts (Haiku: distances + 1), within [0,
  // size_unlimited] as the layouters count them (Haiku cast to int32)
  const auto unlimited = static_cast<std::int32_t>(size_unlimited);
  if (orientation_ == layout::Orientation::horizontal) {
    range.previous_min = layouter_size(previous_info->min.w);
    range.previous_max = layouter_size(previous_info->max.w, unlimited);
    range.previous_size = layouter_size(previous_info->layout_frame.width());
    range.next_min = layouter_size(next_info->min.w);
    range.next_max = layouter_size(next_info->max.w, unlimited);
    range.next_size = layouter_size(next_info->layout_frame.width());
  } else {
    range.previous_min = layouter_size(previous_info->min.h);
    range.previous_max = layouter_size(previous_info->max.h, unlimited);
    range.previous_size = layouter_size(previous_info->layout_frame.height());
    range.next_min = layouter_size(next_info->min.h);
    range.next_max = layouter_size(next_info->max.h, unlimited);
    range.next_size = layouter_size(next_info->layout_frame.height());
  }

  const std::int64_t gap = layouter_spacing(spacing());
  range.sum_value = range.previous_size + range.next_size;
  if (previous_info->is_visible) {
    range.sum_value += gap;
  }
  if (next_info->is_visible) {
    range.sum_value += gap;
  }
}

std::int64_t SplitLayout::splitter_value(std::int32_t index) const {
  const ItemLayoutInfo* info = item_layout_info(item_at(index));
  if ((info != nullptr) && info->is_visible) {
    // NewGUI: within the layouters' range (Haiku cast to int32)
    const std::int64_t gap = layouter_spacing(spacing());
    if (orientation_ == layout::Orientation::horizontal) {
      return layouter_size(info->layout_frame.width()) + gap;
    }
    return layouter_size(info->layout_frame.height()) + gap;
  }
  return 0;
}

void SplitLayout::layout_item(LayoutItem* item, gfx::Rect frame, bool visible) {
  // update the layout frame
  ItemLayoutInfo* info = item_layout_info(item);
  info->is_visible = visible;
  if (visible) {
    info->layout_frame = frame;
  } else {
    info->layout_frame = {0, 0, 0, 0};
  }

  // update min/max
  info->min = item->min_size();
  info->max = item->max_size();

  if (item->has_height_for_width()) {
    const gfx::Rect area = layout_area();
    const gfx::Size size = subtract_insets({area.width(), area.height()});
    float min_height = 0.0F;
    float max_height = 0.0F;
    item->get_height_for_width(size.w, &min_height, &max_height, nullptr);
    info->min.h = std::max(info->min.h, min_height);
    info->max.h = std::min(info->max.h, max_height);
  }

  // layout the item
  if (visible) {
    item->align_in_frame(frame);
  }
}

// NewGUI: false if a hook of the item's view added or removed items of the
// layout meanwhile, or destroyed the layout: showing, hiding and placing a
// view run its hooks. \a item and \a info may be gone then and are not used
// any more.
bool SplitLayout::layout_item(LayoutItem* item, ItemLayoutInfo* info) {
  const std::weak_ptr<const bool> alive = life_sign();
  const std::uint32_t item_changes = item_changes_;

  // update the visibility of the item
  const bool is_visible = item->is_visible();
  const bool visibility_changed = (info->is_visible != is_visible);
  if (visibility_changed) {
    item->set_visible(info->is_visible);
    if (alive.expired() || item_changes_ != item_changes) {
      return false;
    }
  }

  // nothing more to do, if the item is not visible
  if (!info->is_visible) {
    return true;
  }

  item->align_in_frame(info->layout_frame);
  if (alive.expired() || item_changes_ != item_changes) {
    return false;
  }

  // if the item became visible, we need to update its internal layout
  if (visibility_changed && (orientation_ != layout::Orientation::horizontal ||
                             !has_height_for_width())) {
    item->relayout(true);
  }
  return !alive.expired() && item_changes_ == item_changes;
}

namespace {

// The sizes of the two items next to a splitter and whether they collapse.
struct SplitterSizes {
  std::int64_t previous_size;
  std::int64_t next_size;
  bool previous_collapsed;
  bool next_collapsed;
};

// The limits of a splitter drag: the value range, the spacing and whether the
// two items may collapse.
struct SplitterLimits {
  std::int64_t sum_value;
  std::int64_t previous_min;
  std::int64_t previous_max;
  std::int64_t next_min;
  std::int64_t next_max;
  std::int64_t gap;
  bool previous_collapsible;
  bool next_collapsible;
};

// Keeps at most one of the items collapsed, and only if the other one can
// take all the space.
void resolve_collapsed_items(const SplitterLimits& range,
                             SplitterSizes& sizes) {
  const std::int64_t gap = range.gap;
  std::int64_t& previous_size = sizes.previous_size;
  std::int64_t& next_size = sizes.next_size;
  bool& previous_collapsed = sizes.previous_collapsed;
  bool& next_collapsed = sizes.next_collapsed;

  if (previous_collapsed && next_collapsed) {
    // we cannot collapse both items; we have to decide for one
    if (previous_size < next_size) {
      // collapse previous
      next_collapsed = false;
      next_size = range.sum_value - gap;
    } else {
      // collapse next
      previous_collapsed = false;
      previous_size = range.sum_value - gap;
    }
  }

  if (previous_collapsed || next_collapsed) {
    // one collapsed item -- check whether that violates the constraints
    // of the other one
    const std::int64_t available_space = range.sum_value - gap;
    if (previous_collapsed) {
      if (available_space < range.next_min ||
          available_space > range.next_max) {
        // we cannot collapse the previous item
        previous_collapsed = false;
      }
    } else {
      if (available_space < range.previous_min ||
          available_space > range.previous_max) {
        // we cannot collapse the next item
        next_collapsed = false;
      }
    }
  }
}

// Collapses one item when there is not enough space for both; gives both
// their minimum size when neither is collapsible.
void collapse_for_lack_of_space(const SplitterLimits& range,
                                SplitterSizes& sizes) {
  const std::int64_t gap = range.gap;
  std::int64_t& previous_size = sizes.previous_size;
  std::int64_t& next_size = sizes.next_size;
  bool& previous_collapsed = sizes.previous_collapsed;
  bool& next_collapsed = sizes.next_collapsed;

  const std::int64_t available_space = range.sum_value - gap;
  // The first and third branches repeat each other as in Haiku.
  if (previous_size < next_size && available_space >= range.next_min &&
      available_space <= range.next_max &&
      range.previous_collapsible) {  // NOLINT(bugprone-branch-clone)
    previous_collapsed = true;
  } else if (available_space >= range.previous_min &&
             available_space <= range.previous_max && range.next_collapsible) {
    next_collapsed = true;
  } else if (available_space >= range.next_min &&
             available_space <= range.next_max && range.previous_collapsible) {
    previous_collapsed = true;
  } else {
    if (previous_size < next_size && range.previous_collapsible) {
      previous_collapsed = true;
    } else if (range.next_collapsible) {
      next_collapsed = true;
    } else {
      // Neither item is collapsible although there's not enough
      // space: Give them both their minimum size.
      previous_size = range.previous_min;
      next_size = range.next_min;
    }
  }
}

// Moves the splitter so that both items satisfy their min constraints and,
// if possible, their max constraints.
void fit_sizes_to_min_max(const SplitterLimits& range, SplitterSizes& sizes) {
  const std::int64_t gap = range.gap;
  std::int64_t& previous_size = sizes.previous_size;
  std::int64_t& next_size = sizes.next_size;

  // make sure the min constraints are satisfied
  if (previous_size < range.previous_min) {
    previous_size = range.previous_min;
    next_size = range.sum_value - previous_size - (2 * gap);
  } else if (next_size < range.next_min) {
    next_size = range.next_min;
    previous_size = range.sum_value - next_size - (2 * gap);
  }

  // if we can, also satisfy the max constraints
  if (range.previous_max + range.next_max + (2 * gap) >= range.sum_value) {
    if (previous_size > range.previous_max) {
      previous_size = range.previous_max;
      next_size = range.sum_value - previous_size - (2 * gap);
    } else if (next_size > range.next_max) {
      next_size = range.next_max;
      previous_size = range.sum_value - next_size - (2 * gap);
    }
  }
}

}  // namespace

bool SplitLayout::set_splitter_value(std::int32_t index, std::int64_t value) {
  // if both items are collapsed, nothing can be dragged
  LayoutItem* previous_item = item_at(index);
  LayoutItem* next_item = item_at(index + 1);
  SplitterItem* splitter_item = splitter_item_at(index);
  ItemLayoutInfo* previous_info = item_layout_info(previous_item);
  ItemLayoutInfo* next_info = item_layout_info(next_item);
  ItemLayoutInfo* splitter_info = item_layout_info(splitter_item);
  const bool previous_visible = previous_info->is_visible;
  const bool next_visible = next_info->is_visible;
  if (!previous_visible && !next_visible) {
    return false;
  }

  // NewGUI: within the layouters' range, in 64 bits (see ValueRange)
  const std::int64_t gap = layouter_spacing(spacing());

  ValueRange range{};
  get_splitter_value_range(index, range);

  value = std::max(std::min(value, range.sum_value), -gap);

  const SplitterLimits limits{
      .sum_value = range.sum_value,
      .previous_min = range.previous_min,
      .previous_max = range.previous_max,
      .next_min = range.next_min,
      .next_max = range.next_max,
      .gap = gap,
      .previous_collapsible = previous_info->is_collapsible,
      .next_collapsible = next_info->is_collapsible};
  SplitterSizes sizes{.previous_size = value - gap,
                      .next_size = range.sum_value - value - gap,
                      .previous_collapsed = false,
                      .next_collapsed = false};
  std::int64_t& previous_size = sizes.previous_size;
  std::int64_t& next_size = sizes.next_size;
  bool& previous_collapsed = sizes.previous_collapsed;
  bool& next_collapsed = sizes.next_collapsed;

  // Note: While this collapsed-check is mathematically correct (i.e. we
  // collapse an item, if it would become smaller than half its minimum
  // size), we might want to change it, since for the user it looks like
  // collapsing happens earlier. The reason being that the only visual mark
  // the user has is the mouse cursor which indeed hasn't crossed the middle
  // of the item yet.
  previous_collapsed = (previous_size <= range.previous_min / 2) &&
                       previous_info->is_collapsible;
  next_collapsed =
      (next_size <= range.next_min / 2) && next_info->is_collapsible;
  resolve_collapsed_items(limits, sizes);

  if (!(previous_collapsed || next_collapsed)) {
    // no collapsed item -- check whether there is a close solution
    previous_size = value - gap;
    next_size = range.sum_value - value - gap;

    if (range.previous_min + range.next_min + (2 * gap) > range.sum_value) {
      // we don't have enough space to uncollapse both items
      collapse_for_lack_of_space(limits, sizes);
    } else {
      // there is enough space for both items
      fit_sizes_to_min_max(limits, sizes);
    }
  }

  // compute the size for one collapsed item; for none collapsed item we
  // already have correct values
  if (previous_collapsed || next_collapsed) {
    const std::int64_t available_space = range.sum_value - gap;
    if (previous_collapsed) {
      previous_size = 0;
      next_size = available_space;
    } else {
      previous_size = available_space;
      next_size = 0;
    }
  }

  const std::int64_t new_value = previous_size + (previous_collapsed ? 0 : gap);
  if (new_value == dragging_current_value_) {
    // nothing changed
    return false;
  }

  // something changed: we need to recompute the layout
  const std::int64_t base_offset = -dragging_current_value_;
  // offset to the current splitter position
  const std::int64_t splitter_offset = base_offset + new_value;
  const std::int64_t next_offset =
      splitter_offset + layouter_size(splitter_size_) + gap;

  // NewGUI: half-open frames
  const gfx::Rect splitter_frame(splitter_info->layout_frame);
  if (orientation_ == layout::Orientation::horizontal) {
    // horizontal layout
    // previous item
    float left = splitter_frame.x0 + static_cast<float>(base_offset);
    previous_info->layout_frame = {left, splitter_frame.y0,
                                   left + static_cast<float>(previous_size),
                                   splitter_frame.y1};

    // next item
    left = splitter_frame.x0 + static_cast<float>(next_offset);
    next_info->layout_frame = {left, splitter_frame.y0,
                               left + static_cast<float>(next_size),
                               splitter_frame.y1};

    // splitter
    splitter_info->layout_frame.x0 += static_cast<float>(splitter_offset);
    splitter_info->layout_frame.x1 += static_cast<float>(splitter_offset);
  } else {
    // vertical layout
    // previous item
    float top = splitter_frame.y0 + static_cast<float>(base_offset);
    previous_info->layout_frame = {splitter_frame.x0, top, splitter_frame.x1,
                                   top + static_cast<float>(previous_size)};

    // next item
    top = splitter_frame.y0 + static_cast<float>(next_offset);
    next_info->layout_frame = {splitter_frame.x0, top, splitter_frame.x1,
                               top + static_cast<float>(next_size)};

    // splitter
    splitter_info->layout_frame.y0 += static_cast<float>(splitter_offset);
    splitter_info->layout_frame.y1 += static_cast<float>(splitter_offset);
  }

  previous_info->is_visible = !previous_collapsed;
  next_info->is_visible = !next_collapsed;

  const bool height_for_width =
      (orientation_ == layout::Orientation::horizontal &&
       has_height_for_width());

  // If the item visibility is to be changed, we need to update the splitter
  // values now, since the visibility change will cause an invalidation.
  if (previous_visible != previous_info->is_visible ||
      next_visible != next_info->is_visible || height_for_width) {
    update_splitter_weights();
  }

  // do the layout
  // NewGUI: a hook of an item's view may add or remove items meanwhile (a
  // pane that closes below a width). That ends the drag, and the items and
  // infos fetched above may be gone, so nothing more is done with them, nor
  // with this layout, which goes when a hook destroys the split view.
  // true either way: the split view looks different.
  if (place_dragged_items(previous_item, splitter_item, next_item,
                          height_for_width)) {
    dragging_current_value_ = new_value;
  }

  return true;
}

// NewGUI: the end of set_splitter_value(): gives the two items next to the
// dragged splitter and the splitter the frames of their infos. Invalidating
// and placing an item run hooks of its view; false as soon as one of them
// added or removed items of the layout or destroyed it, after which none of
// the three is used any more.
bool SplitLayout::place_dragged_items(LayoutItem* previous_item,
                                      LayoutItem* splitter_item,
                                      LayoutItem* next_item,
                                      bool height_for_width) {
  const std::weak_ptr<const bool> alive = life_sign();
  const std::uint32_t item_changes = item_changes_;

  // If we have height for width items, we need to invalidate the previous
  // and the next item. Actually we would only need to invalidate height for
  // width items, but since non height for width items might be aligned with
  // height for width items, we need to trigger a layout that creates a
  // context that spans all aligned items.
  // We invalidate already here, so that changing the items' size won't cause
  // an immediate relayout.
  if (height_for_width) {
    previous_item->invalidate_layout();
    if (alive.expired() || item_changes_ != item_changes) {
      return false;
    }
    next_item->invalidate_layout();
    if (alive.expired() || item_changes_ != item_changes) {
      return false;
    }
  }

  // Each info is looked up when its turn comes: the item before it left
  // the items as they were.
  return layout_item(previous_item, item_layout_info(previous_item)) &&
         layout_item(splitter_item, item_layout_info(splitter_item)) &&
         layout_item(next_item, item_layout_info(next_item));
}

SplitLayout::ItemLayoutInfo* SplitLayout::item_layout_info(
    const LayoutItem* item) const {
  const auto found = item_infos_.find(item);
  return found != item_infos_.end() ? found->second.get() : nullptr;
}

void SplitLayout::update_splitter_weights() {
  const std::int32_t count = count_items();
  for (std::int32_t i = 0; i < count; i++) {
    float weight = 0.0F;
    if (orientation_ == layout::Orientation::horizontal) {
      weight = item_layout_info(item_at(i))->layout_frame.width();
    } else {
      weight = item_layout_info(item_at(i))->layout_frame.height();
    }

    set_item_weight(i, weight, false);
  }

  // Just updating the splitter weights is fine in principle. The next
  // layout pass (do_layout()) will use the correct values. But, if our
  // orientation is vertical, the cached height for width info needs to be
  // flushed, or the obsolete cached values will be used.
  if (orientation_ == layout::Orientation::vertical) {
    invalidate_cached_height_for_width();
  }
}

void SplitLayout::validate_min_max() {
  if (horizontal_layouter_ != nullptr) {
    return;
  }

  layout_valid_ = false;

  visible_items_.clear();
  height_for_width_items_.clear();
  invalidate_cached_height_for_width();

  // filter the visible items
  std::int32_t item_count = count_items();
  for (std::int32_t i = 0; i < item_count; i++) {
    LayoutItem* item = item_at(i);
    if (item->is_visible()) {
      visible_items_.push_back(item);
    }

    // Add "height for width" items even, if they aren't visible. Otherwise
    // we may get our parent into trouble, since we could change from
    // "height for width" to "not height for width".
    if (item->has_height_for_width()) {
      height_for_width_items_.push_back(item);
    }
  }
  item_count = static_cast<std::int32_t>(visible_items_.size());

  // create the layouters
  std::unique_ptr<Layouter> item_layouter =
      std::make_unique<SimpleLayouter>(item_count, 0.0F);

  if (orientation_ == layout::Orientation::horizontal) {
    horizontal_layouter_ = std::move(item_layouter);
    vertical_layouter_ = std::make_unique<OneElementLayouter>();
  } else {
    horizontal_layouter_ = std::make_unique<OneElementLayouter>();
    vertical_layouter_ = std::move(item_layouter);
  }

  // tell the layouters about our constraints
  if (item_count > 0) {
    for (std::int32_t i = 0; i < item_count; i++) {
      LayoutItem* item = visible_items_[static_cast<std::size_t>(i)];
      const gfx::Size min = item->min_size();
      const gfx::Size max = item->max_size();
      const gfx::Size preferred = item->preferred_size();

      horizontal_layouter_->add_constraints(i, 1, min.w, max.w, preferred.w);
      vertical_layouter_->add_constraints(i, 1, min.h, max.h, preferred.h);

      const float weight = item_weight(item);
      horizontal_layouter_->set_weight(i, weight);
      vertical_layouter_->set_weight(i, weight);
    }
  }

  min_.w = horizontal_layouter_->min_size();
  min_.h = vertical_layouter_->min_size();
  max_.w = horizontal_layouter_->max_size();
  max_.h = vertical_layouter_->max_size();
  preferred_.w = horizontal_layouter_->preferred_size();
  preferred_.h = vertical_layouter_->preferred_size();

  horizontal_layout_info_ = horizontal_layouter_->create_layout_info();
  if (height_for_width_items_.empty()) {
    vertical_layout_info_ = vertical_layouter_->create_layout_info();
  }

  reset_layout_invalidation();
}

void SplitLayout::internal_get_height_for_width(float width, bool real_layout,
                                                float* min_height,
                                                float* max_height,
                                                float* preferred_height) {
  if ((real_layout && height_for_width_vertical_layouter_width_ != width) ||
      (!real_layout && cached_height_for_width_width_ != width)) {
    // The general strategy is to clone the vertical layouter, which only
    // knows the general min/max constraints, do a horizontal layout for the
    // given width, and add the children's height for width constraints to
    // the cloned vertical layouter. If this method is invoked internally,
    // we keep the cloned vertical layouter, for it will be used for doing
    // the layout. Otherwise we just drop it after we've got the height for
    // width info.

    // clone the vertical layouter and get the horizontal layout info to be used
    LayoutInfo* horizontal_layout_info = nullptr;
    std::unique_ptr<Layouter> cloned = vertical_layouter_->clone_layouter();
    Layouter* vertical_layouter = cloned.get();
    if (real_layout) {
      horizontal_layout_info = horizontal_layout_info_.get();
      height_for_width_vertical_layouter_ = std::move(cloned);
      vertical_layout_info_ = vertical_layouter->create_layout_info();
      height_for_width_vertical_layouter_width_ = width;
    } else {
      if (height_for_width_horizontal_layout_info_ == nullptr) {
        height_for_width_horizontal_layout_info_ =
            horizontal_layouter_->create_layout_info();
      }
      horizontal_layout_info = height_for_width_horizontal_layout_info_.get();
    }

    // do the horizontal layout (already done when doing this for the real
    // layout)
    if (!real_layout) {
      horizontal_layouter_->layout(*horizontal_layout_info, width);
    }

    // add the children's height for width constraints
    for (LayoutItem* item : height_for_width_items_) {
      const auto found = std::ranges::find(visible_items_, item);
      if (found != visible_items_.end()) {
        const auto index =
            static_cast<std::int32_t>(found - visible_items_.begin());
        float item_min_height = 0.0F;
        float item_max_height = 0.0F;
        float item_preferred_height = 0.0F;
        item->get_height_for_width(horizontal_layout_info->element_size(index),
                                   &item_min_height, &item_max_height,
                                   &item_preferred_height);
        vertical_layouter->add_constraints(
            index, 1, item_min_height, item_max_height, item_preferred_height);
      }
    }

    // get the height for width info
    cached_height_for_width_width_ = width;
    cached_min_height_for_width_ = vertical_layouter->min_size();
    cached_max_height_for_width_ = vertical_layouter->max_size();
    cached_preferred_height_for_width_ = vertical_layouter->preferred_size();
  }

  if (min_height != nullptr) {
    *min_height = cached_min_height_for_width_;
  }
  if (max_height != nullptr) {
    *max_height = cached_max_height_for_width_;
  }
  if (preferred_height != nullptr) {
    *preferred_height = cached_preferred_height_for_width_;
  }
}

float SplitLayout::splitter_space() const {
  const auto splitters = static_cast<float>(splitter_items_.size());
  float space = 0;
  if (splitters > 0) {
    space = ((static_cast<float>(visible_items_.size()) + splitters - 1) *
             spacing()) +
            (splitters * splitter_size_);
  }

  return space;
}

float SplitLayout::left_inset() const {
  return LayoutUtils::compose_spacing(left_inset_);
}

float SplitLayout::top_inset() const {
  return LayoutUtils::compose_spacing(top_inset_);
}

float SplitLayout::right_inset() const {
  return LayoutUtils::compose_spacing(right_inset_);
}

float SplitLayout::bottom_inset() const {
  return LayoutUtils::compose_spacing(bottom_inset_);
}

gfx::Size SplitLayout::add_insets(gfx::Size size) {
  // NewGUI: pixel counts
  size.w = LayoutUtils::add_distances(size.w, left_inset() + right_inset());
  size.h = LayoutUtils::add_distances(size.h, top_inset() + bottom_inset());

  const float spacing = splitter_space();
  if (orientation_ == layout::Orientation::horizontal) {
    size.w = LayoutUtils::add_distances(size.w, spacing);
  } else {
    size.h = LayoutUtils::add_distances(size.h, spacing);
  }

  return size;
}

void SplitLayout::add_insets(float* min_height, float* max_height,
                             float* preferred_height) {
  float insets = top_inset() + bottom_inset();
  if (orientation_ == layout::Orientation::vertical) {
    insets += splitter_space();
  }
  if (min_height != nullptr) {
    *min_height = LayoutUtils::add_distances(*min_height, insets);
  }
  if (max_height != nullptr) {
    *max_height = LayoutUtils::add_distances(*max_height, insets);
  }
  if (preferred_height != nullptr) {
    *preferred_height = LayoutUtils::add_distances(*preferred_height, insets);
  }
}

gfx::Size SplitLayout::subtract_insets(gfx::Size size) {
  size.w =
      LayoutUtils::subtract_distances(size.w, left_inset() + right_inset());
  size.h =
      LayoutUtils::subtract_distances(size.h, top_inset() + bottom_inset());

  const float spacing = splitter_space();
  if (orientation_ == layout::Orientation::horizontal) {
    size.w = LayoutUtils::subtract_distances(size.w, spacing);
  } else {
    size.h = LayoutUtils::subtract_distances(size.h, spacing);
  }

  return size;
}

}  // namespace ngui::layout::details
