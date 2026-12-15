/*
 * Copyright 2006-2010, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief GridView: a view with a GridLayout.

#include <memory>
#include <string_view>

#include <libngui/export.hpp>
#include <libngui/layout/grid_layout.hpp>
#include <libngui/view.hpp>

namespace ngui::layout {

/// A view with a GridLayout (Haiku's BGridView), in the panel background color.
/// Only grid layouts can be set.
class LIBNGUI_EXPORT GridView : public View {
 public:
  /// A grid without a name.
  GridView(float horizontal_spacing = use_default_spacing,
           float vertical_spacing = use_default_spacing);
  /// A grid called \a name.
  GridView(std::string_view name,
           float horizontal_spacing = use_default_spacing,
           float vertical_spacing = use_default_spacing);

  /// Takes only a GridLayout; nullptr for others.
  layout::Layout* set_layout(std::unique_ptr<layout::Layout> layout) override;
  /// Its layout.
  [[nodiscard]] GridLayout* grid_layout() const;
};

}  // namespace ngui::layout
