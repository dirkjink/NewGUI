// SPDX-FileCopyrightText: 2010 Haiku, Inc.
// SPDX-FileCopyrightText: 2006 Ingo Weinhold <bonefish@cs.tu-berlin.de>
// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

// Ported from Haiku: src/kits/interface/GroupView.cpp, GridView.cpp and
// CardView.cpp (commit b1d497bb69), without archiving. AdoptSystemColors() is
// the panel background as view color.

#include <libngui/interface_defs.hpp>
#include <libngui/layout/card_layout.hpp>
#include <libngui/layout/card_view.hpp>
#include <libngui/layout/grid_layout.hpp>
#include <libngui/layout/grid_view.hpp>
#include <libngui/layout/group_layout.hpp>
#include <libngui/layout/group_view.hpp>
#include <libngui/layout/layout.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/view.hpp>

#include <memory>
#include <utility>

namespace ngui::layout {

GroupView::GroupView(layout::Orientation orientation, float spacing)
    : GroupView("", orientation, spacing) {}

GroupView::GroupView(std::string_view name, layout::Orientation orientation,
                     float spacing)
    : View(name, ViewFlags()) {
  set_view_color(look::ColorRole::panel_background);
  View::set_layout(std::make_unique<GroupLayout>(orientation, spacing));
}

layout::Layout* GroupView::set_layout(std::unique_ptr<layout::Layout> layout) {
  // only BGroupLayouts are allowed
  if (dynamic_cast<GroupLayout*>(layout.get()) == nullptr) {
    return nullptr;
  }

  return View::set_layout(std::move(layout));
}

GroupLayout* GroupView::group_layout() {
  return dynamic_cast<GroupLayout*>(get_layout());
}

const GroupLayout* GroupView::group_layout() const {
  return dynamic_cast<const GroupLayout*>(get_layout());
}

GridView::GridView(float horizontal_spacing, float vertical_spacing)
    : GridView("", horizontal_spacing, vertical_spacing) {}

GridView::GridView(std::string_view name, float horizontal_spacing,
                   float vertical_spacing)
    : View(name, ViewFlags()) {
  set_view_color(look::ColorRole::panel_background);
  View::set_layout(
      std::make_unique<GridLayout>(horizontal_spacing, vertical_spacing));
}

layout::Layout* GridView::set_layout(std::unique_ptr<layout::Layout> layout) {
  // only BGridLayouts are allowed
  if (dynamic_cast<GridLayout*>(layout.get()) == nullptr) {
    return nullptr;
  }

  return View::set_layout(std::move(layout));
}

GridLayout* GridView::grid_layout() {
  return dynamic_cast<GridLayout*>(get_layout());
}

const GridLayout* GridView::grid_layout() const {
  return dynamic_cast<const GridLayout*>(get_layout());
}

CardView::CardView(std::string_view name) : View(name, ViewFlags()) {
  set_view_color(look::ColorRole::panel_background);
  View::set_layout(std::make_unique<CardLayout>());
}

layout::Layout* CardView::set_layout(std::unique_ptr<layout::Layout> layout) {
  if (dynamic_cast<CardLayout*>(layout.get()) == nullptr) {
    return nullptr;
  }

  return View::set_layout(std::move(layout));
}

CardLayout* CardView::card_layout() {
  return dynamic_cast<CardLayout*>(get_layout());
}

const CardLayout* CardView::card_layout() const {
  return dynamic_cast<const CardLayout*>(get_layout());
}

}  // namespace ngui::layout
