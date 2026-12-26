// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#include <libngui/flags.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <type_traits>

// In a named namespace, as the enumerations of the library and of programs.
// NOLINTBEGIN(misc-use-internal-linkage)
namespace test_flags {

enum class State : std::uint32_t {
  focused = 1U << 0,
  clicked = 1U << 1,
  disabled = 1U << 2
};
LIBNGUI_FLAG_ENUM(State)

enum class Border : std::uint8_t {
  left = 1U << 0,
  right = 1U << 1,
  top = 1U << 2,
  bottom = 1U << 3
};
LIBNGUI_FLAG_ENUM(Border)

enum class NotOptedIn : std::uint8_t { a = 1 };

}  // namespace test_flags
// NOLINTEND(misc-use-internal-linkage)

namespace {

using test_flags::Border;
using test_flags::State;
using StateFlags = ngui::Flags<State>;
using BorderFlags = ngui::Flags<Border>;

static_assert(std::is_trivially_copyable_v<StateFlags>);
static_assert(ngui::flag_enum<State>);
static_assert(!ngui::flag_enum<test_flags::NotOptedIn>);

TEST(FlagsTest, CombineAndQuery) {
  // What is tested: Building a set with `E | E`, querying it with has(),
  // has_any() and is_empty(), and raw().
  // Success criteria: The set holds exactly the combined flags, and its raw
  // value is the bitwise or of the enumerators.
  // Why it matters: Control states and border masks of the looks are written
  // this way (specification 18.3, L5); it replaces Haiku's B_ constants.
  //
  // Given
  constexpr StateFlags state = State::focused | State::clicked;

  // When / Then
  static_assert(state.has(State::focused) && state.has(State::clicked));
  static_assert(!state.has(State::disabled));
  static_assert(state.has_any(State::clicked | State::disabled));
  static_assert(!StateFlags().has_any(State::focused));
  static_assert(StateFlags().is_empty());
  static_assert(state.raw() == 0b011U);
  static_assert(StateFlags::from_raw(0b011U) == state);
}

TEST(FlagsTest, ModifyInPlace) {
  // What is tested: set(), clear() and the compound operators.
  // Success criteria: Each modifies exactly the bits of its operand.
  // Why it matters: Views update their state flags in place on every event;
  // a wrong mask would leave a control stuck in a state.
  //
  // Given
  BorderFlags borders = Border::left;

  // When
  borders.set(Border::top).set(Border::left, false);
  borders |= Border::bottom;

  // Then
  EXPECT_EQ(borders, Border::top | Border::bottom);
  borders ^= Border::top | Border::right;
  EXPECT_EQ(borders, Border::right | Border::bottom);
  borders &= Border::right;
  EXPECT_EQ(borders, BorderFlags(Border::right));
  borders.clear(Border::right);
  EXPECT_TRUE(borders.is_empty());
  EXPECT_EQ((~BorderFlags(Border::left)).raw(), 0xfeU);
  EXPECT_EQ((BorderFlags(Border::left) & Border::right).raw(), 0U);
  EXPECT_EQ((BorderFlags(Border::left) ^ Border::left).raw(), 0U);
}

}  // namespace
