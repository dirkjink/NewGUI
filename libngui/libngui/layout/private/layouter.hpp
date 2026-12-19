/*
 * Copyright 2006, Haiku Inc.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/layouter/Layouter.h (commit
 * b1d497bb69). Internal to the layout engine (module G10).
 *
 * NewGUI: sizes are pixel counts (ngui/LayoutUtils.h); the layouters
 * return unique_ptr instead of raw pointers and take the layout info by
 * reference.
 */
#pragma once

#include <cstdint>
#include <memory>

namespace ngui::layout::details {

// The result of Layouter::layout(): where each element lies along one axis.
class LayoutInfo {
 public:
  LayoutInfo();
  virtual ~LayoutInfo();
  LayoutInfo(const LayoutInfo&) = delete;
  LayoutInfo& operator=(const LayoutInfo&) = delete;
  LayoutInfo(LayoutInfo&&) = delete;
  LayoutInfo& operator=(LayoutInfo&&) = delete;

  virtual float element_location(std::int32_t element) = 0;
  virtual float element_size(std::int32_t element) = 0;
  virtual float element_range_size(std::int32_t position, std::int32_t length);
};

// Distributes a size along one axis over elements with constraints on
// single elements or ranges of them (min, max, preferred) and weights.
class Layouter {
 public:
  Layouter();
  virtual ~Layouter();
  Layouter(const Layouter&) = delete;
  Layouter& operator=(const Layouter&) = delete;
  Layouter(Layouter&&) = delete;
  Layouter& operator=(Layouter&&) = delete;

  virtual void add_constraints(std::int32_t element, std::int32_t length,
                               float min, float max, float preferred) = 0;
  virtual void set_weight(std::int32_t element, float weight) = 0;

  virtual float min_size() = 0;
  virtual float max_size() = 0;
  virtual float preferred_size() = 0;

  [[nodiscard]] virtual std::unique_ptr<LayoutInfo> create_layout_info() = 0;

  virtual void layout(LayoutInfo& layout_info, float size) = 0;

  [[nodiscard]] virtual std::unique_ptr<Layouter> clone_layouter() = 0;
};

// NewGUI: a size as the layouters count it, whole pixels from 0 to
// size_unlimited. Larger sizes (FLT_MAX meant as "no limit") count as
// size_unlimited, negative ones as 0, NaN as \a not_a_number; Haiku cast to
// int32, which is undefined from 2^31 on.
std::int32_t layouter_size(float size, std::int32_t not_a_number = 0);

// NewGUI: a spacing as the layouters count it, whole pixels from
// -size_unlimited to size_unlimited (negative spacing overlaps the elements,
// as in Haiku); NaN counts as 0.
std::int32_t layouter_spacing(float spacing);

// NewGUI: a weight as the layouters use it, 0 or more: negative weights and
// NaN count as 0, infinity as the largest float. Haiku converted infinite
// and NaN weights to integers (undefined).
float layouter_weight(float weight);

// NewGUI: how often a layout's do_layout() lays out anew when frame hooks of
// its items keep adding or removing items.
inline constexpr std::int32_t max_layout_passes = 3;

}  // namespace ngui::layout::details
