/*
 * Copyright 2006-2010, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief LayoutItem: something a layout places.

#include <memory>

#include <libngui/export.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>

namespace ngui {
class View;
}  // namespace ngui

namespace ngui::layout {

class Layout;

/// Something a layout places (module G10), as Haiku's BLayoutItem: a view
/// (through an internal item add_view() makes), a space (SpaceLayoutItem) or a
/// nested layout.
///
/// Sizes are pixel counts (see LayoutUtils); size_unset marks an unset part of
/// an explicit size. Frames are in the coordinates of the layout's target view,
/// half-open like every gfx::Rect.
///
/// An item belongs to the layout it was added to (Layout::add_item() takes it).
/// If the item stands for a view and is the last one of it, removing it from
/// the layout takes the view out of the target view as well; the item then
/// holds the view, which lives as long as the item does.
class LIBNGUI_EXPORT LayoutItem {
 public:
  LayoutItem();
  LayoutItem(const LayoutItem&) = delete;
  LayoutItem& operator=(const LayoutItem&) = delete;
  /// Destroys a view it was given on removal.
  virtual ~LayoutItem();
  LayoutItem(LayoutItem&&) = delete;
  LayoutItem& operator=(LayoutItem&&) = delete;

  /// The layout it belongs to, or nullptr.
  [[nodiscard]] Layout* layout() const;
  /// Takes the item out of its layout and gives it back; nullptr if it has
  /// none.
  std::unique_ptr<LayoutItem> remove_self();
  /// Holds \a view, which is view() and has no parent, until a layout adds the
  /// item and makes the view a child of its target, as Layout::add_view() does
  /// (NewGUI: Haiku's layout adopted a parentless view of any item). Gives \a
  /// view back if it is not view(), has a parent, or the item is in a layout or
  /// holds a view already.
  std::unique_ptr<View> take_view(std::unique_ptr<View> view);

  /// The smallest size it can have.
  virtual gfx::Size min_size() = 0;
  /// The largest size it can use.
  virtual gfx::Size max_size() = 0;
  /// The size it would like to have.
  virtual gfx::Size preferred_size() = 0;
  /// Where it goes in a larger frame than it uses.
  virtual layout::Alignment alignment() = 0;

  /// Overrides the set parts of min_size().
  virtual void set_explicit_min_size(gfx::Size size) = 0;
  /// Overrides the set parts of max_size().
  virtual void set_explicit_max_size(gfx::Size size) = 0;
  /// Overrides the set parts of preferred_size().
  virtual void set_explicit_preferred_size(gfx::Size size) = 0;
  /// Sets all three explicit sizes.
  void set_explicit_size(gfx::Size size);
  /// Overrides the set parts of alignment().
  virtual void set_explicit_alignment(layout::Alignment alignment) = 0;

  /// Whether it is shown; hidden items take no space.
  virtual bool is_visible() = 0;
  /// Shows or hides it.
  virtual void set_visible(bool visible) = 0;

  /// Where the layout placed it.
  virtual gfx::Rect frame() = 0;
  /// Places it; called by the layout.
  virtual void set_frame(gfx::Rect frame) = 0;

  /// Whether its height depends on its width (wrapped text); false by default.
  virtual bool has_height_for_width();
  /// The heights for \a width; the pointers may be nullptr. Nothing by default.
  virtual void get_height_for_width(float width, float* min, float* max,
                                    float* preferred);

  /// The view it stands for, or nullptr.
  virtual View* view();

  /// Its sizes changed: layout_invalidated(), then the layout it belongs to is
  /// invalidated.
  virtual void invalidate_layout(bool children = false);
  /// Lays out its view again (now if \a immediate).
  virtual void relayout(bool immediate = false);

  /// Data its layout keeps with it; owned by the layout.
  [[nodiscard]] void* layout_data() const;
  /// Sets the layout's data.
  void set_layout_data(void* data);

  /// set_frame() with \a frame reduced to max_size() and placed by alignment();
  /// height for width included.
  void align_in_frame(gfx::Rect frame);

 protected:
  /// Hook: its sizes changed.
  virtual void layout_invalidated(bool children);
  /// Hook: it was added to layout().
  virtual void attached_to_layout();
  /// Hook: it was removed from \a layout.
  virtual void detached_from_layout(Layout* layout);
  /// Hook: a layout it is in was shown or hidden.
  virtual void ancestor_visibility_changed(bool shown);

 private:
  friend class Layout;

  void set_layout(Layout* layout);

  Layout* layout_ = nullptr;
  void* layout_data_ = nullptr;
  std::unique_ptr<View> removed_view_;
  // its view, taken out of the target on removal
};

}  // namespace ngui::layout
