/*
 * Copyright 2001-2020 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/TextView.cpp (commit b1d497bb69);
 * the undo steps of textview_support/UndoBuffer.cpp are in
 * private/text_undo_buffer.hpp. What an application sees of the differences
 * is in the class documentation of TextView; here what a reader of this file
 * needs beyond it.
 * NewGUI, across the file:
 * - TextLayout breaks the lines and answers point_at() and offset_at();
 *   refresh() lays out all of the text again.
 * - Views are redrawn whole: highlight(), the caret and the selection
 *   invalidate, and draw() draws them while the view is active (Haiku:
 *   B_OP_INVERT on the screen).
 * - Sizes are pixel counts; Haiku's inclusive rectangles become half-open
 *   ones with the same edges.
 * The other differences are stated where they are made: the caret by
 * graphemes and the visual arrows (next_grapheme_start(),
 * handle_arrow_key()), the caret's timer (start_blinking()), the drag
 * (get_drag_parameters(), initiate_drag(), message_dropped()), the context
 * menu (show_context_menu()), auto scrolling (perform_auto_scrolling(),
 * on_track_ping()), typing undo by graphemes (TypingUndoBuffer) and input
 * methods (key_down(), on_input_method_event(), update_text_input_area()).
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

#include <libngui/app_defs.hpp>
#include <libngui/clipboard.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/region.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/message_runner.hpp>  // IWYU pragma: keep, destroys a MessageRunner
#include <libngui/messenger.hpp>
#include <libngui/private/view_private.hpp>
#include <libngui/text/font.hpp>
#include <libngui/text/text_layout.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/widgets/private/text_style_buffer.hpp>
#include <libngui/widgets/private/text_undo_buffer.hpp>
#include <libngui/widgets/private/text_view_internal.hpp>
#include <libngui/window.hpp>

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ngui::widgets {

namespace {
gfx::Color inverted(const gfx::Color& color) {
  return {1 - color.r, 1 - color.g, 1 - color.b, color.a};
}

// Haiku's colors of the text an input method composes.
constexpr gfx::Color blue_input_color = gfx::Color::from_rgba8(152, 203, 255);
constexpr gfx::Color red_input_color = gfx::Color::from_rgba8(255, 152, 152);

}  // namespace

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
        const auto [first_line, last_line] = lines_under(rect);
        context.canvas.save();
        context.canvas.clip_rect(rect);
        context.canvas.fill_rect(rect, gfx::Paint{.color = color});
        layout_.draw(context.canvas, origin, text, first_line, last_line);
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
    // the look's color under the text as it is (specification 18.18)
    const std::optional<gfx::Color> fill = look().text_selection_background(
        context.palette, look::ControlState::focused);
    gfx::Region region;
    get_text_region(sel_start_, sel_end_, &region);
    for (std::int32_t i = 0; i < region.count_rects(); i++) {
      const gfx::Rect rect = region.rect_at(i).to_rect();
      const auto [first_line, last_line] = lines_under(rect);
      context.canvas.save();
      context.canvas.clip_rect(rect);
      if (fill.has_value()) {
        context.canvas.fill_rect(rect, gfx::Paint{.color = *fill});
        layout_.draw(context.canvas, origin, text, first_line, last_line);
      } else {
        context.canvas.fill_rect(rect,
                                 gfx::Paint{.color = inverted(background)});
        layout_.draw(context.canvas, origin, text, first_line, last_line,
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
  // the hook of the view that had the focus may destroy this one or take it
  // out (ADR-150)
  const ngui::details::ViewWatch watch(this);
  View::make_focus(focus);
  if (watch.left_window()) {
    return;
  }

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

    case details::msg_navigate_arrow:
      handle_arrow_key(static_cast<std::uint8_t>(message->get_int32("key", 0)),
                       modifiers_of(*message));
      break;

    case details::msg_navigate_page:
      handle_page_key(static_cast<std::uint8_t>(message->get_int32("key", 0)),
                      modifiers_of(*message));
      break;

    case details::msg_remove_word:
      on_remove_word(*message);
      break;

    case details::msg_track_ping:
      on_track_ping();
      break;

    case details::msg_caret_blink:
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
  if (ngui::details::invalidate_layout_of(*this)) {
    refresh();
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
  const ModifierFlags modifiers = modifiers_of(message);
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
  // or a part of it): the old text goes before the new one comes
  // (TextViewTest.TheTextMayBeSetFromItself)
  std::string kept;
  if (!text.empty() && std::less_equal<>()(text_.data(), text.data()) &&
      std::less<>()(text.data(), std::to_address(text_.end()))) {
    kept = text;
    text = kept;
  }

  replace_range(0, text_length(), text, runs, CaretAfterEdit::at_start, false);

  // NewGUI: the recorded step belongs to the text that is gone; undo()
  // would apply its offsets and its text to the new one (Haiku keeps it)
  if (undo_ != nullptr) {
    undo_ = std::make_shared<UndoBuffer>(this, UndoState::unavailable);
  }
}

void TextView::insert(std::string_view text, const TextRunArray* runs) {
  // Don't do any work if the text view is full
  if (!text.empty() && !exceeds_max_bytes(0, text.size())) {
    // a copy: \a text may be of this view, whose hooks may change it
    do_insert_text(std::string(text), sel_start_, runs);
  }
}

void TextView::insert(std::int32_t offset, std::string_view text,
                      const TextRunArray* runs) {
  offset = std::clamp(offset, 0, text_length());
  // Don't do any work if the text view is full
  if (!text.empty() && !exceeds_max_bytes(0, text.size())) {
    // a copy: \a text may be of this view, whose hooks may change it
    do_insert_text(std::string(text), offset, runs);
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

  // Undo, Cut and assistive technology delete through here.
  replace_range(start_offset, end_offset, {}, nullptr,
                CaretAfterEdit::follows_text, true);
}

// NewGUI: the one way the text changes, but for an input method's
// composition (finding 6 of the architecture review of 2026-12-20): ends
// the composition, hides the caret or selection, replaces from..to with
// text through the delete_text() and insert_text() hooks, leaves the caret
// as caret says, then lays the text out once, scrolls to the caret if
// scroll says so and shows the caret. lay_out false leaves the last three
// to the caller (insert_styled()). The two hooks may change the text itself:
// the caret then follows the selection they left, not the offsets asked for,
// and an undo step records what they put in (UndoBuffer::text_inserted()).
// Laying out may destroy the view (refresh()): a caller that goes on
// watches it.
void TextView::replace_range(std::int32_t from, std::int32_t to,
                             std::string_view text, const TextRunArray* runs,
                             CaretAfterEdit caret, bool scroll, bool lay_out) {
  // NewGUI: an edit ends a composition; its offsets would no longer hold,
  // and its next update deleted the user's text (open question Q14 of the
  // defect analysis of 2026-11-30)
  cancel_input_method();

  // hide the caret/selection
  if (lay_out && active_) {
    hide_selection();
  }

  // the step a user's edit recorded; set_text() in a hook replaces it
  const std::shared_ptr<UndoBuffer> step =
      caret == CaretAfterEdit::behind_text ? undo_ : nullptr;

  if (from < to) {
    // remove data from buffer
    const std::int32_t left = text_length() - (to - from);
    delete_text(from, to);

    if (text_length() != left) {
      // an override changed the text otherwise: the selection it left
      caret_offset_ = sel_start_ = sel_end_;
    } else if (caret == CaretAfterEdit::follows_text) {
      // check if the caret needs to be moved (erase())
      if (caret_offset_ >= to) {
        caret_offset_ -= (to - from);
      } else if (caret_offset_ >= from) {
        caret_offset_ = from;
      }
      sel_end_ = sel_start_ = caret_offset_;
    }
  }

  // the text goes where the range was, which delete_text() left selected
  if (caret == CaretAfterEdit::behind_text) {
    from = caret_offset_ = sel_start_ = sel_end_;
  }

  // copy data into buffer; insert_text() moves the caret behind the text if
  // it was not before it
  if (!text.empty()) {
    const std::int32_t before = text_length();
    insert_text(text, from, runs);
    if (step != nullptr && undo_ == step) {
      step->text_inserted(static_cast<std::int32_t>(text.size()),
                          std::max(text_length() - before, 0));
    }
  }

  if (caret == CaretAfterEdit::at_start) {
    caret_offset_ = sel_start_ = sel_end_ = from;
  } else if (caret == CaretAfterEdit::behind_text) {
    caret_offset_ = sel_start_ = sel_end_;
  }

  if (!lay_out) {
    return;
  }

  // recalc line breaks and draw the text, then the caret
  if (refresh(scroll ? std::optional<std::int32_t>(caret_offset_)
                     : std::nullopt)) {
    show_caret();
  }
}

// Takes the selection, or the caret if it is empty, off the view.
void TextView::hide_selection() {
  if (sel_start_ == sel_end_) {
    hide_caret();
  } else if (selectable_) {
    highlight(sel_start_, sel_end_);
  }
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
    const ngui::details::ViewWatch watch(this);
    erase(0, text_length());
    if (watch.destroyed()) {
      return;
    }
    // NewGUI: nor can undo bring it back
    if (undo_ != nullptr) {
      undo_ = std::make_shared<UndoBuffer>(this, UndoState::unavailable);
    }
  }
  hide_typing_ = enabled;
  refresh();
}

bool TextView::is_typing_hidden() const { return hide_typing_; }

bool TextView::is_input_private() const {
  return hide_typing_ || View::is_input_private();
}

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
  if (ngui::details::invalidate_layout_of(*this) && refresh()) {
    show_caret();
  }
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

// False if the view is gone: a container of make_resizable() takes its new
// size here, and a frame hook may destroy the view (ADR-150).
bool TextView::refresh(std::optional<std::int32_t> scroll_to) {
  // recalculate line breaks and redraw everything (NewGUI: Haiku's
  // _Refresh() recalculated and drew only the lines of the changed range)
  refresh_layout();

  if (window() == nullptr) {
    return true;
  }

  if (!auto_resize()) {
    return false;
  }

  invalidate();
  update_scrollbars();

  if (scroll_to.has_value()) {
    scroll_to_offset(*scroll_to);
  }
  return true;
}

}  // namespace ngui::widgets
