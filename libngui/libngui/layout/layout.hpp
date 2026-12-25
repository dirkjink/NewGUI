// SPDX-FileCopyrightText: 2006-2010 Haiku, Inc. All rights reserved.
// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

/// \file
/// \brief Layout: places layout items in the bounds of a view.

#include <libngui/export.hpp>
#include <libngui/layout/layout_item.hpp>

#include <cstdint>
#include <memory>
#include <vector>

namespace ngui::layout {

class LayoutContext;

/// Places layout items in the bounds of a view, as Haiku's Layout.
/// Subclasses compute the sizes in LayoutItem's methods and place the items in
/// do_layout().
///
/// The view a layout belongs to is its owner (View::set_layout()); a layout
/// without owner can be an item of another layout (nested). Either way the
/// views of its items are children of its target view: the owner, or the target
/// of the layout it is nested in. A nested layout must be added to its layout
/// before items are added to it, as in Haiku.
///
/// Ownership (NewGUI): the layout owns its items; add_view() makes an item for
/// a view, which becomes a child of the target view if it is not one already. A
/// layout that has an owner belongs to that view and cannot be an item of
/// another layout; Haiku shared it between the two.
///
/// Layout happens on the thread of the window of the target view.
class LIBNGUI_EXPORT Layout : public LayoutItem {
 public:
  Layout();
  /// Destroys its items; views stay children of the target.
  ~Layout() override;
  Layout(const Layout&) = delete;
  Layout& operator=(const Layout&) = delete;
  Layout(Layout&&) = delete;
  Layout& operator=(Layout&&) = delete;

  /// The view whose layout this is, or nullptr.
  /// \return The owning view; nullptr for a nested layout or one not set on a
  /// view yet.
  [[nodiscard]] View* owner();
  /// As above, for a layout that is only read (ADR-162).
  /// \return The owning view; nullptr for a nested layout or one not set on a
  /// view yet.
  [[nodiscard]] const View* owner() const;
  /// The view the items' views are children of.
  /// \return The target view; nullptr while the layout is neither owned nor
  /// nested in a layout with a target.
  [[nodiscard]] View* target_view();
  /// As above, for a layout that is only read (ADR-162).
  /// \return The target view; nullptr while the layout is neither owned nor
  /// nested in a layout with a target.
  [[nodiscard]] const View* target_view() const;
  /// The owner.
  /// \return The owner; nullptr if it has none.
  View* view() override;

  // methods dealing with items

  /// Makes \a child a child of the target view and adds an item for it; returns
  /// the item, nullptr if there is no target.
  /// \param child The view to add, taken over by the layout's target view.
  /// \return The new item, owned by the layout; nullptr if there is no target,
  /// \a child is nullptr or the item is refused (then \a child is destroyed).
  LayoutItem* add_view(std::unique_ptr<View> child);
  /// The same at \a index.
  /// \param index Where to insert the item, from 0 to count_items() (NewGUI:
  /// out of range refuses it; Haiku appended).
  /// \param child The view to add, taken over by the layout's target view.
  /// \return The new item, owned by the layout; nullptr if there is no target,
  /// \a child is nullptr or the item is refused (then \a child is destroyed).
  LayoutItem* add_view(std::int32_t index, std::unique_ptr<View> child);
  /// Adds an item for \a child, which must be a child of the target view
  /// already and not in this layout yet; nullptr otherwise.
  /// \param child A child of the target view; not owned.
  /// \return The new item, owned by the layout; nullptr if there is no target,
  /// \a child is nullptr, not a child of the target, has an item in this
  /// layout already (View::add_child() adds one) or is refused.
  LayoutItem* add_view(View* child);
  /// The same at \a index.
  /// \param index Where to insert the item, from 0 to count_items(); out of
  /// range refuses it.
  /// \param child A child of the target view; not owned.
  /// \return The new item, owned by the layout; nullptr if there is no target,
  /// \a child is nullptr, not a child of the target, has an item in this
  /// layout already or is refused.
  LayoutItem* add_view(std::int32_t index, View* child);
  /// Adds \a item at the end; returns it, nullptr if there is no target,
  /// \a item is nullptr, a layout with an owner, the item of a view
  /// (add_view()) whose view has one in this layout already, or refused by
  /// item_added().
  /// \param item The item to add, taken over by the layout.
  /// \return The item, owned by the layout; nullptr if it was not added (it is
  /// then destroyed).
  LayoutItem* add_item(std::unique_ptr<LayoutItem> item);
  /// The same at \a index.
  /// \param index Where to insert \a item, from 0 to count_items(); out of
  /// range refuses it (NewGUI: Haiku appended).
  /// \param item The item to add, taken over by the layout.
  /// \return The item, owned by the layout; nullptr if it was not added (it is
  /// then destroyed).
  virtual LayoutItem* add_item(std::int32_t index,
                               std::unique_ptr<LayoutItem> item);

