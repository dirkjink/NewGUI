/*
 * Copyright 2006, Ingo Weinhold <bonefish@cs.tu-berlin.de>.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/layouter/SimpleLayouter.cpp (commit
 * b1d497bb69). Haiku counts the pixels internally and converts at the
 * interface ("+ 1" in add_constraints() and layout(), "- 1" in the sizes it
 * returns); NewGUI's sizes are pixel counts already, so these are gone.
 * BList became std::vector. The sum of the minimums stays at size_unlimited
 * as that of the maximums does, and spacings, locations and the space to
 * share are counted in 64 bits: sizes and spacings of size_unlimited left
 * the 32 bits Haiku counts in.
 */

#include <libngui/layout/private/simple_layouter.hpp>

#include <libngui/layout/layout_utils.hpp>
#include <libngui/layout/private/layouter.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

namespace ngui::layout::details {

class SimpleLayouter::ElementLayoutInfo {
 public:
  std::int32_t size{0};
  // NewGUI: 64 bits; sizes and spacings of up to size_unlimited each add
  // up beyond 32
  std::int64_t location{0};

  ElementLayoutInfo() = default;
};

class SimpleLayouter::ElementInfo {
 public:
  std::int32_t index;
  std::int32_t min;
  std::int32_t max;
  std::int32_t preferred;
  float weight;
  std::int64_t temp_weight;

  ElementInfo()
      : index(0),
        min(0),
        max(static_cast<std::int32_t>(size_unlimited)),
        preferred(0),
        weight(1),
        temp_weight(0) {}

  explicit ElementInfo(int element_index)
      : index(element_index),
        min(0),
        max(static_cast<std::int32_t>(size_unlimited)),
        preferred(0),
        weight(1),
        temp_weight(0) {}

  void assign(const ElementInfo& info) {
    min = info.min;
    max = info.max;
    preferred = info.preferred;
    weight = info.weight;
    temp_weight = info.temp_weight;
  }
};

class SimpleLayouter::MyLayoutInfo : public LayoutInfo {
 public:
  std::int32_t size{0};
  std::vector<ElementLayoutInfo> elements;
  std::int32_t element_count;

  explicit MyLayoutInfo(std::int32_t count)
      : elements(static_cast<std::size_t>(count)), element_count(count) {}

  float element_location(std::int32_t element) override {
    if (element < 0 || element >= element_count) {
      // error
      return 0;
    }

    return static_cast<float>(
        elements[static_cast<std::size_t>(element)].location);
  }

  float element_size(std::int32_t element) override {
    if (element < 0 || element >= element_count) {
      // error
      return 0;
    }

    return static_cast<float>(elements[static_cast<std::size_t>(element)].size);
  }
};

SimpleLayouter::SimpleLayouter(std::int32_t element_count, float spacing)
    : element_count_(element_count),
      // NewGUI: NaN and huge spacings are not converted (undefined)
      spacing_(layouter_spacing(spacing)),
      elements_(static_cast<std::size_t>(element_count)),

