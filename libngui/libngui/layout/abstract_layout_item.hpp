/*
 * Copyright 2006-2010, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <libngui/export.hpp>
#include <libngui/layout/layout_item.hpp>
#include <libngui/layout/layout_utils.hpp>

namespace ngui::layout {

/*! A layout item that keeps explicit sizes and an explicit alignment and
    composes them with base values (Haiku's BAbstractLayoutItem):
    min_size() is the explicit minimum where set, base_min_size() elsewhere. */
class LIBNGUI_EXPORT AbstractLayoutItem : public LayoutItem {
 public:
  AbstractLayoutItem();
  ~AbstractLayoutItem() override;
  /*!< Destroys the item. */

  gfx::Size min_size() override;
  /*!< Explicit minimum over base_min_size(). */
  gfx::Size max_size() override;
  /*!< Explicit maximum over base_max_size(). */
  gfx::Size preferred_size() override;
  /*!< Explicit preferred size over
       base_preferred_size(). */
  layout::Alignment alignment() override;
  /*!< Explicit alignment over base_alignment(). */

  void set_explicit_min_size(gfx::Size size) override;
  /*!< Sets the explicit minimum. */
  void set_explicit_max_size(gfx::Size size) override;
  /*!< Sets the explicit maximum. */
  void set_explicit_preferred_size(gfx::Size size) override;
  /*!< Sets the explicit preferred size. */
  void set_explicit_alignment(layout::Alignment alignment) override;
  /*!< Sets the explicit alignment. */

  virtual gfx::Size base_min_size();
  /*!< 0 × 0 by default. */
  virtual gfx::Size base_max_size();
  /*!< Unlimited by default. */
  virtual gfx::Size base_preferred_size();
  /*!< 0 × 0 by default. */
  virtual layout::Alignment base_alignment();
  /*!< Centered by default. */

 private:
  gfx::Size min_size_ = unset_size;
  gfx::Size max_size_ = unset_size;
  gfx::Size preferred_size_ = unset_size;
  layout::Alignment alignment_;
};

}  // namespace ngui::layout
