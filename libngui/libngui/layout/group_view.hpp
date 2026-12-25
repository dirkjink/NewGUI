// SPDX-FileCopyrightText: 2006-2010 Haiku, Inc. All rights reserved.
// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

// Ported from Haiku: headers/os/interface/GroupView.h (commit b1d497bb69)

#pragma once

/// \file
/// \brief GroupView: a view with a GroupLayout.

#include <libngui/export.hpp>
#include <libngui/layout/group_layout.hpp>
#include <libngui/view.hpp>

#include <memory>
#include <string_view>

namespace ngui::layout {

/// A view with a GroupLayout (Haiku's BGroupView), in the panel background
/// color. Only group layouts can be set.
class LIBNGUI_EXPORT GroupView : public View {
 public:
  /// A group without a name.
  /// \param orientation horizontal for a row, vertical for a column.
  /// \param spacing The space between the items, in logical pixels, or a
  /// spacing constant such as use_default_spacing for the look's item spacing.
  explicit GroupView(
      layout::Orientation orientation = layout::Orientation::horizontal,
      float spacing = use_default_spacing);
  /// A group called \a name.
  /// \param name The view's name; may be empty.
  /// \param orientation horizontal for a row, vertical for a column.
  /// \param spacing The space between the items, in logical pixels, or a
  /// spacing constant such as use_default_spacing for the look's item spacing.
  explicit GroupView(
      std::string_view name,
      layout::Orientation orientation = layout::Orientation::horizontal,
      float spacing = use_default_spacing);

  /// Takes only a GroupLayout; nullptr for others.
  /// \param layout The new layout; anything but a GroupLayout (nullptr
  /// included) is destroyed and the old layout stays.
  /// \return The new layout, owned by the view; nullptr if \a layout is not a
  /// GroupLayout.
  /// Unlike View::set_layout(), nullptr does not remove the layout: the view
  /// needs one (ADR-138: a refused object is destroyed).
  layout::Layout* set_layout(std::unique_ptr<layout::Layout> layout) override;
  /// Its layout.
  /// \return The view's GroupLayout, owned by the view; nullptr if it has none.
  [[nodiscard]] GroupLayout* group_layout();
  /// As above, for a view that is only read (ADR-162).
  /// \return The view's GroupLayout, owned by the view; nullptr if it has none.
  [[nodiscard]] const GroupLayout* group_layout() const;
};

}  // namespace ngui::layout
