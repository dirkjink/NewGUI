/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "fuzz_target.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>

#include <libngui/gfx/int_rect.hpp>
#include <libngui/gfx/region.hpp>

#include "gfx/region_invariants.hpp"

namespace {

using ngui::gfx::IntRect;
using ngui::gfx::Region;

// The model: one bool per pixel of a small grid. Coordinates of the
// operations lie in [grid_min, grid_max], so every pixel they touch is in the
// grid.
constexpr int grid_min = -8;
constexpr int grid_max = 24;
constexpr int grid_size = grid_max - grid_min;

class Bitmap {
 public:
  [[nodiscard]] bool get(int x, int y) const;
  void set(const IntRect& rect, bool value);
  [[nodiscard]] bool any_in(const IntRect& rect) const;
  bool operator==(const Bitmap& other) const = default;

  template <typename Function>
  void combine(const Bitmap& other, Function function);

 private:
  std::array<bool, static_cast<std::size_t>(grid_size* grid_size)> pixels_ = {};
};

// The index of a pixel inside the grid.
std::size_t pixel_index(int x, int y) {
  const int index = ((y - grid_min) * grid_size) + (x - grid_min);
  return static_cast<std::size_t>(index);
}

bool Bitmap::get(int x, int y) const { return pixels_[pixel_index(x, y)]; }

void Bitmap::set(const IntRect& rect, bool value) {
  for (int y = rect.y0; y < rect.y1; y++) {
    for (int x = rect.x0; x < rect.x1; x++) {
      pixels_[pixel_index(x, y)] = value;
    }
  }
}

bool Bitmap::any_in(const IntRect& rect) const {
  for (int y = rect.y0; y < rect.y1; y++) {
    for (int x = rect.x0; x < rect.x1; x++) {
      if (get(x, y)) {
        return true;
      }
    }
  }
  return false;
}

template <typename Function>
void Bitmap::combine(const Bitmap& other, Function function) {
  for (std::size_t i = 0; i < pixels_.size(); i++) {
    pixels_[i] = function(pixels_[i], other.pixels_[i]);
  }
}

// Reads the operations; missing bytes count as zero.
class Reader {
 public:
  Reader(std::span<const std::uint8_t> data);

  [[nodiscard]] bool at_end() const;
  std::uint8_t byte();
  IntRect rect();

 private:
  std::span<const std::uint8_t> data_;
};

Reader::Reader(std::span<const std::uint8_t> data) : data_(data) {}

bool Reader::at_end() const { return data_.empty(); }

std::uint8_t Reader::byte() {
  if (data_.empty()) {
    return 0;
  }
  const std::uint8_t value = data_.front();
  data_ = data_.subspan(1);
  return value;
}

IntRect Reader::rect() {
  // Inverted and empty rectangles stay possible on purpose.
  const auto coordinate = [this]() {
    return static_cast<std::int32_t>(byte() % (grid_size + 1)) + grid_min;
  };
  const std::int32_t x0 = coordinate();
  const std::int32_t y0 = coordinate();
  const std::int32_t x1 = coordinate();
  const std::int32_t y1 = coordinate();
  return {.x0 = x0, .y0 = y0, .x1 = x1, .y1 = y1};
}

// The model of an operation on a rectangle, clipped to its non-empty part.
void apply(Bitmap& bitmap, const IntRect& rect, bool value) {
  if (!rect.is_empty()) {
    bitmap.set(rect, value);
  }
}

bool matches(const Region& region, const Bitmap& bitmap) {
  for (int y = grid_min - 1; y <= grid_max; y++) {
    for (int x = grid_min - 1; x <= grid_max; x++) {
      const bool in_grid =
          x >= grid_min && x < grid_max && y >= grid_min && y < grid_max;
      if (region.contains(x, y) != (in_grid && bitmap.get(x, y))) {
        return false;
      }
    }
  }
  return true;
}

}  // namespace

LIBNGUI_FUZZ_TARGET(Region) {
  // What is tested: Arbitrary sequences of Region operations (Set, Include,
  // Exclude, intersect_with, exclusive_include, copy and move) on two regions,
  // against a bitmap model of the same operations.
  // Success criteria: After every operation both regions cover exactly the
  // pixels of their model, are in canonical banded form, answer Intersects
  // like the model, and compare equal exactly when their models are equal.
  // Why it matters: The region is the clip state of the Canvas
  // (specification 7) and a port of 1,600 lines of X11 banding code; the
  // half-open conversion and the canonical form are what a bitmap oracle
  // checks exhaustively and hand-written tests cannot.
  //
  // Given
  Reader reader(data);
  Region a;
  Region b;
  Bitmap model_a;
  Bitmap model_b;

  for (int step = 0; step < 64 && !reader.at_end(); step++) {
    // When
    const std::uint8_t operation = reader.byte() % 11;
    const IntRect rect = reader.rect();
    switch (operation) {
      case 0:
        a.include(rect);
        apply(model_a, rect, true);
        break;
      case 1:
        a.exclude(rect);
        apply(model_a, rect, false);
        break;
      case 2:
        b.include(rect);
        apply(model_b, rect, true);
        break;
      case 3:
        b.exclude(rect);
        apply(model_b, rect, false);
        break;
      case 4:
        a.intersect_with(b);
        model_a.combine(model_b, [](bool p, bool q) { return p && q; });
        break;
      case 5:
        a.include(b);
        model_a.combine(model_b, [](bool p, bool q) { return p || q; });
        break;
      case 6:
        a.exclude(b);
        model_a.combine(model_b, [](bool p, bool q) { return p && !q; });
        break;
      case 7:
        a.exclusive_include(b);
        model_a.combine(model_b, [](bool p, bool q) { return p != q; });
        break;
      case 8:
        a.set(rect);
        model_a = Bitmap();
        apply(model_a, rect, true);
        break;
      case 9:
        a = b;
        model_a = model_b;
        break;
      case 10:
        // The moved-from region must be empty, as documented.
        a = std::move(b);
        model_a = model_b;
        model_b = Bitmap();
        break;
      default:
        break;
    }

    // Then
    LIBNGUI_FUZZ_CHECK(ngui::test::is_canonical(a));
    // NOLINTNEXTLINE(bugprone-use-after-move): checks the moved-from state
    LIBNGUI_FUZZ_CHECK(ngui::test::is_canonical(b));
    LIBNGUI_FUZZ_CHECK(matches(a, model_a));
    LIBNGUI_FUZZ_CHECK(matches(b, model_b));
    LIBNGUI_FUZZ_CHECK(a.intersects(rect) ==
                       (!rect.is_empty() && model_a.any_in(rect)));
    LIBNGUI_FUZZ_CHECK((a == b) == (model_a == model_b));
  }
}
