// SPDX-FileCopyrightText: 2006-2009 Haiku, Inc. All rights reserved.
// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

/// \file
/// \brief CardLayout: shows one of its items at a time.

#include <libngui/export.hpp>
#include <libngui/layout/abstract_layout.hpp>

#include <cstdint>

namespace ngui::layout {

/// Shows one of its items at a time, in the whole layout area (Haiku's
/// CardLayout): the pages of a wizard or of tabs. Its sizes are those of all
/// items together, so that switching pages does not resize the window. The
/// first item added is shown.
class LIBNGUI_EXPORT CardLayout : public AbstractLayout {
 public:
  CardLayout();

  /// The item shown, or nullptr.
  /// \return The visible item, owned by the layout; nullptr if none is shown.
  [[nodiscard]] LayoutItem* visible_item();
  /// As above, for a layout that is only read (ADR-162).
  /// \return The visible item, owned by the layout; nullptr if none is shown.
  [[nodiscard]] const LayoutItem* visible_item() const;
  /// Its index, or -1.
  /// \return The index of the visible item, from 0; -1 if none is shown.
  [[nodiscard]] std::int32_t visible_index() const;
  /// Shows item \a index (none if out of range).
  /// \param index The index of the item to show, from 0; out of range hides the
  /// visible item and shows none.
  void set_visible_item(std::int32_t index);
  /// Shows \a item, which must be an item of the layout, or none for nullptr.
  /// \param item The item to show, not owned; nullptr hides the visible item.
  /// An item that is not in the layout is ignored.
  void set_visible_item(LayoutItem* item);

  /// The largest minimum of the items.
  /// \return The largest minimum width and height of the items.
  gfx::Size base_min_size() override;
  /// The smallest maximum, at least the minimum.
  /// \return The smallest maximum width and height of the items, at least
  /// base_min_size().
  gfx::Size base_max_size() override;
  /// The largest preferred size, within the limits.
  /// \return The largest preferred width and height of the items, between
  /// base_min_size() and base_max_size().
  gfx::Size base_preferred_size() override;
  /// Full width and height.
  /// \return HorizontalAlignment::use_full_width and
  /// VerticalAlignment::use_full_height: the visible item fills the layout
  /// area.
  layout::Alignment base_alignment() override;

  /// Whether an item has height for width.
  /// \return true if at least one item has height for width, false otherwise.
  bool has_height_for_width() override;
  /// The heights of all items for \a width.
  /// \param width The width to compute the heights for, in logical pixels.
  /// \param min Receives the largest minimum height of the items; may be
  /// nullptr.
  /// \param max Receives the smallest maximum height, at least \a min; may be
  /// nullptr.
  /// \param preferred Receives the largest preferred height, between \a min and
  /// \a max; may be nullptr.
  void get_height_for_width(float width, float* min, float* max,
                            float* preferred) override;

 protected:
  /// Drops the computed sizes.
  /// \param children Whether the items were invalidated as well; ignored.
  void layout_invalidated(bool children) override;
  /// Places the visible item.
  void do_layout() override;

  /// Shows the first item, hides the others.
  /// \param item The new item, owned by the layout.
  /// \param at_index Its index, from 0; ignored.
  /// \return Always true: every item is kept.
  bool item_added(LayoutItem* item, std::int32_t at_index) override;
  /// Shows none if the visible one is removed.
  /// \param item The removed item.
  /// \param from_index The index it had, from 0; ignored.
  void item_removed(LayoutItem* item, std::int32_t from_index) override;

 private:
  void validate_min_max();

  gfx::Size min_;
  gfx::Size max_;
  gfx::Size preferred_;
  LayoutItem* visible_item_{nullptr};
  bool min_max_valid_{false};
};

}  // namespace ngui::layout
