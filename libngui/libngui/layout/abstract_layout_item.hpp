/*
 * Copyright 2006-2010, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief AbstractLayoutItem: a layout item with explicit sizes and alignment.

#include <libngui/export.hpp>
#include <libngui/layout/layout_item.hpp>
#include <libngui/layout/layout_utils.hpp>

namespace ngui::layout {

/// A layout item that keeps explicit sizes and an explicit alignment and
/// composes them with base values (Haiku's BAbstractLayoutItem): min_size() is
/// the explicit minimum where set, base_min_size() elsewhere.
class LIBNGUI_EXPORT AbstractLayoutItem : public LayoutItem {
 public:
  AbstractLayoutItem();

  /// Explicit minimum over base_min_size().
  /// \return The minimum in logical pixels: the explicit minimum, its unset
  /// parts from base_min_size().
  gfx::Size min_size() override;
  /// Explicit maximum over base_max_size().
  /// \return The maximum in logical pixels: the explicit maximum, its unset
  /// parts from base_max_size().
  gfx::Size max_size() override;
  /// Explicit preferred size over base_preferred_size().
  /// \return The preferred size in logical pixels: the explicit one, its unset
  /// parts from base_preferred_size().
  gfx::Size preferred_size() override;
  /// Explicit alignment over base_alignment().
  /// \return The explicit alignment, its unset parts from base_alignment().
  layout::Alignment alignment() override;

  /// Sets the explicit minimum; a change invalidates the layout.
  /// \param size The minimum in logical pixels; a part that is size_unset falls
  /// back to base_min_size(), unset_size clears it.
  void set_explicit_min_size(gfx::Size size) override;
  /// Sets the explicit maximum; a change invalidates the layout.
  /// \param size The maximum in logical pixels; a part that is size_unset falls
  /// back to base_max_size(), unset_size clears it.
  void set_explicit_max_size(gfx::Size size) override;
  /// Sets the explicit preferred size; a change invalidates the layout.
  /// \param size The preferred size in logical pixels; a part that is
  /// size_unset falls back to base_preferred_size(), unset_size clears it.
  void set_explicit_preferred_size(gfx::Size size) override;
  /// Sets the explicit alignment; a change invalidates the layout.
  /// \param alignment The alignment; unset parts fall back to base_alignment().
  void set_explicit_alignment(layout::Alignment alignment) override;

  /// 0 × 0 by default.
  /// \return The minimum when none is set explicitly, in logical pixels.
  virtual gfx::Size base_min_size();
  /// Unlimited by default.
  /// \return The maximum when none is set explicitly, in logical pixels;
  /// size_unlimited in both directions by default.
  virtual gfx::Size base_max_size();
  /// 0 × 0 by default.
  /// \return The preferred size when none is set explicitly, in logical pixels.
  virtual gfx::Size base_preferred_size();
  /// Centered by default.
  /// \return The alignment when none is set explicitly.
  virtual layout::Alignment base_alignment();

 private:
  gfx::Size min_size_ = unset_size;
  gfx::Size max_size_ = unset_size;
  gfx::Size preferred_size_ = unset_size;
  layout::Alignment alignment_;
};

}  // namespace ngui::layout
