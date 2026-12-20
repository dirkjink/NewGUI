/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/layout/private/layouter.hpp>

#include "fuzz_target.hpp"
#include <libngui/layout/layout_utils.hpp>
#include <libngui/layout/private/collapsing_layouter.hpp>
#include <libngui/layout/private/complex_layouter.hpp>
#include <libngui/layout/private/simple_layouter.hpp>

#include <cfloat>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <span>

namespace {

using namespace ngui;
using namespace ngui::layout;

// Reads the input byte by byte; 0 once it is used up.
class Bytes {
 public:
  explicit Bytes(std::span<const std::uint8_t> data) : data_(data) {}

  int next() { return next_ < data_.size() ? data_[next_++] : 0; }

  [[nodiscard]] bool at_end() const { return next_ >= data_.size(); }

 private:
  std::span<const std::uint8_t> data_;
  std::size_t next_ = 0;
};

}  // namespace

LIBNGUI_FUZZ_TARGET(Layouter) {
  // What is tested: A Simple, Complex or Collapsing layouter (first byte)
  // with 1 to 8 elements, a spacing of 0 to 7, and constraints and
  // weights from the remaining bytes (element, length, min, max, weight;
  // a max byte of 255 is size_unlimited, 254 FLT_MAX, 253 NaN), laid out
  // at a size from 0 to 1020, and its clone laid out the same.
  // Success criteria: No crash or sanitizer report; minimum <= preferred
  // <= maximum; no element has a negative size or lies outside the laid
  // out size; for the Simple and Complex layouters, at a size between
  // minimum and maximum the elements and spacings fill it exactly; the
  // clone gives the same result.
  // Why it matters: Layouts get their constraints from applications and
  // from font metrics; no combination may break the layouter or leave
  // gaps that views would not cover.
  //
  // Given
  Bytes bytes(data);
  const int kind = bytes.next() % 3;
  const std::int32_t count = 1 + (bytes.next() % 8);
  const auto spacing = static_cast<float>(bytes.next() % 8);
  std::unique_ptr<layout::details::Layouter> layouter;
  if (kind == 0) {
    layouter =
        std::make_unique<layout::details::SimpleLayouter>(count, spacing);
  } else if (kind == 1) {
    layouter =
        std::make_unique<layout::details::ComplexLayouter>(count, spacing);
  } else {
    layouter =
        std::make_unique<layout::details::CollapsingLayouter>(count, spacing);
  }
  const auto size = static_cast<float>(bytes.next() * 4);
  while (!bytes.at_end()) {
    const std::int32_t element = bytes.next() % count;
    const std::int32_t length =
        kind == 0 ? 1 : 1 + (bytes.next() % (count - element));
    const auto min = static_cast<float>(bytes.next());
    const int max_byte = bytes.next();
    float max = min + static_cast<float>(max_byte);
    if (max_byte == 255) {
      max = layout::size_unlimited;
    } else if (max_byte == 254) {
      max = FLT_MAX;
    } else if (max_byte == 253) {
      max = std::numeric_limits<float>::quiet_NaN();
    }
    layouter->add_constraints(element, length, min, max, min);
    layouter->set_weight(element, static_cast<float>(bytes.next() % 4));
  }

  // When
  const float min_size = layouter->min_size();
  const float max_size = layouter->max_size();
  const float preferred = layouter->preferred_size();
  const std::unique_ptr<layout::details::LayoutInfo> info =
      layouter->create_layout_info();
  layouter->layout(*info, size);
  const std::unique_ptr<layout::details::Layouter> clone =
      layouter->clone_layouter();
  const std::unique_ptr<layout::details::LayoutInfo> clone_info =
      clone->create_layout_info();
  clone->layout(*clone_info, size);

  // Then
  LIBNGUI_FUZZ_CHECK(min_size >= 0);
  LIBNGUI_FUZZ_CHECK(min_size <= preferred);
  LIBNGUI_FUZZ_CHECK(preferred <= max_size);
  const float laid_out = size < min_size ? min_size : size;
  for (std::int32_t i = 0; i < count; i++) {
    LIBNGUI_FUZZ_CHECK(info->element_size(i) >= 0);
    LIBNGUI_FUZZ_CHECK(info->element_location(i) >= 0);
    LIBNGUI_FUZZ_CHECK(info->element_location(i) + info->element_size(i) <=
                           laid_out ||
                       laid_out > max_size);
    LIBNGUI_FUZZ_CHECK(clone_info->element_location(i) ==
                       info->element_location(i));
    LIBNGUI_FUZZ_CHECK(clone_info->element_size(i) == info->element_size(i));
  }
  if (kind != 2 && size >= min_size && size <= max_size) {
    LIBNGUI_FUZZ_CHECK(info->element_location(count - 1) +
                           info->element_size(count - 1) ==
                       size);
  }
}
