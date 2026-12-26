// SPDX-FileCopyrightText: 2010 Haiku Inc.
// SPDX-FileCopyrightText: 2006 Ingo Weinhold <bonefish@cs.tu-berlin.de>
// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

// Ported from Haiku: src/kits/interface/Layout.cpp (commit b1d497bb69),
// without archiving. NewGUI: the layout owns its items (unique_ptr); an item
// removed as the last one of its view takes the view along (see
// LayoutItem); add_view() with a pointer takes views that are children of
// the target already, add_view() with a unique_ptr adds new ones; a layout
// with an owner is not added as an item (Haiku shared it between its view
// and the other layout and needed BView::_LayoutLeft() for that).

#include <libngui/layout/layout.hpp>

#include <libngui/gfx/rect.hpp>
#include <libngui/layout/layout_context.hpp>
#include <libngui/layout/layout_item.hpp>
#include <libngui/layout/private/layout_pass.hpp>
#include <libngui/layout/private/layouter.hpp>
#include <libngui/layout/private/view_layout_item.hpp>
#include <libngui/private/view_private.hpp>
#include <libngui/view.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

namespace ngui::layout {

namespace {
// The bits of Layout::state_, as Haiku's BLayout.
// Set by invalidate_layout(): the items changed; read by is_valid().
constexpr std::uint32_t layout_invalid = 0x80000000UL;
// Set by invalidate_layout(): the sizes must be computed again; cleared by
// reset_layout_invalidation().
constexpr std::uint32_t layout_cache_invalid = 0x40000000UL;
// Set by require_layout() and relayout(): lay out again, sizes kept.
constexpr std::uint32_t layout_required = 0x20000000UL;
// While layout_within_context() runs.
constexpr std::uint32_t layout_in_progress = 0x10000000UL;
constexpr std::uint32_t layout_all_clear = 0UL;

// States of the layout it is nested in that end invalidate_layout() there:
// that layout knows already or is laying out.
constexpr std::uint32_t layout_invalidation_illegal =
    layout_cache_invalid | layout_in_progress;
// States in which layout_items() has something to do.
constexpr std::uint32_t layout_necessary =
    layout_invalid | layout_required | layout_cache_invalid;
// States in which relayout() leaves the layout to the pending one, unless
// immediate.
constexpr std::uint32_t relayout_not_ok = layout_invalid | layout_in_progress;
}  // namespace

Layout::Layout() : state_(layout_all_clear) {}

Layout::~Layout() {
  // NewGUI: remaining items are destroyed; their views stay children of
  // the target. Subclass hooks are not called any more, as in Haiku.
  details::LayoutPass::forget(this);
  target_ = nullptr;
  for (std::int32_t i = count_items() - 1; i >= 0; i--) {
    (void)Layout::remove_item(i);
  }
}

View* Layout::owner() { return owner_; }

const View* Layout::owner() const { return owner_; }

View* Layout::target_view() { return target_; }

const View* Layout::target_view() const { return target_; }

View* Layout::view() { return owner_; }

LayoutItem* Layout::add_view(std::unique_ptr<View> child) {
  return add_view(count_items(), std::move(child));
}

LayoutItem* Layout::add_view(std::int32_t index, std::unique_ptr<View> child) {
  if ((target_ == nullptr) || !child) {
    return nullptr;
  }

  // The item holds the view until add_item() makes it a child of the
  // target; if that fails, the view goes with the item.
  return add_item(index, item_for_view(std::move(child)));
}

LayoutItem* Layout::add_view(View* child) {
  return add_view(count_items(), child);
}

LayoutItem* Layout::add_view(std::int32_t index, View* child) {
  if (child == nullptr) {
    return nullptr;
  }
  return add_item(index, item_for_view(child));
}

std::unique_ptr<LayoutItem> Layout::item_for_view(std::unique_ptr<View> view) {
  View* raw = view.get();
  std::unique_ptr<LayoutItem> item = item_for_view(raw);
  if (item != nullptr) {
    item->removed_view_ = std::move(view);
  }
  return item;
}

std::unique_ptr<LayoutItem> Layout::item_for_view(View* view) {
  if (view == nullptr) {
    return nullptr;
  }
  return std::make_unique<details::ViewLayoutItem>(view);
}

LayoutItem* Layout::add_item(std::unique_ptr<LayoutItem> item) {
  return add_item(count_items(), std::move(item));
}

LayoutItem* Layout::add_item(std::int32_t index,
                             std::unique_ptr<LayoutItem> item) {
  // NewGUI: an index out of range is refused, as by ListView and Menu;
  // count_items() appends (ADR-138). Haiku appended for any index out of range.
  if ((target_ == nullptr) || !item || index_of_item(item.get()) >= 0 ||
      index < 0 || index > count_items()) {
    return nullptr;
  }
  if (auto* layout = dynamic_cast<Layout*>(item.get());
      layout != nullptr && layout->owner() != nullptr) {
    return nullptr;
  }

  // NewGUI: a view that has its item in this layout already is refused, as
  // the same item is; a second one placed it in two cells (Haiku added it).
  // Other items of the view, such as the label of a menu field, may join.
  View* view = item->view();
  const auto is_view_item_of = [view](LayoutItem* candidate) {
    return dynamic_cast<details::ViewLayoutItem*>(candidate) != nullptr &&
           candidate->view() == view;
  };
  if (view != nullptr && is_view_item_of(item.get()) &&
      std::ranges::any_of(items_, [&](const auto& existing) {
        return is_view_item_of(existing.get());
      })) {
    return nullptr;
  }

  // if the item refers to a BView, we make sure it is a child of the
  // target view (NewGUI: a view the item took along on an earlier removal
  // is given back to the target; any other must be a child already)
  bool view_added = false;
  if ((view != nullptr) && view->parent_ != target_) {
    if (item->removed_view_.get() != view) {
      return nullptr;
    }
    // NewGUI: in a window this runs the attach hooks of the view, which may
    // add or remove items of this layout. An item that was to go to the end
    // still goes there; any other index is limited to the items now there.
    // The hooks, and layout_invalidated() of the target, may also destroy
    // the target, and this layout with it, or take the view out again: then
    // nothing is touched, and the item is not added; the view belongs to
    // whoever took it.
    const bool append = index == count_items();
    const ngui::details::ViewWatch target_watch(target_);
    const ngui::details::ViewWatch view_watch(view);
    View* const target = target_;
    target->attach_child(std::move(item->removed_view_), nullptr);
    if (target_watch.destroyed()) {
      return nullptr;
    }
    if (view_watch.left_parent() || target_ != target) {
      return nullptr;
    }
    view_added = true;
    index = append ? count_items() : std::min(index, count_items());
  }

  LayoutItem* added = item.get();
  items_.insert(items_.begin() + index, std::move(item));
  item_changes_++;

  if (!item_added(added, index)) {
    item = std::move(items_[static_cast<std::size_t>(index)]);
    items_.erase(items_.begin() + index);
    if (view_added) {
      item->removed_view_ = view->remove_self();
    }
    return nullptr;
  }

  added->set_layout(this);
  if (!ancestors_visible_) {
    added->ancestor_visibility_changed(ancestors_visible_);
  }
  // NewGUI: the owner's layout_invalidated() may destroy this layout, and
  // the item with it, or take the item out.
  const std::weak_ptr<const bool> alive = alive_;
  invalidate_layout();

  return !alive.expired() && index_of_item(added) >= 0 ? added : nullptr;
}

std::unique_ptr<View> Layout::remove_view(View* child) {
  std::unique_ptr<View> removed_view;
  if (child == nullptr) {
    return removed_view;
  }

  // a view can have any number of layout items - we need to remove them all
  // NewGUI: removing one invalidates the layout, and the owner's
  // layout_invalidated() may remove further items or destroy this layout.
  const std::weak_ptr<const bool> alive = alive_;
  auto remaining = static_cast<std::int32_t>(child->layout_items_.size());
  for (std::int32_t i = count_items() - 1; i >= 0 && remaining > 0; i--) {
    LayoutItem* candidate = item_at(i);
    if (candidate == nullptr || candidate->view() != child) {
      continue;
    }

    std::unique_ptr<LayoutItem> item = remove_item(i);
    if (alive.expired()) {
      return removed_view != nullptr ? std::move(removed_view)
                                     : std::move(item->removed_view_);
    }
    if (item->removed_view_) {
      removed_view = std::move(item->removed_view_);
    }
    remaining--;
  }

  return removed_view;
}

std::unique_ptr<LayoutItem> Layout::remove_item(LayoutItem* item) {
  const std::int32_t index = index_of_item(item);
  return index >= 0 ? remove_item(index) : nullptr;
}

std::unique_ptr<LayoutItem> Layout::remove_item(std::int32_t index) {
  if (index < 0 || index >= count_items()) {
    return nullptr;
  }

  std::unique_ptr<LayoutItem> item =
      std::move(items_[static_cast<std::size_t>(index)]);
  items_.erase(items_.begin() + index);
  item_changes_++;
  // from the destructor the layout's own function is meant
  // NOLINTNEXTLINE(clang-analyzer-optin.cplusplus.VirtualCall)
  item_removed(item.get(), index);
  item->set_layout(nullptr);

  // If this is the last item in use that refers to its BView,
  // that BView now needs to be removed. UNLESS target_ is NULL,
  // in which case we leave the view as is. (See set_target() for more info)
  // NewGUI: the item takes the view along.
  // The hooks this reaches may destroy this layout, with its owner or alone.
  View* view = item->view();
  if ((target_ != nullptr) && (view != nullptr) &&
      view->layout_items_.empty() && view->parent_ == target_) {
    const std::weak_ptr<const bool> alive = alive_;
    item->removed_view_ = view->remove_self();
    if (alive.expired()) {
      return item;
    }
  }

  // from the destructor the layout's own function is meant
  // NOLINTNEXTLINE(clang-analyzer-optin.cplusplus.VirtualCall)
  invalidate_layout();

  return item;
}

LayoutItem* Layout::item_at(std::int32_t index) {
  if (index < 0 || index >= count_items()) {
    return nullptr;
  }
  return items_[static_cast<std::size_t>(index)].get();
}

const LayoutItem* Layout::item_at(std::int32_t index) const {
  if (index < 0 || index >= count_items()) {
    return nullptr;
  }
  return items_[static_cast<std::size_t>(index)].get();
}

std::int32_t Layout::count_items() const {
  return static_cast<std::int32_t>(items_.size());
}

std::int32_t Layout::index_of_item(const LayoutItem* item) const {
  for (std::size_t i = 0; i < items_.size(); i++) {
    if (items_[i].get() == item) {
      return static_cast<std::int32_t>(i);
    }
  }
  return -1;
}

std::int32_t Layout::index_of_view(View* child) const {
  if (child == nullptr) {
    return -1;
  }

  // A BView can have many items, so we just do our best and return the
  // index of the first one in this layout.
  for (LayoutItem* item : child->layout_items_) {
    if (item->layout() == this) {
      return index_of_item(item);
    }
  }
  return -1;
}

bool Layout::ancestors_visible() const { return ancestors_visible_; }

void Layout::invalidate_layout(bool children) {
  if ((target_ != nullptr) && target_->is_layout_invalidation_disabled()) {
    return;
  }
  if (invalidation_disabled_ > 0) {
    return;
  }
  if ((state_ & layout_in_progress) != 0) {
    details::LayoutPass::dropped(*this);
    return;
  }
  if ((state_ & layout_cache_invalid) != 0) {
    // Invalid already, so the layouts above know of it. NewGUI: unless the
    // layout this one is nested in was laying out when it was told, which
    // takes no invalidation: it is valid again by now and has to learn of
    // this one. Haiku returned here in any case, and every later
    // invalidation of a nested layout that was invalidated after its turn
    // in the pass ended at it, so that nothing was laid out again.
    const Layout* nested_in = layout();
    if (nested_in == nullptr ||
        (nested_in->state_ & layout_invalidation_illegal) != 0) {
      // NewGUI: Haiku lost what a hook changed before this one's turn
      details::LayoutPass::dropped(*this);
      return;
    }
  }

  state_ |= layout_necessary;
  layout_invalidated(children);

  // NewGUI: the views of the items and the owner have the hook
  // layout_invalidated(), which may change the items, set another layout or
  // destroy the owner: this layout is not touched any more once it is gone.
  const std::weak_ptr<const bool> alive = alive_;
  if (children) {
    for (std::int32_t i = count_items() - 1; i >= 0; i--) {
      if (LayoutItem* item = item_at(i)) {
        item->invalidate_layout(children);
        if (alive.expired()) {
          return;
        }
      }
    }
  }

  if (owner_ != nullptr) {
    owner_->invalidate_layout(children);
    if (alive.expired()) {
      return;
    }
  }

  if (Layout* nested_in = layout()) {
    nested_in->invalidate_layout();
  } else if (owner_ != nullptr) {
    // If we weren't added as a LayoutItem, we still have to invalidate
    // whatever layout our owner is in.
    owner_->invalidate_parent_layout();
  }
}

void Layout::require_layout() { state_ |= layout_required; }

bool Layout::is_valid() const { return (state_ & layout_invalid) == 0; }

void Layout::disable_layout_invalidation() { invalidation_disabled_++; }

void Layout::enable_layout_invalidation() {
  if (invalidation_disabled_ > 0) {
    invalidation_disabled_--;
  }
}

void Layout::layout_items(bool force) {
  if ((state_ & layout_necessary) == 0 && !force) {
    return;
  }

  if ((layout() != nullptr) && (layout()->state_ & layout_in_progress) != 0) {
    return;  // wait for parent layout to lay us out.
  }

  if ((target_ != nullptr) && (target_->layout_context() != nullptr)) {
    return;
  }

  const std::weak_ptr<const bool> alive = alive_;
  details::run_layout_passes(
      force,
      [this](bool forced, LayoutContext* context) {
        layout_within_context(forced, context);
      },
      [&alive] { return alive.expired(); });
}

void Layout::relayout(bool immediate) {
  if ((state_ & relayout_not_ok) == 0 || immediate) {
    state_ |= layout_required;
    layout_items(false);
  }
}

std::weak_ptr<const bool> Layout::life_sign() const { return alive_; }

void Layout::layout_within_context(bool force, LayoutContext* context) {
  if ((state_ & layout_necessary) == 0 && !force) {
    return;
  }

  // NewGUI: a frame hook of a view that is placed may destroy the owner, and
  // this layout with it (ADR-150): it is not touched any more then.
  const std::weak_ptr<const bool> alive = alive_;
  LayoutContext* old_context = context_;
  context_ = context;

  if ((owner_ != nullptr) && owner_->will_layout()) {
    // in this case, let our owner decide whether or not to have us
    // do our layout, if they do, we won't end up here again.
    owner_->layout_tree(force, context);
    if (alive.expired()) {
      return;
    }
  } else {
    state_ |= layout_in_progress;
    // NewGUI: a frame hook of a view that a nested layout places may add or
    // remove items of this layout, and a layout in progress takes no
    // invalidation. When the items changed, what was computed from the old
    // ones is dropped and the layout is done anew, in max_layout_passes
    // passes at most. Changes while do_layout() itself places the items are
    // for do_layout() to notice.
    bool items_changed = false;
    for (std::int32_t pass = 0; pass < details::max_layout_passes; pass++) {
      if (items_changed) {
        // this pass places the items anew, whatever was invalidated here
        details::LayoutPass::forget(this);
        layout_invalidated(false);
      }
      do_layout();
      if (alive.expired()) {
        return;
      }
      const std::uint32_t changes = item_changes_;
      layout_nested_layouts(force, context);
      if (alive.expired()) {
        return;
      }
      items_changed = item_changes_ != changes;
      if (!items_changed) {
        break;
      }
    }
    if (items_changed) {
      layout_invalidated(false);
    }
    state_ = layout_all_clear;
  }

  context_ = old_context;
}

// we must ensure that all items are laid out, layouts with a view will
// have their layout process triggered by their view, but nested
// view-less layouts must have their layout triggered here (if it hasn't
// already been triggered). A hook may destroy this layout meanwhile: the
// caller asks alive_.
void Layout::layout_nested_layouts(bool force, LayoutContext* context) {
  // NewGUI: a copy, since a nested layout may change the list: a frame hook
  // of a view it places may remove nested layouts and destroy them. Each
  // pointer of the copy is looked up in the list before it is followed.
  const std::weak_ptr<const bool> alive = alive_;
  const std::vector<Layout*> nested_layouts = nested_layouts_;
  for (Layout* layout : nested_layouts) {
    if (alive.expired()) {
      return;
    }
    if (std::ranges::find(nested_layouts_, layout) != nested_layouts_.end() &&
        (layout->state_ & layout_necessary) != 0) {
      layout->layout_within_context(force, context);
    }
  }
}

gfx::Rect Layout::layout_area() {
  gfx::Rect area = frame();
  if (owner_ != nullptr) {
    area = {0, 0, area.width(), area.height()};
  }
  return area;
}

bool Layout::item_added(LayoutItem* /* item*/, std::int32_t /* at_index*/) {
  return true;
}

void Layout::item_removed(LayoutItem* /* item*/, std::int32_t /* from_index*/) {
}

void Layout::layout_invalidated(bool /* children*/) {}

void Layout::owner_changed(View* /* was*/) {}

void Layout::attached_to_layout() {
  if (owner_ == nullptr) {
    layout()->nested_layouts_.push_back(this);
    set_target(layout()->target_view());
  }
}

void Layout::detached_from_layout(Layout* from) {
  if (owner_ == nullptr) {
    std::erase(from->nested_layouts_, this);
    set_target(nullptr);
  }
}

void Layout::ancestor_visibility_changed(bool shown) {
  if (ancestors_visible_ == shown) {
    return;
  }

  ancestors_visible_ = shown;
  visibility_changed(shown);
}

void Layout::visibility_changed(bool show) {
  if (owner_ != nullptr) {
    return;
  }

  for (std::int32_t i = count_items() - 1; i >= 0; i--) {
    item_at(i)->ancestor_visibility_changed(show);
  }
}

void Layout::reset_layout_invalidation() { state_ &= ~layout_cache_invalid; }

LayoutContext* Layout::layout_context() const { return context_; }

void Layout::set_owner(View* owner) {
  if (owner_ == owner) {
    return;
  }

  set_target(owner);
  std::swap(owner_, owner);

  owner_changed(owner);
  // call hook
}

void Layout::set_target(View* target) {
  if (target_ != target) {
    /* With target_ NULL, remove_item() will not remove the views from their
     * parent. This ensures that the views are not lost to the void.
     */
    target_ = nullptr;

    // remove and delete all items
    for (std::int32_t i = count_items() - 1; i >= 0; i--) {
      (void)remove_item(i);
    }

    target_ = target;

    invalidate_layout();
  }
}

}  // namespace ngui::layout
