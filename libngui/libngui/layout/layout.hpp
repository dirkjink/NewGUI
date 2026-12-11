/*
 * Copyright 2006-2010, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include <libngui/export.hpp>
#include <libngui/layout/layout_item.hpp>
#include <libngui/support_defs.hpp>

namespace ngui::layout {

class LayoutContext;

/*! Places layout items in the bounds of a view (module G10), as Haiku's
    Layout. Subclasses compute the sizes in LayoutItem's methods and place
    the items in do_layout().

    The view a layout belongs to is its owner (BView::SetLayout()); a layout
    without owner can be an item of another layout (nested). Either way the
    views of its items are children of its target view: the owner, or the
    target of the layout it is nested in. A nested layout must be added to
    its layout before items are added to it, as in Haiku.

    Ownership (NewGUI): the layout owns its items; add_view() makes an item
    for a view, which becomes a child of the target view if it is not one
    already. A layout that has an owner belongs to that view and cannot be
    an item of another layout; Haiku shared it between the two.

    Layout happens on the thread of the window of the target view.
*/
class NGUI_EXPORT Layout : public LayoutItem {
 public:
  Layout();
  ~Layout() override;
  /*!< Destroys its items; views stay children of the
       target. */

  BView* owner() const;
  /*!< The view whose layout this is, or nullptr. */
  BView* target_view() const;
  /*!< The view the items' views are children of. */
  BView* view() override;
  /*!< The owner. */

  // methods dealing with items

  LayoutItem* add_view(std::unique_ptr<BView> child);
  /*!< Makes \a child a child of the target view and adds
       an item for it; returns the item, nullptr if there
       is no target. */
  LayoutItem* add_view(std::int32_t index, std::unique_ptr<BView> child);
  /*!< The same at \a index (at the end if out of
       range). */
  LayoutItem* add_view(BView* child);
  /*!< Adds an item for \a child, which must be a child of
       the target view already; nullptr otherwise. */
  LayoutItem* add_view(std::int32_t index, BView* child);
  /*!< The same at \a index. */
  LayoutItem* add_item(std::unique_ptr<LayoutItem> item);
  /*!< Adds \a item at the end; returns it, nullptr if
       there is no target, \a item is nullptr, a layout
       with an owner, or refused by item_added(). */
  virtual LayoutItem* add_item(std::int32_t index,
                               std::unique_ptr<LayoutItem> item);
  /*!< The same at \a index (at the end if out of
       range). */

  std::unique_ptr<BView> remove_view(BView* child);
  /*!< Removes all items of \a child and takes it out of
       the target view; nullptr if it has no item here. */
  std::unique_ptr<LayoutItem> remove_item(LayoutItem* item);
  /*!< Removes \a item and gives it back, with its view
       if it was the view's last item; nullptr if it is
       not here. */
  virtual std::unique_ptr<LayoutItem> remove_item(std::int32_t index);
  /*!< The same for the item at \a index. */

  LayoutItem* item_at(std::int32_t index) const;
  /*!< The item at \a index, or nullptr. */
  std::int32_t count_items() const;
  /*!< The number of items. */
  std::int32_t index_of_item(const LayoutItem* item) const;
  /*!< The index of \a item, or -1. */
  std::int32_t index_of_view(BView* child) const;
  /*!< The index of the first item of \a child, or -1. */

  bool ancestors_visible() const;
  /*!< Whether the layouts it is nested in are shown. */

  // Layouting related methods

  void invalidate_layout(bool children = false) override;
  /*!< Its sizes must be computed again; tells the owner
       and the layout it is nested in. */
  void relayout(bool immediate = false) override;
  /*!< Lays the items out again. */

  void require_layout();
  /*!< Marks that the items must be laid out again. */
  bool is_valid();
  /*!< Whether no layout is pending. */
  void enable_layout_invalidation();
  /*!< Undoes one disable_layout_invalidation(). */
  void disable_layout_invalidation();
  /*!< Ignores invalidate_layout() until enabled again. */

  void layout_items(bool force = false);
  /*!< Lays out the items if needed (always if \a force). */
  gfx::Rect layout_area();
  /*!< The area to place the items in: the owner's
       bounds, or the frame of a nested layout. */
  LayoutContext* layout_context() const;
  /*!< The layout pass running, or nullptr. */

 protected:
  static std::unique_ptr<LayoutItem> item_for_view(std::unique_ptr<BView> view);
  /*!< The item add_view() makes for a new view: added
       with add_item(), the view becomes a child of the
       target; destroyed unadded, it destroys the view. */
  static std::unique_ptr<LayoutItem> item_for_view(BView* view);
  /*!< The item add_view() makes for a child of the
       target. */

  // Layout hook methods
  virtual bool item_added(LayoutItem* item, std::int32_t at_index);
  /*!< \a item was added at \a at_index; false refuses it. */
  virtual void item_removed(LayoutItem* item, std::int32_t from_index);
  /*!< \a item was removed from \a from_index. */
  void layout_invalidated(bool children) override;
  /*!< The sizes must be computed again. */
  virtual void do_layout() = 0;
  /*!< Places the items in layout_area(). */
  virtual void owner_changed(BView* was);
  /*!< The owner changed from \a was to owner(). */

  // LayoutItem hook methods
  void attached_to_layout() override;
  /*!< Nested: takes over the target of its layout. */
  void detached_from_layout(Layout* layout) override;
  /*!< Nested: drops the target and its items. */
  void ancestor_visibility_changed(bool shown) override;
  /*!< Passes the visibility on. */

  // To be called by sub-classes in set_visible().
  void visibility_changed(bool show);
  /*!< Tells the items of a nested layout. */
  // To be called when layout data is known to be good
  void reset_layout_invalidation();
  /*!< The sizes are computed. */

 private:
  friend class ngui::BView;

  void set_owner(BView* owner);
  void set_target(BView* target);

  void layout_within_context(bool force, LayoutContext* context);

  std::uint32_t state_;
  bool ancestors_visible_;
  std::int32_t invalidation_disabled_;
  LayoutContext* context_;
  BView* owner_;
  BView* target_;
  std::vector<std::unique_ptr<LayoutItem>> items_;
  std::vector<Layout*> nested_layouts_;
};

}  // namespace ngui::layout
