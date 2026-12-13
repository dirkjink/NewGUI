/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "fuzz_target.hpp"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>

#include <libngui/gfx/path.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/shape.hpp>

namespace {

using namespace ngui;

// The bytes of a fuzz input, taken one after the other; zeros at the end.
class Bytes {
 public:
  explicit Bytes(std::span<const std::uint8_t> data) : data_(data) {}

  [[nodiscard]] bool at_end() const { return next_ >= data_.size(); }

  std::uint8_t next() { return next_ < data_.size() ? data_[next_++] : 0; }

  // A float from four bytes: any value, NaN and infinity included.
  float next_float() {
    std::uint32_t bits = 0;
    for (int i = 0; i < 4; i++) {
      bits = (bits << 8) | next();
    }
    float value = 0;
    std::memcpy(&value, &bits, sizeof value);
    return value;
  }

  // A coordinate of -1000 .. 1000 in steps of 1/16.
  float small() {
    const auto high = static_cast<std::uint32_t>(next());
    const std::uint32_t value = (high << 8) | next();
    return static_cast<float>(static_cast<int>(value % 32001) - 16000) / 16.0F;
  }

  gfx::Point point(bool wild) {
    if (wild) {
      const float x = next_float();
      return {x, next_float()};
    }
    const float x = small();
    return {x, small()};
  }

 private:
  std::span<const std::uint8_t> data_;
  std::size_t next_ = 0;
};

// Counts the points the iterator hands out.
class CountingIterator : public gfx::ShapeIterator {
 public:
  std::size_t points = 0;

  void iterate_move_to(gfx::Point /*point*/) override { points++; }
  void iterate_line_to(std::span<const gfx::Point> line) override {
    points += line.size();
  }
  void iterate_bezier_to(std::span<const gfx::Point> curves) override {
    LIBNGUI_FUZZ_CHECK(curves.size() % 3 == 0);
    points += curves.size();
  }
  void iterate_arc_to(float /*rx*/, float /*ry*/, float /*angle*/,
                      bool /*large_arc*/, bool /*counter_clock_wise*/,
                      gfx::Point /*point*/) override {
    points += 3;
  }
};

}  // namespace

LIBNGUI_FUZZ_TARGET(Shape) {
  // What is tested: A gfx::Shape built from arbitrary steps (move_to, line_to,
  // bezier_to, arc_to with any radii, angle and flags, Close), with small
  // coordinates or with any float values (NaN and infinity included) as
  // the first byte says; its iteration, to_path() and bounds().
  // Success criteria: No crash or sanitizer report. The iterator hands
  // out curves in threes. to_path() is a valid sequence of verbs; with
  // small coordinates and radii it is finite, and an arc becomes at most
  // four curves; each step adds at most one Close.
  // Why it matters: Shapes come from applications and files (Haiku's
  // archived BShape, icons); the arc conversion computes with radii and
  // angles anyone may pass.
  //
  Bytes bytes(data);
  const bool wild = (bytes.next() & 1) != 0;
  gfx::Shape shape;
  int arcs = 0;
  int others = 0;
  while (!bytes.at_end()) {
    switch (bytes.next() % 6) {
      case 0:
        shape.move_to(bytes.point(wild));
        others++;
        break;
      case 1:
        shape.line_to(bytes.point(wild));
        others++;
        break;
      case 2: {
        const gfx::Point control1 = bytes.point(wild);
        const gfx::Point control2 = bytes.point(wild);
        shape.bezier_to(control1, control2, bytes.point(wild));
        others++;
        break;
      }
      case 3:
      case 4: {
        const float rx = wild ? bytes.next_float() : bytes.small();
        const float ry = wild ? bytes.next_float() : bytes.small();
        const float angle = wild ? bytes.next_float() : bytes.small();
        const std::uint8_t flags = bytes.next();
        shape.arc_to(rx, ry, angle, (flags & 1) != 0, (flags & 2) != 0,
                     bytes.point(wild));
        arcs++;
        break;
      }
      case 5:
        shape.close();
        break;
      default:
        break;
    }
  }

  CountingIterator counter;
  counter.iterate(shape);
  const gfx::Path path = shape.to_path();
  LIBNGUI_FUZZ_CHECK(
      gfx::Path::is_valid_sequence(path.verbs(), path.points().size()));
  (void)shape.bounds();
  if (!wild) {
    LIBNGUI_FUZZ_CHECK(path.is_finite());
    // every step but an arc gives at most one verb plus a Move, an arc
    // at most four curves plus a Move and a line; each step can be
    // followed by one Close (gfx::Shape drops a second one)
    LIBNGUI_FUZZ_CHECK(
        path.verbs().size() <=
        static_cast<std::size_t>((3 * others) + (8 * arcs) + 64));
  }
}
