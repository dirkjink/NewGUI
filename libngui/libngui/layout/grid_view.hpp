// SPDX-FileCopyrightText: 2006-2010 Haiku, Inc. All rights reserved.
// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

// Ported from Haiku: headers/os/interface/GridView.h (commit b1d497bb69)

#pragma once

/// \file
/// \brief GridView: a view with a GridLayout.

#include <libngui/export.hpp>
#include <libngui/layout/grid_layout.hpp>
#include <libngui/view.hpp>

#include <memory>
#include <string_view>

namespace ngui::layout {

/// A view with a GridLayout (Haiku's BGridView), in the panel background color.
/// Only grid layouts can be set.
class LIBNGUI_EXPORT GridView : public View {
 public:
  /// A grid without a name.
  /// \param horizontal_spacing The space between columns, in logical pixels, or
  /// a spacing constant such as use_default_spacing.
  /// \param vertical_spacing The space between rows, in logical pixels, or a
  /// spacing constant.
  explicit GridView(float horizontal_spacing = use_default_spacing,
                    float vertical_spacing = use_default_spacing);
  /// A grid called \a name.
  /// \param name The view's name.
  /// \param horizontal_spacing The space between columns, in logical pixels, or
  /// a spacing constant such as use_default_spacing.
  /// \param vertical_spacing The space between rows, in logical pixels, or a
  /// spacing constant.
  explicit GridView(std::string_view name,
                    float horizontal_spacing = use_default_spacing,
                    float vertical_spacing = use_default_spacing);

  /// Takes only a GridLayout; nullptr for others.
  /// \param layout The new layout, taken over by the view. Another kind of
  /// layout is destroyed and the current one kept.
  /// \return The layout now owned by the view; nullptr if \a layout was no
  /// GridLayout.
  /// Unlike View::set_layout(), nullptr does not remove the layout: the view
  /// needs one (ADR-138: a refused object is destroyed).
  layout::Layout* set_layout(std::unique_ptr<layout::Layout> layout) override;
  /// Its layout.
  /// \return The grid layout, owned by the view; nullptr if it has none.
  [[nodiscard]] GridLayout* grid_layout();
  /// As above, for a view that is only read (ADR-162).
  /// \return The grid layout, owned by the view; nullptr if it has none.
  [[nodiscard]] const GridLayout* grid_layout() const;
};

}  // namespace ngui::layout
