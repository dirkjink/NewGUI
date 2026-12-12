/*
 * Copyright 2006-2009, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <memory>
#include <string_view>

#include <libngui/export.hpp>
#include <libngui/layout/card_layout.hpp>
#include <libngui/view.hpp>

namespace ngui::layout {

/*! A view with a CardLayout (Haiku's BCardView), in the panel background
    color. Only card layouts can be set. */
class LIBNGUI_EXPORT CardView : public View {
 public:
  CardView(std::string_view name = "");
  /*!< A card view called \a name. */
  ~CardView() override;
  /*!< Destroys the view. */

  layout::Layout* set_layout(std::unique_ptr<layout::Layout> layout) override;
  /*!< Takes only a CardLayout; nullptr for others. */
  CardLayout* card_layout() const;
  /*!< Its layout. */
};

}  // namespace ngui::layout
