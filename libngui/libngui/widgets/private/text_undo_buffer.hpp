// SPDX-FileCopyrightText: 2001-2020 Haiku, Inc. All rights reserved.
// SPDX-FileCopyrightText: 2026 The NewGUI Authors
// SPDX-FileContributor: Hiroshi Lockheimer
// SPDX-FileContributor: John Scipione <jscipione@gmail.com>
// SPDX-FileContributor: Ingo Weinhold <ingo_weinhold@gmx.de>
// SPDX-FileContributor: Stephan Aßmus <superstippi@gmx.de>
// SPDX-FileContributor: Axel Dörfler <axeld@pinc-software.de>
// SPDX-FileContributor: Oliver Tappe <zooey@hirschkaefer.de>
// SPDX-FileContributor: Stefano Ceccherini <stefano.ceccherini@gmail.com>
// SPDX-FileContributor: Marc Flerackers <mflerackers@androme.be>
//
// SPDX-License-Identifier: MIT

// Ported from Haiku: src/kits/interface/textview_support/UndoBuffer.cpp (commit
// b1d497bb69): TextView::UndoBuffer and the undo steps of cut, paste, drop,
// clear and typing. Nested classes of TextView, which text_view.cpp needs
// complete to destroy a TextView and the other files of TextView to record a
// step; included by these files only.
//
// Hiroshi Lockheimer: BTextView is based on his STEngine.

#pragma once

#include <libngui/clipboard.hpp>
#include <libngui/private/view_private.hpp>
#include <libngui/widgets/private/text_selection.hpp>
#include <libngui/widgets/private/text_style_buffer.hpp>
#include <libngui/widgets/private/text_view_internal.hpp>
#include <libngui/widgets/text_view.hpp>
#include <libngui/window.hpp>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ngui::widgets {

// Ported from Haiku: src/kits/interface/textview_support/UndoBuffer.cpp
// (commit b1d497bb69), with std::string. The
// runs are kept as the style buffer has them (colors that follow the text
// color included). NewGUI: the selection is read from the view's members
// (Haiku: GetSelection(), which gives 0, 0 in a view that is not
// selectable, though it can be edited there).
class TextView::UndoBuffer {
 public:
  UndoBuffer(TextView* text_view, UndoState state)
      : text_view_(text_view),
        start_(text_view->selection_->start()),
        end_(text_view->selection_->end()),
        state_(state) {
    text_data_ = text_view_->get_text(start_, end_ - start_);
    if (text_view_->is_stylable()) {
      run_array_ = text_view_->style_runs(start_, end_);
    }
  }

  virtual ~UndoBuffer() = default;
  UndoBuffer(const UndoBuffer&) = delete;
  UndoBuffer& operator=(const UndoBuffer&) = delete;
  UndoBuffer(UndoBuffer&&) = delete;
  UndoBuffer& operator=(UndoBuffer&&) = delete;

  // Undoes the step, or redoes it once it is undone. NewGUI: a step that
  // could not be done stays to be done (the redo of a cut whose clipboard
  // does not take the text).
  void undo(Clipboard* clipboard) {
    const ngui::details::ViewWatch watch(text_view_);
    watch_ = &watch;
    const bool done = redo_ ? redo_self(clipboard) : undo_self(clipboard);
    if (done) {
      redo_ = !redo_;
    }
    watch_ = nullptr;
  }

  // The edit this step recorded gave insert_text(), a hook, \a asked bytes,
  // and the text grew by \a inserted: what undoing takes out again.
  virtual void text_inserted(std::int32_t /* asked*/,
                             std::int32_t /* inserted*/) {}

  UndoState state(bool* is_redo) const {
    if (is_redo != nullptr) {
      *is_redo = redo_;
    }

    return state_;
  }

 protected:
  virtual bool undo_self(Clipboard* /* clipboard*/) {
    select(start_, start_);
    insert_styled(start_, text_data_, run_array_);
    select(start_, start_);
    return true;
  }

  virtual bool redo_self(Clipboard* /* clipboard*/) { return true; }

  // What a step replays with. NewGUI: undo and redo put back what was
  // there: at the offsets the step recorded, in a view that cannot be
  // selected too (where select() does nothing), and beyond max_bytes(),
  // which limits what the user enters and not the text (set_text()). Haiku
  // replays through Select(), Insert() and Delete().
  //
  // Each of them runs hooks of the view (insert_text(), delete_text(),
  // select()). Once a hook replaced this record, as set_text() does, the
  // rest of the replay does nothing: its offsets belong to the text that is
  // gone. TextView::undo() keeps the record until the replay is over. The
  // same goes once a hook of the new layout destroyed the view.
  [[nodiscard]] bool replaced() const {
    return (watch_ != nullptr && watch_->destroyed()) ||
           text_view_->undo_.get() != this;
  }

