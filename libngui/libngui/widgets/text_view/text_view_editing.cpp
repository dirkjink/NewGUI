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

// Ported from Haiku: src/kits/interface/TextView.cpp (commit b1d497bb69), the
// part of TextView that handles editing: the input method, the clipboard, drops
// and the drag parameters, max_bytes() while typing, styles and runs, the
// disallowed characters, the undo helpers and the caret.
//
// The rest of the class is in text_view.cpp, whose header lists the changes to
// the original; each is marked with "NewGUI:" in the code.
//
// Hiroshi Lockheimer: BTextView is based on his STEngine.

#include <libngui/app_defs.hpp>
#include <libngui/clipboard.hpp>
#include <libngui/clock.hpp>
#include <libngui/cursor.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/message_runner.hpp>
#include <libngui/messenger.hpp>
#include <libngui/private/foundation/byte_view.hpp>
#include <libngui/private/foundation/utf8_text.hpp>
#include <libngui/private/view_private.hpp>
#include <libngui/private/widget_window_access.hpp>
#include <libngui/sound/private/user_input.hpp>
#include <libngui/sound/sound.hpp>
#include <libngui/text/font.hpp>
#include <libngui/text/text_layout.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/private/text_selection.hpp>
#include <libngui/widgets/private/text_style_buffer.hpp>
#include <libngui/widgets/private/text_undo_buffer.hpp>
#include <libngui/widgets/private/text_view_internal.hpp>
#include <libngui/widgets/text_view.hpp>
#include <libngui/window.hpp>

#include <algorithm>
#include <cassert>
#include <chrono>  // IWYU pragma: keep, the time literals
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ngui::widgets {

using namespace std::chrono_literals;

namespace {

constexpr Clock::Time caret_blink_rate = 500ms;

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
  const ngui::details::Utf8Character character =
      ngui::details::utf8_character_at(text, at);
  if (character.length == 0) {
    return {};
  }
  return {.code_point = character.code_point, .length = character.length};
}

}  // namespace

