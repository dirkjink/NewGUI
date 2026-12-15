/*
 * Copyright 2006-2010, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief GroupView: a view with a GroupLayout.

#include <memory>
#include <string_view>

#include <libngui/export.hpp>
#include <libngui/layout/group_layout.hpp>
#include <libngui/view.hpp>

namespace ngui::layout {

/// A view with a GroupLayout (Haiku's BGroupView), in the panel background
/// color. Only group layouts can be set.
class LIBNGUI_EXPORT GroupView : public View {
 public:
  /// A group without a name.
  GroupView(layout::Orientation orientation = layout::Orientation::horizontal,
            float spacing = use_default_spacing);
  /// A group called \a name.
  GroupView(std::string_view name,
            layout::Orientation orientation = layout::Orientation::horizontal,
            float spacing = use_default_spacing);

  /// Takes only a GroupLayout; nullptr for others.
  layout::Layout* set_layout(std::unique_ptr<layout::Layout> layout) override;
  /// Its layout.
  [[nodiscard]] GroupLayout* group_layout() const;
};

}  // namespace ngui::layout
