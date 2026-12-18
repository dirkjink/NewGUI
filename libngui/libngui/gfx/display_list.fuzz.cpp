/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/gfx/display_list.hpp>

#include "fuzz_target.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace {

using ngui::gfx::DisplayList;
using ngui::gfx::Op;
using ngui::gfx::OpCode;

// Where the values read by touch() go, so that the reads are not optimized
// away.
volatile std::uint64_t& sink() {
  static volatile std::uint64_t value = 0;
  return value;
}

// Sums up the rectangles of every clip of the list.
std::uint64_t touch_clips(const DisplayList& list) {
  std::uint64_t sum = 0;
  for (std::uint32_t i = 0; i < list.clip_count(); i++) {
    for (const auto& rect : list.clip(i)) {
      sum += static_cast<std::uint32_t>(rect.x0) ^
             static_cast<std::uint32_t>(rect.y1);
    }
  }
  return sum;
}

// Sums up the arrays of a glyph run operation.
std::uint64_t touch_glyph_run(const Op& op) {
  std::uint64_t sum = 0;
  for (const std::uint32_t glyph : op.glyphs()) {
    sum += glyph;
  }
  for (const auto& position : op.positions()) {
    sum += position.x > 0 ? 1 : 0;
  }
  for (const std::uint32_t cluster : op.clusters()) {
    sum += cluster;
  }
  for (const char c : op.text()) {
    sum += static_cast<unsigned char>(c);
  }
  return sum;
}

// Sums up the arrays of one operation that its code says it has.
std::uint64_t touch_arrays(const Op& op) {
  std::uint64_t sum = 0;
  switch (op.code()) {
    case OpCode::fill_convex_polygon:
    case OpCode::stroke_polyline:
      for (const auto& point : op.points()) {
        sum += point.x != point.y ? 1 : 0;
      }
      break;
    case OpCode::fill_path:
    case OpCode::stroke_path:
      for (const auto verb : op.path_verbs()) {
        sum += static_cast<std::uint8_t>(verb);
      }
      for (const auto& point : op.path_points()) {
        sum += point.x != point.y ? 1 : 0;
      }
      sum += op.to_path().verbs().size();
      break;
    case OpCode::draw_lines:
      for (const auto& line : op.lines()) {
        sum += line.color.a > 0.5F ? 1 : 0;
      }
      break;
    case OpCode::draw_glyph_run:
      sum += touch_glyph_run(op);
      break;
    default:
      break;
  }
  return sum;
}

// Reads every array of every operation, of this list and of its children,
// so that the sanitizers see any access a backend would make; returns the
// number of operations of this list the iterator yielded.
std::uint32_t touch(const DisplayList& list) {
  std::uint64_t sum = touch_clips(list);
  std::uint32_t count = 0;
  for (const Op& op : list.ops()) {
    count++;
    sum += op.clip_index() + op.payload().size();
    sum += touch_arrays(op);
  }
  for (const auto& child : list.children()) {
    touch(*child);
  }
  sink() = sink() + sum;
  return count;
}

}  // namespace

LIBNGUI_FUZZ_TARGET(DisplayList) {
  // What is tested: deserialize() of arbitrary bytes, and serialize() and
  // the iteration of every list it accepts.
  // Success criteria: No input crashes or reads out of bounds (checked by
  // the sanitizers); every accepted input serializes back to exactly the
  // same bytes.
  // Why it matters: A serialized DisplayList may come from outside, for
  // remote rendering (specification 11.3); deserialize() is the boundary
  // that must hold for anything, and the canonical form is what makes
  // snapshots comparable.
  //
  // When
  const auto list = DisplayList::deserialize(std::as_bytes(data));
  if (!list.has_value()) {
    return;
  }

  // Then
  const std::vector<std::byte> again = (*list)->serialize();
  LIBNGUI_FUZZ_CHECK(
      again.size() == data.size() &&
      std::equal(again.begin(), again.end(), std::as_bytes(data).begin()));
  LIBNGUI_FUZZ_CHECK(touch(**list) == (*list)->op_count());
}
