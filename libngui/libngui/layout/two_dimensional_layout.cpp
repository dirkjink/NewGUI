/*
 * Copyright 2006-2010, Ingo Weinhold <ingo_weinhold@gmx.de>.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/TwoDimensionalLayout.cpp (commit
 * b1d497bb69), without archiving and debug output. NewGUI:
 * - Sizes are pixel counts: the "- 1" with the insets is gone.
 * - Insets and spacings are kept as given and resolved by
 *   LayoutUtils::compose_spacing() when they are used.
 * - The compound layouters are shared with std::shared_ptr (Haiku:
 *   BReferenceable); layouters and layout infos are owned by unique_ptr;
 *   the local and vertical compound layouters leave the layout contexts
 *   they listen to when they are destroyed.
 * - A column or row constraint with only one of minimum and maximum set
 *   has no limit on the other side; Haiku passed the unset maximum (-2) on,
 *   which made it the minimum.
 * - do_layout() lays out anew when a frame hook of an item added or
 *   removed items, or invalidated a layout this one is aligned with.
 */

#include <libngui/layout/two_dimensional_layout.hpp>

#include <libngui/gfx/insets.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/abstract_layout.hpp>
#include <libngui/layout/layout_context.hpp>
#include <libngui/layout/layout_item.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/layout/private/collapsing_layouter.hpp>
#include <libngui/layout/private/layouter.hpp>

#include <algorithm>
#include <cstdint>
#include <memory>
#include <ranges>
#include <vector>

namespace ngui::layout {

using details::CollapsingLayouter;
using details::Layouter;
using details::LayoutInfo;

// Some words of explanation:
//
// This class is the base class for BLayouts that organize their items
// on a grid, with each item covering one or more grid cells (always a
// rectangular area). The derived classes only need to implement the
// hooks reporting the constraints for the items and additional constraints
// for the rows and columns. This class does all the layouting.
//
// The basic idea of the layout process is simple. The horizontal and the
// vertical dimensions are laid out independently and the items are set to the
// resulting locations and sizes. The "height for width" feature makes the
// height depend on the width, which makes things a bit more complicated.
// The horizontal dimension must be laid out first and and the results are
// fed into the vertical layout process.
//
// The align_layout_with() feature, which allows to align layouts for different
// views with each other, causes the need for the three inner *Layouter classes.
// For each set of layouts aligned with each other with respect to one
// dimension that dimension must be laid out together. The class responsible
// is CompoundLayouter; one instance exists per such set. The derived class
// VerticalCompoundLayouter is a specialization for the vertical dimension
// which additionally takes care of the "height for width" feature. Per layout
// a single LocalLayouter exists, which comprises the required glue layout
// code and serves as a proxy for the layout, providing service methods
// needed by the CompoundLayouter.

class TwoDimensionalLayout::CompoundLayouter
    : public std::enable_shared_from_this<CompoundLayouter> {
 public:
  explicit CompoundLayouter(layout::Orientation orientation);
  virtual ~CompoundLayouter();
  CompoundLayouter(const CompoundLayouter&) = delete;
  CompoundLayouter& operator=(const CompoundLayouter&) = delete;
  CompoundLayouter(CompoundLayouter&&) = delete;
  CompoundLayouter& operator=(CompoundLayouter&&) = delete;

  layout::Orientation orientation();

  virtual details::Layouter* get_layouter(bool min_max);

  details::LayoutInfo* get_layout_info();

  void add_local_layouter(LocalLayouter* local_layouter);
  void remove_local_layouter(LocalLayouter* local_layouter);

  void absorb_compound_layouter(std::shared_ptr<CompoundLayouter> other);

  virtual void invalidate_layout();
  bool is_min_max_valid();
  void validate_min_max();
  void layout(float size, LocalLayouter* local_layouter,
              LayoutContext* context);

 protected:
  virtual void do_layout(float size, LocalLayouter* local_layouter,
                         LayoutContext* context);

  std::unique_ptr<details::Layouter> layouter_;
  std::unique_ptr<details::LayoutInfo> layout_info_;
  layout::Orientation orientation_;
  std::vector<LocalLayouter*> local_layouters_;
  LayoutContext* layout_context_{nullptr};
  float last_layout_size_{-1};

  void prepare_items();

  std::int32_t count_elements();

  void add_constraints(details::Layouter* layouter);

  float spacing();
};

class TwoDimensionalLayout::VerticalCompoundLayouter
    : public CompoundLayouter,
      private LayoutContextListener {
 public:
  VerticalCompoundLayouter();
  ~VerticalCompoundLayouter() override;
  VerticalCompoundLayouter(const VerticalCompoundLayouter&) = delete;
  VerticalCompoundLayouter& operator=(const VerticalCompoundLayouter&) = delete;
  VerticalCompoundLayouter(VerticalCompoundLayouter&&) = delete;
  VerticalCompoundLayouter& operator=(VerticalCompoundLayouter&&) = delete;

  details::Layouter* get_layouter(bool min_max) override;

  void invalidate_layout() override;

  void invalidate_height_for_width();

  void internal_get_height_for_width(LocalLayouter* local_layouter,
                                     LayoutContext* context, bool real_layout,
                                     float* min_height, float* max_height,
                                     float* preferred_height);

 protected:
  void do_layout(float size, LocalLayouter* local_layouter,
                 LayoutContext* context) override;

 private:
  std::unique_ptr<details::Layouter> height_for_width_layouter_;
  float cached_min_height_for_width_{0};
  float cached_max_height_for_width_{0};
  float cached_preferred_height_for_width_{0};
  LayoutContext* height_for_width_layout_context_{nullptr};

  bool has_height_for_width();

  bool set_height_for_width_layout_context(LayoutContext* context);

  // LayoutContextListener
  void layout_context_left(LayoutContext* context) override;
};

class TwoDimensionalLayout::LocalLayouter : private LayoutContextListener {
 public:
  explicit LocalLayouter(TwoDimensionalLayout* layout);
  ~LocalLayouter() override;
  LocalLayouter(const LocalLayouter&) = delete;
  LocalLayouter& operator=(const LocalLayouter&) = delete;
  LocalLayouter(LocalLayouter&&) = delete;
  LocalLayouter& operator=(LocalLayouter&&) = delete;