  /// Removes all items of \a child and takes it out of the target view; nullptr
  /// if it has no item here.
  /// \param child The view whose items to remove; may be nullptr.
  /// \return The view, now owned by the caller; nullptr if it had no item here
  /// or \a child is nullptr.
  [[nodiscard]] std::unique_ptr<View> remove_view(View* child);
  /// Removes \a item and gives it back, with its view if it was the view's last
  /// item; nullptr if it is not here.
  /// \param item The item to remove.
  /// \return The item, now owned by the caller (holding its view if it took it
  /// along); nullptr if \a item is not in this layout.
  [[nodiscard]] std::unique_ptr<LayoutItem> remove_item(LayoutItem* item);
  /// The same for the item at \a index.
  /// \param index The index of the item to remove, from 0.
  /// \return The item, now owned by the caller (holding its view if it took it
  /// along); nullptr if \a index is out of range.
  [[nodiscard]] virtual std::unique_ptr<LayoutItem> remove_item(
      std::int32_t index);

  /// The item at \a index, or nullptr.
  /// \param index The index of the item, from 0.
  /// \return The item, owned by the layout; nullptr if \a index is out of
  /// range.
  [[nodiscard]] LayoutItem* item_at(std::int32_t index);
  /// As above, for a layout that is only read (ADR-162).
  /// \param index The index of the item, from 0.
  /// \return The item, owned by the layout; nullptr if \a index is out of
  /// range.
  [[nodiscard]] const LayoutItem* item_at(std::int32_t index) const;
  /// The number of items.
  /// \return The number of items; 0 if there are none.
  [[nodiscard]] std::int32_t count_items() const;
  /// The index of \a item, or -1.
  /// \param item The item to look for.
  /// \return Its index, from 0; -1 if it is not in this layout.
  [[nodiscard]] std::int32_t index_of_item(const LayoutItem* item) const;
  /// The index of the first item of \a child, or -1.
  /// \param child The view to look for; may be nullptr.
  /// \return The index of its first item in this layout, from 0; -1 if it has
  /// none here or \a child is nullptr.
  [[nodiscard]] std::int32_t index_of_view(View* child) const;

  /// Whether the layouts it is nested in are shown.
  /// \return true if all layouts it is nested in are shown, false if one is
  /// hidden.
  [[nodiscard]] bool ancestors_visible() const;

  // Layouting related methods

  /// Its sizes must be computed again; tells the owner and the layout it is
  /// nested in.
  /// \param children Whether to invalidate the items as well, down the whole
  /// tree.
  void invalidate_layout(bool children = false) override;
  /// Lays the items out again.
  /// \param immediate Whether to lay out even while a relayout is not allowed.
  void relayout(bool immediate = false) override;

  /// Marks that the items must be laid out again, with the sizes kept; it
  /// does not make is_valid() false.
  void require_layout();
  /// Whether it was not invalidated since it was last laid out, as Haiku's
  /// BLayout::IsValid().
  /// \return false from invalidate_layout() on until the next layout, true
  /// otherwise; a layout requested by require_layout() alone leaves it true.
  [[nodiscard]] bool is_valid() const;
  /// Undoes one disable_layout_invalidation().
  void enable_layout_invalidation();
  /// Ignores invalidate_layout() until enabled again.
  void disable_layout_invalidation();