  void select(std::int32_t start, std::int32_t end) const {
    if (!replaced()) {
      text_view_->restore_selection(start, end);
    }
  }

  void erase(std::int32_t start, std::int32_t end) const {
    if (!replaced()) {
      text_view_->erase(start, end);
    }
  }

  // How many bytes the text grew by: insert_text() may put in another text.
  std::int32_t insert(std::int32_t offset, std::string_view text,
                      const TextRunArray* runs = nullptr) const {
    if (replaced() || text.empty()) {
      return 0;
    }
    const std::int32_t before = text_view_->text_length();
    text_view_->do_insert_text(text, offset, runs);
    return replaced() ? 0 : std::max(text_view_->text_length() - before, 0);
  }

  void insert_styled(
      std::int32_t offset, std::string_view text,
      const std::vector<details::TextStyleRunEntry>& runs) const {
    if (!replaced()) {
      text_view_->insert_styled(offset, text, runs);
    }
  }

  TextView* text_view_;
  std::int32_t start_ = 0;
  std::int32_t end_ = 0;
  std::string text_data_;
  std::vector<details::TextStyleRunEntry> run_array_;
  bool redo_ = false;

 private:
  UndoState state_;
  // the view, while the step is replayed
  const ngui::details::ViewWatch* watch_ = nullptr;
};

class TextView::CutUndoBuffer : public TextView::UndoBuffer {
 public:
  explicit CutUndoBuffer(TextView* text_view)
      : UndoBuffer(text_view, UndoState::cut) {}

 protected:
  bool redo_self(Clipboard* clipboard) override {
    // NewGUI: the clipboard first, and the text goes only once the
    // clipboard has it, as in TextView::cut() (Haiku: the text first,
    // whatever became of the copy)
    const TextRunArray runs = text_view_->resolved_runs(run_array_);
    if (!details::put_on_clipboard(clipboard, text_data_,
                                   run_array_.empty() ? nullptr : &runs)) {
      return false;
    }
    select(start_, start_);
    erase(start_, end_);
    return true;
  }
};

class TextView::PasteUndoBuffer : public TextView::UndoBuffer {
 public:
  PasteUndoBuffer(TextView* text_view, std::string_view text,
                  std::optional<TextRunArray> run_array)
      : UndoBuffer(text_view, UndoState::paste),
        paste_text_(text),
        paste_run_array_(std::move(run_array)),
        pasted_length_(static_cast<std::int32_t>(text.size())) {}

  void text_inserted(std::int32_t /* asked*/, std::int32_t inserted) override {
    pasted_length_ = inserted;
  }

 protected:
  bool undo_self(Clipboard* /* clipboard*/) override {
    select(start_, start_);
    erase(start_, start_ + pasted_length_);
    insert_styled(start_, text_data_, run_array_);
    select(start_, end_);
    return true;
  }

  bool redo_self(Clipboard* /* clipboard*/) override {
    select(start_, start_);
    erase(start_, end_);
    pasted_length_ =
        insert(start_, paste_text_,
               paste_run_array_.has_value() ? &*paste_run_array_ : nullptr);
    select(start_ + pasted_length_, start_ + pasted_length_);
    return true;
  }

 private:
  std::string paste_text_;
  std::optional<TextRunArray> paste_run_array_;
  std::int32_t pasted_length_;
};

class TextView::DropUndoBuffer : public TextView::UndoBuffer {
 public:
  DropUndoBuffer(TextView* text_view, std::string_view text,
                 std::optional<TextRunArray> run_array, std::int32_t location,
                 bool internal_drop)
      : UndoBuffer(text_view, UndoState::drop),
        drop_text_(text),
        drop_run_array_(std::move(run_array)),
        drop_location_(location),
        dropped_length_(static_cast<std::int32_t>(text.size())),
        internal_drop_(internal_drop) {
    // NewGUI: by the selection moved (Haiku: by the text dropped)
    if (internal_drop_ && drop_location_ >= end_) {
      drop_location_ -= end_ - start_;
    }
  }

  void text_inserted(std::int32_t /* asked*/, std::int32_t inserted) override {
    dropped_length_ = inserted;
  }

 protected:
  bool undo_self(Clipboard* /* clipboard*/) override {
    select(drop_location_, drop_location_);
    erase(drop_location_, drop_location_ + dropped_length_);
    if (internal_drop_) {
      select(start_, start_);
      insert_styled(start_, text_data_, run_array_);
    }
    select(start_, end_);
    return true;
  }

