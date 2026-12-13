/*
 * Copyright 2007, Ingo Weinhold <bonefish@cs.tu-berlin.de>.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/layouter/ComplexLayouter.cpp (commit
 * b1d497bb69). NewGUI: sizes are pixel counts, so the "+ 1" and "- 1" at
 * the interface are gone (Haiku counts pixels internally as well); arrays
 * became std::vector, the constraints are owned by constraint_storage_; the
 * tracing is gone; preferred_size() validates first, as min_size() does.
 *
 * Corrections, all found by fuzzing (tests/fuzz/LayouterFuzz.cpp) and
 * explained where they are:
 * - validate_layout() is new. Haiku computes the bounds of the sums
 *   c[i] = x_1 + ... + x_i by propagating them back and forth and relaxes
 *   conflicting maximums on the way; that lost bounds (an element covered
 *   only by spans lost the minimums before it), kept bounds of relaxed
 *   constraints, and could end inconsistent, so that layouts had elements
 *   of negative size. The constraints are differences of sums, so their
 *   exact bounds are shortest paths; NewGUI computes them incrementally
 *   and relaxes conflicting maximums as Haiku means to: in Haiku's order,
 *   each as little as needed. Where Haiku's propagation is right, the
 *   bounds are the same.
 * - Every element starts with the constraint 0 <= x_i <= unlimited, which
 *   Haiku has only implicitly.
 * - Constraint() raises its maximum to its minimum, and is_satisfied()
 *   checks the right elements against the relaxed maximum.
 * - add_optimizer_constraints() gives the optimizer all constraints.
 * - layout_elements() rounds sums just below an integer up for the size as
 * well.
 * - clone_layouter() copies the relaxed maximums and the bounds.
 */

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <libngui/layout/private/complex_layouter.hpp>
#include <memory>
#include <vector>

#include <cmath>

#include <libngui/layout/layout_utils.hpp>

#include <libngui/layout/private/layout_optimizer.hpp>
#include <libngui/layout/private/layouter.hpp>
#include <libngui/layout/private/simple_layouter.hpp>

namespace ngui::layout::details {

// MyLayoutInfo
class ComplexLayouter::MyLayoutInfo : public LayoutInfo {
 public:
  MyLayoutInfo(std::int32_t element_count, std::int32_t element_spacing)
      : count(element_count),
        spacing(element_spacing),
        // We also store the location of the virtual element_count-th element.
        // Thus locations[i + 1] - locations[i] is the size of the ith element
        // (not considering spacing).
        locations(static_cast<std::size_t>(element_count) + 1) {}

  void init_from_sizes(const std::int32_t* sizes) {
    locations[0] = 0;
    for (std::int32_t i = 0; i < count; i++) {
      locations[static_cast<std::size_t>(i) + 1] =
          locations[static_cast<std::size_t>(i)] + sizes[i] + spacing;
    }
  }

  float element_location(std::int32_t element) override {
    if (element < 0 || element >= count) {
      return 0;
    }

    return (float)locations[static_cast<std::size_t>(element)];
  }

  float element_size(std::int32_t element) override {
    if (element < 0 || element >= count) {
      return 0;
    }

    return (float)(locations[static_cast<std::size_t>(element) + 1] -
                   locations[static_cast<std::size_t>(element)] - spacing);
  }

  float element_range_size(std::int32_t position,
                           std::int32_t length) override {
    if (position < 0 || length < 0 || position + length > count) {
      return 0;
    }

    return (float)(locations[static_cast<std::size_t>(position) +
                             static_cast<std::size_t>(length)] -
                   locations[static_cast<std::size_t>(position)] - spacing);
  }

  std::int32_t count;
  std::int32_t spacing;
  std::vector<std::int32_t> locations;
};

// Constraint
struct ComplexLayouter::Constraint {
  // NewGUI: the parameters are named apart from the members.
  Constraint(std::int32_t start_element, std::int32_t end_element,
             std::int32_t min_size, std::int32_t max_size)
      : start(start_element),
        end(end_element),
        min(min_size),
        // NewGUI: the member is raised to min, as Haiku meant to; its
        // "if (min > max) max = min;" changed the parameter of the same
        // name, so a span whose maximum is below its spacing could never
        // be satisfied.
        max(std::max(min_size, max_size)),
        effective_max(std::max(min_size, max_size)) {}

