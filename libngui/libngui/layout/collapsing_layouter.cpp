/*
 * Copyright 2011, Haiku, Inc.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/layouter/CollapsingLayouter.cpp
 * (commit b1d497bb69). NewGUI: BObjectList and raw pointers became
 * std::vector and unique_ptr. set_to() copies the constraints in their
 * order; Haiku reversed it, and add_constraints() reverses it once more,
 * so a clone of a clone added them in a different order than its original.
 * Elements without a position get no weight; Haiku passed position -1,
 * which the layouters ignore. A constraint added to an existing layouter
 * goes to the element's collapsed position; Haiku passed the element's own
 * index, which is another element once one before it has collapsed.
 */

#include <libngui/layout/private/collapsing_layouter.hpp>

#include <libngui/layout/layout_utils.hpp>
#include <libngui/layout/private/complex_layouter.hpp>
#include <libngui/layout/private/layouter.hpp>
#include <libngui/layout/private/one_element_layouter.hpp>
#include <libngui/layout/private/simple_layouter.hpp>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

namespace ngui::layout::details {

class CollapsingLayouter::ProxyLayoutInfo : public LayoutInfo {
 public:
  explicit ProxyLayoutInfo(std::int32_t element_count)
      : elements_(static_cast<std::size_t>(element_count), -1),
        element_count_(element_count) {}

  // NewGUI: the info of the wrapped layouter is made when it is laid out,
  // by the layouter that fills it. Made with this info, it belonged to the
  // layouter of that time: a constraint added since to an element without
  // one replaces that layouter by one with more elements or of another
  // kind (the heights for a width are added to a clone after its info was
  // made), which then wrote into an info that was not its own or missing.
  void layout_target(Layouter* layouter, float size) {
    target_ = layouter != nullptr ? layouter->create_layout_info() : nullptr;
    if (target_ != nullptr) {
      layouter->layout(*target_, size);
    }
  }

  void set_element_position(std::int32_t element, std::int32_t position) {
    elements_[static_cast<std::size_t>(element)] = position;
  }

  float element_location(std::int32_t element) override {
    if (element < 0 || element >= element_count_ ||
        elements_[static_cast<std::size_t>(element)] < 0) {
      return 0;
    }
    return target_->element_location(
        elements_[static_cast<std::size_t>(element)]);
  }

  float element_size(std::int32_t element) override {
    if (element < 0 || element >= element_count_ ||
        elements_[static_cast<std::size_t>(element)] < 0) {
      return 0;
    }
    return target_->element_size(elements_[static_cast<std::size_t>(element)]);
  }

  float element_range_size(std::int32_t element, std::int32_t length) override {
    if (element < 0 || element >= element_count_ ||
        elements_[static_cast<std::size_t>(element)] < 0) {
      return 0;
    }
    return target_->element_range_size(
        elements_[static_cast<std::size_t>(element)], length);
  }

 private:
  std::vector<std::int32_t> elements_;
  std::unique_ptr<LayoutInfo> target_;
  std::int32_t element_count_;
};

struct CollapsingLayouter::Constraint {
  std::int32_t length;
  float min;
  float max;
  float preferred;
};

struct CollapsingLayouter::ElementInfo {
  float weight{0};
  std::int32_t position{-1};
  bool valid{false};
  std::vector<Constraint> constraints;

  ElementInfo() = default;

  void set_to(const ElementInfo& other) {
    weight = other.weight;
    position = other.position;
    valid = other.valid;
    constraints = other.constraints;
  }
};

CollapsingLayouter::CollapsingLayouter(std::int32_t element_count,
                                       float spacing)
    : element_count_(element_count),
      elements_(static_cast<std::size_t>(element_count)),

