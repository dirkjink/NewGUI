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
/// the layout keeps its own. NewGUI: the explicit sizes and alignment set
/// before the layout has an owner go to its first owner where the owner has
/// none of its own (Haiku dropped them); its visibility does not.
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
  /// \return The minimum size, in logical pixels.
  gfx::Size min_size() override;
  /// Explicit maximum over base_max_size().
  /// \return The maximum size, in logical pixels.
  gfx::Size max_size() override;
  /// Explicit preferred size over base_preferred_size().
  /// \return The preferred size, in logical pixels.
  gfx::Size preferred_size() override;
  /// Explicit alignment over base_alignment().
  /// \return The alignment.
  layout::Alignment alignment() override;

  /// Sets the explicit minimum; a change invalidates the layout (through the
  /// owner, if it has one).
  /// \param size The explicit minimum, in logical pixels.
  void set_explicit_min_size(gfx::Size size) override;
  /// Sets the explicit maximum; a change invalidates the layout.
  /// \param size The explicit maximum, in logical pixels.
  void set_explicit_max_size(gfx::Size size) override;
  /// Sets the explicit preferred size; a change invalidates the layout.
  /// \param size The explicit preferred size, in logical pixels.
  void set_explicit_preferred_size(gfx::Size size) override;
  /// Sets the explicit alignment; a change invalidates the layout.
  /// \param alignment The explicit alignment.
  void set_explicit_alignment(layout::Alignment alignment) override;

  /// 0 × 0 by default.
  /// \return The minimum size the layout's items need, in logical pixels.
  virtual gfx::Size base_min_size();
  /// Unlimited by default.
  /// \return The maximum size the layout's items allow, in logical pixels.
  virtual gfx::Size base_max_size();
  /// 0 × 0 by default.
  /// \return The size the layout's items prefer, in logical pixels.
  virtual gfx::Size base_preferred_size();
  /// Full width and height by default.
  /// \return The alignment without an explicit one.
  virtual layout::Alignment base_alignment();

  /// The owner's frame, or its own.
  /// \return The owner's frame in its parent's coordinates, or the layout's
  /// own frame without an owner.
  gfx::Rect frame() override;
  /// Moves the owner, or sets its own frame and lays out again.
  /// \param frame The new frame; with an owner in its parent's coordinates.
  void set_frame(gfx::Rect frame) override;

  /// Whether the owner, or the layout, is shown.
  /// \return true if the owner, or the layout without one, is visible.
  bool is_visible() override;
  /// Shows or hides the owner, or the layout.
  /// \param visible true to show, false to hide.
  void set_visible(bool visible) override;

 protected:
  /// Switches between the owner's and its own data; from its own to the
  /// owner's, it hands its explicit sizes and alignment on (see the class).
  /// \param was The previous owner; nullptr if there was none.
  void owner_changed(View* was) override;
  /// Shows or hides the owner with its ancestors.
  /// \param shown true if the ancestors were shown, false if hidden.
  void ancestor_visibility_changed(bool shown) override;

 private:
  struct Proxy;
  struct DataProxy;
  struct ViewProxy;

  std::unique_ptr<Proxy> explicit_data_;
};

}  // namespace ngui::layout