  void restrict(std::int32_t new_min, std::int32_t new_max) {
    min = std::max(new_min, min);
    max = std::min(new_max, max);
    max = std::max(min, max);
    effective_max = max;
  }

  bool is_satisfied(const std::int32_t* sum_values) const {
    // sum_values[k] is the sum of the first k elements, so elements
    // start to end sum up to sum_values[end + 1] - sum_values[start].
    // Haiku reads sum_values[end] - sum_values[start - 1]: one element
    // too early, and before the array for start = 0. The maximum is
    // the relaxed one, which the layout is computed with.
    const std::int32_t value = sum_values[end + 1] - sum_values[start];
    return (value >= min && value <= effective_max);
  }

  std::int32_t start;
  std::int32_t end;
  std::int32_t min;
  std::int32_t max;
  std::int32_t effective_max;
  Constraint* next{nullptr};
};

namespace {

// No bound: larger than any sum of bounds, without overflowing a sum of two.
constexpr std::int64_t infinite = (std::int64_t)1 << 50;

}  // namespace

// #pragma mark - ComplexLayouter

// constructor
ComplexLayouter::ComplexLayouter(std::int32_t element_count, float spacing)
    : element_count_(element_count),
      // NewGUI: NaN and huge spacings are not converted (undefined)
      spacing_(layouter_spacing(spacing)),
      constraints_(static_cast<std::size_t>(element_count), nullptr),
      weights_(static_cast<std::size_t>(element_count), 1.0F),
      optimizer_(std::make_unique<LayoutOptimizer>(element_count)),

