/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The rounded clip (Canvas::ClipRRect(), specification 7.1): recorded with
// the clip region, kept by Save() and Restore(), serialized, dumped and
// exported to SVG.

#include <libngui/gfx/canvas.hpp>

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

const Paint kRed{.color = {1, 0, 0, 1}};

TEST(ClipRRectTest, TheCanvasRecordsTheShapeWithTheRegion) {
  // What is tested: A canvas of 100 x 100, translated by (5, 5), clipped to
  //   a rounded rectangle (0, 0, 40, 30) with radius 8; a rectangle filled
  //   in it, then after Restore() another; and one under a second, empty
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
  canvas.Save();
  canvas.Translate(5, 5);
  canvas.ClipRRect({{0, 0, 40, 30}, Radii::Uniform(8)});
  canvas.FillRect({0, 0, 100, 100}, kRed);
  canvas.Restore();
  canvas.FillRect({0, 0, 10, 10}, kRed);
  canvas.Save();
  canvas.ClipRRect({{20, 20, 20, 40}, Radii::Uniform(4)});
  canvas.FillRect({0, 0, 100, 100}, kRed);
  canvas.Restore();
  const DisplayListRef list = canvas.Finish();

  // Then
  ASSERT_EQ(list->OpCount(), 2u);
  auto op = list->Ops().begin();
  const std::uint32_t first = (*op).ClipIndex();
  ++op;
  const std::uint32_t second = (*op).ClipIndex();
  ASSERT_EQ(list->Clip(first).size(), 1u);
  EXPECT_EQ(list->Clip(first)[0], (IntRect{5, 5, 45, 35}));
  ASSERT_EQ(list->ClipShapes(first).size(), 1u);
  EXPECT_EQ(list->ClipShapes(first)[0],
            (RRect{{5, 5, 45, 35}, Radii::Uniform(8)}));
  EXPECT_TRUE(list->ClipShapes(second).empty());
  EXPECT_EQ(list->Clip(second)[0], (IntRect{0, 0, 100, 100}));
}

// A list of 100 x 100 with a red fill under the rounded clip (10, 10, 60,
// 50) of radius 12.
DisplayListRef RoundedList() {
  Canvas canvas({0, 0, 100, 100});
  canvas.ClipRRect({{10, 10, 60, 50}, Radii::Uniform(12)});
  canvas.FillRect({0, 0, 100, 100}, kRed);
  return canvas.Finish();
}

TEST(ClipRRectTest, TheShapeIsSerializedDumpedAndExported) {
  // What is tested: The list of RoundedList(): serialized and read back;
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
  const DisplayListRef list = RoundedList();
  std::vector<std::byte> bytes = list->Serialize();
  std::vector<std::byte> damaged = bytes;
  // header 48, the clip's count 4 and rectangle 16, its shape count 4,
  // then the shape: rect 16, radii tl at 16
  const float huge = 1000;
  std::memcpy(damaged.data() + 48 + 4 + 16 + 4 + 16, &huge, sizeof(huge));
  const ngui::test::FixedTextSystem text;

  // When
  const auto restored = DisplayList::Deserialize(bytes);
  const auto rejected = DisplayList::Deserialize(damaged);
  const std::string dump = DumpText(*list);
  const auto svg = ExportSvg(*list, list->Bounds(), {}, &text);

  // Then
  ASSERT_TRUE(restored.has_value()) << restored.error().message;
  EXPECT_EQ((*restored)->Serialize(), bytes);
  ASSERT_EQ((*restored)->ClipShapes(0).size(), 1u);
  EXPECT_EQ((*restored)->ClipShapes(0)[0], list->ClipShapes(0)[0]);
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
