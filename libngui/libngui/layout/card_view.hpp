// SPDX-FileCopyrightText: 2006-2009 Haiku, Inc. All rights reserved.
// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

// Ported from Haiku: headers/os/interface/CardView.h (commit b1d497bb69)

#pragma once

/// \file
/// \brief CardView: a view with a CardLayout.

#include <libngui/export.hpp>
#include <libngui/layout/card_layout.hpp>
#include <libngui/view.hpp>

#include <memory>
#include <string_view>

namespace ngui::layout {

/// A view with a CardLayout (Haiku's BCardView), in the panel background color.
/// Only card layouts can be set.
class LIBNGUI_EXPORT CardView : public View {
 public:
  /// A card view called \a name.
  /// \param name The view's name; may be empty.
  explicit CardView(std::string_view name = "");

  /// Takes only a CardLayout; nullptr for others.
  /// \param layout The new layout; anything but a CardLayout (nullptr included)
  /// is destroyed and the old layout stays.
  /// \return The new layout, owned by the view; nullptr if \a layout is not a
  /// CardLayout.
  /// Unlike View::set_layout(), nullptr does not remove the layout: the view
  /// needs one (ADR-138: a refused object is destroyed).
  layout::Layout* set_layout(std::unique_ptr<layout::Layout> layout) override;
  /// Its layout.
  /// \return The view's CardLayout, owned by the view; nullptr if it has none.
  [[nodiscard]] CardLayout* card_layout();
  /// As above, for a view that is only read (ADR-162).
  /// \return The view's CardLayout, owned by the view; nullptr if it has none.
  [[nodiscard]] const CardLayout* card_layout() const;
};

}  // namespace ngui::layout