  bool redo_self(Clipboard* /* clipboard*/) override {
    if (internal_drop_) {
      select(start_, start_);
      erase(start_, end_);
    }
    select(drop_location_, drop_location_);
    dropped_length_ =
        insert(drop_location_, drop_text_,
               drop_run_array_.has_value() ? &*drop_run_array_ : nullptr);
    select(drop_location_, drop_location_ + dropped_length_);
    return true;
  }

 private:
  std::string drop_text_;
  std::optional<TextRunArray> drop_run_array_;
  std::int32_t drop_location_;
  std::int32_t dropped_length_;
  bool internal_drop_;
};

class TextView::ClearUndoBuffer : public TextView::UndoBuffer {
 public:
  explicit ClearUndoBuffer(TextView* text_view)
      : UndoBuffer(text_view, UndoState::clear) {}

 protected:
  bool redo_self(Clipboard* /* clipboard*/) override {
    select(start_, start_);
    erase(start_, end_);
    return true;
  }
};

class TextView::TypingUndoBuffer : public TextView::UndoBuffer {
 public:
  explicit TypingUndoBuffer(TextView* text_view)
      : UndoBuffer(text_view, UndoState::typing),
        typed_start_(start_),
        typed_end_(end_) {}

  void input_character(std::int32_t length) {
    const std::int32_t start = text_view_->selection_->start();
    const std::int32_t end = text_view_->selection_->end();

    if (!continues_at(start, end)) {
      reset();
    }

    typed_end_ += length;
  }

  // The text from \a start to \a end came in through an input method.
  void input_composed(std::int32_t start, std::int32_t end) {
    if (!continues_at(start, start)) {
      begin_at(start, start);
    }
    typed_end_ = end;
  }

  void text_inserted(std::int32_t asked, std::int32_t inserted) override {
    typed_end_ = std::max(typed_end_ + inserted - asked, typed_start_);
  }

  void backward_erase() {
    const std::int32_t start = text_view_->selection_->start();
    const std::int32_t end = text_view_->selection_->end();

    // the grapheme Backspace removes (Haiku: the code point)
    const std::int32_t char_len =
        start - text_view_->previous_grapheme_start(start);

    if (!continues_at(start, end)) {
      reset();
      // if we've got a selection, we're already done
      if (start != end) {
        return;
      }
    }

    typed_start_ = start - char_len;
    text_data_.insert(0, text_view_->get_text(typed_start_, char_len));
    typed_end_ -= char_len;
  }

  void forward_erase() {
    const std::int32_t start = text_view_->selection_->start();
    const std::int32_t end = text_view_->selection_->end();

    // the grapheme Delete removes (Haiku: the code point)
    const std::int32_t char_len =
        text_view_->next_grapheme_start(start) - start;

    if (!continues_at(start, end)) {
      reset();
      // if we've got a selection, we're already done
      if (start_ == end_) {
        text_data_ = text_view_->get_text(start, char_len);
      }
    } else {
      text_data_ += text_view_->get_text(start, char_len);
    }
  }

 protected:
  bool undo_self(Clipboard* /* clipboard*/) override {
    typed_text_ = text_view_->get_text(typed_start_, typed_end_ - typed_start_);

    select(typed_start_, typed_start_);
    erase(typed_start_, typed_end_);
    (void)insert(typed_start_, text_data_);
    select(start_, end_);
    undone_++;
    return true;
  }

  bool redo_self(Clipboard* /* clipboard*/) override {
    select(typed_start_, typed_start_);
    erase(typed_start_,
          typed_start_ + static_cast<std::int32_t>(text_data_.size()));
    typed_end_ = typed_start_ + insert(typed_start_, typed_text_);
    undone_--;
    return true;
  }

 private:
  // Whether a key at the selection \a start to \a end goes on with this
  // step: the caret is where its typing ended, and the step was not undone.
  // NewGUI: every key begins a new step after an undo (Haiku: only Delete;
  // Backspace and typed text went into the undone step, whose next undo then
  // ran as a redo and took out text nobody had touched).
  [[nodiscard]] bool continues_at(std::int32_t start, std::int32_t end) const {
    return start == typed_end_ && end == typed_end_ && undone_ == 0;
  }

  void reset() {
    begin_at(text_view_->selection_->start(), text_view_->selection_->end());
  }

  // Begins a new step, which replaces the text from \a start to \a end.
  void begin_at(std::int32_t start, std::int32_t end) {
    start_ = start;
    end_ = end;
    text_data_ = text_view_->get_text(start_, end_ - start_);
    typed_start_ = start_;
    typed_end_ = start_;

    typed_text_.clear();

    redo_ = false;
    undone_ = 0;
  }

  std::string typed_text_;
  std::int32_t typed_start_;
  std::int32_t typed_end_;
  std::int32_t undone_ = 0;
};

}  // namespace ngui::widgets
