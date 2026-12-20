/*
 * Copyright 2001-2020 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/TextView.cpp (commit b1d497bb69),
 * with textview_support/UndoBuffer.cpp. What an application sees of the
 * differences is in the class documentation of TextView; here what a reader
 * of this file needs beyond it.
 * NewGUI:
 * - TextLayout breaks the lines and answers point_at() and offset_at();
 *   refresh() lays out all of the text again.
 * - The caret moves by graphemes in the text's order (Haiku: by code
 *   points). In text with right-to-left runs the left and
 *   right arrows without Command or Option move visually
 *   (TextLayout::caret_left() and caret_right()), a selection
 *   grows from its anchor, and get_text_region() gives the pieces of the
 *   range on the screen (TextLayout::selection_rects()).
 * - highlight(), the caret and the selection invalidate; draw() draws them
 *   while the view is active: the selection on the look's color where the
 *   look has one (ControlLook::text_selection_background()), otherwise
 *   filled with the inverted background and its text drawn inverted
 *   (Haiku: B_OP_INVERT on the screen).
 * - The caret blinks on a MessageRunner (Haiku: pulse() at 500 ms).
 * - Dragging the selection (Haiku's _InitiateDrag()) has no runner of its
 *   own (Haiku's _DISPOSE_DRAG_): the drag reaches the view through
 *   mouse_moved() as any other, and draw() draws the drag caret. The drag
 *   has no "be_actions" (Tracker's trash). A dropped text keeps its runs
 *   only if no character was filtered out.
 * - The context menu's labels are English (the kit has no catalog); its
 *   go() returns at once, the chosen item sends its message to the view.
 * - Auto scrolling runs on a MessageRunner of its own while the mouse is
 *   tracked (Haiku's TextTrackState); the mouse is kept on the screen,
 *   since the view scrolls under it (Haiku: GetMouse()).
 * - scroll_to_offset() does not realign a text that does not wrap.
 * - Sizes are pixel counts; Haiku's inclusive rectangles become
 *   half-open ones with the same edges.
 * - Typing undo erases and restores graphemes (Haiku: code points), as
 *   Backspace and Delete remove them.
 * - Input methods: msg_input_method_event as Haiku's B_INPUT_METHOD_EVENT, but
 *   without an input method messenger (the platform composes; no location
 *   replies, the text input area goes to the platform window instead);
 *   input_method_stopped takes an active composition's text out (its final
 *   text comes as key events), and while composing the view leaves the
 *   input method's control keys (Backspace, arrows, Enter ...) alone.
 *
 * Authors (Haiku):
 *      Hiroshi Lockheimer (BTextView is based on his STEngine)
 *      John Scipione, jscipione@gmail.com
 *      Ingo Weinhold, ingo_weinhold@gmx.de
 *      Stephan Aßmus, superstippi@gmx.de
 *      Axel Dörfler, axeld@pinc-software.de
 *      Oliver Tappe, zooey@hirschkaefer.de
 *      Stefano Ceccherini, stefano.ceccherini@gmail.com
 *      Marc Flerackers, mflerackers@androme.be
 */

#include <libngui/widgets/text_view.hpp>

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/clipboard.hpp>
#include <libngui/clock.hpp>
#include <libngui/compat/private/interface_defs.hpp>
#include <libngui/cursor.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/insets.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/region.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/message_runner.hpp>
#include <libngui/messenger.hpp>
#include <libngui/private/byte_view.hpp>
#include <libngui/text/font.hpp>
#include <libngui/text/text_layout.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/widgets/pop_up_menu.hpp>
#include <libngui/widgets/private/text_style_buffer.hpp>
#include <libngui/widgets/scroll_bar.hpp>
#include <libngui/window.hpp>

#include <algorithm>
#include <array>
#include <bit>
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