  // interface for the TwoDimensionalLayout class

  gfx::Size min_size();
  gfx::Size max_size();
  gfx::Size preferred_size();

  void invalidate_layout();
  void layout(gfx::Size size);
  // Changes whenever the layout of the columns or of the rows is dropped,
  // by this layout or by one aligned with it: what layout() computed for
  // item_frame() is there only until then.
  [[nodiscard]] std::uint32_t invalidations() const;

  gfx::Rect item_frame(Dimensions item_dimensions);

  void validate_min_max();

  void do_horizontal_layout(float width);

  void internal_get_height_for_width(float width, float* min_height,
                                     float* max_height,
                                     float* preferred_height);

  void align_with(LocalLayouter* other, layout::Orientation orientation);

  // interface for the compound layout context

  void prepare_items(CompoundLayouter* compound_layouter);
  std::int32_t count_elements(CompoundLayouter* compound_layouter);

  void add_constraints(CompoundLayouter* compound_layouter,
                       details::Layouter* layouter);

  float spacing(CompoundLayouter* compound_layouter);

  bool has_height_for_width();

  bool add_height_for_width_constraints(
      VerticalCompoundLayouter* compound_layouter, details::Layouter* layouter,
      LayoutContext* context);
  void set_height_for_width_constraints_added(bool added);

  void set_compound_layouter(
      std::shared_ptr<CompoundLayouter> compound_layouter,
      layout::Orientation orientation);

  void internal_invalidate_layout(CompoundLayouter* compound_layouter);

  // implementation private
 private:
  TwoDimensionalLayout* layout_;
  std::shared_ptr<CompoundLayouter> h_layouter_;
  std::shared_ptr<VerticalCompoundLayouter> v_layouter_;
  std::vector<LayoutItem*> height_for_width_items_;

  // active layout context when doing last horizontal layout
  LayoutContext* horizontal_layout_context_{nullptr};
  float horizontal_layout_width_{0};
  bool height_for_width_constraints_added_{false};
  std::uint32_t invalidations_{0};

  void add_item_constraints(layout::Orientation orientation,
                            details::Layouter* layouter, int item_count);

  void set_horizontal_layout_context(LayoutContext* context, float width);