// message_received() for msg_input_method_event.
void TextView::on_input_method_event(Message* message) {
  // NewGUI: Haiku's B_INPUT_METHOD_EVENT without an input method messenger:
  // the platform composes, and no location request is answered
  // (update_text_input_area() tells the platform window instead)
  if (!editable_) {
    return;
  }
  switch (message->get_int32("be:opcode", -1)) {
    case input_method_started:
      if (composition_ == nullptr) {
        composition_ = std::make_unique<details::TextComposition>();
      }
      break;

    case input_method_stopped: {
      // NewGUI: the composition's text goes, its final text
      // comes as key events. Laying out may destroy the view (refresh()).
      const ngui::details::ViewWatch watch(this);
      remove_inline_input();
      if (!watch.destroyed()) {
        composition_.reset();
      }
      break;
    }

    case input_method_changed:
      if (composition_ == nullptr) {
        composition_ = std::make_unique<details::TextComposition>();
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

void TextView::cut(Clipboard* clipboard) {
  assert(clipboard != nullptr && "TextView::cut(nullptr)");
  if (clipboard == nullptr) {
    return;
  }

  // NewGUI: nothing to cut changes nothing (Haiku emptied the clipboard and
  // replaced the step undo() would take back)
  if (!editable_ || selection_->is_empty()) {
    sound::details::answer_user(sound::Cue::limit);
    return;
  }

  // NewGUI: the selection goes only once the clipboard has it (Haiku erased
  // it whatever became of the copy: the text was neither here nor there).
  // copy() is a hook; TextView's tells in copy_failed_ whether the clipboard
  // took the text.
  copy_failed_ = false;
  copy(clipboard);
  if (copy_failed_) {
    sound::details::answer_user(sound::Cue::limit);
    return;
  }

  // composed text that stays is a step of its own, before this one
  cancel_input_method();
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
  if (selection_->is_empty()) {
    return;
  }

  const std::string text = get_text(selection_->start(), selection_->length());
  const TextRunArray runs =
      stylable_ ? run_array(selection_->start(), selection_->end())
                : TextRunArray{};
  copy_failed_ =
      !details::put_on_clipboard(clipboard, text, stylable_ ? &runs : nullptr);
}

bool TextView::accepts_drop(const Message* message) const {
  return editable_ && message != nullptr &&
         message->has_data("text/plain", TypeCode::mime);
}

// The styles that came with a dropped text; none if the text here has one.
std::optional<TextRunArray> TextView::dropped_runs(
    const Message& message) const {
  if (!stylable_) {
    return std::nullopt;
  }
  const auto runs =
      message.find_data(details::text_run_array_type, TypeCode::mime);
  if (!runs.has_value()) {
    return std::nullopt;
  }
  auto unflattened = unflatten_run_array(*runs);
  if (!unflattened) {
    return std::nullopt;
  }
  return std::move(*unflattened);
}

bool TextView::message_dropped(Message* message, gfx::Point where) {
  const bool internal_drop =
      message->get_pointer("be:originator", nullptr) == this &&
      !selection_->is_empty();

  drag_caret(-1);

  track_mouse(where, nullptr);

  // are we sure we like this message?
  if (!accepts_drop(message)) {
    return false;
  }

  std::int32_t drop_offset = offset_at(where);
  drop_offset = std::min(drop_offset, text_length());

  // if this view initiated the drag, move instead of copy
  if (internal_drop && drop_offset >= selection_->start() &&
      drop_offset <= selection_->end()) {
    // dropping onto itself
    return true;
  }

  const auto data = message->find_data("text/plain", TypeCode::mime);
  if (!data.has_value()) {
    return true;
  }
  const std::string_view dropped(
      ngui::details::byte_pointer<char>(data->data()), data->size());
  // the runs move with the text the filter leaves, as for a paste
  // (paste_text())
  std::optional<TextRunArray> run_array = dropped_runs(*message);
  const std::string text = filter_disallowed_chars(
      dropped, run_array.has_value() ? &*run_array : nullptr);
  // NewGUI: no beep() for nothing left, nor for a text that does not fit
  // (Haiku recorded the drop for undo, then insert() refused it)
  if (text.empty() ||
      exceeds_max_bytes(internal_drop ? selection_->length() : 0,
                        text.size())) {
    return true;
  }

  const ngui::details::ViewWatch watch(this);
  cancel_input_method();
  if (undo_) {
    undo_ = std::make_shared<DropUndoBuffer>(this, text, run_array, drop_offset,
                                             internal_drop);
  }

  if (internal_drop) {
    // NewGUI: by what erase() removes, the selection (Haiku: by the
    // text dropped, shorter if characters were filtered out)
    if (drop_offset > selection_->end()) {
      drop_offset -= selection_->length();
    }
    erase();
    if (watch.destroyed()) {
      return true;
    }
  }

  // NewGUI: by what insert_text() put in, which may be another text
  const std::shared_ptr<UndoBuffer> step = undo_;
  drop_offset = std::min(drop_offset, text_length());
  const std::int32_t before = text_length();
  insert(drop_offset, text, run_array.has_value() ? &*run_array : nullptr);
  if (watch.destroyed()) {
    return true;
  }
  const std::int32_t inserted = std::max(text_length() - before, 0);
  if (step != nullptr && undo_ == step) {
    step->text_inserted(static_cast<std::int32_t>(text.size()), inserted);
  }
  if (is_focus()) {
    select(drop_offset, drop_offset + inserted);
  }
  return true;
}

void TextView::get_drag_parameters(Message* drag,
                                   std::unique_ptr<gfx::Bitmap>* bitmap,
                                   gfx::Point* /* point*/, Handler** handler) {
  if (drag == nullptr) {
    return;
  }

  // the originator; NewGUI: no "be_actions" (B_TRASH_TARGET is Tracker's)
  (void)drag->add_pointer("be:originator", this);

  // add the text
  const std::string text = get_text(selection_->start(), selection_->length());
  (void)drag->add_data("text/plain", TypeCode::mime, details::bytes(text));

  // add the corresponding styles
  // NewGUI: flattened, as on the clipboard
  (void)drag->add_data(
      details::text_run_array_type, TypeCode::mime,
      flatten_run_array(run_array(selection_->start(), selection_->end())));

  if (bitmap != nullptr) {
    bitmap->reset();
  }

  if (handler != nullptr) {
    *handler = nullptr;
  }
}

void TextView::paste(Clipboard* clipboard) {
  assert(clipboard != nullptr && "TextView::paste(nullptr)");
  if (clipboard == nullptr) {
    return;
  }
  if (!editable_) {
    sound::details::answer_user(sound::Cue::limit);
    return;
  }
  const std::scoped_lock guard(*clipboard);
  if (const Message* clip = clipboard->data()) {
    if (auto data = clip->find_data("text/plain", TypeCode::mime)) {
      paste_text(*clip, std::string_view(
                            ngui::details::byte_pointer<char>(data->data()),
                            data->size()));
      return;
    }
  }
  sound::details::answer_user(sound::Cue::limit);
}

// paste() of the text \a pasted from \a clip, with the styles there.
void TextView::paste_text(const Message& clip, std::string_view pasted) {
  std::optional<TextRunArray> run_array;
  if (stylable_) {
    if (auto runs =
            clip.find_data(details::text_run_array_type, TypeCode::mime)) {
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
  if (text.empty() || exceeds_max_bytes(selection_->length(), text.size())) {
    sound::details::answer_user(sound::Cue::limit);
    return;
  }

  cancel_input_method();
  if (undo_) {
    undo_ = std::make_shared<PasteUndoBuffer>(this, text, run_array);
  }

  // NewGUI: the selection is replaced in one step, laid out once (Haiku
  // erased it, then inserted)
  replace_range(selection_->start(), selection_->end(), text,
                run_array.has_value() ? &*run_array : nullptr,
                CaretAfterEdit::behind_text, true);
}

void TextView::clear() {
  // NewGUI: nothing to delete is no step to undo either (Haiku replaced the
  // recorded one)
  if (selection_->is_empty()) {
    return;
  }

  cancel_input_method();
  if (undo_) {
    undo_ = std::make_shared<ClearUndoBuffer>(this);
  }

  erase();
}

bool TextView::accepts_paste(Clipboard* clipboard) {
  if (!editable_ || clipboard == nullptr) {
    return false;
  }
  const std::scoped_lock guard(*clipboard);
  const Message* data = clipboard->data();
  return data != nullptr && data->has_data("text/plain", TypeCode::mime);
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
    while (length > 0 && ngui::details::is_utf8_continuation(text[length])) {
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
  // insert_text() is a hook: after an override that put in another text the
  // runs would style the wrong bytes (do_insert_text() itself takes all of
  // the text, max_bytes() does not limit it).
  if (text_length() - before == length && stylable_ && !runs.empty()) {
    set_style_runs(at, at + length, runs);
  }
  refresh();
}

std::vector<text::TextStyleRun> TextView::layout_runs() const {
  std::vector<text::TextStyleRun> runs;
  if (styles_->num_runs() == 0) {
    const details::TextStyle& style = styles_->null_style();
    runs.push_back(
        {.start = 0, .font = style.font.spec(), .color = style.color});
    return runs;
  }

  for (std::int32_t i = 0; i < styles_->num_runs(); i++) {
    const details::TextStyleRunEntry& run = styles_->run_at(i);
    // the first run from the start
    const std::int32_t start = i == 0 ? 0 : std::max(run.offset, 0);
    runs.push_back({.start = static_cast<std::size_t>(start),
                    .font = run.style.font.spec(),
                    .color = run.style.color});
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
    run_array.push_back({.offset = run.offset,
                         .font = run.style.font,
                         .color = resolved_color(run.style.color)});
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
  selection_->collapse_to(end);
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
      selection_->is_empty()) {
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
  if (is_composing()) {
    const std::int32_t old_offset = composition_->start();
    composition_->set_in_text(false);
    delete_text(old_offset, composition_->end());
    // NewGUI: the hook may have ended the composition, as set_text() does:
    // its state is gone, and its offsets belong to the text that is gone.
    // The input method's next text begins a new one.
    if (composition_ == nullptr) {
      if (refresh(selection_->end())) {
        show_caret();
      }
      return;
    }
    composition_->finish();
    selection_->collapse_to(old_offset);
  }

  if (confirmed) {
    type_confirmed_text(string);
    return;
  }

  // NewGUI: composed text is typed text. What the view shows of a
  // composition is what the user could type: without the code points
  // disallow_char() names, and cut to the room max_bytes() leaves. A
  // composition that ends and stays (cancel_input_method()) then holds
  // nothing that typing would have refused. Confirmed text is typed through
  // key_down(), which filters and limits it.
  const std::string composed =
      fitting_max_bytes(filter_disallowed_chars(string), selection_->length());
  if (!composed.empty() && !selection_->is_empty() &&
      !delete_selection_to_compose()) {
    return;
  }
  show_composed_text(*message, composed);
}

// NewGUI: a composition replaces the selection, as typing does (Haiku kept
// it, and composed in front of it). The step this begins for undo goes on with
// the text confirmed or kept there, and brings the selection back also after a
// composition that was canceled. False if a hook destroyed the view or ended
// the composition.
bool TextView::delete_selection_to_compose() {
  const ngui::details::ViewWatch watch(this);
  if (TypingUndoBuffer* undo_buffer = typing_undo()) {
    undo_buffer->input_character(0);
  }
  const std::int32_t start = selection_->start();
  delete_text(start, selection_->end());
  if (watch.destroyed()) {
    return false;
  }
  if (composition_ == nullptr) {
    if (refresh(selection_->end())) {
      show_caret();
    }
    return false;
  }
  selection_->collapse_to(std::min(start, text_length()));
  return true;
}

// Types the text an input method confirmed.
void TextView::type_confirmed_text(std::string_view string) {
  if (!refresh(selection_->end())) {
    return;
  }
  show_caret();

  // now we need to feed ourselves the individual characters as if the
  // user would have pressed them now - this lets key_down() pick out all
  // the special characters like keys::backspace, cursor keys and the like:
  std::size_t i = 0;
  while (i < string.size()) {
    std::size_t next = i + 1;
    while (next < string.size() &&
           ngui::details::is_utf8_continuation(string[next])) {
      next++;
    }
    // a hook of events: it may destroy the view (ADR-150), as the field of
    // a spinner does whose value_changed() ends the spinner
    const ngui::details::ViewWatch watch(this);
    key_down(string.substr(i, next - i));
    if (watch.destroyed()) {
      return;
    }
    i = next;
  }

  if (!refresh(selection_->end())) {
    return;
  }
  update_text_input_area();
}

// Shows \a composed as the text an input method is composing, with the part
// \a message tells selected.
void TextView::show_composed_text(const Message& message,
                                  const std::string& composed) {
  // temporarily show transient state of inline input
  // NewGUI: its selected part pinned to what is shown of it
  const auto selection_end = message.find_int32("be:selection", 1);
  composition_->show(
      selection_->start(), static_cast<std::int32_t>(composed.size()),
      message.get_int32("be:selection", 0),
      selection_end.has_value() ? std::optional<std::int32_t>(*selection_end)
                                : std::nullopt);

  if (!composed.empty()) {
    const std::int32_t before = text_length();
    insert_text(composed, selection_->start(), nullptr);
    // the hook may have put in another text, which the next update takes
    // out again, or have ended the composition (set_text())
    if (composition_ != nullptr) {
      composition_->set_length(std::max(text_length() - before, 0));
      composition_->set_in_text(true);
    }
  }

  if (!refresh(selection_->end())) {
    return;
  }
  show_caret();
  update_text_input_area();
}

// Whether an input method composes text here; its control keys are its own
// meanwhile.
bool TextView::is_composing() const {
  return composition_ != nullptr && composition_->is_active();
}

void TextView::remove_inline_input() {
  // NewGUI: the composed text goes (Haiku's input method sent the final
  // text confirmed instead)
  if (!is_composing()) {
    return;
  }

  hide_caret();
  const std::int32_t offset = composition_->start();
  composition_->set_in_text(false);
  delete_text(offset, composition_->end());
  // the hook may have ended the composition (handle_input_method_changed())
  if (composition_ == nullptr) {
    if (refresh(selection_->end())) {
      show_caret();
    }
    return;
  }
  composition_->finish();
  selection_->collapse_to(offset);
  if (refresh(offset)) {
    show_caret();
  }
}

void TextView::cancel_input_method() {
  if (composition_ == nullptr) {
    return;
  }

  const std::unique_ptr<details::TextComposition> ended =
      std::move(composition_);
  if (!ended->is_active()) {
    return;
  }

  // NewGUI: the composed text stays and counts as typed: undo() takes it out
  // again. Haiku recorded nothing, and undoing the step before took out other
  // text, at offsets the composed text had moved.
  if (ended->is_in_text() && ended->start() < ended->end()) {
    if (TypingUndoBuffer* undo_buffer = typing_undo()) {
      undo_buffer->input_composed(ended->start(), ended->end());
    }
  }
  if (window() != nullptr) {
    // The input method ends (Haiku: sent it B_INPUT_METHOD_STOPPED). The text
    // is laid out already; only the marks of the composition go. No
    // refresh(): it may destroy the view, and the callers go on with it.
    invalidate();
    ngui::details::WidgetWindowAccess::clear_composition(*window());
  }
}

void TextView::update_text_input_area() {
  // NewGUI: where the platform's input method shows its candidates
  // (Haiku answered B_INPUT_METHOD_LOCATION_REQUEST)
  if (window() == nullptr || !active_) {
    return;
  }

  const std::int32_t offset =
      is_composing() ? composition_->start() : selection_->start();
  const gfx::Point point = point_at(offset);
  const float height = caret_height(offset);
  const gfx::Point window = convert_to_window(point);
  ngui::details::WidgetWindowAccess::set_text_input_area(
      *this->window(), {window.x, window.y, window.x + 1, window.y + height},
      0);
}

void TextView::hide_caret() {
  if (caret_visible_ && selection_->is_empty()) {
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
      Messenger(this), Message(details::msg_caret_blink), caret_blink_rate);
}

void TextView::stop_mouse_tracking() { tracking_mouse_.reset(); }

}  // namespace ngui::widgets
