/*
 * Copyright 2010, Haiku, Inc.
 * Copyright 2006, Ingo Weinhold <bonefish@cs.tu-berlin.de>.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/AbstractLayoutItem.cpp (commit
 * b1d497bb69), without archiving. preferred_size() composes the explicit
 * preferred size; Haiku composed the explicit maximum there.
 */

#include <libngui/layout/abstract_layout_item.hpp>

#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout_utils.hpp>

namespace ngui::layout {

AbstractLayoutItem::AbstractLayoutItem() = default;

AbstractLayoutItem::~AbstractLayoutItem() = default;

gfx::Size AbstractLayoutItem::min_size() {
  return LayoutUtils::compose_size(min_size_, base_min_size());
}

gfx::Size AbstractLayoutItem::max_size() {
  return LayoutUtils::compose_size(max_size_, base_max_size());
}

gfx::Size AbstractLayoutItem::preferred_size() {
  return LayoutUtils::compose_size(preferred_size_, base_preferred_size());
}

layout::Alignment AbstractLayoutItem::alignment() {
  return LayoutUtils::compose_alignment(alignment_, base_alignment());
}

void AbstractLayoutItem::set_explicit_min_size(gfx::Size size) {
  min_size_ = size;
}

void AbstractLayoutItem::set_explicit_max_size(gfx::Size size) {
  max_size_ = size;
}

void AbstractLayoutItem::set_explicit_preferred_size(gfx::Size size) {
  preferred_size_ = size;
}

void AbstractLayoutItem::set_explicit_alignment(layout::Alignment alignment) {
  alignment_ = alignment;
}

gfx::Size AbstractLayoutItem::base_min_size() { return {0, 0}; }

gfx::Size AbstractLayoutItem::base_max_size() {
  return {size_unlimited, size_unlimited};
}

gfx::Size AbstractLayoutItem::base_preferred_size() { return {0, 0}; }

layout::Alignment AbstractLayoutItem::base_alignment() {
  return {.horizontal = layout::HorizontalAlignment::center,
          .vertical = layout::VerticalAlignment::middle};
}

}  // namespace ngui::layout
