// SPDX-FileCopyrightText: 2006-2010 Haiku, Inc. All rights reserved.
// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

/// \file
/// \brief LayoutItem: something a layout places.

#include <libngui/export.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>

#include <memory>

namespace ngui {
class View;
}  // namespace ngui

namespace ngui::layout {

class Layout;

/// Something a layout places, as Haiku's BLayoutItem: a view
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
  /// \return The layout the item belongs to, which owns it; nullptr if it is in
  /// none.
  [[nodiscard]] Layout* layout();
  /// As above, for a item that is only read (ADR-162).
  /// \return The layout the item belongs to, which owns it; nullptr if it is in
  /// none.
  [[nodiscard]] const Layout* layout() const;
  /// Takes the item out of its layout and gives it back; nullptr if it has
  /// none.
  /// \return The item itself, now owned by the caller; nullptr if it was in no
  /// layout.
  [[nodiscard]] std::unique_ptr<LayoutItem> remove_self();
  /// Holds \a view, which is view() and has no parent, until a layout adds the
  /// item and makes the view a child of its target, as Layout::add_view() does
  /// (NewGUI: Haiku's layout adopted a parentless view of any item). Gives
  /// \a view back if it is not view(), has a parent, or the item is in a layout
  /// or holds a view already.
  ///
  /// The one exception to ADR-138's rule that a refused object is destroyed:
  /// the item never took \a view, so it gives it back, and nullptr means
  /// success.
  /// \param view The view the item stands for; may be nullptr.
  /// \return nullptr if the item now holds \a view; otherwise \a view itself,
  /// given back to the caller.
  [[nodiscard]] std::unique_ptr<View> take_view(std::unique_ptr<View> view);

  /// The smallest size it can have.
  /// \return The minimum size, in pixels.
  virtual gfx::Size min_size() = 0;
  /// The largest size it can use.
  /// \return The maximum size, in pixels; size_unlimited in a direction without
  /// a limit.
  virtual gfx::Size max_size() = 0;
  /// The size it would like to have.
  /// \return The preferred size, in pixels.
  virtual gfx::Size preferred_size() = 0;
  /// Where it goes in a larger frame than it uses.
  /// \return The horizontal and vertical alignment.
  virtual layout::Alignment alignment() = 0;

  /// Overrides the set parts of min_size().
  /// \param size The explicit minimum size, in pixels; size_unset for a part
  /// that is not overridden.
  virtual void set_explicit_min_size(gfx::Size size) = 0;
  /// Overrides the set parts of max_size().
  /// \param size The explicit maximum size, in pixels; size_unset for a part
  /// that is not overridden.
  virtual void set_explicit_max_size(gfx::Size size) = 0;
  /// Overrides the set parts of preferred_size().
  /// \param size The explicit preferred size, in pixels; size_unset for a part
  /// that is not overridden.
  virtual void set_explicit_preferred_size(gfx::Size size) = 0;
  /// Sets all three explicit sizes.
  /// \param size The explicit minimum, maximum and preferred size, in pixels;
  /// size_unset for a part that is not overridden.
  void set_explicit_size(gfx::Size size);
  /// Overrides the set parts of alignment().
  /// \param alignment The explicit alignment; an unset part is not overridden.
  virtual void set_explicit_alignment(layout::Alignment alignment) = 0;

  /// Whether it is shown; hidden items take no space.
  /// \return true if the item is shown, false if it is hidden.
  [[nodiscard]] virtual bool is_visible() const = 0;
  /// Shows or hides it.
  /// \param visible true to show the item, false to hide it.
  virtual void set_visible(bool visible) = 0;

  /// Where the layout placed it.
  /// \return The frame, in the coordinates of the layout's target view.
  virtual gfx::Rect frame() = 0;
  /// Places it; called by the layout.
  /// \param frame The new frame, in the coordinates of the layout's target
  /// view.
  virtual void set_frame(gfx::Rect frame) = 0;

  /// Whether its height depends on its width (wrapped text); false by default.
  /// \return true if the item's height depends on its width, false otherwise.
  virtual bool has_height_for_width();
  /// The heights for \a width; the pointers may be nullptr. Nothing by default.
  /// \param width The width to compute the heights for, in pixels.
  /// \param min Receives the minimum height; may be nullptr.
  /// \param max Receives the maximum height; may be nullptr.
  /// \param preferred Receives the preferred height; may be nullptr.
  virtual void get_height_for_width(float width, float* min, float* max,
                                    float* preferred);

  /// The view it stands for, or nullptr.
  /// \return The view, not owned by the caller; nullptr for an item that stands
  /// for no view (the default).
  virtual View* view();

  /// Its sizes changed: layout_invalidated(), then the layout it belongs to is
  /// invalidated.
  /// \param children Whether the items of nested layouts are invalidated as
  /// well.
  virtual void invalidate_layout(bool children = false);
  /// Lays out its view again (now if \a immediate).
  /// \param immediate true to lay out the view now, false to only mark it for
  /// the next layout pass. Nothing happens without a view.
  virtual void relayout(bool immediate = false);

  /// Data its layout keeps with it; owned by the layout.
  /// \return The data set with set_layout_data(); nullptr if none was set.
  [[nodiscard]] void* layout_data() const;
  /// Sets the layout's data.
  /// \param data The data, owned by the layout; may be nullptr.
  void set_layout_data(void* data);

  /// set_frame() with \a frame reduced to max_size() and placed by alignment();
  /// height for width included.
  /// \param frame The area to place the item in, in the coordinates of the
  /// layout's target view.
  void align_in_frame(gfx::Rect frame);

 protected:
  /// Hook: its sizes changed.
  /// \param children Whether the items of nested layouts are invalidated as
  /// well.
  virtual void layout_invalidated(bool children);
  /// Hook: it was added to layout().
  virtual void attached_to_layout();
  /// Hook: it was removed from \a layout.
  /// \param layout The layout the item was removed from.
  virtual void detached_from_layout(Layout* layout);
  /// Hook: a layout it is in was shown or hidden.
  /// \param shown true if the layout was shown, false if it was hidden.
  virtual void ancestor_visibility_changed(bool shown);

 private:
  friend class Layout;

  void set_layout(Layout* layout);

  Layout* layout_ = nullptr;
  void* layout_data_ = nullptr;
  // Its view while the view is in no target: handed over to Layout::add_view()
  // or take_view(), or taken out of the target when the item was removed.
  // Adding the item gives it to the target.
  std::unique_ptr<View> removed_view_;
};

}  // namespace ngui::layout