  // LayoutContextListener
  void layout_context_left(LayoutContext* context) override;
};

TwoDimensionalLayout::TwoDimensionalLayout()
    : local_layouter_(std::make_unique<LocalLayouter>(this)) {}

TwoDimensionalLayout::~TwoDimensionalLayout() = default;

void TwoDimensionalLayout::set_insets(float left, float top, float right,
                                      float bottom) {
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

void TwoDimensionalLayout::set_insets(float horizontal, float vertical) {
  set_insets(horizontal, vertical, horizontal, vertical);
}

void TwoDimensionalLayout::set_insets(float insets) {
  set_insets(insets, insets, insets, insets);
}

gfx::Insets TwoDimensionalLayout::insets() const {
  return {.left = LayoutUtils::compose_spacing(left_inset_),
          .top = LayoutUtils::compose_spacing(top_inset_),
          .right = LayoutUtils::compose_spacing(right_inset_),
          .bottom = LayoutUtils::compose_spacing(bottom_inset_)};
}

void TwoDimensionalLayout::align_layout_with(TwoDimensionalLayout* other,
                                             layout::Orientation orientation) {
  if ((other == nullptr) || other == this) {
    return;
  }

  local_layouter_->align_with(other->local_layouter_.get(), orientation);

  invalidate_layout();
}

gfx::Size TwoDimensionalLayout::base_min_size() {
  validate_min_max();
  return add_insets(local_layouter_->min_size());
}

gfx::Size TwoDimensionalLayout::base_max_size() {
  validate_min_max();
  return add_insets(local_layouter_->max_size());
}

gfx::Size TwoDimensionalLayout::base_preferred_size() {
  validate_min_max();
  return add_insets(local_layouter_->preferred_size());
}

layout::Alignment TwoDimensionalLayout::base_alignment() {
  return AbstractLayout::base_alignment();
}

bool TwoDimensionalLayout::has_height_for_width() {
  validate_min_max();
  return local_layouter_->has_height_for_width();
}

void TwoDimensionalLayout::get_height_for_width(float width, float* min,
                                                float* max, float* preferred) {
  if (!has_height_for_width()) {
    return;
  }

  const float outer_spacing = LayoutUtils::compose_spacing(left_inset_) +
                              LayoutUtils::compose_spacing(right_inset_);
  local_layouter_->internal_get_height_for_width(
      LayoutUtils::subtract_distances(width, outer_spacing), min, max,
      preferred);
  add_insets(min, max, preferred);
}

void TwoDimensionalLayout::set_frame(gfx::Rect frame) {
  AbstractLayout::set_frame(frame);
}

void TwoDimensionalLayout::layout_invalidated(bool /* children*/) {
  local_layouter_->invalidate_layout();
}

void TwoDimensionalLayout::do_layout() {
  // NewGUI: a frame hook (frame_moved(), frame_resized()) of an item may add
  // or remove items, also one for another so that their count stays, and it
  // may invalidate a layout this one is aligned with, which drops the
  // layout of the columns or rows they share. A layout in progress takes no
  // invalidation, so both are looked for after every item: the placing
  // stops, the layout is computed anew and the items are placed again, in
  // max_layout_passes passes at most. A hook that destroys the owner takes
  // this layout along (ADR-150): nothing of it is touched then.
  const std::weak_ptr<const bool> alive = life_sign();
  for (std::int32_t pass = 0; pass < details::max_layout_passes; pass++) {
    if (pass > 0) {
      layout_invalidated(false);
    }

    validate_min_max();

    // layout the horizontal/vertical elements
    const gfx::Rect area = layout_area();
    const gfx::Size size = subtract_insets({area.width(), area.height()});

    local_layouter_->layout(size);

    // layout the items
    const float left = LayoutUtils::compose_spacing(left_inset_);
    const float top = LayoutUtils::compose_spacing(top_inset_);
    const std::uint32_t item_changes = item_changes_;
    const std::uint32_t invalidations = local_layouter_->invalidations();
    const auto is_current = [this, item_changes, invalidations] {
      return item_changes_ == item_changes &&
             local_layouter_->invalidations() == invalidations;
    };
    const std::int32_t item_count = count_items();
    for (std::int32_t i = 0; i < item_count && is_current(); i++) {
      LayoutItem* item = item_at(i);
      if (item->is_visible()) {
        Dimensions item_dimensions;
        get_item_dimensions(item, &item_dimensions);
        gfx::Rect frame = local_layouter_->item_frame(item_dimensions);
        frame.x0 += left + area.x0;
        frame.y0 += top + area.y0;
        frame.x1 += left + area.x0;
        frame.y1 += top + area.y0;

        item->align_in_frame(frame);
        if (alive.expired()) {
          return;
        }
      }
    }

    if (is_current()) {
      return;
    }
  }

  // The hooks changed the layout in every pass: nothing that was computed
  // from the items of the last one is kept.
  layout_invalidated(false);
}

gfx::Size TwoDimensionalLayout::add_insets(gfx::Size size) const {
  size.w = LayoutUtils::add_distances(
      size.w, LayoutUtils::compose_spacing(left_inset_) +
                  LayoutUtils::compose_spacing(right_inset_));
  size.h = LayoutUtils::add_distances(
      size.h, LayoutUtils::compose_spacing(top_inset_) +
                  LayoutUtils::compose_spacing(bottom_inset_));
  return size;
}

void TwoDimensionalLayout::add_insets(float* min_height, float* max_height,
                                      float* preferred_height) const {
  const float insets = LayoutUtils::compose_spacing(top_inset_) +
                       LayoutUtils::compose_spacing(bottom_inset_);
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

gfx::Size TwoDimensionalLayout::subtract_insets(gfx::Size size) const {
  size.w = LayoutUtils::subtract_distances(
      size.w, LayoutUtils::compose_spacing(left_inset_) +
                  LayoutUtils::compose_spacing(right_inset_));
  size.h = LayoutUtils::subtract_distances(
      size.h, LayoutUtils::compose_spacing(top_inset_) +
                  LayoutUtils::compose_spacing(bottom_inset_));
  return size;
}

void TwoDimensionalLayout::prepare_items(layout::Orientation /* orientation*/) {
}

void TwoDimensionalLayout::validate_min_max() {
  local_layouter_->validate_min_max();
}

TwoDimensionalLayout::CompoundLayouter::CompoundLayouter(
    layout::Orientation orientation)
    : orientation_(orientation) {}

TwoDimensionalLayout::CompoundLayouter::~CompoundLayouter() = default;

layout::Orientation TwoDimensionalLayout::CompoundLayouter::orientation() {
  return orientation_;
}

details::Layouter* TwoDimensionalLayout::CompoundLayouter::get_layouter(
    bool /* min_max*/) {
  return layouter_.get();
}

details::LayoutInfo* TwoDimensionalLayout::CompoundLayouter::get_layout_info() {
  return layout_info_.get();
}

void TwoDimensionalLayout::CompoundLayouter::add_local_layouter(
    LocalLayouter* local_layouter) {
  if (local_layouter != nullptr) {
    if (std::ranges::find(local_layouters_, local_layouter) ==
        local_layouters_.end()) {
      local_layouters_.push_back(local_layouter);
      invalidate_layout();
    }
  }
}

void TwoDimensionalLayout::CompoundLayouter::remove_local_layouter(
    LocalLayouter* local_layouter) {
  if (std::erase(local_layouters_, local_layouter) > 0) {
    invalidate_layout();
  }
}

void TwoDimensionalLayout::CompoundLayouter::absorb_compound_layouter(
    // The caller's pointer changes below.
    // NOLINTNEXTLINE(performance-unnecessary-value-param)
    std::shared_ptr<CompoundLayouter> other) {
  if (other.get() == this) {
    return;
  }

  // NewGUI: a copy, since set_compound_layouter() removes the layouters from
  // other's list.
  const std::vector<LocalLayouter*> layouters = other->local_layouters_;
  for (auto* layouter : std::ranges::reverse_view(layouters)) {
    add_local_layouter(layouter);
    layouter->set_compound_layouter(shared_from_this(), orientation_);
  }

  invalidate_layout();
}

void TwoDimensionalLayout::CompoundLayouter::invalidate_layout() {
  if (!layouter_) {
    return;
  }

  layouter_.reset();
  layout_info_.reset();
  layout_context_ = nullptr;

  // notify all local layouters to invalidate the respective views
  // NewGUI: a copy, the invalidation must not change the list, but should
  // not depend on that
  const std::vector<LocalLayouter*> layouters = local_layouters_;
  for (LocalLayouter* layouter : layouters) {
    layouter->internal_invalidate_layout(this);
  }
}

bool TwoDimensionalLayout::CompoundLayouter::is_min_max_valid() {
  return layouter_ != nullptr;
}

void TwoDimensionalLayout::CompoundLayouter::validate_min_max() {
  if (is_min_max_valid()) {
    return;
  }

  last_layout_size_ = -1;

  // create the layouter
  prepare_items();

  const int element_count = count_elements();

  layouter_ =
      std::make_unique<details::CollapsingLayouter>(element_count, spacing());

  // tell the layouter about our constraints
  // Local layouters whose view is hidden take part too, as in Haiku: hidden
  // would have to mean hidden relative to a common parent, not only to the
  // view's own parent, and that is not known here.
  add_constraints(layouter_.get());

  layout_info_ = layouter_->create_layout_info();
}

void TwoDimensionalLayout::CompoundLayouter::layout(
    float size, LocalLayouter* local_layouter, LayoutContext* context) {
  validate_min_max();

  if (context != layout_context_ || last_layout_size_ != size) {
    do_layout(size, local_layouter, context);
    layout_context_ = context;
    last_layout_size_ = size;
  }
}

void TwoDimensionalLayout::CompoundLayouter::do_layout(
    float size, LocalLayouter* /* local_layouter*/,
    LayoutContext* /* context*/) {
  layouter_->layout(*layout_info_, size);
}

void TwoDimensionalLayout::CompoundLayouter::prepare_items() {
  for (LocalLayouter* layouter : local_layouters_) {
    layouter->prepare_items(this);
  }
}

std::int32_t TwoDimensionalLayout::CompoundLayouter::count_elements() {
  std::int32_t element_count = 0;
  for (LocalLayouter* layouter : local_layouters_) {
    const std::int32_t layouter_count = layouter->count_elements(this);
    element_count = std::max(element_count, layouter_count);
  }

  return element_count;
}

void TwoDimensionalLayout::CompoundLayouter::add_constraints(
    details::Layouter* layouter) {
  for (LocalLayouter* local_layouter : local_layouters_) {
    local_layouter->add_constraints(this, layouter);
  }
}

float TwoDimensionalLayout::CompoundLayouter::spacing() {
  if (!local_layouters_.empty()) {
    return local_layouters_.front()->spacing(this);
  }
  return 0;
}

TwoDimensionalLayout::VerticalCompoundLayouter::VerticalCompoundLayouter()
    : CompoundLayouter(layout::Orientation::vertical) {}

TwoDimensionalLayout::VerticalCompoundLayouter::~VerticalCompoundLayouter() {
  // NewGUI: leave a context that is still running
  if (height_for_width_layout_context_ != nullptr) {
    height_for_width_layout_context_->remove_listener(this);
  }
}

details::Layouter* TwoDimensionalLayout::VerticalCompoundLayouter::get_layouter(
    bool min_max) {
  return (min_max || !has_height_for_width()
              ? layouter_.get()
              : height_for_width_layouter_.get());
}

void TwoDimensionalLayout::VerticalCompoundLayouter::invalidate_layout() {
  CompoundLayouter::invalidate_layout();

  invalidate_height_for_width();
}

void TwoDimensionalLayout::VerticalCompoundLayouter::
    invalidate_height_for_width() {
  if (height_for_width_layouter_ != nullptr) {
    height_for_width_layouter_.reset();

    // also make sure we're not reusing the old layout info
    last_layout_size_ = -1;

    for (LocalLayouter* layouter : local_layouters_) {
      layouter->set_height_for_width_constraints_added(false);
    }
  }
}

void TwoDimensionalLayout::VerticalCompoundLayouter::
    internal_get_height_for_width(LocalLayouter* local_layouter,
                                  LayoutContext* context, bool /* real_layout*/,
                                  float* min_height, float* max_height,
                                  float* preferred_height) {
  // NewGUI: the aligned layouts are validated first; one changed since
  // its last validation still listed its old height-for-width items,
  // destroyed ones too (defect analysis of 2026-11-30, question Q17)
  for (LocalLayouter* layouter :
       std::vector<LocalLayouter*>(local_layouters_)) {
    layouter->validate_min_max();
  }

  bool update_cached_info = false;

  if (set_height_for_width_layout_context(context) ||
      height_for_width_layouter_ == nullptr) {
    // Either the layout context changed or we haven't initialized the
    // height for width layouter yet. We create it and init it now.

    // clone the vertical layouter
    height_for_width_layouter_ = layouter_->clone_layouter();
    layout_info_ = height_for_width_layouter_->create_layout_info();

    // add the children's height for width constraints
    for (LocalLayouter* layouter : local_layouters_) {
      if (layouter->has_height_for_width()) {
        layouter->add_height_for_width_constraints(
            this, height_for_width_layouter_.get(), context);
      }
    }

    update_cached_info = true;
  } else if (local_layouter->has_height_for_width()) {
    // There is a height for width layouter and it has been initialized
    // in the current layout context. So we just add the height for width
    // constraints of the calling local layouter, if they haven't been
    // added yet.
    update_cached_info = local_layouter->add_height_for_width_constraints(
        this, height_for_width_layouter_.get(), context);
  }

  // update cached height for width info, if something changed
  if (update_cached_info) {
    // get the height for width info
    cached_min_height_for_width_ = height_for_width_layouter_->min_size();
    cached_max_height_for_width_ = height_for_width_layouter_->max_size();
    cached_preferred_height_for_width_ =
        height_for_width_layouter_->preferred_size();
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

void TwoDimensionalLayout::VerticalCompoundLayouter::do_layout(
    float size, LocalLayouter* local_layouter, LayoutContext* context) {
  details::Layouter* layouter = nullptr;
  if (has_height_for_width()) {
    float min_height = 0.0F;
    float max_height = 0.0F;
    float preferred_height = 0.0F;
    internal_get_height_for_width(local_layouter, context, true, &min_height,
                                  &max_height, &preferred_height);
    size = std::max(size, min_height);
    layouter = height_for_width_layouter_.get();
  } else {
    layouter = layouter_.get();
  }

  layouter->layout(*layout_info_, size);
}

bool TwoDimensionalLayout::VerticalCompoundLayouter::has_height_for_width() {
  for (LocalLayouter* layouter : local_layouters_) {
    if (layouter->has_height_for_width()) {
      return true;
    }
  }

  return false;
}

bool TwoDimensionalLayout::VerticalCompoundLayouter ::
    set_height_for_width_layout_context(LayoutContext* context) {
  if (context == height_for_width_layout_context_) {
    return false;
  }

  if (height_for_width_layout_context_ != nullptr) {
    height_for_width_layout_context_->remove_listener(this);
    height_for_width_layout_context_ = nullptr;
  }

  // We can ignore the whole context business, if we have no more than one
  // local layouter. We use the layout context only to recognize when calls
  // of different local layouters belong to the same context.
  if (local_layouters_.size() <= 1) {
    return false;
  }

  height_for_width_layout_context_ = context;

  if (height_for_width_layout_context_ != nullptr) {
    height_for_width_layout_context_->add_listener(this);
  }

  invalidate_height_for_width();

  return true;
}

void TwoDimensionalLayout::VerticalCompoundLayouter::layout_context_left(
    LayoutContext* /* context*/) {
  height_for_width_layout_context_ = nullptr;
}

TwoDimensionalLayout::LocalLayouter::LocalLayouter(TwoDimensionalLayout* layout)
    : layout_(layout),
      h_layouter_(
          std::make_shared<CompoundLayouter>(layout::Orientation::horizontal)),
      v_layouter_(std::make_shared<VerticalCompoundLayouter>()) {
  h_layouter_->add_local_layouter(this);
  v_layouter_->add_local_layouter(this);
}

TwoDimensionalLayout::LocalLayouter::~LocalLayouter() {
  if (h_layouter_ != nullptr) {
    h_layouter_->remove_local_layouter(this);
  }

  if (v_layouter_ != nullptr) {
    v_layouter_->remove_local_layouter(this);
  }

  // NewGUI: leave a context that is still running
  if (horizontal_layout_context_ != nullptr) {
    horizontal_layout_context_->remove_listener(this);
  }
}

gfx::Size TwoDimensionalLayout::LocalLayouter::min_size() {
  return {h_layouter_->get_layouter(true)->min_size(),
          v_layouter_->get_layouter(true)->min_size()};
}

gfx::Size TwoDimensionalLayout::LocalLayouter::max_size() {
  return {h_layouter_->get_layouter(true)->max_size(),
          v_layouter_->get_layouter(true)->max_size()};
}

gfx::Size TwoDimensionalLayout::LocalLayouter::preferred_size() {
  return {h_layouter_->get_layouter(true)->preferred_size(),
          v_layouter_->get_layouter(true)->preferred_size()};
}

void TwoDimensionalLayout::LocalLayouter::invalidate_layout() {
  h_layouter_->invalidate_layout();
  v_layouter_->invalidate_layout();
}

void TwoDimensionalLayout::LocalLayouter::layout(gfx::Size size) {
  do_horizontal_layout(size.w);
  v_layouter_->layout(size.h, this, layout_->layout_context());
}

std::uint32_t TwoDimensionalLayout::LocalLayouter::invalidations() const {
  return invalidations_;
}

gfx::Rect TwoDimensionalLayout::LocalLayouter::item_frame(
    Dimensions item_dimensions) {
  details::LayoutInfo* h_layout_info = h_layouter_->get_layout_info();
  details::LayoutInfo* v_layout_info = v_layouter_->get_layout_info();
  const float x = h_layout_info->element_location(item_dimensions.x);
  const float y = v_layout_info->element_location(item_dimensions.y);
  const float width = h_layout_info->element_range_size(item_dimensions.x,
                                                        item_dimensions.width);
  const float height = v_layout_info->element_range_size(
      item_dimensions.y, item_dimensions.height);
  return {x, y, x + width, y + height};
}

void TwoDimensionalLayout::LocalLayouter::validate_min_max() {
  if (h_layouter_->is_min_max_valid() && v_layouter_->is_min_max_valid()) {
    return;
  }

  if (!h_layouter_->is_min_max_valid()) {
    height_for_width_items_.clear();
  }

  set_horizontal_layout_context(nullptr, -1);

  h_layouter_->validate_min_max();
  v_layouter_->validate_min_max();
  layout_->reset_layout_invalidation();
}

void TwoDimensionalLayout::LocalLayouter::do_horizontal_layout(float width) {
  LayoutContext* context = layout_->layout_context();
  if (horizontal_layout_context_ != context ||
      width != horizontal_layout_width_) {
    set_horizontal_layout_context(context, width);
    h_layouter_->layout(width, this, context);
    v_layouter_->invalidate_height_for_width();
  }
}

void TwoDimensionalLayout::LocalLayouter::internal_get_height_for_width(
    float width, float* min_height, float* max_height,
    float* preferred_height) {
  do_horizontal_layout(width);
  v_layouter_->internal_get_height_for_width(this, horizontal_layout_context_,
                                             false, min_height, max_height,
                                             preferred_height);
}

void TwoDimensionalLayout::LocalLayouter::align_with(
    LocalLayouter* other, layout::Orientation orientation) {
  if (orientation == layout::Orientation::horizontal) {
    other->h_layouter_->absorb_compound_layouter(h_layouter_);
  } else {
    other->v_layouter_->absorb_compound_layouter(v_layouter_);
  }
}

void TwoDimensionalLayout::LocalLayouter::prepare_items(
    CompoundLayouter* compound_layouter) {
  layout_->prepare_items(compound_layouter->orientation());
}

std::int32_t TwoDimensionalLayout::LocalLayouter::count_elements(
    CompoundLayouter* compound_layouter) {
  if (compound_layouter->orientation() == layout::Orientation::horizontal) {
    return layout_->internal_count_columns();
  }
  return layout_->internal_count_rows();
}

void TwoDimensionalLayout::LocalLayouter::add_constraints(
    CompoundLayouter* compound_layouter, details::Layouter* layouter) {
  const layout::Orientation orientation = compound_layouter->orientation();
  // NewGUI: the list is rebuilt whenever the horizontal compound adds the
  // constraints, also when another aligned layout validated it; it kept
  // removed and destroyed items and grew (finding 4 of the defect analysis
  // of 2026-12-06)
  if (orientation == layout::Orientation::horizontal) {
    height_for_width_items_.clear();
  }
  const int item_count = layout_->count_items();
  if (item_count > 0) {
    add_item_constraints(orientation, layouter, item_count);

    // add column/row constraints
    const int element_count = count_elements(compound_layouter);
    for (int element = 0; element < element_count; element++) {
      ColumnRowConstraints constraints;
      layout_->get_column_row_constraints(orientation, element, &constraints);
      // NewGUI: a part that is not set has no limit (see the top)
      float min = constraints.min;
      float max = constraints.max;
      if (LayoutUtils::is_set(min) || LayoutUtils::is_set(max)) {
        if (!LayoutUtils::is_set(min)) {
          min = 0;
        }
        if (!LayoutUtils::is_set(max)) {
          max = size_unlimited;
        }
      }
      layouter->set_weight(element, constraints.weight);
      layouter->add_constraints(element, 1, min, max, min);
    }
  }
}

// Adds the constraints of the visible items in the orientation; collects the
// height for width items in the horizontal one.
void TwoDimensionalLayout::LocalLayouter::add_item_constraints(
    layout::Orientation orientation, details::Layouter* layouter,
    int item_count) {
  for (int i = 0; i < item_count; i++) {
    LayoutItem* item = layout_->item_at(i);
    if (item->is_visible()) {
      Dimensions item_dimensions;
      layout_->get_item_dimensions(item, &item_dimensions);

      const gfx::Size min = item->min_size();
      const gfx::Size max = item->max_size();
      const gfx::Size preferred = item->preferred_size();

      if (orientation == layout::Orientation::horizontal) {
        layouter->add_constraints(item_dimensions.x, item_dimensions.width,
                                  min.w, max.w, preferred.w);

        if (item->has_height_for_width()) {
          height_for_width_items_.push_back(item);
        }

      } else {
        layouter->add_constraints(item_dimensions.y, item_dimensions.height,
                                  min.h, max.h, preferred.h);
      }
    }
  }
}

float TwoDimensionalLayout::LocalLayouter::spacing(
    CompoundLayouter* compound_layouter) {
  return LayoutUtils::compose_spacing(compound_layouter->orientation() ==
                                              layout::Orientation::horizontal
                                          ? layout_->h_spacing_
                                          : layout_->v_spacing_);
}

bool TwoDimensionalLayout::LocalLayouter::has_height_for_width() {
  return !height_for_width_items_.empty();
}

bool TwoDimensionalLayout::LocalLayouter::add_height_for_width_constraints(
    VerticalCompoundLayouter* /* compound_layouter*/,
    details::Layouter* layouter, LayoutContext* context) {
  if (context != horizontal_layout_context_) {
    return false;
  }

  if (height_for_width_constraints_added_) {
    return false;
  }

  // NewGUI: not laid out horizontally since its last change, it has no
  // widths yet (Haiku read a null layout info); its next horizontal
  // layout invalidates the height for width, which adds them then
  details::LayoutInfo* h_layout_info = h_layouter_->get_layout_info();
  if (h_layout_info == nullptr || horizontal_layout_width_ < 0) {
    return false;
  }

  // add the children's height for width constraints
  for (LayoutItem* item : height_for_width_items_) {
    Dimensions item_dimensions;
    layout_->get_item_dimensions(item, &item_dimensions);

    float min_height = 0.0F;
    float max_height = 0.0F;
    float preferred_height = 0.0F;
    item->get_height_for_width(h_layout_info->element_range_size(
                                   item_dimensions.x, item_dimensions.width),
                               &min_height, &max_height, &preferred_height);
    layouter->add_constraints(item_dimensions.y, item_dimensions.height,
                              min_height, max_height, preferred_height);
  }

  set_height_for_width_constraints_added(true);

  return true;
}

void TwoDimensionalLayout::LocalLayouter::
    set_height_for_width_constraints_added(bool added) {
  height_for_width_constraints_added_ = added;
}

void TwoDimensionalLayout::LocalLayouter::set_compound_layouter(
    // NOLINTNEXTLINE(performance-unnecessary-value-param): stored below
    std::shared_ptr<CompoundLayouter> compound_layouter,
    layout::Orientation orientation) {
  std::shared_ptr<CompoundLayouter> old_compound_layouter;
  if (orientation == layout::Orientation::horizontal) {
    old_compound_layouter = h_layouter_;
    h_layouter_ = compound_layouter;
  } else {
    old_compound_layouter = v_layouter_;
    v_layouter_ =
        std::static_pointer_cast<VerticalCompoundLayouter>(compound_layouter);
  }

  if (compound_layouter == old_compound_layouter) {
    return;
  }

  if (old_compound_layouter != nullptr) {
    old_compound_layouter->remove_local_layouter(this);
  }

  internal_invalidate_layout(compound_layouter.get());
}

void TwoDimensionalLayout::LocalLayouter::internal_invalidate_layout(
    CompoundLayouter* /* compound_layouter*/) {
  invalidations_++;
  set_horizontal_layout_context(nullptr, -1);

  layout_->Layout::invalidate_layout();
}

void TwoDimensionalLayout::LocalLayouter::set_horizontal_layout_context(
    LayoutContext* context, float width) {
  if (context != horizontal_layout_context_) {
    if (horizontal_layout_context_ != nullptr) {
      horizontal_layout_context_->remove_listener(this);
    }

    horizontal_layout_context_ = context;

    if (horizontal_layout_context_ != nullptr) {
      horizontal_layout_context_->add_listener(this);
    }
  }

  horizontal_layout_width_ = width;
}

void TwoDimensionalLayout::LocalLayouter::layout_context_left(
    LayoutContext* /* context*/) {
  horizontal_layout_context_ = nullptr;
  horizontal_layout_width_ = -1;
}

}  // namespace ngui::layout
