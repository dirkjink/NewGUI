/*
 * Copyright 2006-2009, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <libngui/export.hpp>
#include <libngui/layout/abstract_layout.hpp>

namespace ngui::layout {

/*! Shows one of its items at a time, in the whole layout area (Haiku's
    CardLayout): the pages of a wizard or of tabs. Its sizes are those of
    all items together, so that switching pages does not resize the
    window. The first item added is shown. */
class LIBNGUI_EXPORT CardLayout : public AbstractLayout {
 public:
  CardLayout();
  ~CardLayout() override;
  /*!< Destroys the layout. */

  LayoutItem* visible_item() const;
  /*!< The item shown, or nullptr. */
  std::int32_t visible_index() const;
  /*!< Its index, or -1. */
  void set_visible_item(std::int32_t index);
  /*!< Shows item \a index (none if out of range). */
  void set_visible_item(LayoutItem* item);
  /*!< Shows \a item, which must be an item of the
       layout, or none for nullptr. */

  gfx::Size base_min_size() override;
  /*!< The largest minimum of the items. */
  gfx::Size base_max_size() override;
  /*!< The smallest maximum, at least the minimum. */
  gfx::Size base_preferred_size() override;
  /*!< The largest preferred size, within the limits. */
  layout::Alignment base_alignment() override;
  /*!< Full width and height. */

  bool has_height_for_width() override;
  /*!< Whether an item has height for width. */
  void get_height_for_width(float width, float* min, float* max,
                            float* preferred) override;
  /*!< The heights of all items for \a width. */

 protected:
  void layout_invalidated(bool children) override;
  /*!< Drops the computed sizes. */
  void do_layout() override;
  /*!< Places the visible item. */

  bool item_added(LayoutItem* item, std::int32_t at_index) override;
  /*!< Shows the first item, hides the others. */
  void item_removed(LayoutItem* item, std::int32_t from_index) override;
  /*!< Shows none if the visible one is removed. */

 private:
  void validate_min_max();

  gfx::Size min_;
  gfx::Size max_;
  gfx::Size preferred_;
  LayoutItem* visible_item_;
  bool min_max_valid_;
};

}  // namespace ngui::layout
