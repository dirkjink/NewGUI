/*
 * Copyright 2010, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief AbstractLayout: a layout with explicit sizes, an alignment and a
/// frame.

#include <memory>

#include <libngui/export.hpp>
#include <libngui/layout/layout.hpp>

namespace ngui::layout {

/// A layout with explicit sizes, an alignment, a frame and visibility (Haiku's
/// BAbstractLayout), the base of the group and grid layouts. With an owner
/// these are the owner view's explicit sizes, frame and visibility; without one
/// the layout keeps its own.
class LIBNGUI_EXPORT AbstractLayout : public Layout {
 public:
  AbstractLayout();
  /// Destroys the layout.
  ~AbstractLayout() override;
  AbstractLayout(const AbstractLayout&) = delete;
  AbstractLayout& operator=(const AbstractLayout&) = delete;
  AbstractLayout(AbstractLayout&&) = delete;
  AbstractLayout& operator=(AbstractLayout&&) = delete;

  /// Explicit minimum over base_min_size().
  gfx::Size min_size() override;
  /// Explicit maximum over base_max_size().
  gfx::Size max_size() override;
  /// Explicit preferred size over base_preferred_size().
  gfx::Size preferred_size() override;
  /// Explicit alignment over base_alignment().
  layout::Alignment alignment() override;

  /// Sets the explicit minimum.
  void set_explicit_min_size(gfx::Size size) override;
  /// Sets the explicit maximum.
  void set_explicit_max_size(gfx::Size size) override;
  /// Sets the explicit preferred size.
  void set_explicit_preferred_size(gfx::Size size) override;
  /// Sets the explicit alignment.
  void set_explicit_alignment(layout::Alignment alignment) override;

  /// 0 × 0 by default.
  virtual gfx::Size base_min_size();
  /// Unlimited by default.
  virtual gfx::Size base_max_size();
  /// 0 × 0 by default.
  virtual gfx::Size base_preferred_size();
  /// Full width and height by default.
  virtual layout::Alignment base_alignment();

  /// The owner's frame, or its own.
  gfx::Rect frame() override;
  /// Moves the owner, or sets its own frame and lays out again.
  void set_frame(gfx::Rect frame) override;

  /// Whether the owner, or the layout, is shown.
  bool is_visible() override;
  /// Shows or hides the owner, or the layout.
  void set_visible(bool visible) override;

 protected:
  /// Switches between the owner's and its own data.
  void owner_changed(View* was) override;
  /// Shows or hides the owner with its ancestors.
  void ancestor_visibility_changed(bool shown) override;

 private:
  struct Proxy;
  struct DataProxy;
  struct ViewProxy;

  std::unique_ptr<Proxy> explicit_data_;
};

}  // namespace ngui::layout