  /// Lays out the items if needed (always if \a force).
  /// \param force Whether to lay out even if nothing was invalidated.
  void layout_items(bool force = false);
  /// The area to place the items in: the owner's bounds, or the frame of a
  /// nested layout.
  /// \return For an owned layout the owner's bounds (origin 0, 0); for a nested
  /// one its frame, in the target view's coordinates.
  [[nodiscard]] gfx::Rect layout_area();
  /// The layout pass running, or nullptr.
  /// \return The context of the pass that is laying this layout out; nullptr
  /// outside a pass.
  [[nodiscard]] LayoutContext* layout_context() const;

 protected:
  /// The item add_view() makes for a new view: added with add_item(), the view
  /// becomes a child of the target; destroyed unadded, it destroys the view.
  /// \param view The view; the returned item holds it until it is added.
  /// \return The item for \a view; nullptr if \a view is nullptr.
  [[nodiscard]] static std::unique_ptr<LayoutItem> item_for_view(
      std::unique_ptr<View> view);
  /// The item add_view() makes for a child of the target.
  /// \param view A child of the target view; not owned.
  /// \return The item for \a view; nullptr if \a view is nullptr.
  [[nodiscard]] static std::unique_ptr<LayoutItem> item_for_view(View* view);

  // Layout hook methods
  /// \a item was added at \a at_index; false refuses it.
  /// \param item The new item, owned by the layout.
  /// \param at_index Its index, from 0.
  /// \return true to keep \a item, false to refuse it; the default keeps every
  /// item.
  virtual bool item_added(LayoutItem* item, std::int32_t at_index);
  /// \a item was removed from \a from_index.
  /// \param item The removed item; no longer in the list.
  /// \param from_index The index it had, from 0.
  virtual void item_removed(LayoutItem* item, std::int32_t from_index);
  /// The sizes must be computed again.
  /// \param children Whether the items are invalidated as well.
  void layout_invalidated(bool children) override;
  /// Places the items in layout_area(). A frame hook of a view it places may
  /// add or remove items of the layout; when a hook of a view that a nested
  /// layout places did so, do_layout() is called again, after
  /// layout_invalidated(), three times at most. The hook may also destroy the
  /// owner, and this layout with it (ADR-150): life_sign() tells.
  virtual void do_layout() = 0;
  /// Expires when the layout is destroyed. A do_layout() that goes on after it
  /// placed an item takes it before, and touches nothing of the layout once it
  /// has expired.
  /// \return The life sign; not expired while the layout exists.
  [[nodiscard]] std::weak_ptr<const bool> life_sign() const;
  /// The owner changed from \a was to owner().
  /// \param was The previous owner; nullptr if there was none.
  virtual void owner_changed(View* was);

  // LayoutItem hook methods
  /// Nested: takes over the target of its layout.
  void attached_to_layout() override;
  /// Nested: drops the target and its items.
  /// \param from The layout it was nested in.
  void detached_from_layout(Layout* from) override;
  /// Passes the visibility on.
  /// \param shown Whether the layouts it is nested in are now all shown.
  void ancestor_visibility_changed(bool shown) override;

  /// Tells the items of a nested layout. For subclasses to call in their
  /// set_visible().
  /// \param show Whether the layout is now shown.
  void visibility_changed(bool show);
  /// The sizes are computed. For subclasses to call when their layout data is
  /// known to be good.
  void reset_layout_invalidation();

 private:
  friend class ngui::View;
  // reads item_changes_ while it places its items
  friend class TwoDimensionalLayout;

  void set_owner(View* owner);
  void set_target(View* target);

  void layout_within_context(bool force, LayoutContext* context);
  void layout_nested_layouts(bool force, LayoutContext* context);

  std::uint32_t state_;
  // Counts every item added and removed: what a layout pass computed from
  // the items is stale when it differs. The count of items does not tell,
  // one item may replace another.
  std::uint32_t item_changes_{0};
  bool ancestors_visible_{true};
  std::int32_t invalidation_disabled_{0};
  LayoutContext* context_{nullptr};
  View* owner_{nullptr};
  View* target_{nullptr};
  std::vector<std::unique_ptr<LayoutItem>> items_;
  std::vector<Layout*> nested_layouts_;
  // Expires with the layout: tells code that goes on after an invalidation,
  // which reaches hooks of the owner, that a hook destroyed the layout.
  std::shared_ptr<const bool> alive_{std::make_shared<const bool>(true)};
};

}  // namespace ngui::layout
