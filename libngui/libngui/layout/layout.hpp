/*
 * Copyright 2006-2010, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief Layout: places layout items in the bounds of a view.

#include <cstdint>
#include <memory>
#include <vector>

#include <libngui/export.hpp>
#include <libngui/layout/layout_item.hpp>

namespace ngui::layout {

class LayoutContext;

/// Places layout items in the bounds of a view (module G10), as Haiku's Layout.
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
  [[nodiscard]] View* owner() const;
  /// The view the items' views are children of.
  [[nodiscard]] View* target_view() const;
  /// The owner.
  View* view() override;

  // methods dealing with items

  /// Makes \a child a child of the target view and adds an item for it; returns
  /// the item, nullptr if there is no target.
  LayoutItem* add_view(std::unique_ptr<View> child);
  /// The same at \a index (at the end if out of range).
  LayoutItem* add_view(std::int32_t index, std::unique_ptr<View> child);
  /// Adds an item for \a child, which must be a child of the target view
  /// already; nullptr otherwise.
  LayoutItem* add_view(View* child);
  /// The same at \a index.
  LayoutItem* add_view(std::int32_t index, View* child);
  /// Adds \a item at the end; returns it, nullptr if there is no target, \a
  /// item is nullptr, a layout with an owner, or refused by item_added().
  LayoutItem* add_item(std::unique_ptr<LayoutItem> item);
  /// The same at \a index (at the end if out of range).
  virtual LayoutItem* add_item(std::int32_t index,
                               std::unique_ptr<LayoutItem> item);

  /// Removes all items of \a child and takes it out of the target view; nullptr
  /// if it has no item here.
  std::unique_ptr<View> remove_view(View* child);
  /// Removes \a item and gives it back, with its view if it was the view's last
  /// item; nullptr if it is not here.
  std::unique_ptr<LayoutItem> remove_item(LayoutItem* item);
  /// The same for the item at \a index.
  virtual std::unique_ptr<LayoutItem> remove_item(std::int32_t index);

  /// The item at \a index, or nullptr.
  [[nodiscard]] LayoutItem* item_at(std::int32_t index) const;
  /// The number of items.
  [[nodiscard]] std::int32_t count_items() const;
  /// The index of \a item, or -1.
  std::int32_t index_of_item(const LayoutItem* item) const;
  /// The index of the first item of \a child, or -1.
  std::int32_t index_of_view(View* child) const;

  /// Whether the layouts it is nested in are shown.
  [[nodiscard]] bool ancestors_visible() const;

  // Layouting related methods

  /// Its sizes must be computed again; tells the owner and the layout it is
  /// nested in.
  void invalidate_layout(bool children = false) override;
  /// Lays the items out again.
  void relayout(bool immediate = false) override;

  /// Marks that the items must be laid out again.
  void require_layout();
  /// Whether no layout is pending.
  [[nodiscard]] bool is_valid() const;
  /// Undoes one disable_layout_invalidation().
  void enable_layout_invalidation();
  /// Ignores invalidate_layout() until enabled again.
  void disable_layout_invalidation();

  /// Lays out the items if needed (always if \a force).
  void layout_items(bool force = false);
  /// The area to place the items in: the owner's bounds, or the frame of a
  /// nested layout.
  gfx::Rect layout_area();
  /// The layout pass running, or nullptr.
  [[nodiscard]] LayoutContext* layout_context() const;

 protected:
  /// The item add_view() makes for a new view: added with add_item(), the view
  /// becomes a child of the target; destroyed unadded, it destroys the view.
  static std::unique_ptr<LayoutItem> item_for_view(std::unique_ptr<View> view);
  /// The item add_view() makes for a child of the target.
  static std::unique_ptr<LayoutItem> item_for_view(View* view);

  // Layout hook methods
  /// \a item was added at \a at_index; false refuses it.
  virtual bool item_added(LayoutItem* item, std::int32_t at_index);
  /// \a item was removed from \a from_index.
  virtual void item_removed(LayoutItem* item, std::int32_t from_index);
  /// The sizes must be computed again.
  void layout_invalidated(bool children) override;
  /// Places the items in layout_area().
  virtual void do_layout() = 0;
  /// The owner changed from \a was to owner().
  virtual void owner_changed(View* was);

  // LayoutItem hook methods
  /// Nested: takes over the target of its layout.
  void attached_to_layout() override;
  /// Nested: drops the target and its items.
  void detached_from_layout(Layout* from) override;
  /// Passes the visibility on.
  void ancestor_visibility_changed(bool shown) override;

  // To be called by sub-classes in set_visible().
  /// Tells the items of a nested layout.
  void visibility_changed(bool show);
  // To be called when layout data is known to be good
  /// The sizes are computed.
  void reset_layout_invalidation();

 private:
  friend class ngui::View;

  void set_owner(View* owner);
  void set_target(View* target);

  void layout_within_context(bool force, LayoutContext* context);

  std::uint32_t state_;
  bool ancestors_visible_{true};
  std::int32_t invalidation_disabled_{0};
  LayoutContext* context_{nullptr};
  View* owner_{nullptr};
  View* target_{nullptr};
  std::vector<std::unique_ptr<LayoutItem>> items_;
  std::vector<Layout*> nested_layouts_;
};

}  // namespace ngui::layout
