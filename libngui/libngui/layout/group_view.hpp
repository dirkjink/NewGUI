/*
 * Copyright 2006-2010, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <memory>
#include <string_view>

#include <libngui/export.hpp>
#include <libngui/layout/group_layout.hpp>
#include <libngui/view.hpp>

namespace ngui::layout {

/*! A view with a GroupLayout (Haiku's BGroupView), in the panel
    background color. Only group layouts can be set. */
class LIBNGUI_EXPORT GroupView : public View {
 public:
  GroupView(layout::Orientation orientation = layout::Orientation::horizontal,
            float spacing = use_default_spacing);
  /*!< A group without a name. */
  GroupView(std::string_view name,
            layout::Orientation orientation = layout::Orientation::horizontal,
            float spacing = use_default_spacing);
  /*!< A group called \a name. */
  ~GroupView() override;
  /*!< Destroys the view. */

  layout::Layout* set_layout(std::unique_ptr<layout::Layout> layout) override;
  /*!< Takes only a GroupLayout; nullptr for others. */
  GroupLayout* group_layout() const;
  /*!< Its layout. */
};

}  // namespace ngui::layout
