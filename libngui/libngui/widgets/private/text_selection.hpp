/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// The selection of a TextView and the text an input method composes in it:
// the offsets, and the rules by which they follow the text. Both know
// neither the text nor the view, which keeps the offsets within the text and
// draws what they say.

#include <algorithm>
#include <cstdint>
#include <optional>

namespace ngui::widgets::details {

// The selected bytes from start() to end(), none if both are the same, and
// the caret. The caret is where the keys move from. It is at start() of an
// empty selection and at one end of another, but for one moment: the keys, the
// mouse and assistive technology move it first, and TextView::select() lets the
// selection follow.
class TextSelection {
 public:
  [[nodiscard]] std::int32_t start() const { return start_; }
  [[nodiscard]] std::int32_t end() const { return end_; }
  [[nodiscard]] std::int32_t caret() const { return caret_; }
  [[nodiscard]] std::int32_t length() const { return end_ - start_; }
  [[nodiscard]] bool is_empty() const { return start_ == end_; }

  // Nothing selected, the caret at \a offset.
  void collapse_to(std::int32_t offset) { start_ = end_ = caret_ = offset; }
  // Selects from \a start to \a end, not before \a start. A caret at one of
  // the two stays, any other goes to \a end.
  void set_range(std::int32_t start, std::int32_t end) {
    start_ = start;
    end_ = end;
    if (caret_ != start) {
      caret_ = end;
    }
  }
  // The caret alone; the selection stays.
  void move_caret(std::int32_t offset) { caret_ = offset; }

  // \a length bytes were inserted at \a offset: a caret or selection that
  // does not end before them collapses behind them, as if they had been
  // typed at its start.
  void text_inserted(std::int32_t offset, std::int32_t length) {
    if (offset <= end_) {
      collapse_to(start_ + length);
    }
  }
  // The bytes from \a from to \a to were removed: each offset behind them
  // moves with its text, one within them goes to \a from.
  void text_removed(std::int32_t from, std::int32_t to) {
    start_ = after_removal(start_, from, to);
    end_ = after_removal(end_, from, to);
    caret_ = after_removal(caret_, from, to);
  }

 private:
  static std::int32_t after_removal(std::int32_t offset, std::int32_t from,
                                    std::int32_t to) {
    return offset >= to ? offset - (to - from) : std::min(offset, from);
  }

  std::int32_t start_ = 0;
  std::int32_t end_ = 0;
  std::int32_t caret_ = 0;
};

// The text an input method composes in the view (Haiku's InlineInput), and
// the part of it the method shows as selected. It begins without text.
class TextComposition {
 public:
  // Whether composed text is in the view; the rest holds only then.
  [[nodiscard]] bool is_active() const { return active_; }
  [[nodiscard]] std::int32_t start() const { return start_; }
  [[nodiscard]] std::int32_t end() const { return start_ + length_; }
  // The selected part, in the view's text; none if both are the same.
  [[nodiscard]] std::int32_t selection_start() const {
    return start_ + selection_start_;
  }
  [[nodiscard]] std::int32_t selection_end() const {
    return start_ + selection_end_;
  }

  // \a length bytes at \a start are composed now. The input method selects
  // them from \a selection_start to \a selection_end, counted from \a start,
  // or nothing without an end; what lies outside the text is cut off.
  void show(std::int32_t start, std::int32_t length,
            std::int32_t selection_start,
            std::optional<std::int32_t> selection_end) {
    active_ = true;
    in_text_ = false;
    start_ = start;
    length_ = length;
    selection_start_ = std::clamp(selection_start, 0, length);
    selection_end_ = std::clamp(selection_end.value_or(selection_start_),
                                selection_start_, length);
  }
  // Whether the view's text holds the composed text now: not while
  // insert_text() and delete_text(), hooks, still move it.
  [[nodiscard]] bool is_in_text() const { return in_text_; }
  void set_in_text(bool in_text) { in_text_ = in_text; }
  // The view took \a length bytes instead of those shown.
  void set_length(std::int32_t length) {
    length_ = length;
    selection_start_ = std::min(selection_start_, length);
    selection_end_ = std::min(selection_end_, length);
  }
  // The composed text left the view.
  void finish() { active_ = false; }

 private:
  bool active_ = false;
  bool in_text_ = false;
  std::int32_t start_ = 0;
  std::int32_t length_ = 0;
  std::int32_t selection_start_ = 0;
  std::int32_t selection_end_ = 0;
};

}  // namespace ngui::widgets::details
