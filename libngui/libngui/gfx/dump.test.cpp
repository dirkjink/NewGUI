/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The dumps of lists the checks of the Canvas and of deserialize() would
// not let through: the builder records whatever it gets.

#include <libngui/gfx/dump.hpp>

#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/int_rect.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/gfx/private/display_list_builder.hpp>
#include <libngui/gfx/private/dump_number.hpp>
#include <libngui/gfx/region.hpp>

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>

namespace {

using namespace ngui::gfx;

constexpr float infinity = std::numeric_limits<float>::infinity();
constexpr float nan = std::numeric_limits<float>::quiet_NaN();

TEST(DumpUnitTest, NumbersThatAreNotFiniteHaveNames) {
  // What is tested: details::dump_number() with NaN, +infinity, -infinity,
  // -0.0001 and 2.5.
  // Success criteria: "nan", "inf", "-inf", "0" and "2.5".
  // Why it matters: The text dump and the SVG export write every number
  // through it; a value that is not finite must still give a readable,
  // locale-independent word instead of whatever the library prints.
  //
  // When / Then
  EXPECT_EQ(details::dump_number(nan), "nan");
  EXPECT_EQ(details::dump_number(infinity), "inf");
  EXPECT_EQ(details::dump_number(-infinity), "-inf");
  EXPECT_EQ(details::dump_number(-0.0001F), "0");
  EXPECT_EQ(details::dump_number(2.5F), "2.5");
}

TEST(DumpUnitTest, UncheckedListsStillGiveValidJson) {
  // What is tested: dump_text() and dump_json() of a list from the builder
  // with a NaN rectangle edge and an infinite stroke width.
  // Success criteria: The text writes "nan" and "inf"; the JSON writes null
  // for each number that is not finite (JSON has no NaN).
  // Why it matters: The dumps are the tool to look at lists that went
  // wrong; they must not themselves produce invalid JSON for them.
  //
  // Given
  details::DisplayListBuilder builder({0, 0, 10, 10});
  const std::uint32_t clip =
      builder.add_clip(Region(IntRect{.x0 = 0, .y0 = 0, .x1 = 10, .y1 = 10}));
  builder.fill_rect(clip, {nan, 0, 10, 10},
                    Paint{.color = {1, 0, 0, 1}, .stroke_width = infinity});
  const DisplayListRef list = builder.finish();

  // When
  const std::string text = dump_text(*list);
  const std::string json = dump_json(*list);

  // Then
  EXPECT_NE(text.find("FillRect rect=[nan 0 10 10] color=(1 0 0 1) width=inf"
                      " cap=Butt join=Miter aa=1"),
            std::string::npos)
      << text;
  EXPECT_NE(json.find(R"("rect":[null,0,10,10],"paint":{"color":[1,0,0,1],)"
                      R"("width":null,"cap":"Butt","join":"Miter")"),
            std::string::npos)
      << json;
}

TEST(DumpUnitTest, ListsNestedTooDeeplyEndInAMarker) {
  // What is tested: dump_text() and dump_json() of lists nested with the
  // builder 44 levels deeper than DisplayList::max_depth, the innermost
  // filling a rectangle.
  // Success criteria: max_depth levels below the outer list are written:
  // the text has max_depth + 1 "DisplayList" lines and once the line
  // "nested too deeply, not written", indented max_depth + 1 levels; the
  // JSON has max_depth + 1 "bounds" and once "list":null. The rectangle
  // of the innermost list is in neither.
  // Why it matters: The writers recurse for each level. Neither the
  // Canvas nor deserialize() lets a list nest deeper than max_depth; a
  // list that broke that rule must still not overflow the stack of the
  // tool one looks at it with.
  //
  // Given
  const auto clip = [](details::DisplayListBuilder& builder) {
    return builder.add_clip(
        Region(IntRect{.x0 = 0, .y0 = 0, .x1 = 4, .y1 = 4}));
  };
  details::DisplayListBuilder leaf({0, 0, 4, 4});
  leaf.fill_rect(clip(leaf), {0, 0, 4, 4}, Paint{.color = {1, 0, 0, 1}});
  DisplayListRef list = leaf.finish();
  for (int level = 0; level < DisplayList::max_depth + 44; level++) {
    details::DisplayListBuilder builder({0, 0, 4, 4});
    builder.draw_list(clip(builder), list, {0, 0});
    list = builder.finish();
  }
  const auto count = [](const std::string& text, const std::string& part) {
    std::size_t found = 0;
    for (std::size_t at = text.find(part); at != std::string::npos;
         at = text.find(part, at + part.size())) {
      found++;
    }
    return found;
  };
  const auto levels = static_cast<std::size_t>(DisplayList::max_depth) + 1;

  // When
  const std::string text = dump_text(*list);
  const std::string json = dump_json(*list);

  // Then
  EXPECT_EQ(count(text, "DisplayList bounds="), levels);
  EXPECT_EQ(count(text, "\n" + std::string(2 * levels, ' ') +
                            "nested too deeply, not written\n"),
            1U);
  EXPECT_EQ(count(text, "FillRect"), 0U);
  EXPECT_EQ(count(json, "\"bounds\""), levels);
  EXPECT_EQ(count(json, "\"list\":null"), 1U);
  EXPECT_EQ(count(json, "FillRect"), 0U);
}

}  // namespace
