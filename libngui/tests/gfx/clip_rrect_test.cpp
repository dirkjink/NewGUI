/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The rounded clip (Canvas::clip_rrect(), specification 7.1): recorded with
// the clip region, kept by save() and restore(), serialized, dumped and
// exported to SVG.

#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/int_rect.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/gfx/rrect.hpp>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/dump.hpp>
#include <libngui/gfx/svg_export_backend.hpp>

#include "support/fixed_text_system.hpp"

namespace {

using namespace ngui::gfx;

const Paint red_color{.color = {1, 0, 0, 1}};

TEST(ClipRRectTest, TheCanvasRecordsTheShapeWithTheRegion) {
  // What is tested: A canvas of 100 x 100, translated by (5, 5), clipped to
  //   a rounded rectangle (0, 0, 40, 30) with radius 8; a rectangle filled
  //   in it, then after restore() another; and one under a second, empty
  //   rounded clip.
  // Success criteria: The first fill's clip region is the rounded
  //   rectangle's bounds, translated (5, 5, 45, 35), its clip shape the
  //   rectangle there with radius 8; the second fill has no shape and the
  //   whole canvas; the empty rounded clip drops the operation.
  // Why it matters: A window's content is cut to the frame's rounded
  //   corners (specification 7.1); the shape must be in the list with the
  //   operations it applies to, and only those.
  //
  // Given
  Canvas canvas({0, 0, 100, 100});

  // When
  canvas.save();
  canvas.translate(5, 5);
  canvas.clip_rrect({.rect = {0, 0, 40, 30}, .radii = Radii::uniform(8)});
  canvas.fill_rect({0, 0, 100, 100}, red_color);
  canvas.restore();
  canvas.fill_rect({0, 0, 10, 10}, red_color);
  canvas.save();
  canvas.clip_rrect({.rect = {20, 20, 20, 40}, .radii = Radii::uniform(4)});
  canvas.fill_rect({0, 0, 100, 100}, red_color);
  canvas.restore();
  const DisplayListRef list = canvas.finish();

  // Then
  ASSERT_EQ(list->op_count(), 2U);
  auto op = list->ops().begin();
  const std::uint32_t first = (*op).clip_index();
  ++op;
  const std::uint32_t second = (*op).clip_index();
  ASSERT_EQ(list->clip(first).size(), 1U);
  EXPECT_EQ(list->clip(first)[0], (IntRect{5, 5, 45, 35}));
  ASSERT_EQ(list->clip_shapes(first).size(), 1U);
  EXPECT_EQ(list->clip_shapes(first)[0],
            (RRect{{5, 5, 45, 35}, Radii::uniform(8)}));
  EXPECT_TRUE(list->clip_shapes(second).empty());
  EXPECT_EQ(list->clip(second)[0], (IntRect{0, 0, 100, 100}));
}

// A list of 100 x 100 with a red fill under the rounded clip (10, 10, 60,
// 50) of radius 12.
DisplayListRef rounded_list() {
  Canvas canvas({0, 0, 100, 100});
  canvas.clip_rrect({.rect = {10, 10, 60, 50}, .radii = Radii::uniform(12)});
  canvas.fill_rect({0, 0, 100, 100}, red_color);
  return canvas.finish();
}

TEST(ClipRRectTest, TheShapeIsSerializedDumpedAndExported) {
  // What is tested: The list of rounded_list(): serialized and read back;
  //   its serialized form with the shape's radius made larger than half
  //   the rectangle (not normalized); its text dump; its SVG export.
  // Success criteria: The list reads back with the same shape and writes
  //   the same bytes again; the damaged form is rejected; the dump names
  //   the shape after the clip's rectangles; the SVG clips to a path of the
  //   rounded rectangle inside the group of the rectangles.
  // Why it matters: Lists go over the wire (remote rendering), into the
  //   test tools' dumps and into SVG and PDF exports; the rounded clip must
  //   survive each.
  //
  // Given
  const DisplayListRef list = rounded_list();
  std::vector<std::byte> bytes = list->serialize();
  std::vector<std::byte> damaged = bytes;
  // header 48, the clip's count 4 and rectangle 16, its shape count 4,
  // then the shape: rect 16, radii tl at 16
  const float huge = 1000;
  std::memcpy(damaged.data() + 48 + 4 + 16 + 4 + 16, &huge, sizeof(huge));
  const ngui::test::FixedTextSystem text;

  // When
  const auto restored = DisplayList::deserialize(bytes);
  const auto rejected = DisplayList::deserialize(damaged);
  const std::string dump = dump_text(*list);
  const auto svg = export_svg(*list, list->bounds(), {}, &text);

  // Then
  ASSERT_TRUE(restored.has_value()) << restored.error().message;
  EXPECT_EQ((*restored)->serialize(), bytes);
  ASSERT_EQ((*restored)->clip_shapes(0).size(), 1U);
  EXPECT_EQ((*restored)->clip_shapes(0)[0], list->clip_shapes(0)[0]);
  EXPECT_FALSE(rejected.has_value());
  EXPECT_NE(
      dump.find("clip [10 10 60 50] rrect=[10 10 60 50] radii=(12 12 12 12)"),
      std::string::npos)
      << dump;
  ASSERT_TRUE(svg.has_value()) << svg.error().message;
  EXPECT_NE(svg->find("<clipPath id=\"c2\"><path d=\"M"), std::string::npos)
      << *svg;
  EXPECT_NE(svg->find("<g clip-path=\"url(#c2)\">"), std::string::npos) << *svg;
}

}  // namespace