namespace ngui::widgets {

using namespace std::chrono_literals;

namespace {

constexpr float horizontal_scroll_bar_step = 10.0F;
constexpr float vertical_scroll_bar_step = 12.0F;

constexpr std::uint32_t msg_navigate_arrow = four_char_code("_NVA");
constexpr std::uint32_t msg_navigate_page = four_char_code("_NVP");
constexpr std::uint32_t msg_remove_word = four_char_code("_RMW");
// NewGUI: the caret's timer (Haiku: pulse())
constexpr std::uint32_t msg_caret_blink = four_char_code("_TVB");
// While selecting: scroll towards a mouse outside (Haiku's _PING_ of
// TextTrackState)
constexpr std::uint32_t msg_track_ping = four_char_code("_TVP");
// Haiku: 40 scroll steps per second
constexpr Clock::Time auto_scroll_rate = 25ms;

constexpr Clock::Time caret_blink_rate = 500ms;
// Haiku's default click speed (get_click_speed())
constexpr Clock::Time click_speed = 500ms;

// The shortcuts activate() installs, in pairs that are installed only if
// the window has neither (Haiku's fInstalled... flags).
struct NavigationShortcut {
  std::uint8_t key;
  ModifierFlags modifiers;
  std::uint32_t what;
};

const auto navigation_shortcuts =
    std::to_array<std::array<NavigationShortcut, 2>>({
        {{{.key = keys::left_arrow,
           .modifiers = Modifier::command,
           .what = msg_navigate_arrow},
          {.key = keys::right_arrow,
           .modifiers = Modifier::command,
           .what = msg_navigate_arrow}}},
        {{{.key = keys::left_arrow,
           .modifiers = Modifier::command | Modifier::shift,
           .what = msg_navigate_arrow},
          {.key = keys::right_arrow,
           .modifiers = Modifier::command | Modifier::shift,
           .what = msg_navigate_arrow}}},
        {{{.key = keys::del,
           .modifiers = Modifier::command,
           .what = msg_remove_word},
          {.key = keys::backspace,
           .modifiers = Modifier::command,
           .what = msg_remove_word}}},
        {{{.key = keys::left_arrow,
           .modifiers = Modifier::option,
           .what = msg_navigate_arrow},
          {.key = keys::right_arrow,
           .modifiers = Modifier::option,
           .what = msg_navigate_arrow}}},
        {{{.key = keys::left_arrow,
           .modifiers = Modifier::option | Modifier::shift,
           .what = msg_navigate_arrow},
          {.key = keys::right_arrow,
           .modifiers = Modifier::option | Modifier::shift,
           .what = msg_navigate_arrow}}},
        {{{.key = keys::del,
           .modifiers = Modifier::option,
           .what = msg_remove_word},
          {.key = keys::backspace,
           .modifiers = Modifier::option,
           .what = msg_remove_word}}},
        {{{.key = keys::up_arrow,
           .modifiers = Modifier::option,
           .what = msg_navigate_arrow},
          {.key = keys::down_arrow,
           .modifiers = Modifier::option,
           .what = msg_navigate_arrow}}},
        {{{.key = keys::up_arrow,
           .modifiers = Modifier::option | Modifier::shift,
           .what = msg_navigate_arrow},
          {.key = keys::down_arrow,
           .modifiers = Modifier::option | Modifier::shift,
           .what = msg_navigate_arrow}}},
        {{{.key = keys::home,
           .modifiers = Modifier::command,
           .what = msg_navigate_page},
          {.key = keys::end,
           .modifiers = Modifier::command,
           .what = msg_navigate_page}}},
        {{{.key = keys::home,
           .modifiers = Modifier::command | Modifier::shift,
           .what = msg_navigate_page},
          {.key = keys::end,
           .modifiers = Modifier::command | Modifier::shift,
           .what = msg_navigate_page}}},
    });

gfx::Color inverted(const gfx::Color& color) {
  return {1 - color.r, 1 - color.g, 1 - color.b, color.a};
}

// Haiku's colors of the text an input method composes.
constexpr gfx::Color blue_input_color = gfx::Color::from_rgba8(152, 203, 255);
constexpr gfx::Color red_input_color = gfx::Color::from_rgba8(255, 152, 152);

// The clipboard's text as bytes.
std::span<const std::byte> bytes(std::string_view text) {
  return std::as_bytes(std::span(text.data(), text.size()));
}

// The type of the runs on the clipboard.
constexpr std::string_view text_run_array_type =
    "application/x-vnd.Be-text_run_array";

// Puts \a text on \a clipboard in place of its content, with \a runs unless
// nullptr. NewGUI: the runs flattened (Haiku: the text_run_array as it is in
// memory).
// \return Whether the clipboard took the text: false if its content cannot
// be filled or the commit failed (the window system refused it).
bool put_on_clipboard(Clipboard* clipboard, std::string_view text,
                      const TextRunArray* runs) {
  if (!clipboard->lock()) {
    return false;
  }

  bool taken = false;
  (void)clipboard->clear();
  if (Message* clip = clipboard->data()) {
    taken =
        clip->add_data("text/plain", TypeCode::mime, bytes(text)).has_value();
    if (taken && runs != nullptr) {
      (void)clip->add_data(text_run_array_type, TypeCode::mime,
                           TextView::flatten_run_array(*runs));
    }
    taken = taken && clipboard->commit().has_value();
  }
  clipboard->unlock();
  return taken;
}

// Whether \a value is a Unicode scalar value: a code point that is no
// surrogate, the only values UTF-8 text can hold.
constexpr bool is_scalar_value(std::uint32_t value) {
  return value <= 0x10ffff && (value < 0xd800 || value > 0xdfff);
}

// What stands at an offset of UTF-8 text: a code point and the number of its
// bytes, or one byte that belongs to no well-formed sequence.
struct Utf8Sequence {
  std::optional<std::uint32_t> code_point;
  std::size_t length = 1;
};

// The sequence at \a at of \a text (inside it). No code point for a stray
// continuation byte, a sequence that is cut off, an overlong form, a
// surrogate and a value above U+10FFFF: such a byte equals no character
// that disallow_char() can name.
Utf8Sequence decode_utf8(std::string_view text, std::size_t at) {
  const auto byte = [&text](std::size_t i) {
    return static_cast<std::uint32_t>(static_cast<unsigned char>(text[i]));
  };
  const std::uint32_t first = byte(at);
  if (first < 0x80) {
    return {.code_point = first, .length = 1};
  }

  std::size_t length = 0;
  std::uint32_t value = 0;
  std::uint32_t minimum = 0;
  if ((first & 0xe0) == 0xc0) {
    length = 2;
    value = first & 0x1f;
    minimum = 0x80;
  } else if ((first & 0xf0) == 0xe0) {
    length = 3;
    value = first & 0x0f;
    minimum = 0x800;
  } else if ((first & 0xf8) == 0xf0) {
    length = 4;
    value = first & 0x07;
    minimum = 0x10000;
  } else {
    return {};
  }
  if (text.size() - at < length) {
    return {};
  }
  for (std::size_t i = 1; i < length; i++) {
    if ((byte(at + i) & 0xc0) != 0x80) {
      return {};
    }
    value = (value << 6) | (byte(at + i) & 0x3f);
  }
  if (value < minimum || !is_scalar_value(value)) {
    return {};
  }
  return {.code_point = value, .length = length};
}

}  // namespace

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
        start_(text_view->sel_start_),
        end_(text_view->sel_end_),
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
    const bool done = redo_ ? redo_self(clipboard) : undo_self(clipboard);
    if (done) {
      redo_ = !redo_;
    }
  }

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
  // gone. TextView::undo() keeps the record until the replay is over.
  [[nodiscard]] bool replaced() const {
    return text_view_->undo_.get() != this;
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

  void insert(std::int32_t offset, std::string_view text,
              const TextRunArray* runs = nullptr) const {
    if (!replaced() && !text.empty()) {
      text_view_->do_insert_text(text, offset, runs);
    }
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
    if (!put_on_clipboard(clipboard, text_data_,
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
        paste_run_array_(std::move(run_array)) {}

 protected:
  bool undo_self(Clipboard* /* clipboard*/) override {
    select(start_, start_);
    erase(start_, start_ + static_cast<std::int32_t>(paste_text_.size()));
    insert_styled(start_, text_data_, run_array_);
    select(start_, end_);
    return true;
  }

  bool redo_self(Clipboard* /* clipboard*/) override {
    select(start_, start_);
    erase(start_, end_);
    insert(start_, paste_text_,
           paste_run_array_.has_value() ? &*paste_run_array_ : nullptr);
    const std::int32_t end =
        start_ + static_cast<std::int32_t>(paste_text_.size());
    select(end, end);
    return true;
  }

 private:
  std::string paste_text_;
  std::optional<TextRunArray> paste_run_array_;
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
        internal_drop_(internal_drop) {
    // NewGUI: by the selection moved (Haiku: by the text dropped)
    if (internal_drop_ && drop_location_ >= end_) {
      drop_location_ -= end_ - start_;
    }
  }

 protected:
  bool undo_self(Clipboard* /* clipboard*/) override {
    select(drop_location_, drop_location_);
    erase(drop_location_,
          drop_location_ + static_cast<std::int32_t>(drop_text_.size()));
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
    insert(drop_location_, drop_text_,
           drop_run_array_.has_value() ? &*drop_run_array_ : nullptr);
    select(drop_location_,
           drop_location_ + static_cast<std::int32_t>(drop_text_.size()));
    return true;
  }

 private:
  std::string drop_text_;
  std::optional<TextRunArray> drop_run_array_;
  std::int32_t drop_location_;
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
    const std::int32_t start = text_view_->sel_start_;
    const std::int32_t end = text_view_->sel_end_;

    if (!continues_at(start, end)) {
      reset();
    }

    typed_end_ += length;
  }

  void backward_erase() {
    const std::int32_t start = text_view_->sel_start_;
    const std::int32_t end = text_view_->sel_end_;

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
    const std::int32_t start = text_view_->sel_start_;
    const std::int32_t end = text_view_->sel_end_;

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
    insert(typed_start_, text_data_);
    select(start_, end_);
    undone_++;
    return true;
  }

  bool redo_self(Clipboard* /* clipboard*/) override {
    select(typed_start_, typed_start_);
    erase(typed_start_,
          typed_start_ + static_cast<std::int32_t>(text_data_.size()));
    insert(typed_start_, typed_text_);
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
    start_ = text_view_->sel_start_;
    end_ = text_view_->sel_end_;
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

// Haiku's character classes: a word (find_word()) is a run of characters of
// one class.
enum class TextView::CharClass : std::uint8_t {
  plain,
  whitespace,
  graphical,
  quote,
  punctuation,
  parens_open,
  parens_close,
  end_of_text
};

TextView::TextView(gfx::Rect frame, std::string_view name, gfx::Rect text_rect,
                   ResizingMode resizing_mode, ViewFlags flags)
    : View(frame, name, resizing_mode, flags) {
  init_object(text_rect);
}

TextView::TextView(gfx::Rect frame, std::string_view name, gfx::Rect text_rect,
                   const text::Font* initial_font,
                   const gfx::Color* initial_color, ResizingMode resizing_mode,
                   ViewFlags flags)
    : View(frame, name, resizing_mode, flags) {
  init_object(text_rect, initial_font, initial_color);
}

TextView::TextView(std::string_view name, ViewFlags flags) : View(name, flags) {
  init_object(bounds());
}

TextView::TextView(std::string_view name, const text::Font* initial_font,
                   const gfx::Color* initial_color, ViewFlags flags)
    : View(name, flags) {
  init_object(bounds(), initial_font, initial_color);
}

TextView::~TextView() = default;

void TextView::attached_to_window() {
  View::attached_to_window();

  caret_visible_ = false;
  click_count_ = 0;
  click_time_.reset();
  active_ = false;

  refresh();
}

void TextView::detached_from_window() {
  // NewGUI: the shortcuts and the timer belong to the window
  if (active_) {
    deactivate();
  }
  stop_mouse_tracking();
  View::detached_from_window();
}

void TextView::draw(look::DrawContext& context) {
  // the role set_text_color() gave, which resolved_color() reports too
  const gfx::Color text =
      text_color_.value_or(context.palette.get(text_ui_color_));
  const gfx::Color background = view_color().value_or(
      context.palette.get(look::ColorRole::document_background));
  const gfx::Point origin{text_rect_.x0, text_rect_.y0};

  layout_.draw(context.canvas, origin, text);

  if (inline_ != nullptr && inline_->active) {
    // the composed text on blue, its selected part on red (Haiku's
    // _DrawLine())
    const auto paint = [&](std::int32_t from, std::int32_t to,
                           const gfx::Color& color) {
      gfx::Region region;
      get_text_region(from, to, &region);
      for (std::int32_t i = 0; i < region.count_rects(); i++) {
        const gfx::Rect rect = region.rect_at(i).to_rect();
        const auto [firstLine, lastLine] = lines_under(rect);
        context.canvas.save();
        context.canvas.clip_rect(rect);
        context.canvas.fill_rect(rect, gfx::Paint{.color = color});
        layout_.draw(context.canvas, origin, text, firstLine, lastLine);
        context.canvas.restore();
      }
    };
    paint(inline_->offset, inline_->offset + inline_->length, blue_input_color);
    if (inline_->selection_length > 0) {
      const std::int32_t selection =
          inline_->offset + inline_->selection_offset;
      paint(selection, selection + inline_->selection_length, red_input_color);
    }
  }

  if (drag_offset_ != -1) {
    // Haiku's _DragCaret(): a caret where a drop would go
    gfx::Point caret = point_at(drag_offset_);
    const float line_height = caret_height(drag_offset_);
    caret.x = std::min(caret.x, text_rect_.x1 - 1);
    context.canvas.fill_rect(
        {caret.x, caret.y, caret.x + 1, caret.y + line_height},
        gfx::Paint{.color = inverted(background)});
  }

  if (!active_) {
    return;
  }

  if (sel_start_ != sel_end_) {
    if (!selectable_) {
      return;
    }

    // Haiku's Highlight(): B_OP_INVERT over the selection; NewGUI: or
    // the look's color under the text as it is (18.18)
    const std::optional<gfx::Color> fill = look().text_selection_background(
        context.palette, look::ControlState::focused);
    gfx::Region region;
    get_text_region(sel_start_, sel_end_, &region);
    for (std::int32_t i = 0; i < region.count_rects(); i++) {
      const gfx::Rect rect = region.rect_at(i).to_rect();
      const auto [firstLine, lastLine] = lines_under(rect);
      context.canvas.save();
      context.canvas.clip_rect(rect);
      if (fill.has_value()) {
        context.canvas.fill_rect(rect, gfx::Paint{.color = *fill});
        layout_.draw(context.canvas, origin, text, firstLine, lastLine);
      } else {
        context.canvas.fill_rect(rect,
                                 gfx::Paint{.color = inverted(background)});
        layout_.draw(context.canvas, origin, text, firstLine, lastLine,
                     inverted);
      }
      context.canvas.restore();
    }
  } else if (caret_visible_ && (editable_ || selectable_)) {
    // Haiku's _DrawCaret(): a line of the line's height, inverted
    gfx::Point caret = point_at(sel_start_);
    const float line_height = caret_height(sel_start_);
    caret.x = std::min(caret.x, text_rect_.x1 - 1);
    context.canvas.fill_rect(
        {caret.x, caret.y, caret.x + 1, caret.y + line_height},
        gfx::Paint{.color = inverted(background)});
  }
}

void TextView::mouse_down(gfx::Point where) {
  if (!editable_ && !selectable_) {
    return;
  }

  cancel_input_method();

  if (!is_focus()) {
    make_focus();
  }

  hide_caret();

  stop_mouse_tracking();

  std::int32_t modifiers = 0;
  std::int32_t buttons = 0;
  if (window() != nullptr && window()->current_message() != nullptr) {
    modifiers = window()->current_message()->get_int32("modifiers", 0);
    buttons = window()->current_message()->get_int32("buttons", 0);
  }

  if (buttons == 2) {
    show_context_menu(where);
    return;
  }

  tracking_mouse_ = TrackState{.click_offset = offset_at(where),
                               .shift_down = false,
                               .anchor = 0,
                               .sel_start = 0,
                               .sel_end = 0,
                               .where = convert_to_screen(where),
                               .runner = nullptr,
                               .dragging = false,
                               .pressed = where};
  if (window() != nullptr) {
    tracking_mouse_->runner = std::make_unique<MessageRunner>(
        Messenger(this), Message(msg_track_ping), auto_scroll_rate);
  }
  tracking_mouse_->shift_down =
      ModifierFlags::from_raw(static_cast<std::uint32_t>(modifiers))
          .has(Modifier::shift);

  const Clock::Time click_time = Clock::get_default().now();
  const bool multiple_click =
      click_time_.has_value() &&
      click_time - std::chrono::microseconds(*click_time_) < click_speed &&
      last_click_offset_ == tracking_mouse_->click_offset;
  const auto click_microseconds =
      std::chrono::duration_cast<std::chrono::microseconds>(click_time).count();

  set_mouse_event_mask(EventMask::pointer);

  // tracking_mouse_ is set above; only stop_mouse_tracking() resets it.
  // NOLINTBEGIN(bugprone-unchecked-optional-access)
  // NewGUI: not in hidden text, whose selection would leave the view as
  // clear text in the drag message (ADR-067); the press is a click there
  if (sel_start_ != sel_end_ && !tracking_mouse_->shift_down &&
      !multiple_click && !hide_typing_) {
    gfx::Region region;
    get_text_region(sel_start_, sel_end_, &region);
    if (region.contains(where)) {
      // Setup things for dragging
      tracking_mouse_->dragging = true;
      click_count_ = 1;
      click_time_ = click_microseconds;
      last_click_offset_ = offset_at(where);
      return;
    }
  }

  if (multiple_click) {
    if (click_count_ > 3) {
      click_count_ = 0;
      click_time_.reset();
    } else {
      click_count_++;
      click_time_ = click_microseconds;
    }
  } else if (!tracking_mouse_->shift_down) {
    last_click_offset_ = caret_offset_ = tracking_mouse_->click_offset;
    click_count_ = 1;
    click_time_ = click_microseconds;

    // Deselect any previously selected text
    select(tracking_mouse_->click_offset, tracking_mouse_->click_offset);
  }

  if (!selectable_) {
    stop_mouse_tracking();
    return;
  }

  std::int32_t offset = sel_start_;
  if (tracking_mouse_->click_offset > sel_start_) {
    offset = sel_end_;
  }

  tracking_mouse_->anchor = offset;
  // NOLINTEND(bugprone-unchecked-optional-access)

  mouse_moved(where, MouseTransit::inside, nullptr);
}

void TextView::mouse_up(gfx::Point where) {
  View::mouse_up(where);
  perform_mouse_up(where);
}

void TextView::mouse_moved(gfx::Point where, MouseTransit transit,
                           const Message* drag_message) {
  // check if it's a "click'n'move"
  if (perform_mouse_moved(where)) {
    return;
  }

  switch (transit) {
    case MouseTransit::entered:
    case MouseTransit::inside:
      track_mouse(where, drag_message);
      break;

    case MouseTransit::exited:
      drag_caret(-1);
      if (drag_message == nullptr) {
        set_view_cursor(Cursor(StandardCursor::system_default));
      }
      break;

    default:
      break;
  }

  View::mouse_moved(where, transit, drag_message);
}

void TextView::window_activated(bool active) {
  View::window_activated(active);

  if (active && is_focus()) {
    if (!active_) {
      activate();
    }
  } else {
    if (active_) {
      deactivate();
    }
  }
}

void TextView::key_down(std::string_view bytes) {
  if (bytes.empty()) {
    return;
  }

  const auto key_pressed = static_cast<std::uint8_t>(bytes[0]);

  if (!editable_) {
    // only arrow and page keys are allowed
    // (no need to hide the cursor)
    switch (key_pressed) {
      case keys::left_arrow:
      case keys::right_arrow:
      case keys::up_arrow:
      case keys::down_arrow:
        handle_arrow_key(key_pressed);
        break;

      case keys::home:
      case keys::end:
      case keys::page_up:
      case keys::page_down:
        handle_page_key(key_pressed);
        break;

      default:
        View::key_down(bytes);
        break;
    }

    return;
  }

  if (is_composing()) {
    // NewGUI: the input method's own keys; typed text ends the
    // composition
    if (key_pressed < 0x20 || key_pressed == 0x7f) {
      return;
    }
    remove_inline_input();
    inline_.reset();
  }

  // hide the caret
  hide_caret();

  switch (key_pressed) {
    case keys::backspace:
      handle_backspace();
      break;

    case keys::left_arrow:
    case keys::right_arrow:
    case keys::up_arrow:
    case keys::down_arrow:
      handle_arrow_key(key_pressed);
      break;

    case keys::del:
      handle_delete();
      break;

    case keys::home:
    case keys::end:
    case keys::page_up:
    case keys::page_down:
      handle_page_key(key_pressed);
      break;

    case keys::escape:
    case keys::insert:
    case keys::function_key:
      // ignore, pass it up to superclass
      View::key_down(bytes);
      break;

    default:
      if (disallowed_chars_.empty()) {
        handle_alpha_key(bytes);
        break;
      }
      {
        // NewGUI: the key's text without the code points disallow_char()
        // names, as a paste (Haiku compared the first byte and bailed out)
        const std::string allowed = filter_disallowed_chars(bytes);
        if (allowed.empty()) {
          // NewGUI: no beep()
          return;
        }
        handle_alpha_key(allowed);
      }
      break;
  }

  // draw the caret
  if (sel_start_ == sel_end_) {
    show_caret();
  }
}

void TextView::frame_resized(float new_width, float new_height) {
  View::frame_resized(new_width, new_height);

  // frame resized in auto_resize() instead
  if (resizable_) {
    return;
  }

  // NewGUI: a text that does not wrap is aligned in refresh_layout() as well
  reset_text_rect();
}

void TextView::make_focus(bool focus) {
  View::make_focus(focus);

  if (focus && window() != nullptr && window()->is_active()) {
    if (!active_) {
      activate();
    }
  } else {
    if (active_) {
      deactivate();
    }
  }
}

void TextView::message_received(Message* message) {
  // was this message dropped?
  if (message->was_dropped()) {
    if (!message_dropped(message, convert_from_screen(message->drop_point()))) {
      View::message_received(message);
    }
    return;
  }

  switch (message->what) {
    case msg_cut:
      // NewGUI: no beep()
      if (!is_typing_hidden()) {
        cut(&Clipboard::system());
      }
      break;

    case msg_copy:
      if (!is_typing_hidden()) {
        copy(&Clipboard::system());
      }
      break;

    case msg_paste:
      paste(&Clipboard::system());
      break;

    case msg_undo:
      undo(&Clipboard::system());
      break;

    case msg_look_changed:
      on_look_changed();
      break;

    case msg_select_all:
      select_all();
      break;

    case msg_input_method_event:
      on_input_method_event(message);
      break;

    case msg_navigate_arrow:
      handle_arrow_key(static_cast<std::uint8_t>(message->get_int32("key", 0)),
                       message->get_int32("modifiers", 0));
      break;

    case msg_navigate_page:
      handle_page_key(static_cast<std::uint8_t>(message->get_int32("key", 0)),
                      message->get_int32("modifiers", 0));
      break;

    case msg_remove_word:
      on_remove_word(*message);
      break;

    case msg_track_ping:
      on_track_ping();
      break;

    case msg_caret_blink:
      on_caret_blink();
      break;

    default:
      View::message_received(message);
      break;
  }
}

// message_received() for msg_look_changed.
void TextView::on_look_changed() {
  // NewGUI: the role fonts follow the application's look
  // (LookInfo::fonts); text in the old ones takes the new ones,
  // fonts the application chose stay
  const std::array<text::Font, 3> roles = {
      text::Font::plain(), text::Font::bold(), text::Font::fixed()};
  for (std::size_t i = 0; i < roles.size(); i++) {
    styles_->replace_font(role_fonts_.at(i), roles.at(i));
  }
  role_fonts_ = roles;
  invalidate_layout();
  refresh();
}

// message_received() for msg_input_method_event.
void TextView::on_input_method_event(Message* message) {
  if (!editable_) {
    return;
  }
  switch (message->get_int32("be:opcode", -1)) {
    case input_method_started:
      if (inline_ == nullptr) {
        inline_ =
            std::make_unique<InlineInput>(InlineInput{.offset = 0,
                                                      .length = 0,
                                                      .selection_offset = 0,
                                                      .selection_length = 0,
                                                      .active = false,
                                                      .clauses = {}});
      }
      break;

    case input_method_stopped:
      // NewGUI: the composition's text goes, its final text
      // comes as key events
      remove_inline_input();
      inline_.reset();
      break;

    case input_method_changed:
      if (inline_ == nullptr) {
        inline_ =
            std::make_unique<InlineInput>(InlineInput{.offset = 0,
                                                      .length = 0,
                                                      .selection_offset = 0,
                                                      .selection_length = 0,
                                                      .active = false,
                                                      .clauses = {}});
      }
      handle_input_method_changed(message);
      break;

    case input_method_location_request:
      update_text_input_area();
      break;

    default:
      break;
  }
}

// message_received() for msg_remove_word.
void TextView::on_remove_word(const Message& message) {
  // NewGUI: Backspace and Delete are the input method's while it composes,
  // with Command or Option too (key_down() leaves the plain ones alone).
  // Deleting here would move the text under the composition, whose offsets
  // would then point at the user's own text.
  if (is_composing()) {
    return;
  }

  const std::int32_t key = message.get_int32("key", 0);
  const std::int32_t modifiers = message.get_int32("modifiers", 0);
  if (key == keys::del) {
    handle_delete(modifiers);
  } else if (key == keys::backspace) {
    handle_backspace(modifiers);
  }
}

// message_received() for msg_track_ping.
void TextView::on_track_ping() {
  // Haiku's _PING_ while tracking: the mouse may stand still
  // outside, so act as if it moved where it was last (on the
  // screen: the view scrolls under it), then scroll
  if (tracking_mouse_.has_value()) {
    perform_mouse_moved(convert_from_screen(tracking_mouse_->where));
    // NewGUI: unless that ended the tracking (a drag began)
    if (tracking_mouse_.has_value()) {
      perform_auto_scrolling();
    }
  }
}

// message_received() for msg_caret_blink.
void TextView::on_caret_blink() {
  // Haiku's pulse()
  if (active_ && (editable_ || selectable_) && sel_start_ == sel_end_) {
    caret_visible_ = !caret_visible_;
    invalidate_caret();
  }
}

void TextView::set_text(std::string_view text, const TextRunArray* runs) {
  // NewGUI: a copy of text that lies in the view's own (set_text(text()),
  // or a part of it): the old text goes before the new one comes (finding
  // 15 of the defect analysis of 2026-12-19)
  std::string kept;
  if (!text.empty() && std::less_equal<>()(text_.data(), text.data()) &&
      std::less<>()(text.data(), std::to_address(text_.end()))) {
    kept = text;
    text = kept;
  }

  cancel_input_method();

  if (active_) {
    if (sel_start_ != sel_end_) {
      if (selectable_) {
        highlight(sel_start_, sel_end_);
      }
    } else {
      hide_caret();
    }
  }

  if (!text_.empty()) {
    delete_text(0, text_length());
  }

  if (!text.empty()) {
    insert_text(text, 0, runs);
  }

  // NewGUI: the recorded step belongs to the text that is gone; undo()
  // would apply its offsets and its text to the new one (Haiku keeps it)
  if (undo_ != nullptr) {
    undo_ = std::make_shared<UndoBuffer>(this, UndoState::unavailable);
  }

  caret_offset_ = sel_start_ = sel_end_ = 0;
  refresh();

  // draw the caret
  show_caret();
}

void TextView::insert(std::string_view text, const TextRunArray* runs) {
  // Don't do any work if the text view is full
  if (!text.empty() && !exceeds_max_bytes(0, text.size())) {
    do_insert_text(text, sel_start_, runs);
  }
}

void TextView::insert(std::int32_t offset, std::string_view text,
                      const TextRunArray* runs) {
  offset = std::clamp(offset, 0, text_length());
  // Don't do any work if the text view is full
  if (!text.empty() && !exceeds_max_bytes(0, text.size())) {
    do_insert_text(text, offset, runs);
  }
}

void TextView::erase() { erase(sel_start_, sel_end_); }

void TextView::erase(std::int32_t start_offset, std::int32_t end_offset) {
  // anchor the offsets
  start_offset = std::clamp(start_offset, 0, text_length());
  end_offset = std::clamp(end_offset, 0, text_length());

  // bail out if there is nothing to do
  // NewGUI: nor for a reversed range, as select() (Haiku moved the caret
  // beyond the text)
  if (start_offset >= end_offset) {
    return;
  }

  // NewGUI: a deletion ends a composition, as an insertion does
  // (do_insert_text()); its offsets would no longer hold, and its next
  // update deleted the user's text (open question Q14 of the defect
  // analysis of 2026-11-30). Undo, Cut and assistive technology delete
  // through here.
  cancel_input_method();

  // hide the caret/selection
  if (active_) {
    if (sel_start_ != sel_end_) {
      if (selectable_) {
        highlight(sel_start_, sel_end_);
      }
    } else {
      hide_caret();
    }
  }

  // remove data from buffer
  delete_text(start_offset, end_offset);

  // check if the caret needs to be moved
  if (caret_offset_ >= end_offset) {
    caret_offset_ -= (end_offset - start_offset);
  } else if (caret_offset_ >= start_offset && caret_offset_ < end_offset) {
    caret_offset_ = start_offset;
  }

  sel_end_ = sel_start_ = caret_offset_;

  // recalc line breaks and draw what's left
  refresh(caret_offset_);

  // draw the caret
  show_caret();
}

std::string_view TextView::text() const { return text_; }

std::int32_t TextView::text_length() const {
  return static_cast<std::int32_t>(text_.size());
}

std::string TextView::get_text(std::int32_t offset, std::int32_t length) const {
  if (offset < 0 || offset >= text_length() || length < 1) {
    return {};
  }
  return text_.substr(static_cast<std::size_t>(offset),
                      static_cast<std::size_t>(length));
}

std::uint8_t TextView::byte_at(std::int32_t offset) const {
  if (offset < 0 || offset >= text_length()) {
    return '\0';
  }

  return static_cast<std::uint8_t>(text_[static_cast<std::size_t>(offset)]);
}

std::int32_t TextView::count_lines() const { return layout_.count_lines(); }

std::int32_t TextView::current_line() const { return line_at(sel_start_); }

void TextView::go_to_line(std::int32_t index) {
  hide_caret();
  sel_start_ = sel_end_ = caret_offset_ = offset_at(index);
  show_caret();
}

void TextView::cut(Clipboard* clipboard) {
  assert(clipboard != nullptr && "TextView::cut(nullptr)");
  if (clipboard == nullptr || !editable_) {
    return;
  }

  // NewGUI: nothing to cut changes nothing (Haiku emptied the clipboard and
  // replaced the step undo() would take back)
  if (sel_start_ == sel_end_) {
    return;
  }

  // NewGUI: the selection goes only once the clipboard has it (Haiku erased
  // it whatever became of the copy: the text was neither here nor there).
  // copy() is a hook; TextView's tells in copy_failed_ whether the clipboard
  // took the text.
  copy_failed_ = false;
  copy(clipboard);
  if (copy_failed_) {
    return;
  }

  if (undo_) {
    undo_ = std::make_shared<CutUndoBuffer>(this);
  }

  erase();
}

void TextView::copy(Clipboard* clipboard) {
  assert(clipboard != nullptr && "TextView::copy(nullptr)");
  if (clipboard == nullptr) {
    return;
  }

  // NewGUI: nothing to copy leaves the clipboard as it is (Haiku emptied
  // it: Command+C at a bare caret lost what the user had copied)
  if (sel_start_ == sel_end_) {
    return;
  }

  const std::string text = get_text(sel_start_, sel_end_ - sel_start_);
  const TextRunArray runs =
      stylable_ ? run_array(sel_start_, sel_end_) : TextRunArray{};
  copy_failed_ =
      !put_on_clipboard(clipboard, text, stylable_ ? &runs : nullptr);
}

bool TextView::accepts_drop(const Message* message) {
  return editable_ && message != nullptr &&
         message->has_data("text/plain", TypeCode::mime);
}

bool TextView::message_dropped(Message* message, gfx::Point where) {
  const bool internal_drop =
      message->get_pointer("be:originator", nullptr) == this &&
      sel_end_ != sel_start_;

  drag_caret(-1);

  track_mouse(where, nullptr);

  // are we sure we like this message?
  if (!accepts_drop(message)) {
    return false;
  }

  std::int32_t drop_offset = offset_at(where);
  drop_offset = std::min(drop_offset, text_length());

  // if this view initiated the drag, move instead of copy
  if (internal_drop) {
    // dropping onto itself?
    if (drop_offset >= sel_start_ && drop_offset <= sel_end_) {
      return true;
    }
  }

  const auto data = message->find_data("text/plain", TypeCode::mime);
  if (!data.has_value()) {
    return true;
  }
  const std::string_view dropped(
      ngui::details::byte_pointer<char>(data->data()), data->size());
  const std::string text = filter_disallowed_chars(dropped);
  // NewGUI: no beep() for nothing left, nor for a text that does not fit
  // (Haiku recorded the drop for undo, then insert() refused it)
  if (text.empty() ||
      exceeds_max_bytes(internal_drop ? sel_end_ - sel_start_ : 0,
                        text.size())) {
    return true;
  }

  // NewGUI: the runs only while the filter kept the text as it was (Haiku
  // moved them with the removed characters)
  std::optional<TextRunArray> run_array;
  if (stylable_ && text.size() == dropped.size()) {
    if (auto runs = message->find_data(text_run_array_type, TypeCode::mime)) {
      if (auto unflattened = unflatten_run_array(*runs)) {
        run_array = std::move(*unflattened);
      }
    }
  }

  if (undo_) {
    undo_ = std::make_shared<DropUndoBuffer>(this, text, run_array, drop_offset,
                                             internal_drop);
  }

  if (internal_drop) {
    // NewGUI: by what erase() removes, the selection (Haiku: by the
    // text dropped, shorter if characters were filtered out)
    if (drop_offset > sel_end_) {
      drop_offset -= sel_end_ - sel_start_;
    }
    erase();
  }

  insert(drop_offset, text, run_array.has_value() ? &*run_array : nullptr);
  if (is_focus()) {
    select(drop_offset, drop_offset + static_cast<std::int32_t>(text.size()));
  }
  return true;
}

void TextView::get_drag_parameters(Message* drag,
                                   std::unique_ptr<gfx::Bitmap>* bitmap,
                                   gfx::Point* /* point*/, Handler** handler) {
  if (drag == nullptr) {
    return;
  }

  // Add originator and action
  // NewGUI: no "be_actions" (B_TRASH_TARGET is Tracker's)
  (void)drag->add_pointer("be:originator", this);

  // add the text
  const std::string text = get_text(sel_start_, sel_end_ - sel_start_);
  (void)drag->add_data("text/plain", TypeCode::mime, bytes(text));

  // add the corresponding styles
  // NewGUI: flattened, as on the clipboard
  (void)drag->add_data(text_run_array_type, TypeCode::mime,
                       flatten_run_array(run_array(sel_start_, sel_end_)));

  if (bitmap != nullptr) {
    bitmap->reset();
  }

  if (handler != nullptr) {
    *handler = nullptr;
  }
}

void TextView::paste(Clipboard* clipboard) {
  assert(clipboard != nullptr && "TextView::paste(nullptr)");
  if (clipboard == nullptr || !editable_ || !clipboard->lock()) {
    return;
  }

  if (Message* clip = clipboard->data()) {
    if (auto data = clip->find_data("text/plain", TypeCode::mime)) {
      paste_text(*clip, std::string_view(
                            ngui::details::byte_pointer<char>(data->data()),
                            data->size()));
    }
  }

  clipboard->unlock();
}

// paste() of the text \a pasted from \a clip, with the styles there.
void TextView::paste_text(const Message& clip, std::string_view pasted) {
  std::optional<TextRunArray> run_array;
  if (stylable_) {
    if (auto runs = clip.find_data(text_run_array_type, TypeCode::mime)) {
      if (auto unflattened = unflatten_run_array(*runs)) {
        run_array = std::move(*unflattened);
      }
    }
  }

  const std::string text = filter_disallowed_chars(
      pasted, run_array.has_value() ? &*run_array : nullptr);
  // NewGUI: nor a text that does not fit (Haiku deleted the
  // selection and recorded the paste for undo, then insert()
  // refused it)
  if (text.empty() || exceeds_max_bytes(sel_end_ - sel_start_, text.size())) {
    // NewGUI: no beep()
    return;
  }

  if (undo_) {
    undo_ = std::make_shared<PasteUndoBuffer>(this, text, run_array);
  }

  if (sel_start_ != sel_end_) {
    erase();
  }

  insert(text, run_array.has_value() ? &*run_array : nullptr);
  scroll_to_offset(sel_end_);
}

void TextView::clear() {
  // NewGUI: nothing to delete is no step to undo either (Haiku replaced the
  // recorded one)
  if (sel_start_ == sel_end_) {
    return;
  }

  if (undo_) {
    undo_ = std::make_shared<ClearUndoBuffer>(this);
  }

  erase();
}

bool TextView::accepts_paste(Clipboard* clipboard) {
  bool result = false;

  if (editable_ && clipboard != nullptr && clipboard->lock()) {
    Message* data = clipboard->data();
    result = data != nullptr && data->has_data("text/plain", TypeCode::mime);
    clipboard->unlock();
  }

  return result;
}

void TextView::undo(Clipboard* clipboard) {
  if (undo_ == nullptr) {
    return;
  }

  // NewGUI: nothing is recorded. The record that stands for that holds no
  // step, only the selection of the moment it was made (set_does_undo(),
  // set_text()), which undoing it would insert a second time.
  bool is_redo = false;
  const UndoState state = undo_->state(&is_redo);
  if (state == UndoState::unavailable) {
    return;
  }

  // Only redoing a cut uses the clipboard (CutUndoBuffer::redo_self()).
  // Without one that step is refused as a whole and stays to be redone
  // (ADR-138): half of it would take the text out and leave the clipboard
  // as it was.
  const bool redoes_cut = state == UndoState::cut && is_redo;
  assert((clipboard != nullptr || !redoes_cut) &&
         "TextView::undo(nullptr) to redo a cut");
  if (clipboard == nullptr && redoes_cut) {
    return;
  }

  // The record replays through the view's hooks (insert_text(),
  // delete_text(), select()). One of them may replace the record, as
  // set_text() does; this reference keeps it until its replay is over.
  const std::shared_ptr<UndoBuffer> record = undo_;
  record->undo(clipboard);
}

UndoState TextView::undo_state(bool* is_redo) const {
  if (undo_ == nullptr) {
    // NewGUI: the out-parameter is written in every case; Haiku left it
    // alone while undoing was off.
    if (is_redo != nullptr) {
      *is_redo = false;
    }
    return UndoState::unavailable;
  }
  return undo_->state(is_redo);
}

void TextView::set_does_undo(bool undo) {
  if (undo && undo_ == nullptr) {
    undo_ = std::make_shared<UndoBuffer>(this, UndoState::unavailable);
  } else if (!undo && undo_ != nullptr) {
    undo_.reset();
  }
}

bool TextView::does_undo() const { return undo_ != nullptr; }

void TextView::hide_typing(bool enabled) {
  if (enabled == hide_typing_) {
    return;
  }

  if (enabled) {
    erase(0, text_length());
    // NewGUI: nor can undo bring it back
    if (undo_ != nullptr) {
      undo_ = std::make_shared<UndoBuffer>(this, UndoState::unavailable);
    }
  }
  hide_typing_ = enabled;
  refresh();
}

bool TextView::is_typing_hidden() const { return hide_typing_; }

void TextView::select(std::int32_t start_offset, std::int32_t end_offset) {
  if (!selectable_) {
    return;
  }

  // pin offsets at reasonable values
  start_offset = std::clamp(start_offset, 0, text_length());
  end_offset = std::clamp(end_offset, 0, text_length());

  // a negative selection?
  if (start_offset > end_offset) {
    return;
  }

  // is the new selection any different from the current selection?
  if (start_offset == sel_start_ && end_offset == sel_end_) {
    return;
  }

  styles_->invalidate_null_style();

  hide_caret();

  if (start_offset == end_offset) {
    if (sel_start_ != sel_end_) {
      // unhilite the selection
      if (active_) {
        highlight(sel_start_, sel_end_);
      }
    }
    sel_start_ = sel_end_ = caret_offset_ = start_offset;
    show_caret();
  } else {
    if (active_) {
      // NewGUI: the old and the new selection are redrawn (Haiku
      // inverted what changed)
      if (sel_start_ != sel_end_) {
        highlight(sel_start_, sel_end_);
      }
      highlight(start_offset, end_offset);
    }
    sel_start_ = start_offset;
    sel_end_ = end_offset;
  }
}

void TextView::select_all() {
  caret_offset_ = text_length();
  select(0, caret_offset_);
}

void TextView::get_selection(std::int32_t* start, std::int32_t* end) const {
  std::int32_t selection_start = 0;
  std::int32_t selection_end = 0;

  if (selectable_) {
    selection_start = sel_start_;
    selection_end = sel_end_;
  }

  if (start != nullptr) {
    *start = selection_start;
  }

  if (end != nullptr) {
    *end = selection_end;
  }
}

void TextView::adopt_system_colors() {
  // Haiku's AdoptSystemColors(): the UI colors, which follow the
  // application's colors
  if (is_editable()) {
    set_view_color(look::ColorRole::document_background);
  } else {
    set_view_color(look::ColorRole::document_background, uneditable_tint());
  }
  set_text_color(look::ColorRole::document_text);
}

void TextView::set_text_color(std::optional<gfx::Color> color) {
  if (text_color_ == color) {
    return;
  }

  text_color_ = color;
  invalidate();
}

void TextView::set_text_color(look::ColorRole which) {
  if (text_ui_color_ == which && !text_color_.has_value()) {
    return;
  }

  text_color_.reset();
  text_ui_color_ = which;
  invalidate();
}

std::optional<gfx::Color> TextView::text_color() const { return text_color_; }

void TextView::set_font_and_color(const text::Font* font,
                                  text::FontModeFlags mode,
                                  const gfx::Color* color) {
  set_font_and_color(sel_start_, sel_end_, font, mode, color);
}

void TextView::set_font_and_color(std::int32_t start_offset,
                                  std::int32_t end_offset,
                                  const text::Font* font,
                                  text::FontModeFlags mode,
                                  const gfx::Color* color) {
  hide_caret();

  const std::int32_t text_length = this->text_length();

  if (!stylable_) {
    // When the text view is not stylable, we always set the whole text's
    // style and ignore the offsets
    start_offset = 0;
    end_offset = text_length;
  } else {
    // pin offsets at reasonable values
    start_offset = std::clamp(start_offset, 0, text_length);
    end_offset = std::clamp(end_offset, 0, text_length);
  }

  // apply the style to the style buffer
  styles_->invalidate_null_style();
  const std::optional<gfx::Color> optional_color =
      color != nullptr ? std::optional<gfx::Color>(*color) : std::nullopt;
  apply_style_range(start_offset, end_offset, mode, font,
                    color != nullptr ? &optional_color : nullptr);

  // NewGUI: laid out and drawn anew in any case (Haiku: only redrawn if
  // neither family, style nor size changed)
  invalidate_layout();
  refresh();

  show_caret();
}

void TextView::get_font_and_color(std::int32_t offset, text::Font* font,
                                  gfx::Color* color) const {
  const details::TextStyle style = styles_->get_style(offset);
  if (font != nullptr) {
    *font = style.font;
  }
  if (color != nullptr) {
    *color = resolved_color(style.color);
  }
}

void TextView::get_font_and_color(text::Font* font, text::FontModeFlags* mode,
                                  gfx::Color* color, bool* same_color) const {
  std::optional<gfx::Color> style_color;
  styles_->continuous_get_style(font, mode, &style_color, same_color,
                                sel_start_, sel_end_);
  if (color != nullptr) {
    *color = resolved_color(style_color);
  }
}

void TextView::set_run_array(std::int32_t start_offset, std::int32_t end_offset,
                             const TextRunArray& runs) {
  cancel_input_method();

  TextRunArray one_run;
  const TextRunArray* used = &runs;

  if (!stylable_) {
    // when the text view is not stylable, we always set the whole text's
    // style with the first run and ignore the offsets
    if (runs.empty()) {
      return;
    }

    start_offset = 0;
    end_offset = text_length();
    one_run.push_back(runs.front());
    one_run.front().offset = 0;
    used = &one_run;
  } else {
    // pin offsets at reasonable values
    start_offset = std::clamp(start_offset, 0, text_length());
    end_offset = std::clamp(end_offset, 0, text_length());
  }

  apply_run_array(start_offset, end_offset, *used);

  refresh();
}

TextRunArray TextView::run_array(std::int32_t start_offset,
                                 std::int32_t end_offset) const {
  // pin offsets at reasonable values
  start_offset = std::clamp(start_offset, 0, text_length());
  end_offset = std::clamp(end_offset, 0, text_length());

  return resolved_runs(style_runs(start_offset, end_offset));
}

void TextView::set_stylable(bool stylable) { stylable_ = stylable; }

bool TextView::is_stylable() const { return stylable_; }

namespace {

// Haiku's flattened_text_run and flattened_text_run_array, big endian.
constexpr std::uint32_t flattened_text_run_array_magic = 0x416c6921;  // 'Ali!'
constexpr std::uint32_t flattened_text_run_array_version = 0;
constexpr std::size_t flattened_header_size = 12;
constexpr std::size_t font_name_length = 64;  // B_FONT_FAMILY_LENGTH + 1
constexpr std::size_t flattened_run_size =
    4 + (2 * font_name_length) + 4 + 4 + 2 + 4 + 2;

void put_uint32(std::vector<std::byte>& out, std::uint32_t value) {
  for (int shift = 24; shift >= 0; shift -= 8) {
    out.push_back(static_cast<std::byte>((value >> shift) & 0xff));
  }
}

void put_uint16(std::vector<std::byte>& out, std::uint16_t value) {
  out.push_back(static_cast<std::byte>(value >> 8));
  out.push_back(static_cast<std::byte>(value & 0xff));
}

void put_float(std::vector<std::byte>& out, float value) {
  put_uint32(out, std::bit_cast<std::uint32_t>(value));
}

void put_name(std::vector<std::byte>& out, const std::string& name) {
  // a C string in a fixed field, cut to fit with its terminating 0
  for (std::size_t i = 0; i < font_name_length; i++) {
    out.push_back(i + 1 < font_name_length && i < name.size()
                      ? static_cast<std::byte>(name[i])
                      : std::byte{0});
  }
}

std::uint32_t get_uint32(std::span<const std::byte> data, std::size_t at) {
  std::uint32_t value = 0;
  for (std::size_t i = 0; i < 4; i++) {
    value = (value << 8) | static_cast<std::uint32_t>(data[at + i]);
  }
  return value;
}

std::uint16_t get_uint16(std::span<const std::byte> data, std::size_t at) {
  return static_cast<std::uint16_t>((static_cast<unsigned>(data[at]) << 8) |
                                    static_cast<unsigned>(data[at + 1]));
}

std::string get_name(std::span<const std::byte> data, std::size_t at) {
  std::string name;
  for (std::size_t i = 0; i < font_name_length && data[at + i] != std::byte{0};
       i++) {
    name.push_back(static_cast<char>(data[at + i]));
  }
  return name;
}

}  // namespace

std::vector<std::byte> TextView::flatten_run_array(const TextRunArray& runs) {
  std::vector<std::byte> out;
  out.reserve(flattened_header_size + (runs.size() * flattened_run_size));
  put_uint32(out, flattened_text_run_array_magic);
  put_uint32(out, flattened_text_run_array_version);
  put_uint32(out, static_cast<std::uint32_t>(runs.size()));

  for (const TextRun& run : runs) {
    put_uint32(out, static_cast<std::uint32_t>(run.offset));
    std::string family;
    std::string style;
    family = run.font.family();
    style = run.font.style();
    put_name(out, family);
    put_name(out, style);
    put_float(out, run.font.size());
    // NewGUI: no shear; Haiku's upright 90 degrees
    put_float(out, 90.0F);
    put_uint16(out, static_cast<std::uint16_t>(run.font.face().raw()));
    const compat::RgbColor color = compat::to_rgb_color(run.color);
    out.push_back(static_cast<std::byte>(color.red));
    out.push_back(static_cast<std::byte>(color.green));
    out.push_back(static_cast<std::byte>(color.blue));
    out.push_back(std::byte{255});
    put_uint16(out, 0);
  }

  return out;
}

std::expected<TextRunArray, Error> TextView::unflatten_run_array(
    std::span<const std::byte> data) {
  if (data.size() < flattened_header_size ||
      get_uint32(data, 0) != flattened_text_run_array_magic ||
      get_uint32(data, 4) != flattened_text_run_array_version) {
    return failure(ErrorCode::bad_data, "not a flattened text_run_array");
  }

  const std::uint32_t count = get_uint32(data, 8);
  if (count > (data.size() - flattened_header_size) / flattened_run_size) {
    return failure(ErrorCode::bad_data,
                   "the flattened text_run_array is cut off");
  }

  TextRunArray run_array;
  for (std::size_t i = 0; i < count; i++) {
    const std::size_t at = flattened_header_size + (i * flattened_run_size);
    TextRun run;
    run.offset = static_cast<std::int32_t>(get_uint32(data, at));

    // Set family and style independently from each other, so that
    // even if the family doesn't exist, we try to preserve the style
    (void)run.font.set_family_and_style(get_name(data, at + 4), "");
    (void)run.font.set_family_and_style(
        "", get_name(data, at + 4 + font_name_length));

    std::size_t field = at + 4 + (2 * font_name_length);
    // the bytes may be anything: an impossible size keeps the default
    if (const auto size = std::bit_cast<float>(get_uint32(data, field));
        size > 0 && std::isfinite(size)) {
      run.font.set_size(size);
    }
    field += 8;  // size and shear (NewGUI: no shear)

    const auto face = text::FontFaceFlags::from_raw(get_uint16(data, field));
    if (face != text::FontFaceFlags(text::FontFace::regular)) {
      // Be's version doesn't seem to set this correctly
      (void)run.font.set_face(face);
    }
    field += 2;

    run.color =
        gfx::Color::from_rgba8(static_cast<std::uint8_t>(data[field]),
                               static_cast<std::uint8_t>(data[field + 1]),
                               static_cast<std::uint8_t>(data[field + 2]),
                               static_cast<std::uint8_t>(data[field + 3]));
    run_array.push_back(run);
  }

  return run_array;
}

std::int32_t TextView::line_at(std::int32_t offset) const {
  return layout_.line_at_offset(
      static_cast<std::size_t>(std::clamp(offset, 0, text_length())));
}

std::int32_t TextView::line_at(gfx::Point point) const {
  return layout_.line_at_y(point.y - text_rect_.y0);
}

gfx::Point TextView::point_at(std::int32_t offset) const {
  const gfx::Point point = layout_.point_at(
      static_cast<std::size_t>(std::clamp(offset, 0, text_length())));
  return {std::round(point.x + text_rect_.x0),
          std::round(point.y + text_rect_.y0)};
}

float TextView::caret_height(std::int32_t offset) const {
  return layout_.caret_height(
      static_cast<std::size_t>(std::clamp(offset, 0, text_length())));
}

std::int32_t TextView::offset_at(gfx::Point point) const {
  return static_cast<std::int32_t>(
      layout_.offset_at({point.x - text_rect_.x0, point.y - text_rect_.y0}));
}

std::int32_t TextView::offset_at(std::int32_t line) const {
  if (line < 0) {
    return 0;
  }

  if (line >= count_lines()) {
    return text_length();
  }

  return static_cast<std::int32_t>(layout_.line_at(line).start);
}

void TextView::find_word(std::int32_t offset, std::int32_t* from_offset,
                         std::int32_t* to_offset) {
  if (offset < 0) {
    if (from_offset != nullptr) {
      *from_offset = 0;
    }
    if (to_offset != nullptr) {
      *to_offset = 0;
    }
    return;
  }

  if (offset > text_length()) {
    if (from_offset != nullptr) {
      *from_offset = text_length();
    }
    if (to_offset != nullptr) {
      *to_offset = text_length();
    }
    return;
  }

  if (from_offset != nullptr) {
    *from_offset = previous_word_boundary(offset);
  }

  if (to_offset != nullptr) {
    *to_offset = next_word_boundary(offset);
  }
}

float TextView::line_width(std::int32_t line_number) const {
  if (line_number < 0 || line_number >= count_lines()) {
    return 0;
  }

  return layout_.line_at(line_number).width;
}

float TextView::line_height(std::int32_t line_number) const {
  float line_height = text_height(line_number, line_number);
  if (line_height == 0.0F) {
    // We probably don't have text content yet. Take the null style's
    // height (Haiku's _NullStyleHeight()).
    text::FontHeight font_height{};
    font_height = styles_->null_style().font.height();
    line_height = std::ceil(font_height.ascent + font_height.descent + 1);
  }
  return line_height;
}

float TextView::text_height(std::int32_t start_line,
                            std::int32_t end_line) const {
  const std::int32_t num_lines = count_lines();
  start_line = std::clamp(start_line, 0, num_lines - 1);
  end_line = std::clamp(end_line, 0, num_lines - 1);

  // NewGUI: the empty line after a final line break is a line of its own
  const float bottom = end_line + 1 < num_lines
                           ? layout_.line_at(end_line + 1).top
                           : layout_.height();
  return std::ceil(bottom - layout_.line_at(start_line).top);
}

void TextView::get_text_region(std::int32_t start_offset,
                               std::int32_t end_offset,
                               gfx::Region* out_region) const {
  if (out_region == nullptr) {
    return;
  }

  out_region->make_empty();

  start_offset = std::clamp(start_offset, 0, text_length());
  end_offset = std::clamp(end_offset, 0, text_length());

  // return an empty region if the range is invalid
  if (start_offset >= end_offset) {
    return;
  }

  const gfx::Point start_pt = point_at(start_offset);
  const float start_line_height = std::ceil(caret_height(start_offset));
  const gfx::Point end_pt = point_at(end_offset);
  const float end_line_height = std::ceil(caret_height(end_offset));

  if (layout_.has_right_to_left()) {
    // NewGUI: right-to-left runs; the range in pieces as it is on the
    // screen (TextLayout::selection_rects())
    for (const gfx::Rect& rect :
         layout_.selection_rects(static_cast<std::size_t>(start_offset),
                                 static_cast<std::size_t>(end_offset))) {
      const gfx::Rect placed{rect.x0 + text_rect_.x0, rect.y0 + text_rect_.y0,
                             rect.x1 + text_rect_.x0, rect.y1 + text_rect_.y0};
      if (placed.x1 > placed.x0 && placed.y1 > placed.y0) {
        out_region->include(gfx::IntRect::rounded_from(placed));
      }
    }
    return;
  }

  const gfx::Rect bounds = this->bounds();
  const float left =
      std::min(text_rect_.x0, bounds.x0 + layout_data_.left_inset);
  const float right =
      std::max(text_rect_.x1, bounds.x1 - layout_data_.right_inset);
  const auto include = [out_region](float x0, float y0, float x1, float y1) {
    if (x1 > x0 && y1 > y0) {
      out_region->include(gfx::IntRect::rounded_from({x0, y0, x1, y1}));
    }
  };

  if (start_pt.y == end_pt.y) {
    // this is a one-line region
    include(start_pt.x, start_pt.y, end_pt.x, end_pt.y + end_line_height);
  } else {
    // more than one line in the specified offset range
    include(start_pt.x, start_pt.y, right, start_pt.y + start_line_height);

    // if the start_pt line and the end_pt line are not adjacent
    // fill the gap
    if (start_pt.y + start_line_height < end_pt.y) {
      include(left, start_pt.y + start_line_height, right, end_pt.y);
    }

    include(left, end_pt.y, end_pt.x, end_pt.y + end_line_height);
  }
}

void TextView::scroll_to_offset(std::int32_t offset) {
  const gfx::Rect bounds = this->bounds();
  const gfx::Point point = point_at(offset);
  const float line_height = caret_height(offset);
  gfx::Point scroll_by{0, 0};

  // horizontal (Haiku's inclusive right edge, one less)
  const float bounds_right = bounds.x1 - 1;
  if (point.x < bounds.x0) {
    scroll_by.x = point.x - bounds_right;
  } else if (point.x > bounds_right) {
    scroll_by.x = point.x - bounds.x0;
  }

  // prevent from scrolling out of view
  if (scroll_by.x != 0.0F) {
    const float right_max = text_rect_.x1 - 1 + layout_data_.right_inset;
    if (bounds_right + scroll_by.x > right_max) {
      scroll_by.x = right_max - bounds_right;
    }
    const float left_min = text_rect_.x0 - layout_data_.left_inset;
    if (bounds.x0 + scroll_by.x < left_min) {
      scroll_by.x = left_min - bounds.x0;
    }
  }

  // vertical
  const float bounds_bottom = bounds.y1 - 1;
  if (count_lines() > 1) {
    // scroll in Y only if multiple lines!
    if (point.y < bounds.y0 - layout_data_.top_inset) {
      scroll_by.y = point.y - bounds.y0 - layout_data_.top_inset;
    } else if (point.y + line_height >
               bounds_bottom + layout_data_.bottom_inset) {
      scroll_by.y =
          point.y + line_height - bounds_bottom + layout_data_.bottom_inset;
    }
  }

  if (scroll_by.x != 0 || scroll_by.y != 0) {
    this->scroll_by(scroll_by.x, scroll_by.y);
  }
}

void TextView::scroll_to_selection() { scroll_to_offset(sel_start_); }

void TextView::highlight(std::int32_t start_offset, std::int32_t end_offset) {
  // get real
  start_offset = std::clamp(start_offset, 0, text_length());
  end_offset = std::clamp(end_offset, 0, text_length());

  if (start_offset >= end_offset) {
    return;
  }

  // NewGUI: views are redrawn whole
  invalidate();
}

void TextView::set_text_rect(gfx::Rect rect) {
  if (rect == text_rect_) {
    return;
  }

  if (!wrap_) {
    rect.x1 = bounds().x1;
    rect.y1 = bounds().y1;
  }

  update_insets(rect);

  text_rect_ = rect;

  reset_text_rect();
}

gfx::Rect TextView::text_rect() const { return text_rect_; }

void TextView::set_insets(float left, float top, float right, float bottom) {
  if (layout_data_.left_inset == left && layout_data_.top_inset == top &&
      layout_data_.right_inset == right &&
      layout_data_.bottom_inset == bottom) {
    return;
  }

  layout_data_.left_inset = left;
  layout_data_.top_inset = top;
  layout_data_.right_inset = right;
  layout_data_.bottom_inset = bottom;

  layout_data_.overridden = true;

  invalidate_layout();
  // NewGUI: the text moves at once (Haiku waited for the layout)
  reset_text_rect();
}

gfx::Insets TextView::insets() const {
  return {.left = layout_data_.left_inset,
          .top = layout_data_.top_inset,
          .right = layout_data_.right_inset,
          .bottom = layout_data_.bottom_inset};
}

void TextView::set_tab_width(float width) {
  if (width == tab_width_) {
    return;
  }

  tab_width_ = width;

  refresh();
}

float TextView::tab_width() const { return tab_width_; }

void TextView::make_selectable(bool selectable) {
  if (selectable == selectable_) {
    return;
  }

  selectable_ = selectable;

  if (active_ && window() != nullptr) {
    if (sel_start_ != sel_end_) {
      highlight(sel_start_, sel_end_);
    } else if (selectable_) {
      show_caret();
    } else {
      hide_caret();
    }
  }
}

bool TextView::is_selectable() const { return selectable_; }

void TextView::make_editable(bool editable) {
  if (editable == editable_) {
    return;
  }

  // Haiku's HasSystemColors()
  float tint = look::no_tint;
  const bool system_colors =
      view_color_role(&tint) == look::ColorRole::document_background &&
      (tint == look::no_tint || tint == uneditable_tint()) &&
      !text_color_.has_value() &&
      text_ui_color_ == look::ColorRole::document_text;

  // NewGUI: a view that cannot be edited takes no messages of an input
  // method, so a composition could neither change nor end. It ends here and
  // its text stays, as when the view loses the focus.
  if (!editable) {
    cancel_input_method();
  }

  editable_ = editable;

  if (system_colors) {
    adopt_system_colors();
  }

  // NewGUI: the null style stays valid (Haiku invalidated it here, because
  // its text controls recolor the text through the styles when they are
  // enabled; NewGUI's set the text color, which no style holds), so that
  // the style set_font_and_color() gave the caret still styles what is
  // typed next.

  if (window() != nullptr && active_) {
    if (!editable_ && !selectable_) {
      hide_caret();
    }
  }
  invalidate();
}

bool TextView::is_editable() const { return editable_; }

void TextView::set_word_wrap(bool wrap) {
  if (wrap == wrap_) {
    return;
  }

  wrap_ = wrap;
  reset_text_rect();

  // NewGUI: without wrapping the text view is as wide as its text, so its
  // size for the layout changes (Haiku kept the old one until the layout
  // was invalidated otherwise)
  invalidate_layout();

  if (editable_ || selectable_) {
    scroll_to_offset(caret_offset_);
  }
}

void TextView::make_resizable(bool resize, View* resize_view) {
  if (resize) {
    resizable_ = true;
    container_view_ = resize_view;

    // Wrapping mode and resizable mode can't live together
    // NewGUI: refresh() draws the selection or the caret anew
    wrap_ = false;

    // We need to reset the right inset, as otherwise the auto-resize would
    // get confused about just how wide the textview needs to be.
    // This seems to be an artifact of how Tracker creates the textview
    // during a rename action.
    layout_data_.right_inset = layout_data_.left_inset;
  } else {
    resizable_ = false;
    container_view_ = nullptr;
    // NewGUI: no offscreen bitmap to renew
  }

  refresh();
}

bool TextView::is_resizable() const { return resizable_; }

bool TextView::does_word_wrap() const { return wrap_; }

void TextView::set_max_bytes(std::int32_t max) {
  const std::int32_t text_length = this->text_length();
  max_bytes_ = max;

  if (max_bytes_ < text_length) {
    std::int32_t offset = max_bytes_;
    // Delete the text after max_bytes_, but only whole graphemes (Haiku:
    // whole code points).
    const std::int32_t previous_start = previous_grapheme_start(offset);
    if (next_grapheme_start(previous_start) != offset) {
      offset = previous_start;
    }

    erase(offset, text_length);
  }
}

std::int32_t TextView::max_bytes() const { return max_bytes_; }

void TextView::disallow_char(std::uint32_t character) {
  // a value outside the domain names no character of any text (ADR-138)
  if (!is_scalar_value(character)) {
    return;
  }

  disallow_chars(character, character);
}

void TextView::allow_char(std::uint32_t character) {
  allow_chars(character, character);
}

void TextView::disallow_chars(std::uint32_t first, std::uint32_t last) {
  if (last < first) {
    return;  // names no code point
  }

  // the new range takes in every range it overlaps or touches, so the
  // ranges stay sorted and apart
  CodePointRange added{.first = first, .last = last};
  std::vector<CodePointRange> ranges;
  ranges.reserve(disallowed_chars_.size() + 1);
  auto range = disallowed_chars_.begin();
  for (; range != disallowed_chars_.end() && range->last < added.first &&
         added.first - range->last > 1;
       ++range) {
    ranges.push_back(*range);
  }
  for (; range != disallowed_chars_.end() &&
         (range->first <= added.last || range->first - added.last == 1);
       ++range) {
    added.first = std::min(added.first, range->first);
    added.last = std::max(added.last, range->last);
  }
  ranges.push_back(added);
  ranges.insert(ranges.end(), range, disallowed_chars_.end());
  disallowed_chars_ = std::move(ranges);
}

void TextView::allow_chars(std::uint32_t first, std::uint32_t last) {
  if (last < first) {
    return;  // names no code point
  }

  std::vector<CodePointRange> ranges;
  ranges.reserve(disallowed_chars_.size() + 1);
  for (const CodePointRange& range : disallowed_chars_) {
    if (range.last < first || last < range.first) {
      ranges.push_back(range);
      continue;
    }
    // what the range has before and after the code points allowed again
    if (range.first < first) {
      ranges.push_back({.first = range.first, .last = first - 1});
    }
    if (last < range.last) {
      ranges.push_back({.first = last + 1, .last = range.last});
    }
  }
  disallowed_chars_ = std::move(ranges);
}

bool TextView::is_disallowed(std::uint32_t code_point) const {
  return std::ranges::any_of(
      disallowed_chars_, [code_point](const CodePointRange& range) {
        return range.first <= code_point && code_point <= range.last;
      });
}

void TextView::set_alignment(layout::HorizontalAlignment alignment) {
  // Do a reality check
  if (alignment_ != alignment &&
      (alignment == layout::HorizontalAlignment::left ||
       alignment == layout::HorizontalAlignment::right ||
       alignment == layout::HorizontalAlignment::center)) {
    alignment_ = alignment;

    // After setting new alignment, update the view/window
    reset_text_rect();
  }
}

layout::HorizontalAlignment TextView::alignment() const { return alignment_; }

void TextView::set_autoindent(bool state) { autoindent_ = state; }

bool TextView::does_autoindent() const { return autoindent_; }

void TextView::set_color_space(gfx::ColorSpace colors) {
  color_space_ = colors;
}

gfx::ColorSpace TextView::color_space() const { return color_space_; }

void TextView::resize_to_preferred() { View::resize_to_preferred(); }

void TextView::get_preferred_size(float* width, float* height) {
  validate_layout_data();

  if (width != nullptr) {
    float preferred_width = bounds().width();
    if (preferred_width < layout_data_.min.w ||
        flags().has(ViewFlag::supports_layout)) {
      preferred_width = layout_data_.min.w;
    }
    *width = preferred_width;
  }

  if (height != nullptr) {
    float preferred_height = bounds().height();
    if (preferred_height < layout_data_.min.h ||
        flags().has(ViewFlag::supports_layout)) {
      preferred_height = layout_data_.min.h;
    }
    *height = preferred_height;
  }
}

gfx::Size TextView::min_size() {
  validate_layout_data();
  return layout::LayoutUtils::compose_size(explicit_min_size(),
                                           layout_data_.min);
}

gfx::Size TextView::max_size() {
  return layout::LayoutUtils::compose_size(
      explicit_max_size(), {layout::size_unlimited, layout::size_unlimited});
}

gfx::Size TextView::preferred_size() {
  validate_layout_data();
  return layout::LayoutUtils::compose_size(explicit_preferred_size(),
                                           layout_data_.preferred);
}

bool TextView::has_height_for_width() {
  if (is_editable()) {
    return View::has_height_for_width();
  }

  // When not editable, we assume that all text is supposed to be visible.
  return true;
}

void TextView::get_height_for_width(float width, float* min, float* max,
                                    float* preferred) {
  if (is_editable()) {
    View::get_height_for_width(width, min, max, preferred);
    return;
  }

  // NewGUI: a layout of its own at that width (Haiku recalculated its
  // lines and restored the text rectangle)
  float text_width = width;
  if (layout_data_.overridden) {
    text_width -= layout_data_.left_inset + layout_data_.right_inset;
  }
  const text::TextLayout layout(text::TextSystem::get_default(), text_,
                                layout_runs(),
                                {.width = text_width,
                                 .wrap = wrap_,
                                 .tab_width = tab_width_,
                                 .alignment = alignment_,
                                 .line_breaks = line_breaks()});
  proposed_line_break_.reset();
  float height = layout.height();
  if (layout_data_.overridden) {
    height += layout_data_.top_inset + layout_data_.bottom_inset;
  }

  if (min != nullptr) {
    *min = height;
  }
  if (max != nullptr) {
    *max = layout::size_unlimited;
  }
  if (preferred != nullptr) {
    *preferred = height;
  }
}

void TextView::layout_invalidated(bool /* descendants*/) {
  layout_data_.valid = false;
}

void TextView::do_layout() {
  // Bail out, if we shan't do layout.
  if (!flags().has(ViewFlag::supports_layout)) {
    return;
  }

  // If the user set a layout, we let the base class version call its
  // hook.
  if (get_layout() != nullptr) {
    View::do_layout();
    return;
  }

  validate_layout_data();

  // reset the text rect
  reset_text_rect();
}

void TextView::insert_text(std::string_view text, std::int32_t offset,
                           const TextRunArray* runs) {
  offset = std::clamp(offset, 0, text_length());

  const auto length = static_cast<std::int32_t>(text.size());
  if (length > 0) {
    // add the text to the buffer
    text_.insert(static_cast<std::size_t>(offset), text);

    // update the style runs
    styles_->bump_offset(length, styles_->offset_to_run(offset - 1) + 1);

    // offset the caret/selection, if the text was inserted before it
    if (offset <= sel_end_) {
      sel_start_ += length;
      caret_offset_ = sel_end_ = sel_start_;
    }
  }

  if (stylable_ && runs != nullptr) {
    apply_run_array(offset, offset + length, *runs);
  } else {
    // apply null-style to inserted text
    apply_style_range(offset, offset + length);
  }
}

void TextView::delete_text(std::int32_t from_offset, std::int32_t to_offset) {
  from_offset = std::clamp(from_offset, 0, text_length());
  to_offset = std::clamp(to_offset, 0, text_length());

  if (from_offset >= to_offset) {
    return;
  }

  // set null_style to style at beginning of range
  styles_->invalidate_null_style();
  styles_->sync_null_style(from_offset);

  // remove from the text buffer
  text_.erase(static_cast<std::size_t>(from_offset),
              static_cast<std::size_t>(to_offset - from_offset));

  // remove any style runs that have been obliterated
  styles_->remove_style_range(from_offset, to_offset);

  // update the selection
  const std::int32_t range = to_offset - from_offset;
  if (sel_start_ >= to_offset) {
    // selection is behind the range that was removed
    sel_start_ -= range;
    sel_end_ -= range;
  } else if (sel_start_ >= from_offset && sel_end_ <= to_offset) {
    // the selection is within the range that was removed
    sel_start_ = sel_end_ = from_offset;
  } else if (sel_start_ >= from_offset && sel_end_ > to_offset) {
    // the selection starts within and ends after the range
    // the remaining part is the part that was after the range
    sel_start_ = from_offset;
    sel_end_ = from_offset + sel_end_ - to_offset;
  } else if (sel_start_ < from_offset && sel_end_ > from_offset &&
             sel_end_ < to_offset) {
    // the selection starts before, but ends within the range
    sel_end_ = from_offset;
  } else if (sel_start_ < from_offset && sel_end_ >= to_offset) {
    // the selection starts before and ends after the range
    sel_end_ -= range;
  }
  // NewGUI: a selection or caret before the range stays where it is (Haiku
  // ended it at the range's start)
}

void TextView::init_object(gfx::Rect text_rect, const text::Font* initial_font,
                           const gfx::Color* initial_color) {
  text_rect_ = text_rect;
  // the view's font unless given, as Haiku's (a role font of it follows
  // the look, see role_fonts_)
  const text::Font font =
      initial_font != nullptr ? *initial_font : View::font();
  const std::optional<gfx::Color> color =
      initial_color != nullptr ? std::optional<gfx::Color>(*initial_color)
                               : std::nullopt;
  styles_ = std::make_unique<details::TextStyleBuffer>(font, color);
  role_fonts_ = {text::Font::plain(), text::Font::bold(), text::Font::fixed()};
  update_insets(text_rect);
  adopt_system_colors();
  set_does_undo(true);
  refresh_layout();
}

void TextView::validate_layout_data() {
  if (layout_data_.valid) {
    return;
  }

  const float line_height = std::ceil(this->line_height(0));

  gfx::Size min{line_height * 3, line_height};
  min.w += layout_data_.left_inset + layout_data_.right_inset;
  min.h += layout_data_.top_inset + layout_data_.bottom_inset;

  layout_data_.min = min;

  // compute our preferred size
  layout_data_.preferred.h = full_text_height();

  if (wrap_) {
    layout_data_.preferred.w = min.w + 5 * line_height;
  } else {
    float max_width = layout_.max_width() + layout_data_.left_inset +
                      layout_data_.right_inset;
    max_width = std::max(max_width, min.w);

    layout_data_.preferred.w = max_width;
    layout_data_.min = layout_data_.preferred;
  }

  layout_data_.valid = true;
  reset_layout_invalidation();
}

void TextView::reset_text_rect() {
  const gfx::Rect bounds = this->bounds();
  text_rect_ = {layout_data_.left_inset, layout_data_.top_inset,
                bounds.width() - layout_data_.right_inset,
                bounds.height() - layout_data_.bottom_inset};

  refresh();
}

// Haiku's CanEndLine() for the layout, while the lines wrap.
std::function<bool(std::size_t, bool)> TextView::line_breaks() {
  if (!wrap_ || hide_typing_) {
    return nullptr;
  }
  return [this](std::size_t offset, bool proposed) {
    proposed_line_break_ = proposed;
    return can_end_line(static_cast<std::int32_t>(offset));
  };
}

bool TextView::can_end_line(std::int32_t offset) {
  // during the layout UAX #14's answer; otherwise the laid-out lines'
  if (offset < 0 || static_cast<std::size_t>(offset) > text_.size()) {
    return false;
  }
  if (proposed_line_break_.has_value()) {
    return *proposed_line_break_;
  }
  return layout_.is_boundary(static_cast<std::size_t>(offset),
                             text::TextBoundary::line);
}

// NewGUI: the first and last line under \a rect (view coordinates), with
// the line above and the one below, whose glyphs may reach into it: what
// draw() draws again over each rectangle of the selection (it drew all
// lines over each, finding 25 of the defect analysis of 2026-12-06).
std::pair<std::int32_t, std::int32_t> TextView::lines_under(
    const gfx::Rect& rect) const {
  const std::int32_t first = layout_.line_at_y(rect.y0 - text_rect_.y0);
  const std::int32_t last = layout_.line_at_y(rect.y1 - text_rect_.y0);
  return {std::max(first - 1, 0), last + 1};
}

void TextView::refresh_layout() {
  // Haiku's _RecalculateLineBreaks() for all of the text: the text rect
  // keeps its left, top and (when wrapping) right edges; its height is
  // the text's. Without wrapping it is as wide as the widest line, placed
  // by the alignment.
  const text::TextSystem& system = text::TextSystem::get_default();
  const std::vector<text::TextStyleRun> runs = layout_runs();
  const gfx::Rect bounds = this->bounds();
  const float left = layout_data_.left_inset;
  const float right = bounds.width() - layout_data_.right_inset;

  // update text rect (Haiku: after the lines, from the bounds and insets)
  text_rect_.x0 = left;
  text_rect_.x1 = right;
  text_rect_.y0 = layout_data_.top_inset;
  text::TextLayoutOptions options{.width = std::max(text_rect_.width(), 0.0F),
                                  .wrap = wrap_,
                                  .tab_width = tab_width_,
                                  .alignment = alignment_,
                                  .hide_text = hide_typing_};
  options.line_breaks = line_breaks();

  if (!wrap_) {
    const text::TextLayout measured(system, text_, runs,
                                    {.width = 0,
                                     .wrap = false,
                                     .tab_width = tab_width_,
                                     .hide_text = hide_typing_,
                                     .line_breaks = nullptr});
    const float min_text_rect_width =
        std::max(std::round(measured.max_width()), 1.0F);
    switch (alignment_) {
      default:
      case layout::HorizontalAlignment::left:
        // move right edge
        text_rect_.x0 = left;
        text_rect_.x1 = left + min_text_rect_width;
        break;

      case layout::HorizontalAlignment::right:
        // move left edge
        text_rect_.x1 = right;
        text_rect_.x0 = right - min_text_rect_width;
        break;

      case layout::HorizontalAlignment::center: {
        // move both edges
        const float inset = (right - left - min_text_rect_width) / 2;
        text_rect_.x0 = left + inset;
        text_rect_.x1 = right - inset;
        break;
      }
    }
    options.width = text_rect_.width();
  }

  layout_ = text::TextLayout(system, text_, runs, options);
  proposed_line_break_.reset();

  // always set text rect bottom (Haiku's _ValidateTextRect(): at least
  // one pixel)
  text_rect_.y1 = text_rect_.y0 + std::max(layout_.height(), 1.0F);
  if (text_rect_.x1 <= text_rect_.x0) {
    text_rect_.x1 = text_rect_.x0 + 1;
  }
}

void TextView::refresh(std::optional<std::int32_t> scroll_to) {
  // recalculate line breaks and redraw everything (NewGUI: Haiku
  // recalculated and drew only the lines from from_offset to to_offset)
  refresh_layout();

  if (window() == nullptr) {
    return;
  }

  auto_resize(false);

  invalidate();
  update_scrollbars();

  if (scroll_to.has_value()) {
    scroll_to_offset(*scroll_to);
  }
}

std::int32_t TextView::current_modifiers() const {
  const Message* current_message =
      window() != nullptr ? window()->current_message() : nullptr;
  return current_message != nullptr ? current_message->get_int32("modifiers", 0)
                                    : 0;
}

void TextView::handle_backspace(std::int32_t modifiers) {
  if (!editable_) {
    return;
  }

  if (modifiers < 0) {
    modifiers = current_modifiers();
  }

  const auto flags =
      ModifierFlags::from_raw(static_cast<std::uint32_t>(modifiers));
  const bool control_key_down = flags.has(Modifier::control);
  const bool option_key_down = flags.has(Modifier::option);
  const bool command_key_down = flags.has(Modifier::command);

  if ((command_key_down || option_key_down) && !control_key_down) {
    sel_start_ = previous_word_start(caret_offset_ - 1);
    sel_end_ = caret_offset_;
  }

  if (TypingUndoBuffer* undo_buffer = typing_undo()) {
    undo_buffer->backward_erase();
  }

  if (sel_start_ == sel_end_) {
    if (sel_start_ != 0) {
      sel_start_ = previous_grapheme_start(sel_start_);
    }
  } else {
    highlight(sel_start_, sel_end_);
  }

  delete_text(sel_start_, sel_end_);
  caret_offset_ = sel_end_ = sel_start_;

  refresh(caret_offset_);
}

// NewGUI: the selection between its anchor and the caret, after the caret
// moved visually from \a previous_caret (the anchor is the other end).
void TextView::select_from_anchor(std::int32_t previous_caret,
                                  std::int32_t* sel_start,
                                  std::int32_t* sel_end) const {
  const std::int32_t anchor =
      previous_caret == sel_start_ ? sel_end_ : sel_start_;
  *sel_start = std::min(anchor, caret_offset_);
  *sel_end = std::max(anchor, caret_offset_);
}

void TextView::handle_arrow_key(std::uint8_t arrow_key,
                                std::int32_t modifiers) {
  // return if there's nothing left to do
  if (text_length() == 0) {
    return;
  }

  std::int32_t sel_start = sel_start_;
  std::int32_t sel_end = sel_end_;

  if (modifiers < 0) {
    modifiers = current_modifiers();
  }

  const auto flags =
      ModifierFlags::from_raw(static_cast<std::uint32_t>(modifiers));
  const bool shift_key_down = flags.has(Modifier::shift);

  switch (arrow_key) {
    case keys::left_arrow:
      move_caret_left(flags, &sel_start, &sel_end);
      break;

    case keys::right_arrow:
      move_caret_right(flags, &sel_start, &sel_end);
      break;

    case keys::up_arrow:
      move_caret_up(flags, &sel_start, &sel_end);
      break;

    case keys::down_arrow:
      move_caret_down(flags, &sel_start, &sel_end);
      break;

    default:
      break;
  }

  styles_->invalidate_null_style();

  if (editable_ || selectable_) {
    if (shift_key_down) {
      select(sel_start, sel_end);
    } else {
      select(caret_offset_, caret_offset_);
    }

    // scroll if needed
    scroll_to_offset(caret_offset_);
  }
}

// The selection after the caret moved back from \a last_click_offset with
// shift down: extended at its start, or shrunk at its end.
void TextView::extend_selection_backward(std::int32_t last_click_offset,
                                         std::int32_t* sel_start,
                                         std::int32_t* sel_end) const {
  if (caret_offset_ < sel_start_) {
    // extend selection to the left (or the top)
    *sel_start = caret_offset_;
    if (last_click_offset > sel_start_) {
      // caret has jumped across "anchor"
      *sel_end = sel_start_;
    }
  } else {
    // shrink selection from the right (or the bottom)
    *sel_end = caret_offset_;
  }
}

// The selection after the caret moved forward from \a last_click_offset
// with shift down: extended at its end, or shrunk at its start.
void TextView::extend_selection_forward(std::int32_t last_click_offset,
                                        std::int32_t* sel_start,
                                        std::int32_t* sel_end) const {
  if (caret_offset_ > sel_end_) {
    // extend selection to the right (or the bottom)
    *sel_end = caret_offset_;
    if (last_click_offset < sel_end_) {
      // caret has jumped across "anchor"
      *sel_start = sel_end_;
    }
  } else {
    // shrink selection from the left (or the top)
    *sel_start = caret_offset_;
  }
}

// handle_arrow_key() for the left arrow: the caret and the new selection.
void TextView::move_caret_left(ModifierFlags flags, std::int32_t* sel_start,
                               std::int32_t* sel_end) {
  const bool shift_key_down = flags.has(Modifier::shift);
  const bool control_key_down = flags.has(Modifier::control);
  const bool option_key_down = flags.has(Modifier::option);
  const bool command_key_down = flags.has(Modifier::command);

  const std::int32_t last_click_offset = caret_offset_;

  if (!editable_ && !selectable_) {
    scroll_text_by(-horizontal_scroll_bar_step, 0);
  } else if (sel_start_ != sel_end_ && !shift_key_down) {
    caret_offset_ = sel_start_;
  } else if (layout_.has_right_to_left() && !command_key_down &&
             !option_key_down) {
    // NewGUI: visually over the grapheme left of the caret
    caret_offset_ = static_cast<std::int32_t>(
        layout_.caret_left(static_cast<std::size_t>(caret_offset_)));
    if (shift_key_down) {
      select_from_anchor(last_click_offset, sel_start, sel_end);
    }
  } else {
    if ((command_key_down || option_key_down) && !control_key_down) {
      caret_offset_ = previous_word_start(caret_offset_ - 1);
    } else {
      caret_offset_ = previous_grapheme_start(caret_offset_);
    }

    if (shift_key_down && caret_offset_ != last_click_offset) {
      extend_selection_backward(last_click_offset, sel_start, sel_end);
    }
  }
}

// handle_arrow_key() for the right arrow: the caret and the new selection.
void TextView::move_caret_right(ModifierFlags flags, std::int32_t* sel_start,
                                std::int32_t* sel_end) {
  const bool shift_key_down = flags.has(Modifier::shift);
  const bool control_key_down = flags.has(Modifier::control);
  const bool option_key_down = flags.has(Modifier::option);
  const bool command_key_down = flags.has(Modifier::command);

  const std::int32_t last_click_offset = caret_offset_;

  if (!editable_ && !selectable_) {
    scroll_text_by(horizontal_scroll_bar_step, 0);
  } else if (sel_start_ != sel_end_ && !shift_key_down) {
    caret_offset_ = sel_end_;
  } else if (layout_.has_right_to_left() && !command_key_down &&
             !option_key_down) {
    // NewGUI: visually over the grapheme right of the caret
    caret_offset_ = static_cast<std::int32_t>(
        layout_.caret_right(static_cast<std::size_t>(caret_offset_)));
    if (shift_key_down) {
      select_from_anchor(last_click_offset, sel_start, sel_end);
    }
  } else {
    if ((command_key_down || option_key_down) && !control_key_down) {
      caret_offset_ = next_word_end(caret_offset_);
    } else {
      caret_offset_ = next_grapheme_start(caret_offset_);
    }

    if (shift_key_down && caret_offset_ != last_click_offset) {
      extend_selection_forward(last_click_offset, sel_start, sel_end);
    }
  }
}

// handle_arrow_key() for the up arrow: the caret and the new selection.
void TextView::move_caret_up(ModifierFlags flags, std::int32_t* sel_start,
                             std::int32_t* sel_end) {
  const bool shift_key_down = flags.has(Modifier::shift);
  const bool control_key_down = flags.has(Modifier::control);
  const bool option_key_down = flags.has(Modifier::option);
  const bool command_key_down = flags.has(Modifier::command);

  const std::int32_t last_click_offset = caret_offset_;

  if (!editable_ && !selectable_) {
    scroll_text_by(0, -vertical_scroll_bar_step);
  } else if (sel_start_ != sel_end_ && !shift_key_down) {
    caret_offset_ = sel_start_;
  } else {
    if (option_key_down && !command_key_down && !control_key_down) {
      caret_offset_ = previous_line_start(caret_offset_);
    } else if (command_key_down && !option_key_down && !control_key_down) {
      scroll_text_to(0, 0);
      caret_offset_ = 0;
    } else {
      gfx::Point point = point_at(caret_offset_);
      const float height = caret_height(caret_offset_);
      // find the caret position on the previous
      // line by gradually moving the point up
      for (int i = 1; static_cast<float>(i) <= height; i++) {
        point.y--;
        const std::int32_t offset = offset_at(point);
        if (offset < caret_offset_ || static_cast<float>(i) == height) {
          caret_offset_ = offset;
          break;
        }
      }
    }

    if (shift_key_down && caret_offset_ != last_click_offset) {
      extend_selection_backward(last_click_offset, sel_start, sel_end);
    }
  }
}

// handle_arrow_key() for the down arrow: the caret and the new selection.
void TextView::move_caret_down(ModifierFlags flags, std::int32_t* sel_start,
                               std::int32_t* sel_end) {
  const bool shift_key_down = flags.has(Modifier::shift);
  const bool control_key_down = flags.has(Modifier::control);
  const bool option_key_down = flags.has(Modifier::option);
  const bool command_key_down = flags.has(Modifier::command);

  const std::int32_t last_click_offset = caret_offset_;

  if (!editable_ && !selectable_) {
    scroll_text_by(0, vertical_scroll_bar_step);
  } else if (sel_start_ != sel_end_ && !shift_key_down) {
    caret_offset_ = sel_end_;
  } else {
    if (option_key_down && !command_key_down && !control_key_down) {
      caret_offset_ = next_line_end(caret_offset_);
    } else if (command_key_down && !option_key_down && !control_key_down) {
      scroll_text_to(0, text_rect_.y1 + layout_data_.bottom_inset);
      caret_offset_ = text_length();
    } else {
      gfx::Point point = point_at(caret_offset_);
      const float height = caret_height(caret_offset_);
      point.y += height;
      caret_offset_ = offset_at(point);
    }

    if (shift_key_down && caret_offset_ != last_click_offset) {
      extend_selection_forward(last_click_offset, sel_start, sel_end);
    }
  }
}

void TextView::handle_delete(std::int32_t modifiers) {
  if (!editable_) {
    return;
  }

  if (modifiers < 0) {
    modifiers = current_modifiers();
  }

  const auto flags =
      ModifierFlags::from_raw(static_cast<std::uint32_t>(modifiers));
  const bool control_key_down = flags.has(Modifier::control);
  const bool option_key_down = flags.has(Modifier::option);
  const bool command_key_down = flags.has(Modifier::command);

  if ((command_key_down || option_key_down) && !control_key_down) {
    sel_start_ = caret_offset_;
    // NewGUI: the next grapheme (Haiku: + 1)
    sel_end_ = next_grapheme_start(next_word_end(caret_offset_));
  }

  if (TypingUndoBuffer* undo_buffer = typing_undo()) {
    undo_buffer->forward_erase();
  }

  if (sel_start_ == sel_end_) {
    if (sel_end_ != text_length()) {
      sel_end_ = next_grapheme_start(sel_end_);
    }
  } else {
    highlight(sel_start_, sel_end_);
  }

  delete_text(sel_start_, sel_end_);
  caret_offset_ = sel_end_ = sel_start_;

  refresh(caret_offset_);
}

void TextView::handle_page_key(std::uint8_t page_key, std::int32_t modifiers) {
  if (modifiers < 0) {
    modifiers = current_modifiers();
  }

  const auto flags =
      ModifierFlags::from_raw(static_cast<std::uint32_t>(modifiers));
  const bool shift_key_down = flags.has(Modifier::shift);

  std::int32_t sel_start = sel_start_;
  std::int32_t sel_end = sel_end_;

  switch (page_key) {
    case keys::home:
      move_caret_home(flags, &sel_start, &sel_end);
      break;

    case keys::end:
      move_caret_end(flags, &sel_start, &sel_end);
      break;

    case keys::page_up:
      move_page_up(shift_key_down, &sel_start, &sel_end);
      break;

    case keys::page_down:
      move_page_down(shift_key_down, &sel_start, &sel_end);
      break;

    default:
      break;
  }

  if (editable_ || selectable_) {
    if (shift_key_down) {
      select(sel_start, sel_end);
    } else {
      select(caret_offset_, caret_offset_);
    }

    scroll_to_offset(caret_offset_);
  }
}

// handle_page_key() for home: the caret and the new selection.
void TextView::move_caret_home(ModifierFlags flags, std::int32_t* sel_start,
                               std::int32_t* sel_end) {
  const bool shift_key_down = flags.has(Modifier::shift);
  const bool control_key_down = flags.has(Modifier::control);
  const bool option_key_down = flags.has(Modifier::option);
  const bool command_key_down = flags.has(Modifier::command);

  const std::int32_t last_click_offset = caret_offset_;

  if (!editable_ && !selectable_) {
    caret_offset_ = 0;
    scroll_text_to(0, 0);
    return;
  }

  if (command_key_down && !option_key_down && !control_key_down) {
    scroll_text_to(0, 0);
    caret_offset_ = 0;
  } else {
    // move cursor to start of current line
    caret_offset_ = offset_at(line_at(last_click_offset));
  }

  if (!shift_key_down) {
    *sel_start = *sel_end = caret_offset_;
  } else if (caret_offset_ != last_click_offset) {
    extend_selection_backward(last_click_offset, sel_start, sel_end);
  }
}

// handle_page_key() for end: the caret and the new selection.
void TextView::move_caret_end(ModifierFlags flags, std::int32_t* sel_start,
                              std::int32_t* sel_end) {
  const bool shift_key_down = flags.has(Modifier::shift);
  const bool control_key_down = flags.has(Modifier::control);
  const bool option_key_down = flags.has(Modifier::option);
  const bool command_key_down = flags.has(Modifier::command);

  const std::int32_t last_click_offset = caret_offset_;

  if (!editable_ && !selectable_) {
    caret_offset_ = text_length();
    scroll_text_to(0, text_rect_.y1 + layout_data_.bottom_inset);
    return;
  }

  if (command_key_down && !option_key_down && !control_key_down) {
    scroll_text_to(0, text_rect_.y1 + layout_data_.bottom_inset);
    caret_offset_ = text_length();
  } else {
    // If we are on the last line, just go to the last
    // character in the buffer, otherwise get the starting
    // offset of the next line, and go to the previous
    // character
    const std::int32_t current_line = line_at(last_click_offset);
    if (current_line + 1 < count_lines() &&
        !is_on_empty_last_line(offset_at(current_line + 1))) {
      caret_offset_ = previous_grapheme_start(offset_at(current_line + 1));
    } else {
      if (caret_offset_ != text_length()) {
        // This check is needed to avoid moving the
        // cursor when the cursor is on the last line,
        // and that line is empty
        caret_offset_ = text_length();
        if (!hide_typing_ && byte_at(caret_offset_ - 1) == '\n') {
          caret_offset_--;
        }
      }
    }
  }

  if (!shift_key_down) {
    *sel_start = *sel_end = caret_offset_;
  } else if (caret_offset_ != last_click_offset) {
    extend_selection_forward(last_click_offset, sel_start, sel_end);
  }
}

// handle_page_key() for page up: the caret a page higher, the text
// scrolled with it, and the new selection.
void TextView::move_page_up(bool shift_key_down, std::int32_t* sel_start,
                            std::int32_t* sel_end) {
  const std::int32_t last_click_offset = caret_offset_;

  const gfx::Point current_pos = point_at(caret_offset_);
  const float line_height = caret_height(caret_offset_);
  gfx::Point next_pos{current_pos.x,
                      current_pos.y + line_height - bounds().height()};
  caret_offset_ = offset_at(next_pos);
  next_pos = point_at(caret_offset_);
  scroll_text_by(0, next_pos.y - current_pos.y);

  if (!editable_ && !selectable_) {
    return;
  }

  if (!shift_key_down) {
    *sel_start = *sel_end = caret_offset_;
  } else if (caret_offset_ != last_click_offset) {
    extend_selection_backward(last_click_offset, sel_start, sel_end);
  }
}

// handle_page_key() for page down: the caret a page lower, the text
// scrolled with it, and the new selection.
void TextView::move_page_down(bool shift_key_down, std::int32_t* sel_start,
                              std::int32_t* sel_end) {
  const std::int32_t last_click_offset = caret_offset_;

  const gfx::Point current_pos = point_at(caret_offset_);
  gfx::Point next_pos{current_pos.x, current_pos.y + bounds().height()};
  caret_offset_ = offset_at(next_pos);
  next_pos = point_at(caret_offset_);
  scroll_text_by(0, next_pos.y - current_pos.y);

  if (!editable_ && !selectable_) {
    return;
  }

  if (!shift_key_down) {
    *sel_start = *sel_end = caret_offset_;
  } else if (caret_offset_ != last_click_offset) {
    extend_selection_forward(last_click_offset, sel_start, sel_end);
  }
}

void TextView::handle_alpha_key(std::string_view bytes) {
  if (!editable_) {
    return;
  }

  // NewGUI: a character that does not fit changes nothing (Haiku recorded
  // it for undo and deleted the selection, then do_insert_text() refused
  // it)
  if (exceeds_max_bytes(sel_end_ - sel_start_, bytes.size())) {
    return;
  }

  // we're only going to handle the first character
  // NewGUI: not in hidden text, which is one line. The indent is read
  // before anything changes, so that the undo step records all that goes
  // in (Haiku: the typed line break only, and undo left the indent); an
  // indent that does not fit is left out.
  std::string indent;
  if (autoindent_ && !hide_typing_ && bytes.size() == 1 &&
      bytes[0] == keys::enter) {
    std::int32_t start = 0;
    std::int32_t offset = 0;
    start = offset = offset_at(line_at(sel_start_));

    while (byte_at(offset) != '\0' &&
           (byte_at(offset) == keys::tab || byte_at(offset) == keys::space) &&
           offset < sel_start_) {
      offset++;
    }

    indent = get_text(start, offset - start);
    if (exceeds_max_bytes(sel_end_ - sel_start_,
                          bytes.size() + indent.size())) {
      indent.clear();
    }
  }

  if (TypingUndoBuffer* undo_buffer = typing_undo()) {
    undo_buffer->input_character(
        static_cast<std::int32_t>(bytes.size() + indent.size()));
  }

  if (sel_start_ != sel_end_) {
    highlight(sel_start_, sel_end_);
    delete_text(sel_start_, sel_end_);
  }

  do_insert_text(bytes, sel_start_);
  if (!indent.empty()) {
    do_insert_text(indent, sel_start_);
  }

  caret_offset_ = sel_end_;
  scroll_to_offset(caret_offset_);
}

// NewGUI: not limited by max_bytes(). What the user enters is checked
// before it comes here (insert(), handle_alpha_key()); undo and redo put
// back what was there (Haiku refused here, for all of them).
void TextView::do_insert_text(std::string_view text, std::int32_t offset,
                              const TextRunArray* runs, bool refresh) {
  cancel_input_method();

  if (sel_start_ != sel_end_) {
    select(sel_start_, sel_start_);
  }

  offset = std::min(offset, text_length());

  // copy data into buffer
  insert_text(text, offset, runs);

  // recalc line breaks and draw the text (NewGUI: unless the caller
  // does)
  if (refresh) {
    this->refresh();
  }
}

// NewGUI: whether the text would be longer than max_bytes() with
// \a removed_bytes of it replaced by \a inserted_bytes; asked before a change
// begins, so that one that does not fit changes nothing.
bool TextView::exceeds_max_bytes(std::int32_t removed_bytes,
                                 std::size_t inserted_bytes) const {
  return static_cast<std::int64_t>(text_length()) - removed_bytes +
             static_cast<std::int64_t>(inserted_bytes) >
         max_bytes();
}

// NewGUI: \a text cut to the room max_bytes() leaves once \a removed_bytes
// of the view's text are gone, at the start of a code point: for text that
// comes as a whole, from assistive technology or an input method.
std::string TextView::fitting_max_bytes(std::string text,
                                        std::int32_t removed_bytes) const {
  const std::int64_t room = std::max<std::int64_t>(
      static_cast<std::int64_t>(max_bytes()) - (text_length() - removed_bytes),
      0);
  if (std::cmp_greater(text.size(), room)) {
    auto length = static_cast<std::size_t>(room);
    while (length > 0 &&
           (static_cast<unsigned char>(text[length]) & 0xC0) == 0x80) {
      length--;
    }
    text.resize(length);
  }
  return text;
}

void TextView::apply_style_range(std::int32_t from_offset,
                                 std::int32_t to_offset,
                                 text::FontModeFlags mode,
                                 const text::Font* font,
                                 const std::optional<gfx::Color>* color,
                                 bool sync_null_style) {
  // NewGUI: no _NormalizeFont() (no encodings and spacing)
  if (!stylable_) {
    // always apply font and color to full range for non-stylable textviews
    from_offset = 0;
    to_offset = text_length();
  }

  if (sync_null_style) {
    styles_->sync_null_style(from_offset);
  }

  styles_->set_style_range(from_offset, to_offset, text_length(), mode, font,
                           color);
}

void TextView::apply_run_array(std::int32_t start_offset,
                               std::int32_t end_offset,
                               const TextRunArray& runs) {
  const auto num_styles = static_cast<std::int32_t>(runs.size());
  if (num_styles > 0) {
    // NewGUI: the offsets pinned to the range, as paste() pins the
    // clipboard's (runs from a drop or a caller may hold any)
    const std::int32_t length = std::max(end_offset - start_offset, 0);
    for (std::int32_t index = 0; index < num_styles; index++) {
      const TextRun& the_run = runs[static_cast<std::size_t>(index)];
      const std::int32_t from_offset =
          std::clamp(the_run.offset, 0, length) + start_offset;
      std::int32_t to_offset = end_offset;
      if (index + 1 < num_styles) {
        // A valid index in int.
        // NOLINTNEXTLINE(bugprone-misplaced-widening-cast)
        to_offset = std::clamp(runs[static_cast<std::size_t>(index + 1)].offset,
                               0, length) +
                    start_offset;
        to_offset = (to_offset > end_offset) ? end_offset : to_offset;
      }

      // NewGUI: a run beyond the range styles nothing (Haiku styled from
      // its offset backwards, or changed the null style)
      if (from_offset >= to_offset) {
        continue;
      }

      // NewGUI: the text color stays the text color, so that the text
      // follows it
      const std::optional<gfx::Color> color =
          the_run.color == resolved_color(std::nullopt)
              ? std::nullopt
              : std::optional<gfx::Color>(the_run.color);
      apply_style_range(from_offset, to_offset, text::font_all, &the_run.font,
                        &color, false);
    }
    styles_->invalidate_null_style();
  }
}

std::vector<details::TextStyleRunEntry> TextView::style_runs(
    std::int32_t start_offset, std::int32_t end_offset) const {
  return styles_->get_style_range(start_offset, end_offset - 1);
}

void TextView::set_style_runs(
    std::int32_t start_offset, std::int32_t end_offset,
    const std::vector<details::TextStyleRunEntry>& runs) {
  // apply_run_array() with the runs as kept, colors that follow the text
  // color included
  const auto num_styles = static_cast<std::int32_t>(runs.size());
  for (std::int32_t index = 0; index < num_styles; index++) {
    const details::TextStyleRunEntry& the_run =
        runs[static_cast<std::size_t>(index)];
    const std::int32_t from_offset = the_run.offset + start_offset;
    std::int32_t to_offset = end_offset;
    if (index + 1 < num_styles) {
      // NOLINTBEGIN(bugprone-misplaced-widening-cast): a valid index in int
      to_offset = std::min(
          runs[static_cast<std::size_t>(index + 1)].offset + start_offset,
          end_offset);
      // NOLINTEND(bugprone-misplaced-widening-cast)
    }
    if (from_offset >= to_offset) {
      continue;
    }
    apply_style_range(from_offset, to_offset, text::font_all,
                      &the_run.style.font, &the_run.style.color, false);
  }
  if (num_styles > 0) {
    styles_->invalidate_null_style();
  }
}

void TextView::insert_styled(
    std::int32_t offset, std::string_view text,
    const std::vector<details::TextStyleRunEntry>& runs) {
  // Haiku's undo buffers: insert() with the run array they kept; styled
  // is only what was inserted, where it was
  const std::int32_t at = std::clamp(offset, 0, text_length());
  const std::int32_t before = text_length();
  const auto length = static_cast<std::int32_t>(text.size());
  if (length == 0) {
    return;
  }
  // NewGUI: laid out once, with the styles (insert() laid the text out
  // before they were set)
  do_insert_text(text, at, nullptr, false);
  if (text_length() - before != length) {
    return;
  }
  if (stylable_ && !runs.empty()) {
    set_style_runs(at, at + length, runs);
  }
  refresh();
}

std::vector<text::TextStyleRun> TextView::layout_runs() const {
  std::vector<text::TextStyleRun> runs;
  if (styles_->num_runs() == 0) {
    const details::TextStyle& style = styles_->null_style();
    runs.push_back({0, style.font.spec(), style.color});
    return runs;
  }

  for (std::int32_t i = 0; i < styles_->num_runs(); i++) {
    const details::TextStyleRunEntry& run = styles_->run_at(i);
    // the first run from the start
    const std::int32_t start = i == 0 ? 0 : std::max(run.offset, 0);
    runs.push_back({static_cast<std::size_t>(start), run.style.font.spec(),
                    run.style.color});
  }
  return runs;
}

gfx::Color TextView::resolved_color(
    const std::optional<gfx::Color>& color) const {
  return color.value_or(
      text_color_.value_or(look::Palette::current().get(text_ui_color_)));
}

std::string TextView::filter_disallowed_chars(std::string_view text,
                                              TextRunArray* run_array) const {
  // Haiku's _FilterDisallowedChars(); NewGUI: code point by code point
  // (Haiku: byte by byte, which never matched a character above U+007F
  // and took single bytes out of others). Bytes that are no UTF-8 stay.
  // The runs move with the text that is left.
  std::string filtered;
  filtered.reserve(text.size());
  std::vector<std::int32_t> kept_before(text.size() + 1, 0);
  for (std::size_t i = 0; i < text.size();) {
    const Utf8Sequence sequence = decode_utf8(text, i);
    const bool kept = !sequence.code_point.has_value() ||
                      !is_disallowed(*sequence.code_point);
    for (std::size_t k = 0; k < sequence.length; k++) {
      kept_before[i + k] =
          static_cast<std::int32_t>(filtered.size() + (kept ? k : 0));
    }
    if (kept) {
      filtered.append(text, i, sequence.length);
    }
    i += sequence.length;
  }
  kept_before[text.size()] = static_cast<std::int32_t>(filtered.size());

  if (run_array != nullptr) {
    for (TextRun& run : *run_array) {
      const auto offset = static_cast<std::size_t>(
          std::clamp(run.offset, 0, static_cast<std::int32_t>(text.size())));
      run.offset = kept_before[offset];
    }
  }
  return filtered;
}

TextRunArray TextView::resolved_runs(
    const std::vector<details::TextStyleRunEntry>& runs) const {
  TextRunArray run_array;
  for (const details::TextStyleRunEntry& run : runs) {
    run_array.push_back(
        {run.offset, run.style.font, resolved_color(run.style.color)});
  }
  return run_array;
}

// The selection as undo and redo set it: select(), and in a view that cannot
// be selected, where select() does nothing, the caret at \a end.
void TextView::restore_selection(std::int32_t start, std::int32_t end) {
  if (selectable_) {
    select(start, end);
    return;
  }

  start = std::clamp(start, 0, text_length());
  end = std::clamp(end, 0, text_length());
  if (start > end) {
    return;
  }
  hide_caret();
  sel_start_ = sel_end_ = caret_offset_ = end;
  show_caret();
}

TextView::TypingUndoBuffer* TextView::typing_undo() {
  if (undo_ == nullptr) {
    return nullptr;
  }

  auto* undo_buffer = dynamic_cast<TypingUndoBuffer*>(undo_.get());
  if (undo_buffer == nullptr) {
    auto typing = std::make_shared<TypingUndoBuffer>(this);
    undo_buffer = typing.get();
    undo_ = std::move(typing);
  }
  return undo_buffer;
}

void TextView::show_caret() {
  if (active_ && !caret_visible_ && (editable_ || selectable_) &&
      sel_start_ == sel_end_) {
    caret_visible_ = true;
    invalidate_caret();
    start_blinking();
    update_text_input_area();
  }
}

void TextView::handle_input_method_changed(Message* message) {
  if (!message->has_string("be:string")) {
    return;
  }
  const std::string string(message->get_string("be:string", ""));

  hide_caret();

  const bool confirmed = message->get_bool("be:confirmed", false);

  // Delete the previously inserted text (if any)
  if (inline_->active) {
    const std::int32_t old_offset = inline_->offset;
    delete_text(old_offset, old_offset + inline_->length);
    // NewGUI: the hook may have ended the composition, as set_text() does:
    // its state is gone, and its offsets belong to the text that is gone.
    // The input method's next text begins a new one.
    if (inline_ == nullptr) {
      refresh(sel_end_);
      show_caret();
      return;
    }
    if (confirmed) {
      inline_->active = false;
    }
    caret_offset_ = sel_start_ = sel_end_ = old_offset;
  }

  // NewGUI: composed text is typed text. What the view shows of a
  // composition is what the user could type: without the code points
  // disallow_char() names, and cut to the room max_bytes() leaves. A
  // composition that ends and stays (cancel_input_method()) then holds
  // nothing that typing would have refused. Confirmed text is typed through
  // key_down(), which filters and limits it.
  const std::string composed =
      confirmed ? std::string()
                : fitting_max_bytes(filter_disallowed_chars(string), 0);

  inline_->offset = sel_start_;
  inline_->length = static_cast<std::int32_t>(composed.size());
  inline_->clauses.clear();

  if (!confirmed && !inline_->active) {
    inline_->active = true;
  }

  // Get the clauses, and pass them to the InlineInput object
  for (std::int32_t i = 0;
       auto start = message->find_int32("be:clause_start", i); i++) {
    auto end = message->find_int32("be:clause_end", i);
    if (!end.has_value()) {
      break;
    }
    inline_->clauses.emplace_back(*start, *end);
  }

  if (confirmed) {
    refresh(sel_end_);
    show_caret();

    // now we need to feed ourselves the individual characters as if the
    // user would have pressed them now - this lets key_down() pick out all
    // the special characters like B_BACKSPACE, cursor keys and the like:
    std::size_t i = 0;
    while (i < string.size()) {
      std::size_t next = i + 1;
      while (next < string.size() &&
             (static_cast<unsigned char>(string[next]) & 0xc0) == 0x80) {
        next++;
      }
      key_down(std::string_view(string).substr(i, next - i));
      i = next;
    }

    refresh(sel_end_);
  } else {
    // temporarily show transient state of inline input
    // NewGUI: its selected part pinned to what is shown of it
    const std::int32_t selection_start =
        std::clamp(message->get_int32("be:selection", 0), 0, inline_->length);
    const auto selection_end = message->find_int32("be:selection", 1);
    inline_->selection_offset = selection_start;
    inline_->selection_length =
        selection_end.has_value()
            ? std::clamp(*selection_end, selection_start, inline_->length) -
                  selection_start
            : 0;

    if (!composed.empty()) {
      insert_text(composed, sel_start_, nullptr);
    }

    refresh(sel_end_);
    show_caret();
  }
  update_text_input_area();
}

// Whether an input method composes text here; its control keys are its own
// meanwhile.
bool TextView::is_composing() const {
  return inline_ != nullptr && inline_->active;
}

void TextView::remove_inline_input() {
  // NewGUI: the composed text goes (Haiku's input method sent the final
  // text confirmed instead)
  if (inline_ == nullptr || !inline_->active) {
    return;
  }

  hide_caret();
  const std::int32_t offset = inline_->offset;
  delete_text(offset, offset + inline_->length);
  // the hook may have ended the composition (handle_input_method_changed())
  if (inline_ == nullptr) {
    refresh(sel_end_);
    show_caret();
    return;
  }
  inline_->active = false;
  caret_offset_ = sel_start_ = sel_end_ = offset;
  refresh(caret_offset_);
  show_caret();
}

void TextView::cancel_input_method() {
  if (inline_ == nullptr) {
    return;
  }

  const bool active = inline_->active;
  inline_.reset();

  if (active && window() != nullptr) {
    // the composed text stays; the input method ends (Haiku: sent it
    // B_INPUT_METHOD_STOPPED)
    refresh();
    window()->clear_composition();
  }
}

void TextView::update_text_input_area() {
  // NewGUI: where the platform's input method shows its candidates
  // (Haiku answered B_INPUT_METHOD_LOCATION_REQUEST)
  if (window() == nullptr || !active_) {
    return;
  }

  const std::int32_t offset =
      inline_ != nullptr && inline_->active ? inline_->offset : sel_start_;
  const gfx::Point point = point_at(offset);
  const float height = caret_height(offset);
  const gfx::Point window = convert_to_window(point);
  this->window()->set_text_input_area(
      {window.x, window.y, window.x + 1, window.y + height}, 0);
}

void TextView::hide_caret() {
  if (caret_visible_ && sel_start_ == sel_end_) {
    caret_visible_ = false;
    invalidate_caret();
  }
}

void TextView::invalidate_caret() {
  // NewGUI: views are redrawn whole
  invalidate();
}

void TextView::start_blinking() {
  // NewGUI: the caret changes every 500 ms from now on (Haiku: pulse(),
  // 500 ms after fCaretTime)
  if (window() == nullptr) {
    return;
  }
  caret_runner_ = std::make_unique<MessageRunner>(
      Messenger(this), Message(msg_caret_blink), caret_blink_rate);
}

void TextView::stop_mouse_tracking() { tracking_mouse_.reset(); }

bool TextView::perform_mouse_up(gfx::Point /* where*/) {
  if (!tracking_mouse_.has_value()) {
    return false;
  }

  // pressed in the selection, released without moving: a click
  if (tracking_mouse_->dragging) {
    select(tracking_mouse_->click_offset, tracking_mouse_->click_offset);
  }

  stop_mouse_tracking();
  return true;
}

bool TextView::perform_mouse_moved(gfx::Point where) {
  if (!tracking_mouse_.has_value()) {
    return false;
  }

  const std::int32_t current_offset = offset_at(where);

  TrackState& tracking = *tracking_mouse_;
  tracking.where = convert_to_screen(where);
  if (tracking.dragging) {
    // we are tracking the mouse for drag action, if the mouse has moved
    // to another index or more than three pixels from where it was clicked,
    // we initiate a drag now:
    if (current_offset != tracking.click_offset ||
        std::fabs(tracking.pressed.x - where.x) > 3 ||
        std::fabs(tracking.pressed.y - where.y) > 3) {
      stop_mouse_tracking();
      initiate_drag();
      return true;
    }
    return false;
  }
  switch (click_count_) {
    case 3:
      // triple click, extend selection linewise
      extend_tracking_by_lines(&tracking, current_offset);
      break;

    case 2:
      // double click, extend selection wordwise
      extend_tracking_by_words(&tracking, current_offset);
      break;

    default:
      // new click, extend selection char by char
      if (current_offset <= tracking.anchor) {
        tracking.sel_start = current_offset;
        tracking.sel_end = tracking.shift_down ? sel_end_ : tracking.anchor;
      } else {
        tracking.sel_start = tracking.shift_down ? sel_start_ : tracking.anchor;
        tracking.sel_end = current_offset;
      }
      break;
  }

  // position caret to follow the direction of the selection
  if (tracking.sel_end != sel_end_) {
    caret_offset_ = tracking.sel_end;
  } else if (tracking.sel_start != sel_start_) {
    caret_offset_ = tracking.sel_start;
  }

  select(tracking.sel_start, tracking.sel_end);
  return true;
}

// perform_mouse_moved() after a triple click: the selection of the lines
// from the anchor to \a current_offset.
void TextView::extend_tracking_by_lines(TrackState* tracking,
                                        std::int32_t current_offset) const {
  if (current_offset <= tracking->anchor) {
    tracking->sel_start = offset_at(line_at(current_offset));
    tracking->sel_end = tracking->shift_down
                            ? sel_end_
                            : offset_at(line_at(tracking->anchor) + 1);
  } else {
    tracking->sel_start = tracking->shift_down
                              ? sel_start_
                              : offset_at(line_at(tracking->anchor));
    tracking->sel_end = offset_at(line_at(current_offset) + 1);
  }
}

// perform_mouse_moved() after a double click: the selection of the words
// from the anchor to \a current_offset.
void TextView::extend_tracking_by_words(TrackState* tracking,
                                        std::int32_t current_offset) {
  if (current_offset <= tracking->anchor) {
    tracking->sel_start = previous_word_boundary(current_offset);
    tracking->sel_end =
        tracking->shift_down ? sel_end_ : next_word_boundary(tracking->anchor);
  } else {
    tracking->sel_start = tracking->shift_down
                              ? sel_start_
                              : previous_word_boundary(tracking->anchor);
    tracking->sel_end = next_word_boundary(current_offset);
  }
}

void TextView::track_mouse(gfx::Point where, const Message* message) {
  gfx::Region text_region;
  get_text_region(sel_start_, sel_end_, &text_region);

  if (message != nullptr && accepts_drop(message)) {
    track_drag(where);
  } else if ((selectable_ || editable_) &&
             (tracking_mouse_.has_value() || !text_region.contains(where))) {
    set_view_cursor(Cursor(StandardCursor::i_beam));
  } else {
    set_view_cursor(Cursor(StandardCursor::system_default));
  }
}

void TextView::track_drag(gfx::Point where) {
  if (bounds().contains(where)) {
    drag_caret(offset_at(where));
  }
}

void TextView::drag_caret(std::int32_t offset) {
  // does the caret need to move?
  if (offset == drag_offset_) {
    return;
  }

  // do we have a new location?
  // NewGUI: draw() draws it, so only the offset changes here
  if (offset != -1 && active_) {
    // ignore if offset is within active selection
    if (offset >= sel_start_ && offset <= sel_end_) {
      offset = -1;
    }
  }

  if (offset != drag_offset_) {
    drag_offset_ = offset;
    invalidate_caret();
  }
}

void TextView::initiate_drag() {
  // NewGUI: hidden text does not leave the view by a drag either
  // (ADR-067); mouse_down() begins none, this holds for any other caller
  if (hide_typing_) {
    return;
  }

  Message drag_message(msg_mime_data);
  std::unique_ptr<gfx::Bitmap> drag_bitmap;
  gfx::Point bitmap_point{0, 0};
  Handler* drag_handler = nullptr;

  get_drag_parameters(&drag_message, &drag_bitmap, &bitmap_point,
                      &drag_handler);
  set_view_cursor(Cursor(StandardCursor::system_default));

  if (drag_bitmap != nullptr) {
    this->drag_message(drag_message, std::move(drag_bitmap), bitmap_point,
                       drag_handler);
  } else {
    gfx::Region region;
    get_text_region(sel_start_, sel_end_, &region);
    const gfx::Rect bounds = this->bounds();
    gfx::Rect drag_rect = region.bounds().to_rect();
    drag_rect = bounds & drag_rect;

    this->drag_message(drag_message, drag_rect, drag_handler);
  }
  // NewGUI: no _DISPOSE_DRAG_ runner; the drag reaches this view through
  // mouse_moved() as any other
}

void TextView::auto_resize(bool redraw) {
  if (!resizable_ || container_view_ == nullptr) {
    return;
  }

  // move container view if not left aligned
  const float old_width = bounds().width();
  const float new_width = text_width();
  float grow = new_width - old_width;

  if (alignment_ == layout::HorizontalAlignment::center) {
    // NOLINTNEXTLINE(bugprone-integer-division): whole pixels, as in Haiku
    grow = static_cast<float>(static_cast<int>(grow) / 2);
    container_view_->move_by(-grow, 0);
    grow *= 2;
  } else if (alignment_ == layout::HorizontalAlignment::right) {
    container_view_->move_by(-grow, 0);
  }

  // resize container view
  container_view_->resize_by(grow, 0);

  // reposition text view
  text_rect_.offset_to({layout_data_.left_inset, layout_data_.top_inset});

  // scroll rect to start, there is room for full text
  scroll_to_offset(0);

  // NewGUI: views are redrawn whole
  if (redraw) {
    invalidate();
  }
}

void TextView::perform_auto_scrolling() {
  // Scroll the view a bit if mouse is outside the view bounds
  const gfx::Rect bounds = this->bounds();
  // Called only while tracking.
  // NOLINTNEXTLINE(bugprone-unchecked-optional-access)
  const gfx::Point where = convert_from_screen(tracking_mouse_->where);
  gfx::Point scroll_by{0, 0};

  // R5 does a pretty soft auto-scroll, we try to do the same by
  // simply scrolling the distance between cursor and border
  // NewGUI: half-open bounds, so the last pixel inside is x1 - 1
  if (where.x >= bounds.x1) {
    scroll_by.x = where.x - (bounds.x1 - 1);
  } else if (where.x < bounds.x0) {
    scroll_by.x = where.x - bounds.x0;  // negative value
  }

  // prevent horizontal scrolling if text rect is inside view rect
  if (text_rect_.x0 > bounds.x0 && text_rect_.x1 < bounds.x1) {
    scroll_by.x = 0;
  }

  if (count_lines() > 1) {
    // scroll in Y only if multiple lines!
    if (where.y >= bounds.y1) {
      scroll_by.y = where.y - (bounds.y1 - 1);
    } else if (where.y < bounds.y0) {
      scroll_by.y = where.y - bounds.y0;  // negative value
    }
  }

  // prevent vertical scrolling if text rect is inside view rect
  if (text_rect_.y0 > bounds.y0 && text_rect_.y1 < bounds.y1) {
    scroll_by.y = 0;
  }

  if (scroll_by.x != 0 || scroll_by.y != 0) {
    scroll_text_by(scroll_by.x, scroll_by.y);
  }
}

bool TextView::context_menu_requested(gfx::Point where) {
  // below the caret, the selection's end, while it is in sight
  std::int32_t start = 0;
  std::int32_t finish = 0;
  get_selection(&start, &finish);
  const gfx::Point caret = point_at(finish);
  const float height = caret_height(finish);
  const gfx::Point below = {caret.x, caret.y + height};
  show_context_menu(bounds().contains(below) ? below : where);
  return true;
}

void TextView::show_context_menu(gfx::Point where) {
  bool is_redo = false;
  const UndoState state = undo_state(&is_redo);
  const bool is_undo = state != UndoState::unavailable && !is_redo;

  std::int32_t start = 0;
  std::int32_t finish = 0;
  get_selection(&start, &finish);

  const bool can_edit = is_editable();
  const std::int32_t length = text_length();

  // NewGUI: the labels in English (the kit has no catalog of its own)
  auto menu = std::make_unique<PopUpMenu>("", false, false);

  const auto add_item = [&menu](std::string_view label, std::uint32_t what,
                                char shortcut, bool enabled) {
    auto item = std::make_unique<MenuItem>(
        label, std::make_unique<Message>(what),
        static_cast<std::uint32_t>(static_cast<unsigned char>(shortcut)));
    item->set_enabled(enabled);
    (void)menu->add_item(std::move(item));
  };
  // Undo and Redo show no shortcut, as in Haiku's menu
  add_item("Undo", msg_undo, 0, can_edit && is_undo);
  add_item("Redo", msg_undo, 0, can_edit && is_redo);
  (void)menu->add_separator_item();
  add_item("Cut", msg_cut, 'X', can_edit && start != finish);
  add_item("Copy", msg_copy, 'C', start != finish);
  add_item("Paste", msg_paste, 'V',
           can_edit && Clipboard::system().system_count() > 0);
  (void)menu->add_separator_item();
  add_item("Select all", msg_select_all, 'A',
           !(start == 0 && finish == length));

  (void)menu->set_target_for_items(this);  // shown: in a window
  // NewGUI: go() returns at once; the chosen item sends its message
  (void)PopUpMenu::go(std::move(menu), convert_to_screen(where),
                      {.auto_invoke = true});
}

void TextView::update_scrollbars() {
  const gfx::Rect bounds = this->bounds();
  widgets::ScrollBar* horizontal_scroll_bar =
      scroll_bar(layout::Orientation::horizontal);
  widgets::ScrollBar* vertical_scroll_bar =
      scroll_bar(layout::Orientation::vertical);

  // do we have a horizontal scroll bar?
  if (horizontal_scroll_bar != nullptr) {
    const float view_width = bounds.width();
    const float data_width = std::ceil(text_width());

    const float max_range = std::max(data_width - view_width, 0.0F);

    horizontal_scroll_bar->set_range(0, max_range);
    horizontal_scroll_bar->set_proportion(view_width / data_width);
    horizontal_scroll_bar->set_steps(horizontal_scroll_bar_step,
                                     data_width / 10);
  }

  // how about a vertical scroll bar?
  if (vertical_scroll_bar != nullptr) {
    const float view_height = bounds.height();
    const float data_height = std::ceil(full_text_height());

    const float max_range = std::max(data_height - view_height, 0.0F);

    vertical_scroll_bar->set_range(0, max_range);
    vertical_scroll_bar->set_proportion(view_height / data_height);
    vertical_scroll_bar->set_steps(vertical_scroll_bar_step, view_height);
  }
}

void TextView::scroll_text_by(float horizontal, float vertical) {
  const gfx::Rect bounds = this->bounds();
  scroll_text_to(bounds.x0 + horizontal, bounds.y0 + vertical);
}

void TextView::scroll_text_to(float x, float y) {
  const gfx::Rect bounds = this->bounds();
  const float view_width = bounds.width();
  const float view_height = bounds.height();

  const float min_width = text_rect_.x0 - layout_data_.left_inset;
  const float max_width = text_rect_.x1 + layout_data_.right_inset - view_width;
  const float min_height = text_rect_.y0 - layout_data_.top_inset;
  const float max_height =
      text_rect_.y1 + layout_data_.bottom_inset - view_height;

  x = std::min(x, max_width);
  x = std::max(x, min_width);
  y = std::min(y, max_height);
  y = std::max(y, min_height);

  scroll_to({x, y});
}

void TextView::activate() {
  active_ = true;

  if (sel_start_ != sel_end_) {
    if (selectable_) {
      highlight(sel_start_, sel_end_);
    }
  } else {
    show_caret();
  }

  Window* window = this->window();
  if (window == nullptr) {
    return;
  }

  // The window keeps Command keys for its shortcuts: those the text view
  // handles come to it as shortcuts, if the window has none of its own.
  for (const auto& pair : navigation_shortcuts) {
    if (window->has_shortcut(pair[0].key, pair[0].modifiers) ||
        window->has_shortcut(pair[1].key, pair[1].modifiers)) {
      continue;
    }
    for (const NavigationShortcut& shortcut : pair) {
      auto message = std::make_unique<Message>(shortcut.what);
      (void)message->add_int32("key", shortcut.key);
      (void)message->add_int32(
          "modifiers", static_cast<std::int32_t>(shortcut.modifiers.raw()));
      window->add_shortcut(shortcut.key, shortcut.modifiers, std::move(message),
                           this);
      installed_shortcuts_.emplace_back(shortcut.key, shortcut.modifiers);
    }
  }
}

void TextView::deactivate() {
  active_ = false;
  cancel_input_method();
  caret_runner_.reset();

  if (sel_start_ != sel_end_) {
    if (selectable_) {
      highlight(sel_start_, sel_end_);
    }
  } else {
    hide_caret();
  }

  if (Window* window = this->window()) {
    // Only those still the view's: the application may have replaced one.
    for (const auto& [key, modifiers] : installed_shortcuts_) {
      window->remove_shortcut_to(key, modifiers, this);
    }
  }
  installed_shortcuts_.clear();
}

TextView::CharClass TextView::char_classification(std::int32_t offset) const {
  // NewGUI: hidden text is one word, without white space or line breaks
  // (as its TextLayout)
  if (hide_typing_ && byte_at(offset) != '\0') {
    return CharClass::plain;
  }

  switch (byte_at(offset)) {
    case '\0':
      return CharClass::end_of_text;

    case keys::space:
    case keys::tab:
    case keys::enter:
      return CharClass::whitespace;

    case '=':
    case '+':
    case '@':
    case '#':
    case '$':
    case '%':
    case '^':
    case '&':
    case '*':
    case '\\':
    case '|':
    case '<':
    case '>':
    case '/':
    case '~':
      return CharClass::graphical;

    case '\'':
    case '"':
      return CharClass::quote;

    case ',':
    case '.':
    case '?':
    case '!':
    case ';':
    case ':':
    case '-':
      return CharClass::punctuation;

    case '(':
    case '[':
    case '{':
      return CharClass::parens_open;

    case ')':
    case ']':
    case '}':
      return CharClass::parens_close;

    default:
      return CharClass::plain;
  }
}

std::int32_t TextView::next_grapheme_start(std::int32_t offset) const {
  // In the text's order (not on the screen: only the arrow keys move
  // visually). Always ahead, so that the loops stepping over the text end.
  if (offset >= text_length()) {
    return offset;
  }
  offset = std::max(offset, 0);
  const auto next = static_cast<std::int32_t>(layout_.next_boundary(
      static_cast<std::size_t>(offset), text::TextBoundary::grapheme));
  return std::clamp(next, offset + 1, text_length());
}

std::int32_t TextView::previous_grapheme_start(std::int32_t offset) const {
  // In the text's order; always back, so that the loops end.
  offset = std::min(offset, text_length());
  if (offset <= 0) {
    return 0;
  }
  const auto previous = static_cast<std::int32_t>(layout_.previous_boundary(
      static_cast<std::size_t>(offset), text::TextBoundary::grapheme));
  return std::clamp(previous, 0, offset - 1);
}

std::int32_t TextView::previous_line_start(std::int32_t offset) {
  if (offset <= 0) {
    return 0;
  }

  while (offset > 0) {
    offset = previous_grapheme_start(offset);
    if (char_classification(offset) == CharClass::whitespace &&
        byte_at(offset) == '\n') {
      return offset + 1;
    }
  }

  return offset;
}

std::int32_t TextView::next_line_end(std::int32_t offset) {
  const std::int32_t text_len = text_length();
  if (offset >= text_len) {
    return text_len;
  }

  while (offset < text_len) {
    if (char_classification(offset) == CharClass::whitespace &&
        byte_at(offset) == '\n') {
      break;
    }
    offset = next_grapheme_start(offset);
  }

  return offset;
}

std::int32_t TextView::previous_word_boundary(std::int32_t offset) {
  const CharClass char_type = char_classification(offset);
  std::int32_t previous = 0;
  while (offset > 0) {
    previous = previous_grapheme_start(offset);
    if (char_classification(previous) != char_type) {
      break;
    }
    offset = previous;
  }

  return offset;
}

std::int32_t TextView::next_word_boundary(std::int32_t offset) {
  const std::int32_t text_len = text_length();
  const CharClass char_type = char_classification(offset);
  while (offset < text_len) {
    offset = next_grapheme_start(offset);
    if (char_classification(offset) != char_type) {
      break;
    }
  }

  return offset;
}

std::int32_t TextView::previous_word_start(std::int32_t offset) {
  if (offset <= 1) {
    return 0;
  }

  --offset;
  // need to look at previous char
  if (char_classification(offset) != CharClass::plain) {
    // skip non-word characters
    while (offset > 0) {
      offset = previous_grapheme_start(offset);
      if (char_classification(offset) == CharClass::plain) {
        break;
      }
    }
  }
  while (offset > 0) {
    // skip to start of word
    const std::int32_t previous = previous_grapheme_start(offset);
    if (char_classification(previous) != CharClass::plain) {
      break;
    }
    offset = previous;
  }

  return offset;
}

std::int32_t TextView::next_word_end(std::int32_t offset) {
  const std::int32_t text_len = text_length();
  if (char_classification(offset) != CharClass::plain) {
    // skip non-word characters
    while (offset < text_len) {
      offset = next_grapheme_start(offset);
      if (char_classification(offset) == CharClass::plain) {
        break;
      }
    }
  }
  while (offset < text_len) {
    // skip to end of word
    offset = next_grapheme_start(offset);
    if (char_classification(offset) != CharClass::plain) {
      break;
    }
  }

  return offset;
}

bool TextView::is_on_empty_last_line(std::int32_t offset) const {
  return !hide_typing_ && offset == text_length() && offset > 0 &&
         byte_at(offset - 1) == '\n';
}

void TextView::update_insets(const gfx::Rect& rect) {
  // do not update insets if set_insets() was called
  if (layout_data_.overridden) {
    return;
  }

  const gfx::Rect bounds = this->bounds();

  // we disallow negative insets, as they would cause parts of the
  // text to be hidden
  layout_data_.left_inset = rect.x0 >= bounds.x0 ? rect.x0 - bounds.x0 : 0;
  layout_data_.top_inset = rect.y0 >= bounds.y0 ? rect.y0 - bounds.y0 : 0;
  layout_data_.right_inset = bounds.x1 >= rect.x1 ? bounds.x1 - rect.x1 : 0;
  layout_data_.bottom_inset = bounds.y1 >= rect.y1 ? bounds.y1 - rect.y1 : 0;

  // only add default insets if text rect is set to bounds
  if (rect == bounds && (editable_ || selectable_)) {
    const float h_padding =
        look().default_label_spacing(text::TextSystem::get_default());
    const float h_inset = std::floor(h_padding / 2.0F);
    const float v_inset = 1;
    layout_data_.left_inset += h_inset;
    layout_data_.top_inset += v_inset;
    layout_data_.right_inset += h_inset;
    layout_data_.bottom_inset += v_inset;
  }
}

float TextView::text_width() const {
  return text_rect_.width() + layout_data_.left_inset +
         layout_data_.right_inset;
}

float TextView::full_text_height() const {
  return text_rect_.height() + layout_data_.top_inset +
         layout_data_.bottom_inset;
}

float TextView::uneditable_tint() {
  // Haiku's rgb_color::IsLight(): brightness above 127
  const gfx::Color background =
      look::Palette::current().get(look::ColorRole::document_background);
  const float brightness =
      (background.r * 299 + background.g * 587 + background.b * 114) * 255 /
      1000;
  return brightness > 127 ? look::darken1_tint : 0.853F;
}

namespace {

// A text run of a text view: its bytes and where each character begins.
struct TextRunPiece {
  std::size_t start = 0;
  std::size_t end = 0;
  std::vector<std::size_t> characters;
};

// AccessKit's limit: indices of characters in a run are bytes.
constexpr std::size_t run_characters = 255;
// And so is a character's length in bytes.
constexpr std::size_t character_bytes = 255;

bool is_space(char c) { return c == ' ' || c == '\t' || c == '\n'; }

// Where the character of a text run that begins at \a offset of \a text ends:
// at the end of its grapheme, \a next. A grapheme of more bytes than a length
// can say (a letter with a hundred combining marks) is given in pieces of as
// many whole code points as fit, so that the lengths of a run add up to the
// bytes of its value.
std::size_t character_end(std::string_view text, std::size_t offset,
                          std::size_t next) {
  if (next - offset <= character_bytes) {
    return next;
  }
  std::size_t end = offset + character_bytes;
  while (end > offset && end < text.size() &&
         (static_cast<unsigned char>(text[end]) & 0xC0) == 0x80) {
    end--;
  }
  // bytes that are no UTF-8 are cut where the length ends
  return end > offset ? end : offset + character_bytes;
}

// The runs of \a text: a piece per line, or per 255 characters of one; an
// empty piece for an empty text or an empty last line.
std::vector<TextRunPiece> run_pieces(const text::TextLayout& layout,
                                     std::string_view text) {
  std::vector<TextRunPiece> pieces;
  for (std::int32_t i = 0; i < layout.count_lines(); i++) {
    const text::TextLayout::Line& line = layout.line_at(i);
    TextRunPiece piece;
    piece.start = line.start;
    for (std::size_t offset = line.start; offset < line.end;) {
      if (piece.characters.size() == run_characters) {
        piece.end = offset;
        pieces.push_back(std::move(piece));
        piece = TextRunPiece{};
        piece.start = offset;
      }
      piece.characters.push_back(offset);
      const std::size_t next = std::min(
          layout.next_boundary(offset, text::TextBoundary::grapheme), line.end);
      offset = character_end(text, offset, next);
    }
    piece.end = line.end;
    if (!piece.characters.empty() || pieces.empty() ||
        line.start == text.size()) {
      pieces.push_back(std::move(piece));
    }
  }
  if (pieces.empty()) {
    pieces.push_back(TextRunPiece{.start = 0, .end = 0, .characters = {}});
  }
  return pieces;
}

// The text run of \a piece for get_accessible_text(): its characters (as
// bullets if \a hidden), where the words begin, and where the characters
// are in \a view.
accessibility::AccessibleItem accessible_run(const TextView& view,
                                             const std::string& text,
                                             const text::TextLayout& layout,
                                             const TextRunPiece& piece,
                                             bool hidden) {
  accessibility::AccessibleItem run;
  run.info.role = accessibility::AccessibleRole::text_run;
  const gfx::Point start =
      view.point_at(static_cast<std::int32_t>(piece.start));
  const float height =
      view.caret_height(static_cast<std::int32_t>(piece.start));
  for (std::size_t k = 0; k < piece.characters.size(); k++) {
    const std::size_t offset = piece.characters[k];
    // the layout describes the text; should it not, no character
    // beyond it
    if (offset >= text.size()) {
      break;
    }
    const std::size_t next = std::min(
        k + 1 < piece.characters.size() ? piece.characters[k + 1] : piece.end,
        text.size());
    if (hidden) {
      run.info.value += "\u2022";
      run.info.character_lengths.push_back(3);
    } else {
      // at most character_bytes long (run_pieces()), so the lengths
      // describe all of the value
      run.info.value.append(text, offset, next - offset);
      run.info.character_lengths.push_back(
          static_cast<std::uint8_t>(next - offset));
      // a word begins after white space, and where the layout
      // sees one begin that is no white space
      if (!is_space(text[offset]) &&
          layout.is_boundary(offset, text::TextBoundary::word)) {
        run.info.word_starts.push_back(static_cast<std::uint8_t>(k));
      }
    }
    const float x = view.point_at(static_cast<std::int32_t>(offset)).x;
    const float after = text[offset] == '\n'
                            ? x
                            : view.point_at(static_cast<std::int32_t>(next)).x;
    run.info.character_positions.push_back(x - start.x);
    run.info.character_widths.push_back(std::max(after - x, 0.0F));
  }
  float right = start.x;
  if (!run.info.character_positions.empty()) {
    right = start.x + run.info.character_positions.back() +
            run.info.character_widths.back();
  }
  run.frame = {start.x, start.y, std::max(right, start.x + 1),
               start.y + height};
  return run;
}

// Where byte offset \a at is in the runs \a pieces.
accessibility::AccessibleTextPosition text_position(
    const std::vector<TextRunPiece>& pieces, std::size_t at) {
  for (std::size_t i = 0; i < pieces.size(); i++) {
    const TextRunPiece& piece = pieces[i];
    const bool last = i + 1 == pieces.size();
    if (at < piece.start || (at >= piece.end && !(last && at == piece.end))) {
      continue;
    }
    const auto before = std::ranges::count_if(
        piece.characters,
        [&](std::size_t character) { return character < at; });
    return accessibility::AccessibleTextPosition{
        .item = static_cast<std::int32_t>(i),
        .character = static_cast<std::int32_t>(before)};
  }
  return accessibility::AccessibleTextPosition{
      .item = static_cast<std::int32_t>(pieces.size() - 1), .character = 0};
}

}  // namespace

void TextView::get_accessible_info(accessibility::AccessibleInfo* info) const {
  View::get_accessible_info(info);
  if (info == nullptr) {
    return;
  }
  if (is_typing_hidden()) {
    info->role = accessibility::AccessibleRole::password_input;
  } else if (!editable_ && !selectable_) {
    info->role = accessibility::AccessibleRole::label;
  } else {
    info->role = accessibility::AccessibleRole::multiline_text_input;
  }
  if (info->role == accessibility::AccessibleRole::label) {
    if (info->name.empty()) {
      info->name = text();
    }
    return;
  }
  if (!is_typing_hidden()) {
    info->value = text();
  }
  get_accessible_text(nullptr, &info->text_selection);
  if (selectable_) {
    info->actions |= accessibility::AccessibleAction::set_text_selection;
  }
  if (!editable_) {
    info->states |= accessibility::AccessibleState::read_only;
  } else {
    info->actions |= accessibility::AccessibleAction::set_value |
                     accessibility::AccessibleAction::replace_selected_text;
  }
}

void TextView::get_accessible_items(
    std::vector<accessibility::AccessibleItem>* items) const {
  if (items == nullptr || (!editable_ && !selectable_ && !is_typing_hidden())) {
    return;
  }
  get_accessible_text(items, nullptr);
}

void TextView::get_accessible_text(
    std::vector<accessibility::AccessibleItem>* runs,
    std::optional<accessibility::AccessibleTextSelection>* selection) const {
  const std::vector<TextRunPiece> pieces = run_pieces(layout_, text_);
  const bool hidden = is_typing_hidden();
  if (runs != nullptr) {
    for (const TextRunPiece& piece : pieces) {
      runs->push_back(accessible_run(*this, text_, layout_, piece, hidden));
    }
  }
  if (selection != nullptr) {
    // where a byte offset is in the runs
    const auto position = [&](std::int32_t offset) {
      return text_position(pieces, static_cast<std::size_t>(
                                       std::clamp(offset, 0, text_length())));
    };
    const bool caret_at_start =
        caret_offset_ == sel_start_ && sel_start_ != sel_end_;
    *selection = accessibility::AccessibleTextSelection{
        .anchor = position(caret_at_start ? sel_end_ : sel_start_),
        .focus = position(caret_at_start ? sel_start_ : sel_end_)};
  }
}

std::int32_t TextView::accessible_text_offset(
    accessibility::AccessibleTextPosition position) const {
  const std::vector<TextRunPiece> pieces = run_pieces(layout_, text_);
  if (position.item < 0 ||
      static_cast<std::size_t>(position.item) >= pieces.size() ||
      position.character < 0) {
    return -1;
  }
  const TextRunPiece& piece = pieces[static_cast<std::size_t>(position.item)];
  const auto character = static_cast<std::size_t>(position.character);
  if (character > piece.characters.size()) {
    return -1;
  }
  return static_cast<std::int32_t>(character < piece.characters.size()
                                       ? piece.characters[character]
                                       : piece.end);
}

std::expected<void, Error> TextView::perform_accessible_action(
    accessibility::AccessibleAction action, const Message& data) {
  switch (action) {
    case accessibility::AccessibleAction::set_value:
    case accessibility::AccessibleAction::replace_selected_text:
      return replace_accessible_text(action, data);
    case accessibility::AccessibleAction::set_text_selection:
      return select_accessible_text(data);
    default:
      return View::perform_accessible_action(action, data);
  }
}

// perform_accessible_action() for set_value and replace_selected_text.
std::expected<void, Error> TextView::replace_accessible_text(
    accessibility::AccessibleAction action, const Message& data) {
  const auto value = data.find_string("value");
  if (!value.has_value()) {
    return failure(ErrorCode::invalid_argument, "the action needs a \"value\"");
  }
  if (!editable_) {
    return failure(ErrorCode::not_supported, "the text cannot be edited");
  }
  // NewGUI: assistive technology types the text (ADR-006): the code
  // points disallow_char() names are dropped, as from a paste, and what
  // does not fit into max_bytes() is cut at the start of a code point.
  // set_value replaces the whole text, replace_selected_text the
  // selection; the caret is after the new text.
  const bool whole = action == accessibility::AccessibleAction::set_value;
  const std::int32_t from = whole ? 0 : sel_start_;
  const std::int32_t to = whole ? text_length() : sel_end_;
  const std::string text =
      fitting_max_bytes(filter_disallowed_chars(*value), to - from);
  if (from == to && text.empty()) {
    return {};
  }

  // the range as the selection, which the undo records and erase()
  // removes (select() does nothing in a view that cannot select,
  // where the members are the caret)
  if (selectable_) {
    select(from, to);
  } else {
    sel_start_ = from;
    sel_end_ = caret_offset_ = to;
  }
  if (TypingUndoBuffer* undo_buffer = typing_undo()) {
    undo_buffer->input_character(static_cast<std::int32_t>(text.size()));
  }
  erase();
  insert(from, text);
  const std::int32_t after = from + static_cast<std::int32_t>(text.size());
  select(after, after);
  scroll_to_offset(after);
  return {};
}

// perform_accessible_action() for set_text_selection.
std::expected<void, Error> TextView::select_accessible_text(
    const Message& data) {
  if (!selectable_) {
    return failure(ErrorCode::not_supported, "the text cannot be selected");
  }
  const std::int32_t anchor = accessible_text_offset(
      {.item = data.get_int32("anchorItem", -1),
       .character = data.get_int32("anchorCharacter", -1)});
  const std::int32_t focus = accessible_text_offset(
      {.item = data.get_int32("focusItem", -1),
       .character = data.get_int32("focusCharacter", -1)});
  if (anchor < 0 || focus < 0) {
    return failure(ErrorCode::invalid_argument, "no such place in the text");
  }
  select(std::min(anchor, focus), std::max(anchor, focus));
  return {};
}
}  // namespace ngui::widgets
