/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/layout/grid_layout.hpp>

#include "fuzz_target.hpp"
#include <libngui/gfx/rect.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/view.hpp>

#include <cfloat>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

namespace {

using namespace ngui;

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

bool overlap(const gfx::Rect& a, const gfx::Rect& b) {
  return a.x0 < b.x1 && b.x0 < a.x1 && a.y0 < b.y1 && b.y0 < a.y1;
}

// A maximum \a byte above \a minimum; FLT_MAX for 255 (no limit, beyond
// what an int32 holds).
float maximum(float minimum, int byte) {
  return byte == 255 ? FLT_MAX : minimum + static_cast<float>(byte);
}

}  // namespace

LIBNGUI_FUZZ_TARGET(GridLayout) {
  // What is tested: A grid layout with spacings 0 to 7 in a view, filled
  // from the input with views at cells of up to 6 × 6 spanning up to 3
  // columns and rows, with minimum and maximum sizes, and column limits
  // (a maximum byte of 255 is FLT_MAX); laid out at a size from the
  // input, then at its minimum size.
  // Success criteria: No crash or sanitizer report; no view has a
  // negative size; at a size of at least the minimum every view lies in
  // the owner; views of different items never overlap.
  // Why it matters: Forms are grids built from application data; no
  // combination of cells and sizes may break the layout or put views on
  // top of each other.
  //
  // Given
  Bytes bytes(data);
  View owner({0, 0, 100, 100}, "owner");
  const auto horizontal = static_cast<float>(bytes.next() % 8);
  const auto vertical = static_cast<float>(bytes.next() % 8);
  auto* grid = dynamic_cast<layout::GridLayout*>(owner.set_layout(
      std::make_unique<layout::GridLayout>(horizontal, vertical)));
  const auto width = static_cast<float>(bytes.next() * 2);
  const auto height = static_cast<float>(bytes.next() * 2);
  std::vector<View*> views;
  while (!bytes.at_end()) {
    const int kind = bytes.next() % 4;
    if (kind == 3) {
      const std::int32_t column = bytes.next() % 6;
      grid->set_min_column_width(column, static_cast<float>(bytes.next() % 64));
      grid->set_max_column_width(column, maximum(64.0F, bytes.next()));
      continue;
    }
    const std::int32_t column = bytes.next() % 6;
    const std::int32_t row = bytes.next() % 6;
    const std::int32_t columns = 1 + (bytes.next() % 3);
    const std::int32_t rows = 1 + (bytes.next() % 3);
    layout::LayoutItem* item =
        grid->add_view(std::make_unique<View>("v"), column, row, columns, rows);
    if (item == nullptr) {
      continue;
    }
    View* view = item->view();
    const auto min_width = static_cast<float>(bytes.next() % 80);
    const auto min_height = static_cast<float>(bytes.next() % 80);
    view->set_explicit_min_size({min_width, min_height});
    if (kind == 1) {
      const float max_width = maximum(min_width, bytes.next());
      view->set_explicit_max_size(
          {max_width, maximum(min_height, bytes.next())});
    }
    views.push_back(view);
  }

  // When / Then
  const gfx::Size min = owner.min_size();
  for (const gfx::Size size : {gfx::Size{width, height}, min}) {
    owner.resize_to(size.w, size.h);
    owner.layout(true);
    owner.relayout();
    const bool fits = size.w >= min.w && size.h >= min.h;
    for (std::size_t i = 0; i < views.size(); i++) {
      const gfx::Rect frame = views[i]->frame();
      LIBNGUI_FUZZ_CHECK(frame.width() >= 0 && frame.height() >= 0);
      if (fits) {
        LIBNGUI_FUZZ_CHECK(frame.x0 >= 0 && frame.y0 >= 0);
        LIBNGUI_FUZZ_CHECK(frame.x1 <= size.w && frame.y1 <= size.h);
      }
      for (std::size_t k = 0; k < i; k++) {
        LIBNGUI_FUZZ_CHECK(!overlap(frame, views[k]->frame()));
      }
    }
  }
}
