/*
 * Copyright 2006-2009, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief CardView: a view with a CardLayout.

#include <memory>
#include <string_view>

#include <libngui/export.hpp>
#include <libngui/layout/card_layout.hpp>
#include <libngui/view.hpp>

namespace ngui::layout {

/// A view with a CardLayout (Haiku's BCardView), in the panel background color.
/// Only card layouts can be set.
class LIBNGUI_EXPORT CardView : public View {
 public:
  /// A card view called \a name.
  CardView(std::string_view name = "");

  /// Takes only a CardLayout; nullptr for others.
  layout::Layout* set_layout(std::unique_ptr<layout::Layout> layout) override;
  /// Its layout.
  [[nodiscard]] CardLayout* card_layout() const;
};

}  // namespace ngui::layout
