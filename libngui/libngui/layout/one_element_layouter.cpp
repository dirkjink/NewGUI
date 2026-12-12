/*
 * Copyright 2006, Ingo Weinhold <bonefish@cs.tu-berlin.de>.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/layouter/OneElementLayouter.cpp
 * (commit b1d497bb69). NewGUI: sizes are pixel counts, so the smallest size
 * is 0 where Haiku starts at -1.
 */

#include <libngui/layout/private/one_element_layouter.hpp>

#include <algorithm>

#include <libngui/layout/layout_utils.hpp>

namespace ngui::layout::details {

class OneElementLayouter::MyLayoutInfo : public LayoutInfo {
 public:
  float size;

  MyLayoutInfo() : size(0) {}

  virtual float element_location(std::int32_t /* element*/) { return 0; }

  virtual float element_size(std::int32_t /* element*/) { return size; }
};

// constructor
OneElementLayouter::OneElementLayouter()
    : min_(0), max_(size_unlimited), preferred_(0) {}

// destructor
OneElementLayouter::~OneElementLayouter() {}

// AddConstraints
void OneElementLayouter::add_constraints(std::int32_t /* element*/,
                                         std::int32_t /* length*/, float min,
                                         float max, float preferred) {
  min_ = std::max(min_, min);
  max_ = std::min(max_, max);
  max_ = std::max(max_, min_);
  preferred_ = std::max(preferred_, preferred);
  preferred_ = std::max(preferred_, min_);
  preferred_ = std::min(preferred_, max_);
}

// set_weight
void OneElementLayouter::set_weight(std::int32_t /* element*/,
                                    float /* weight*/) {
  // not needed
}

// min_size
float OneElementLayouter::min_size() { return min_; }

// max_size
float OneElementLayouter::max_size() { return max_; }

// preferred_size
float OneElementLayouter::preferred_size() { return preferred_; }

// create_layout_info
std::unique_ptr<LayoutInfo> OneElementLayouter::create_layout_info() {
  return std::make_unique<MyLayoutInfo>();
}

// Layout
void OneElementLayouter::layout(LayoutInfo& layout_info, float size) {
  static_cast<MyLayoutInfo&>(layout_info).size = std::max(size, min_);
}

// clone_layouter
std::unique_ptr<Layouter> OneElementLayouter::clone_layouter() {
  auto layouter = std::make_unique<OneElementLayouter>();
  layouter->min_ = min_;
  layouter->max_ = max_;
  layouter->preferred_ = preferred_;

  return layouter;
}

}  // namespace ngui::layout::details