      unlimited_((std::int32_t)size_unlimited /
                 (element_count == 0 ? 1 : element_count)) {
  // NewGUI: every element starts with the constraint that it is at least
  // 0 and at most unlimited, see the comment at the top of this file.
  for (std::int32_t i = 0; i < element_count_; i++) {
    constraints_[static_cast<std::size_t>(i)] =
        new_constraint(i, i, 0, unlimited_);
  }
}

// destructor
ComplexLayouter::~ComplexLayouter() = default;

// new_constraint
ComplexLayouter::Constraint* ComplexLayouter::new_constraint(std::int32_t start,
                                                             std::int32_t end,
                                                             std::int32_t min,
                                                             std::int32_t max) {
  constraint_storage_.push_back(
      std::make_unique<Constraint>(start, end, min, max));
  return constraint_storage_.back().get();
}

// AddConstraints
void ComplexLayouter::add_constraints(std::int32_t element, std::int32_t length,
                                      float requested_min, float requested_max,
                                      float /* _preferred*/) {
  if (element < 0 || length <= 0 || element + length > element_count_) {
    return;
  }

  const std::int32_t spacing = spacing_ * (length - 1);
  // NewGUI: within [0, size_unlimited] before the spacing is taken off;
  // NaN sets no limit
  std::int32_t min = layouter_size(requested_min) - spacing;
  std::int32_t max =
      layouter_size(requested_max, (std::int32_t)size_unlimited) - spacing;

  min = std::max(min, 0);
  max = std::min(max, unlimited_);

  const std::int32_t end = element + length - 1;
  Constraint** slot = &constraints_[static_cast<std::size_t>(end)];
  while (*slot != nullptr && (*slot)->start > element) {
    slot = &(*slot)->next;
  }

  if (*slot != nullptr && (*slot)->start == element) {
    // previous constraint exists -- use stricter values
    (*slot)->restrict(min, max);
  } else {
    // no previous constraint -- create new one
    Constraint* constraint = new_constraint(element, end, min, max);
    constraint->next = *slot;
    *slot = constraint;
  }

  min_max_valid_ = false;
}

// set_weight
void ComplexLayouter::set_weight(std::int32_t element, float weight) {
  if (element < 0 || element >= element_count_) {
    return;
  }

  // NewGUI: also NaN and infinity (finding 32 of the defect analysis of
  // 2026-12-06)
  weights_[static_cast<std::size_t>(element)] = layouter_weight(weight);
}

// min_size
float ComplexLayouter::min_size() {
  validate_layout();
  return min_;
}

// max_size
float ComplexLayouter::max_size() {
  validate_layout();
  return max_;
}

// preferred_size
float ComplexLayouter::preferred_size() {
  validate_layout();
  return min_;
}

// create_layout_info
std::unique_ptr<LayoutInfo> ComplexLayouter::create_layout_info() {
  return std::make_unique<MyLayoutInfo>(element_count_, spacing_);
}

// Layout
void ComplexLayouter::layout(LayoutInfo& result_info, float requested_size) {
  if (element_count_ == 0) {
    return;
  }

  validate_layout();

  auto* layout_info = dynamic_cast<MyLayoutInfo*>(&result_info);

  const std::int32_t nodes = element_count_ + 1;
  auto min = (std::int32_t)-distances_[(std::size_t)element_count_ *
                                       static_cast<std::size_t>(nodes)];
  auto max = (std::int32_t)distances_[static_cast<std::size_t>(element_count_)];

  std::int32_t size =
      layouter_size(requested_size) - ((element_count_ - 1) * spacing_);
  size = std::max(size, min);
  size = std::min(size, max);

  // fix the total: c[n] = size
  Distances distances = distances_;
  add_bound(distances, 0, element_count_, size);
  add_bound(distances, element_count_, 0, -size);

  std::vector<std::int32_t> sizes(static_cast<std::size_t>(element_count_));
  if (!layout_elements(size, distances, sizes.data())) {
  }

  layout_info->init_from_sizes(sizes.data());
}

// clone_layouter
std::unique_ptr<Layouter> ComplexLayouter::clone_layouter() {
  auto layouter =
      std::make_unique<ComplexLayouter>(element_count_, (float)spacing_);
  if (!layouter->optimizer_->add_constraints_from(optimizer_.get())) {
    return nullptr;
  }

  // clone the constraints
  for (std::int32_t i = 0; i < element_count_; i++) {
    Constraint* constraint = constraints_[static_cast<std::size_t>(i)];
    layouter->constraints_[static_cast<std::size_t>(i)] = nullptr;
    Constraint** end = &layouter->constraints_[static_cast<std::size_t>(i)];
    while (constraint != nullptr) {
      *end = layouter->new_constraint(constraint->start, constraint->end,
                                      constraint->min, constraint->max);
      // NewGUI: the relaxed maximum as well, since the clone takes
      // over the bounds and min_max_valid_, which were computed with it.
      (*end)->effective_max = constraint->effective_max;

      end = &(*end)->next;
      constraint = constraint->next;
    }
  }

  // copy the other stuff
  layouter->weights_ = weights_;
  layouter->distances_ = distances_;
  layouter->min_ = min_;
  layouter->max_ = max_;
  layouter->min_max_valid_ = min_max_valid_;

  return layouter;
}

// layout_tree
bool ComplexLayouter::layout_elements(std::int32_t size,
                                      const Distances& distances,
                                      std::int32_t* sizes) {
  // prepare the desired solution
  SimpleLayouter::distribute_size(
      size,
      std::span(weights_.data(), static_cast<std::size_t>(element_count_)),
      std::span(sizes, static_cast<std::size_t>(element_count_)));
  if (satisfies_constraints(sizes)) {
    // The desired solution already satisfies all constraints.
    return true;
  }

  std::vector<double> real_sizes(static_cast<std::size_t>(element_count_));
  for (std::int32_t i = 0; i < element_count_; i++) {
    real_sizes[static_cast<std::size_t>(i)] = sizes[i];
  }

  if (!add_optimizer_constraints()) {
    return false;
  }

  // prepare a feasible solution (the minimum)
  // NewGUI: the smallest sums -d(i, 0) of the constraints with the total
  // fixed; they satisfy every constraint (triangle inequality).
  std::vector<double> values(static_cast<std::size_t>(element_count_));
  for (std::int32_t i = 0; i < element_count_; i++) {
    values[static_cast<std::size_t>(i)] =
        (double)(distance(distances, i, 0) - distance(distances, i + 1, 0));
  }

  // solve
  if (!optimizer_->solve(real_sizes.data(), size, values.data())) {
    return false;
  }

  // compute integer solution
  // The basic strategy is to floor() the sums. This guarantees that the
  // difference between two rounded sums remains in the range of floor()
  // and ceil() of their real value difference. Since the constraints have
  // integer values, the integer solution will therefore satisfy all
  // constraints the real solution satisfied.
  double real_sum = 0;
  double previous_sum = 0;
  for (std::int32_t i = 0; i < element_count_; i++) {
    real_sum += values[static_cast<std::size_t>(i)];
    double rounded_real_sum = std::floor(real_sum);
    if (fuzzy_equals(real_sum, rounded_real_sum + 1)) {
      // NewGUI: the size is computed with the rounded up sum as well;
      // Haiku rounded up real_sum only, so a sum just below an integer
      // gave the element one pixel less and a later one -1.
      rounded_real_sum += 1;
      real_sum = rounded_real_sum;
    }
    sizes[i] = std::int32_t(rounded_real_sum - previous_sum);
    previous_sum = rounded_real_sum;
  }

  return satisfies_constraints(sizes);
}

// add_optimizer_constraints
bool ComplexLayouter::add_optimizer_constraints() {
  if (optimizer_constraints_added_) {
    return true;
  }

  optimizer_->remove_all_constraints();

  // add constraints
  for (std::int32_t i = 0; i < element_count_; i++) {
    Constraint* constraint = constraints_[static_cast<std::size_t>(i)];
    while (constraint != nullptr) {
      if (!add_optimizer_constraint(constraint)) {
        return false;
      }

      constraint = constraint->next;
    }
  }

  optimizer_constraints_added_ = true;
  return true;
}

// Adds one constraint to the optimizer, as an equality or as its min and max
// bounds; returns false when the optimizer refuses it.
bool ComplexLayouter::add_optimizer_constraint(const Constraint* constraint) {
  // NewGUI: all constraints go to the optimizer, except maximums of
  // "unlimited", which no layout reaches. Haiku left out those it
  // considered redundant because the bounds of the sums were
  // already stricter than what the constraint gives alone. But the
  // bounds come from the constraints and the optimizer does not
  // know them, so it broke constraints it never got (elements of
  // -10.5 pixels, or -7 where exactly 48 were asked for).
  // NOLINTNEXTLINE(misc-const-correctness): const, MSVC flags the if (C4127)
  bool min_redundant = false;
  const bool max_redundant = constraint->effective_max >= unlimited_;

  if (!min_redundant || !max_redundant) {
    bool success = true;
    if (constraint->min == constraint->effective_max) {
      // min and max equal -- add an equality constraint
      success = optimizer_->add_constraint(
          constraint->start - 1, constraint->end, constraint->min, true);
    } else {
      // min and max not equal -- add them individually,
      // unless redundant
      if (!min_redundant) {
        success |= optimizer_->add_constraint(
            constraint->start - 1, constraint->end, constraint->min, false);
      }
      if (!max_redundant) {
        success |=
            optimizer_->add_constraint(constraint->end, constraint->start - 1,
                                       -constraint->effective_max, false);
      }
    }

    if (!success) {
      return false;
    }
  }

  return true;
}

// satisfies_constraints
bool ComplexLayouter::satisfies_constraints(const std::int32_t* sizes) const {
  std::vector<std::int32_t> sum_values(
      static_cast<std::size_t>(element_count_) + 1);
  sum_values[0] = 0;
  for (std::int32_t i = 0; i < element_count_; i++) {
    sum_values[static_cast<std::size_t>(i) + 1] =
        sum_values[static_cast<std::size_t>(i)] + sizes[i];
  }

  return satisfies_constraints_sums(sum_values.data());
}

// satisfies_constraints_sums
bool ComplexLayouter::satisfies_constraints_sums(
    std::int32_t* sum_values) const {
  for (std::int32_t i = 0; i < element_count_; i++) {
    Constraint* constraint = constraints_[static_cast<std::size_t>(i)];
    while (constraint != nullptr) {
      if (!constraint->is_satisfied(sum_values)) {
        return false;
      }

      constraint = constraint->next;
    }
  }

  return true;
}

// validate_layout
void ComplexLayouter::validate_layout() {
  // NewGUI: new, see the top of this file. As in Haiku, the constraints
  // on the elements x_1, ..., x_n become constraints on the sums
  //   c[0] = 0, c[i] = x_1 + ... + x_i:
  //   c[end + 1] - c[start] >= min and <= max.
  // These are difference constraints; the tightest bounds they imply are
  // shortest paths in the graph with an edge a -> b of weight w for each
  // c[b] - c[a] <= w (a minimum m is the edge b -> a of weight -m). The
  // matrix distances_ holds them for all pairs and is updated with each
  // constraint added. All minimums go first: they only go backwards and
  // cannot contradict each other. Then each maximum is relaxed to the
  // smallest difference the constraints so far allow, if it is below it,
  // and added; the system stays consistent. The bounds of the sums are
  // minc[i] = -d(i, 0) and maxc[i] = d(0, i).

  if (min_max_valid_) {
    return;
  }

  const std::int32_t nodes = element_count_ + 1;
  distances_.assign((std::size_t)nodes * static_cast<std::size_t>(nodes),
                    infinite);
  for (std::int32_t i = 0; i < nodes; i++) {
    distances_[((std::size_t)i * static_cast<std::size_t>(nodes)) +
               static_cast<std::size_t>(i)] = 0;
  }

  // apply the min constraints
  for (std::int32_t i = 0; i < element_count_; i++) {
    for (Constraint* constraint = constraints_[static_cast<std::size_t>(i)];
         constraint != nullptr; constraint = constraint->next) {
      add_bound(distances_, constraint->end + 1, constraint->start,
                -(std::int64_t)constraint->min);
    }
  }

  // apply the max constraints, relaxing conflicting ones
  for (std::int32_t i = 0; i < element_count_; i++) {
    for (Constraint* constraint = constraints_[static_cast<std::size_t>(i)];
         constraint != nullptr; constraint = constraint->next) {
      const std::int64_t smallest =
          -distance(distances_, constraint->end + 1, constraint->start);
      const std::int64_t max =
          std::max((std::int64_t)constraint->max, smallest);
      constraint->effective_max = (std::int32_t)max;
      add_bound(distances_, constraint->start, constraint->end + 1, max);
    }
  }

  if (element_count_ == 0) {
    min_ = 0;
    max_ = size_unlimited;
  } else {
    const std::int32_t spacing = (element_count_ - 1) * spacing_;
    min_ = (float)(-distance(distances_, element_count_, 0) + spacing);
    max_ = (float)std::min(distance(distances_, 0, element_count_) + spacing,
                           (std::int64_t)size_unlimited);
    if (max_ >= (float)unlimited_) {
      max_ = size_unlimited;
    }
  }

  optimizer_constraints_added_ = false;
  min_max_valid_ = true;
}

// add_bound
// Adds c[to] - c[from] <= bound to \a distances and updates the shortest paths
// through the new edge.
void ComplexLayouter::add_bound(Distances& distances, std::int32_t from,
                                std::int32_t to, std::int64_t bound) const {
  const std::int32_t nodes = element_count_ + 1;
  if (distance(distances, from, to) <= bound) {
    return;
  }

  for (std::int32_t a = 0; a < nodes; a++) {
    const std::int64_t to_from = distance(distances, a, from);
    if (to_from >= infinite) {
      continue;
    }
    for (std::int32_t b = 0; b < nodes; b++) {
      const std::int64_t from_to = distance(distances, to, b);
      if (from_to >= infinite) {
        continue;
      }
      std::int64_t& distance =
          distances[((std::size_t)a * static_cast<std::size_t>(nodes)) +
                    static_cast<std::size_t>(b)];
      distance = std::min(distance, to_from + bound + from_to);
    }
  }
}

// distance
std::int64_t ComplexLayouter::distance(const Distances& distances,
                                       std::int32_t from,
                                       std::int32_t to) const {
  return distances[((std::size_t)from *
                    (static_cast<std::size_t>(element_count_ + 1))) +
                   static_cast<std::size_t>(to)];
}

}  // namespace ngui::layout::details
