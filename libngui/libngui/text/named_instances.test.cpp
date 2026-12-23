/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/text/private/named_instances.hpp>

#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

using namespace ngui::text::details;

namespace {

constexpr std::uint32_t weight = 0x77676874;        // 'wght'
constexpr std::uint32_t width = 0x77647468;         // 'wdth'
constexpr std::uint32_t optical_size = 0x6f70737a;  // 'opsz'

}  // namespace

TEST(NamedInstancesTest, AnInstanceIsFoundByTheValuesOfItsAxes) {
  // What is tested: The named instances of the variable test font (weights 100
  // to 900, default 400): the number for the weights 400, 700 and 900, for no
  // value, with an axis the font does not have, and for 450; a font that is
  // not variable, a face the file does not have and a missing file.
  // Success criteria: 400 and no value are the default, 0; 700 is the seventh
  // instance and 900 the ninth, the other axis changes nothing; 450 is none.
  // The others have no axes and only their default.
  // Why it matters: DirectWrite and CoreText tell the values of a font, not its
  // number in the file; without it every style of a variable font was drawn as
  // the regular one.
  //
  // Given
  const std::string fonts = LIBNGUI_TEST_FONTS_DIR;
  const std::string file = fonts + "/VariableTest-Subset.ttf";
  const NamedInstances font = read_named_instances(file, 0);
  const auto at = [&font](float value) {
    return find_named_instance(
        font, std::array{AxisValue{.tag = weight, .value = value}});
  };

  // When
  const auto bold_and_wide = find_named_instance(
      font, std::array{AxisValue{.tag = width, .value = 125},
                       AxisValue{.tag = weight, .value = 700}});
  const NamedInstances fixed =
      read_named_instances(fonts + "/NotoSansHebrew-Subset.ttf", 0);
  const NamedInstances no_face = read_named_instances(file, 1);
  const NamedInstances no_file = read_named_instances(fonts + "/none.ttf", 0);

  // Then
  ASSERT_EQ(font.axes.size(), 1U);
  EXPECT_EQ(font.axes[0].tag, weight);
  EXPECT_EQ(font.axes[0].value, 400);
  EXPECT_EQ(font.instances.size(), 9U);
  EXPECT_EQ(at(400), 0U);
  EXPECT_EQ(at(700), 7U);
  EXPECT_EQ(at(900), 9U);
  EXPECT_EQ(at(450), std::nullopt);
  EXPECT_EQ(find_named_instance(font, {}), 0U);
  EXPECT_EQ(bold_and_wide, 7U);
  for (const NamedInstances& other : {fixed, no_face, no_file}) {
    EXPECT_TRUE(other.axes.empty());
    EXPECT_TRUE(other.instances.empty());
    EXPECT_EQ(find_named_instance(other, {}), 0U);
  }
}

TEST(NamedInstancesTest, AnotherOpticalSizeStillFindsTheInstance) {
  // What is tested: A font with the axes weight and optical size, its instances
  // Bold at the sizes 14 and 28: Bold asked for at 28, at 12, and Regular at
  // 12, where the default is at 14.
  // Success criteria: 28 is the second instance, exactly; 12 is the first one
  // with that weight; Regular is the default.
  // Why it matters: CoreText sets the optical size by the size a font is asked
  // for, so its value is often that of no instance.
  //
  // Given
  const NamedInstances font{.axes = {{.tag = weight, .value = 400},
                                     {.tag = optical_size, .value = 14}},
                            .instances = {{700, 14}, {700, 28}}};
  const auto at = [&font](float weight_value, float size) {
    return find_named_instance(
        font, std::array{AxisValue{.tag = weight, .value = weight_value},
                         AxisValue{.tag = optical_size, .value = size}});
  };

  // When / Then
  EXPECT_EQ(at(700, 28), 2U);
  EXPECT_EQ(at(700, 12), 1U);
  EXPECT_EQ(at(400, 12), 0U);
  EXPECT_EQ(at(600, 14), std::nullopt);
}
