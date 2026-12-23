/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/widgets/private/text_selection.hpp>

#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

namespace ngui::widgets::details {
namespace {

using Offsets = std::array<std::int32_t, 3>;

// Start, end and caret.
Offsets offsets(const TextSelection& selection) {
  return {selection.start(), selection.end(), selection.caret()};
}

// Start and end of the composed text and of its selected part.
std::array<std::int32_t, 4> offsets(const TextComposition& composition) {
  return {composition.start(), composition.end(), composition.selection_start(),
          composition.selection_end()};
}

TEST(TextSelectionTest, RemovedTextTakesTheOffsetsWithIt) {
  // What is tested: The bytes 4 to 8 removed under six selections with the
  //   caret at their end: behind the range, within it, from within to behind
  //   it, from before to within it, around it, and before it.
  // Success criteria: Offsets behind the range move by its four bytes, those
  //   within it go to 4, those before it stay, the caret like the others.
  // Why it matters: Every deletion goes through this rule; an offset it
  //   leaves behind points into other text or beyond the end.
  //
  // Given
  const std::vector<std::array<std::int32_t, 2>> selected = {
      {8, 10}, {5, 7}, {6, 10}, {2, 6}, {2, 10}, {1, 3}};

  // When
  std::vector<Offsets> after;
  for (const auto& [start, end] : selected) {
    TextSelection selection;
    selection.set_range(start, end);
    selection.move_caret(end);
    selection.text_removed(4, 8);
    after.push_back(offsets(selection));
  }

  // Then
  const std::vector<Offsets> expected = {{4, 6, 6}, {4, 4, 4}, {4, 6, 6},
                                         {2, 4, 4}, {2, 6, 6}, {1, 3, 3}};
  EXPECT_EQ(after, expected);
}

TEST(TextSelectionTest, TheCaretIsAtAnEndOfTheSelection) {
  // What is tested: The bytes 2 to 5 selected with the caret before at 0, 2,
  //   3, 5 and 9.
  // Success criteria: The caret stays at 2 and at 5; from elsewhere it goes to
  //   the selection's end, 5.
  // Why it matters: Shift and an arrow extend the selection from the caret,
  //   and screen readers are told the end it is at; a caret left elsewhere by
  //   a program's select() did both wrongly.
  //
  // Given
  const std::vector<std::int32_t> carets = {0, 2, 3, 5, 9};

  // When
  std::vector<std::int32_t> after;
  for (const std::int32_t caret : carets) {
    TextSelection selection;
    selection.move_caret(caret);
    selection.set_range(2, 5);
    after.push_back(selection.caret());
  }

  // Then
  EXPECT_EQ(after, (std::vector<std::int32_t>{5, 2, 5, 5, 5}));
}

TEST(TextSelectionTest, InsertedTextCollapsesWhatItDoesNotFollow) {
  // What is tested: Three bytes inserted before, at the end of and behind the
  //   selection from 2 to 5, whose caret is at its start.
  // Success criteria: Before it and at its end the selection collapses three
  //   bytes behind its start; behind it nothing changes.
  // Why it matters: insert_text() is a hook that programs call and override;
  //   where it leaves the caret decides where the next key types.
  //
  // Given
  TextSelection selection;
  selection.set_range(2, 5);
  selection.move_caret(2);

  // When
  TextSelection before = selection;
  before.text_inserted(0, 3);
  TextSelection at_end = selection;
  at_end.text_inserted(5, 3);
  TextSelection behind = selection;
  behind.text_inserted(6, 3);

  // Then
  EXPECT_EQ(offsets(before), (Offsets{5, 5, 5}));
  EXPECT_EQ(offsets(at_end), (Offsets{5, 5, 5}));
  EXPECT_EQ(offsets(behind), (Offsets{2, 5, 2}));
  EXPECT_TRUE(before.is_empty());
  EXPECT_EQ(behind.length(), 3);
}

TEST(TextCompositionTest, TheSelectedPartStaysWithinTheComposedText) {
  // What is tested: Six composed bytes at offset 10: selected from 2 to 5;
  //   with only 3 taken by the view; selected from -1 to 9; from 4 to 1; from
  //   2 without an end; and finished.
  // Success criteria: The selected part is 12 to 15, then 12 to 13 of the
  //   shorter text; the whole text for the range beyond it; empty at 14 for
  //   the reversed range and at 12 without an end. The composition is active
  //   from the first text until it is finished.
  // Why it matters: The range comes from the input method, and the text may
  //   be cut by max_bytes(); drawing takes both as offsets into the text.
  //
  // Given
  TextComposition composition;
  const bool active_before = composition.is_active();

  // When
  composition.show(10, 6, 2, 5);
  const bool active = composition.is_active();
  const auto shown = offsets(composition);
  composition.set_length(3);
  const auto cut = offsets(composition);
  composition.show(10, 6, -1, 9);
  const auto beyond = offsets(composition);
  composition.show(10, 6, 4, 1);
  const auto reversed = offsets(composition);
  composition.show(10, 6, 2, std::nullopt);
  const auto open = offsets(composition);
  composition.finish();

  // Then
  using Composed = std::array<std::int32_t, 4>;
  EXPECT_FALSE(active_before);
  EXPECT_TRUE(active);
  EXPECT_EQ(shown, (Composed{10, 16, 12, 15}));
  EXPECT_EQ(cut, (Composed{10, 13, 12, 13}));
  EXPECT_EQ(beyond, (Composed{10, 16, 10, 16}));
  EXPECT_EQ(reversed, (Composed{10, 16, 14, 14}));
  EXPECT_EQ(open, (Composed{10, 16, 12, 12}));
  EXPECT_FALSE(composition.is_active());
}

}  // namespace
}  // namespace ngui::widgets::details
