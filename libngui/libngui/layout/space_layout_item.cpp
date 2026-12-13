/*
 * Copyright 2010, Haiku, Inc.
 * Copyright 2006, Ingo Weinhold <bonefish@cs.tu-berlin.de>.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/SpaceLayoutItem.cpp (commit
 * b1d497bb69), without archiving. Sizes are pixel counts: Haiku's -1 (no
 * pixel) is 0. The spacing constants are resolved when the sizes are asked
 * for, not in the constructor, so that they follow the look and the font.
 */

#include <libngui/layout/space_layout_item.hpp>

#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout_utils.hpp>

#include <memory>

namespace ngui::layout {

namespace {

gfx::Size compose_spacing(gfx::Size size) {
  return {LayoutUtils::compose_spacing(size.w),
          LayoutUtils::compose_spacing(size.h)};
}

}  // namespace

SpaceLayoutItem::SpaceLayoutItem(gfx::Size min_size, gfx::Size max_size,
                                 gfx::Size preferred_size,
                                 layout::Alignment alignment)
    : min_size_(min_size),
      max_size_(max_size),
      preferred_size_(preferred_size),
      alignment_(alignment) {}

SpaceLayoutItem::~SpaceLayoutItem() = default;

std::unique_ptr<SpaceLayoutItem> SpaceLayoutItem::create_glue() {
  return std::make_unique<SpaceLayoutItem>(
      gfx::Size{0, 0}, gfx::Size{size_unlimited, size_unlimited},
      gfx::Size{0, 0},
      layout::Alignment{.horizontal = layout::HorizontalAlignment::center,
                        .vertical = layout::VerticalAlignment::middle});
}

std::unique_ptr<SpaceLayoutItem> SpaceLayoutItem::create_horizontal_strut(
    float width) {
  return std::make_unique<SpaceLayoutItem>(
      gfx::Size{width, 0}, gfx::Size{width, size_unlimited},
      gfx::Size{width, 0},
      layout::Alignment{.horizontal = layout::HorizontalAlignment::center,
                        .vertical = layout::VerticalAlignment::middle});
}

std::unique_ptr<SpaceLayoutItem> SpaceLayoutItem::create_vertical_strut(
    float height) {
  return std::make_unique<SpaceLayoutItem>(
      gfx::Size{0, height}, gfx::Size{size_unlimited, height},
      gfx::Size{0, height},
      layout::Alignment{.horizontal = layout::HorizontalAlignment::center,
                        .vertical = layout::VerticalAlignment::middle});
}

gfx::Size SpaceLayoutItem::min_size() { return compose_spacing(min_size_); }

gfx::Size SpaceLayoutItem::max_size() { return compose_spacing(max_size_); }

gfx::Size SpaceLayoutItem::preferred_size() {
  return compose_spacing(preferred_size_);
}

layout::Alignment SpaceLayoutItem::alignment() { return alignment_; }

void SpaceLayoutItem::set_explicit_min_size(gfx::Size size) {
  if (LayoutUtils::is_set(size.w)) {
    min_size_.w = size.w;
  }
  if (LayoutUtils::is_set(size.h)) {
    min_size_.h = size.h;
  }

  invalidate_layout();
}

void SpaceLayoutItem::set_explicit_max_size(gfx::Size size) {
  if (LayoutUtils::is_set(size.w)) {
    max_size_.w = size.w;
  }
  if (LayoutUtils::is_set(size.h)) {
    max_size_.h = size.h;
  }

  invalidate_layout();
}

void SpaceLayoutItem::set_explicit_preferred_size(gfx::Size size) {
  if (LayoutUtils::is_set(size.w)) {
    preferred_size_.w = size.w;
  }
  if (LayoutUtils::is_set(size.h)) {
    preferred_size_.h = size.h;
  }

  invalidate_layout();
}

void SpaceLayoutItem::set_explicit_alignment(layout::Alignment alignment) {
  if (alignment.horizontal != layout::HorizontalAlignment::unset) {
    alignment_.horizontal = alignment.horizontal;
  }
  if (alignment.vertical != layout::VerticalAlignment::unset) {
    alignment_.vertical = alignment.vertical;
  }

  invalidate_layout();
}

bool SpaceLayoutItem::is_visible() { return visible_; }

void SpaceLayoutItem::set_visible(bool visible) { visible_ = visible; }

gfx::Rect SpaceLayoutItem::frame() { return frame_; }

void SpaceLayoutItem::set_frame(gfx::Rect frame) { frame_ = frame; }

}  // namespace ngui::layout