      max_(static_cast<std::int32_t>(size_unlimited)) {
  for (int i = 0; i < element_count; i++) {
    elements_[static_cast<std::size_t>(i)].index = i;
  }
}

SimpleLayouter::~SimpleLayouter() = default;

void SimpleLayouter::add_constraints(std::int32_t element, std::int32_t length,
                                     float requested_min, float requested_max,
                                     float /* _preferred*/) {
  if (element < 0 || element >= element_count_) {
    // error
    return;
  }
  if (length != 1) {
    // error
    return;
  }

  // NewGUI: within [0, size_unlimited]; NaN sets no limit
  const std::int32_t min = layouter_size(requested_min);
  const std::int32_t max =
      layouter_size(requested_max, static_cast<std::int32_t>(size_unlimited));

  ElementInfo& info = elements_[static_cast<std::size_t>(element)];
  info.min = std::max(info.min, min);
  info.max = std::min(info.max, max);
  info.preferred = std::max(info.min, min);

  min_max_valid_ = false;
}

void SimpleLayouter::set_weight(std::int32_t element, float weight) {
  if (element < 0 || element >= element_count_) {
    // error
    return;
  }

  // NewGUI: NaN and infinite weights were converted to int64 (undefined)
  elements_[static_cast<std::size_t>(element)].weight = layouter_weight(weight);
}

float SimpleLayouter::min_size() {
  validate_min_max();
  return static_cast<float>(min_);
}

float SimpleLayouter::max_size() {
  validate_min_max();
  return static_cast<float>(max_);
}

float SimpleLayouter::preferred_size() {
  validate_min_max();
  return static_cast<float>(preferred_);
}

std::unique_ptr<LayoutInfo> SimpleLayouter::create_layout_info() {
  return std::make_unique<MyLayoutInfo>(element_count_);
}

void SimpleLayouter::layout(LayoutInfo& layout_info, float requested_size) {
  const std::int32_t size = layouter_size(requested_size);

  layout_info_ = dynamic_cast<MyLayoutInfo*>(&layout_info);

  validate_min_max();

  if (element_count_ == 0) {
    return;
  }

  layout_info_->size = std::max(size, min_);

  // layout the elements
  if (layout_info_->size >= max_) {
    layout_max();
  } else {
    layout_standard();
  }

  // set locations
  std::int64_t location = 0;
  for (int i = 0; i < element_count_; i++) {
    layout_info_->elements[static_cast<std::size_t>(i)].location = location;
    location += static_cast<std::int64_t>(spacing_) +
                layout_info_->elements[static_cast<std::size_t>(i)].size;
  }
}

std::unique_ptr<Layouter> SimpleLayouter::clone_layouter() {
  auto layouter = std::make_unique<SimpleLayouter>(
      element_count_, static_cast<float>(spacing_));

  for (int i = 0; i < element_count_; i++) {
    layouter->elements_[static_cast<std::size_t>(i)].assign(
        elements_[static_cast<std::size_t>(i)]);
  }

  layouter->min_ = min_;
  layouter->max_ = max_;
  layouter->preferred_ = preferred_;

  return layouter;
}

void SimpleLayouter::distribute_size(std::int32_t size,
                                     std::span<const float> weights,
                                     std::span<std::int32_t> sizes) {
  const auto count = static_cast<std::int32_t>(sizes.size());
  // create element infos
  std::vector<ElementInfo> infos;
  std::vector<ElementInfo*> element_infos;
  infos.reserve(static_cast<std::size_t>(count));
  for (std::int32_t i = 0; i < count; i++) {
    infos.emplace_back(i);
    infos.back().weight = weights[static_cast<std::size_t>(i)];
    element_infos.push_back(&infos.back());
  }

  // compute integer weights
  const std::int64_t sum_weight = calculate_sum_weight(element_infos);

  // distribute the size
  std::int64_t weight = 0;
  std::int32_t sum_size = 0;
  for (std::int32_t i = 0; i < count; i++) {
    ElementInfo* info = element_infos[static_cast<std::size_t>(i)];
    weight += info->temp_weight;
    const std::int32_t old_sum_size = sum_size;
    // no weight at all (no elements): nothing to share out
    sum_size = sum_weight != 0
                   ? static_cast<std::int32_t>(size * weight / sum_weight)
                   : 0;
    sizes[static_cast<std::size_t>(i)] = sum_size - old_sum_size;
  }
}

std::int64_t SimpleLayouter::calculate_sum_weight(
    std::vector<ElementInfo*>& element_infos) {
  if (element_infos.empty()) {
    return 0;
  }
  auto count = static_cast<std::int32_t>(element_infos.size());

  // sum up the floating point weight, so we get a scale
  double scale = 0;
  for (std::int32_t i = 0; i < count; i++) {
    ElementInfo* info = element_infos[static_cast<std::size_t>(i)];
    scale += info->weight;
  }

  std::int64_t weight = 0;

  if (scale == 0) {
    // The weight sum is 0: We assign each info a temporary weight of 1.
    for (std::int32_t i = 0; i < count; i++) {
      ElementInfo* info = element_infos[static_cast<std::size_t>(i)];
      info->temp_weight = 1;
      weight += info->temp_weight;
    }
  } else {
    // We scale the weights so that their sum is about 100000. This should
    // give us ample resolution. If possible make the scale integer, so that
    // integer weights will produce exact results.
    if (scale >= 1 && scale <= 100000) {
      scale = static_cast<double>(std::lround(100000 / scale));
    } else {
      scale = 100000 / scale;
    }

    for (std::int32_t i = 0; i < count; i++) {
      ElementInfo* info = element_infos[static_cast<std::size_t>(i)];
      info->temp_weight = static_cast<std::int64_t>(info->weight * scale);
      weight += info->temp_weight;
    }
  }

  return weight;
}

// NewGUI: the spacings between all elements, within the range of one
// spacing: multiplied in 64 bits, where a spacing of size_unlimited between
// three elements left 32 bits (undefined), and kept in the range the sums
// below count in.
std::int32_t SimpleLayouter::total_spacing() const {
  const auto limit = static_cast<std::int64_t>(size_unlimited);
  return static_cast<std::int32_t>(std::clamp(
      static_cast<std::int64_t>(element_count_ - 1) * spacing_, -limit, limit));
}

void SimpleLayouter::validate_min_max() {
  if (min_max_valid_) {
    return;
  }

  min_max_valid_ = true;

  if (element_count_ == 0) {
    min_ = 0;
    max_ = static_cast<std::int32_t>(size_unlimited);
    preferred_ = 0;
    return;
  }

  const std::int32_t spacing = total_spacing();
  min_ = spacing;
  max_ = spacing;
  preferred_ = spacing;

  for (int i = 0; i < element_count_; i++) {
    ElementInfo& info = elements_[static_cast<std::size_t>(i)];

    // correct the preferred and maximum sizes
    info.max = std::max(info.max, info.min);
    if (info.preferred < info.min) {
      info.preferred = info.min;
    } else if (info.preferred > info.max) {
      info.preferred = info.max;
    }

    // sum up
    // NewGUI: the minimums stay at size_unlimited as the others do; two of
    // size_unlimited overflowed (undefined) and gave a negative minimum
    min_ = LayoutUtils::add_sizes_int32(min_, info.min);
    max_ = LayoutUtils::add_sizes_int32(max_, info.max);
    preferred_ = LayoutUtils::add_sizes_int32(preferred_, info.preferred);
  }
}

void SimpleLayouter::layout_max() {
  const std::int32_t count = element_count_;
  if (count == 0) {
    return;
  }
  const std::span<const ElementInfo> infos =
      std::span(elements_).first(static_cast<std::size_t>(count));

  // NewGUI: in 64 bits; with a negative spacing max_ may be as small as
  // -size_unlimited
  const std::int64_t additional_space =
      static_cast<std::int64_t>(layout_info_->size) - max_;

  // layout to the maximum first
  for (const ElementInfo& info : infos) {
    layout_info_->elements[static_cast<std::size_t>(info.index)].size =
        info.max;
  }

  // Haiku: "Mmh, distributing according to the weights doesn't look that
  // good." -- the code that did is not ported.

  // distribute the additional space equally
  std::int64_t sum_size = 0;
  std::int64_t done = 0;
  for (const ElementInfo& info : infos) {
    const std::int64_t old_sum_size = sum_size;
    sum_size = additional_space * ++done / count;
    layout_info_->elements[static_cast<std::size_t>(info.index)].size +=
        static_cast<std::int32_t>(sum_size - old_sum_size);
  }
}

void SimpleLayouter::layout_standard() {
  // NewGUI: the space and what is assigned of it are counted in 64 bits:
  // with a negative spacing the space is up to twice size_unlimited. Every
  // element's size is brought between its minimum and maximum before it is
  // stored, so the sizes stay within 32 bits.
  std::int64_t space =
      static_cast<std::int64_t>(layout_info_->size) - total_spacing();

  std::vector<ElementInfo*> infos_to_layout;
  infos_to_layout.reserve(static_cast<std::size_t>(element_count_));
  for (int i = 0; i < element_count_; i++) {
    infos_to_layout.push_back(&elements_[static_cast<std::size_t>(i)]);
    layout_info_->elements[static_cast<std::size_t>(i)].size = 0;
  }

  std::vector<ElementInfo*> infos_under_max;
  std::vector<ElementInfo*> infos_over_min;
  while (!infos_to_layout.empty()) {
    std::int64_t remaining_space = 0;
    auto info_count = static_cast<std::int32_t>(infos_to_layout.size());
    const std::int64_t sum_weight = calculate_sum_weight(infos_to_layout);
    std::int64_t assigned_weight = 0;
    std::int64_t assigned_size = 0;

    for (std::int32_t i = 0; i < info_count; i++) {
      ElementInfo* info = infos_to_layout[static_cast<std::size_t>(i)];
      ElementLayoutInfo& layout_info =
          layout_info_->elements[static_cast<std::size_t>(info->index)];
      // The simple algorithm is this:
      // info.size += (int)(space * info.tempWeight / sum_weight);
      // I.e. we simply assign space according to the weight. To avoid the
      // rounding problematic, we make it a bit more complicated. We
      // assign the difference of total assignment for all infos including
      // the current one minus the total excluding the current one.
      assigned_weight += info->temp_weight;
      const std::int64_t old_assigned_size = assigned_size;
      assigned_size =
          sum_weight != 0 ? space * assigned_weight / sum_weight : 0;
      std::int64_t element_size =
          layout_info.size + (assigned_size - old_assigned_size);

      if (element_size < info->min) {
        remaining_space += element_size - info->min;
        element_size = info->min;
      } else if (element_size > info->max) {
        remaining_space += element_size - info->max;
        element_size = info->max;
      }
      layout_info.size = static_cast<std::int32_t>(element_size);

      if (layout_info.size > info->min) {
        infos_over_min.push_back(info);
      }
      if (layout_info.size < info->max) {
        infos_under_max.push_back(info);
      }
    }

    infos_to_layout.clear();
    if (remaining_space > 0) {
      infos_to_layout = infos_under_max;
    } else if (remaining_space < 0) {
      infos_to_layout = infos_over_min;
    }
    infos_under_max.clear();
    infos_over_min.clear();
    space = remaining_space;
  }
}

}  // namespace ngui::layout::details