      spacing_(spacing) {}

CollapsingLayouter::~CollapsingLayouter() = default;

void CollapsingLayouter::add_constraints(std::int32_t element,
                                         std::int32_t length, float min,
                                         float max, float preferred) {
  if (min == size_unset && max == size_unset) {
    return;
  }
  if (element < 0 || length <= 0 || element + length > element_count_) {
    return;
  }

  Constraint constraint{};
  constraint.length = length;
  constraint.min = min;
  constraint.max = max;
  constraint.preferred = preferred;

  if (length > 1) {
    have_multi_element_constraints_ = true;
  }

  const std::int32_t valid_elements = valid_element_count_;

  for (std::int32_t i = element; i < element + length; i++) {
    if (!elements_[static_cast<std::size_t>(i)].valid) {
      elements_[static_cast<std::size_t>(i)].valid = true;
      valid_element_count_++;
    }
  }

  elements_[static_cast<std::size_t>(element)].constraints.push_back(
      constraint);
  if (valid_element_count_ > valid_elements) {
    layouter_.reset();
  }

  if (layouter_) {
    pass_on_constraints(elements_[static_cast<std::size_t>(element)].position,
                        &constraint);
  }
}

void CollapsingLayouter::set_weight(std::int32_t element, float weight) {
  if (element < 0 || element >= element_count_) {
    return;
  }

  ElementInfo& element_info = elements_[static_cast<std::size_t>(element)];
  element_info.weight = weight;

  if (layouter_ && element_info.position >= 0) {
    layouter_->set_weight(element_info.position, weight);
  }
}

float CollapsingLayouter::min_size() {
  validate_layouter();
  return layouter_ ? layouter_->min_size() : 0;
}

float CollapsingLayouter::max_size() {
  validate_layouter();
  return layouter_ ? layouter_->max_size() : size_unlimited;
}

float CollapsingLayouter::preferred_size() {
  validate_layouter();
  return layouter_ ? layouter_->preferred_size() : 0;
}

std::unique_ptr<LayoutInfo> CollapsingLayouter::create_layout_info() {
  return std::make_unique<ProxyLayoutInfo>(element_count_);
}

void CollapsingLayouter::layout(LayoutInfo& layout_info, float size) {
  validate_layouter();
  auto& info = dynamic_cast<ProxyLayoutInfo&>(layout_info);
  for (std::int32_t i = 0; i < element_count_; i++) {
    info.set_element_position(i,
                              elements_[static_cast<std::size_t>(i)].position);
  }

  info.layout_target(layouter_.get(), size);
}

std::unique_ptr<Layouter> CollapsingLayouter::clone_layouter() {
  auto clone = std::make_unique<CollapsingLayouter>(element_count_, spacing_);
  for (std::int32_t i = 0; i < element_count_; i++) {
    clone->elements_[static_cast<std::size_t>(i)].set_to(
        elements_[static_cast<std::size_t>(i)]);
  }

  clone->valid_element_count_ = valid_element_count_;
  clone->have_multi_element_constraints_ = have_multi_element_constraints_;

  if (layouter_) {
    clone->layouter_ = layouter_->clone_layouter();
  }
  return clone;
}

void CollapsingLayouter::validate_layouter() {
  if (layouter_) {
    return;
  }

  create_layouter();
  do_collapse();
  pass_on_constraints();
  set_weights();
}

Layouter* CollapsingLayouter::create_layouter() {
  if (layouter_) {
    return layouter_.get();
  }

  if (valid_element_count_ == 0) {
    layouter_ = nullptr;
  } else if (valid_element_count_ == 1) {
    layouter_ = std::make_unique<OneElementLayouter>();
  } else if (have_multi_element_constraints_) {
    layouter_ =
        std::make_unique<ComplexLayouter>(valid_element_count_, spacing_);
  } else {
    layouter_ =
        std::make_unique<SimpleLayouter>(valid_element_count_, spacing_);
  }

  return layouter_.get();
}

void CollapsingLayouter::do_collapse() {
  std::int32_t shift = 0;
  for (std::int32_t i = 0; i < element_count_; i++) {
    ElementInfo& element = elements_[static_cast<std::size_t>(i)];
    if (!element.valid) {
      shift++;
      element.position = -1;
      continue;
    }
    element.position = i - shift;
  }
}

void CollapsingLayouter::pass_on_constraints() {
  if (layouter_ == nullptr) {
    return;
  }

  for (std::int32_t i = 0; i < element_count_; i++) {
    ElementInfo& element = elements_[static_cast<std::size_t>(i)];
    for (std::int32_t k =
             static_cast<std::int32_t>(element.constraints.size()) - 1;
         k >= 0; k--) {
      pass_on_constraints(element.position,
                          &element.constraints[static_cast<std::size_t>(k)]);
    }
  }
}

void CollapsingLayouter::pass_on_constraints(std::int32_t position,
                                             const Constraint* c) {
  layouter_->add_constraints(position, c->length, c->min, c->max, c->preferred);
}

void CollapsingLayouter::set_weights() {
  if (!layouter_) {
    return;
  }

  for (std::int32_t i = 0; i < element_count_; i++) {
    if (elements_[static_cast<std::size_t>(i)].position >= 0) {
      layouter_->set_weight(elements_[static_cast<std::size_t>(i)].position,
                            elements_[static_cast<std::size_t>(i)].weight);
    }
  }
}

}  // namespace ngui::layout::details
