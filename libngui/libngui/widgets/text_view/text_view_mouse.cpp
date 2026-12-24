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
// part of TextView that handles the mouse: clicks, tracking, the drag, auto
// resizing and auto scrolling, the context menu and the scroll bars.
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
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/region.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/message.hpp>
#include <libngui/message_runner.hpp>
#include <libngui/messenger.hpp>
#include <libngui/private/current_event.hpp>
#include <libngui/private/view_private.hpp>
#include <libngui/standard_cursor.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/widgets/pop_up_menu.hpp>
#include <libngui/widgets/private/click_speed.hpp>
#include <libngui/widgets/private/scroll_extent.hpp>
#include <libngui/widgets/private/text_selection.hpp>
#include <libngui/widgets/private/text_view_internal.hpp>
#include <libngui/widgets/scroll_bar.hpp>
#include <libngui/widgets/text_view.hpp>
#include <libngui/window.hpp>

#include <algorithm>
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>

namespace ngui::widgets {

using namespace std::chrono_literals;

namespace {

// Haiku: 40 scroll steps per second
constexpr Clock::Time auto_scroll_rate = 25ms;

}  // namespace

void TextView::mouse_down(gfx::Point where) {
  if (!editable_ && !selectable_) {
    return;
  }

  cancel_input_method();

  if (!is_focus()) {
    // the hook of the view that had the focus may destroy this one or take
    // it out (ADR-150)
    const ngui::details::ViewWatch watch(this);
    make_focus();
    if (watch.left_window()) {
      return;
    }
  }

  hide_caret();

  stop_mouse_tracking();

  const ModifierFlags modifiers = ngui::details::current_modifiers(*this);
  const MouseButtons buttons = ngui::details::current_mouse_buttons(*this);

  if (buttons == MouseButton::secondary) {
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
        Messenger(this), Message(details::msg_track_ping), auto_scroll_rate);
  }
  tracking_mouse_->shift_down = modifiers.has(Modifier::shift);

  const Clock::Time click_time = Clock::get_default().now();
  const bool multiple_click =
      click_time_.has_value() &&
      click_time - std::chrono::microseconds(*click_time_) <
          details::click_speed &&
      last_click_offset_ == tracking_mouse_->click_offset;
  const auto click_microseconds =
      std::chrono::duration_cast<std::chrono::microseconds>(click_time).count();

  set_mouse_event_mask(EventMask::pointer);

  // tracking_mouse_ is set above; only stop_mouse_tracking() resets it.
  // NOLINTBEGIN(bugprone-unchecked-optional-access)
  // NewGUI: not in hidden text, whose selection would leave the view as
  // clear text in the drag message (ADR-067); the press is a click there
  if (!selection_->is_empty() && !tracking_mouse_->shift_down &&
      !multiple_click && !hide_typing_) {
    gfx::Region region;
    get_text_region(selection_->start(), selection_->end(), &region);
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
    last_click_offset_ = tracking_mouse_->click_offset;
    selection_->move_caret(last_click_offset_);
    click_count_ = 1;
    click_time_ = click_microseconds;

    // Deselect any previously selected text
    select(tracking_mouse_->click_offset, tracking_mouse_->click_offset);
  }

  if (!selectable_) {
    stop_mouse_tracking();
    return;
  }

  std::int32_t offset = selection_->start();
  if (tracking_mouse_->click_offset > selection_->start()) {
    offset = selection_->end();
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
        tracking.sel_end =
            tracking.shift_down ? selection_->end() : tracking.anchor;
      } else {
        tracking.sel_start =
            tracking.shift_down ? selection_->start() : tracking.anchor;
        tracking.sel_end = current_offset;
      }
      break;
  }

  // position caret to follow the direction of the selection
  if (tracking.sel_end != selection_->end()) {
    selection_->move_caret(tracking.sel_end);
  } else if (tracking.sel_start != selection_->start()) {
    selection_->move_caret(tracking.sel_start);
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
                            ? selection_->end()
                            : offset_at(line_at(tracking->anchor) + 1);
  } else {
    tracking->sel_start = tracking->shift_down
                              ? selection_->start()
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
    tracking->sel_end = tracking->shift_down
                            ? selection_->end()
                            : next_word_boundary(tracking->anchor);
  } else {
    tracking->sel_start = tracking->shift_down
                              ? selection_->start()
                              : previous_word_boundary(tracking->anchor);
    tracking->sel_end = next_word_boundary(current_offset);
  }
}

void TextView::track_mouse(gfx::Point where, const Message* message) {
  gfx::Region text_region;
  get_text_region(selection_->start(), selection_->end(), &text_region);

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
    if (offset >= selection_->start() && offset <= selection_->end()) {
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
    get_text_region(selection_->start(), selection_->end(), &region);
    const gfx::Rect bounds = this->bounds();
    gfx::Rect drag_rect = region.bounds().to_rect();
    drag_rect = bounds & drag_rect;

    this->drag_message(drag_message, drag_rect, drag_handler);
  }
  // NewGUI: no _DISPOSE_DRAG_ runner; the drag reaches this view through
  // mouse_moved() as any other
}

// False if a frame hook of the container or of this view destroyed the view.
bool TextView::auto_resize() {
  if (!resizable_ || container_view_ == nullptr) {
    return true;
  }
  const ngui::details::ViewWatch watch(this);
  // the container is another view, or this one, and may go alone; the hook
  // may also have named another by make_resizable()
  View* const container = container_view_;
  const ngui::details::ViewWatch container_watch(container);

  // move container view if not left aligned
  const float old_width = bounds().width();
  const float new_width = text_width();
  float grow = new_width - old_width;

  if (alignment_ == layout::HorizontalAlignment::center) {
    // NOLINTNEXTLINE(bugprone-integer-division): whole pixels, as in Haiku
    grow = static_cast<float>(static_cast<int>(grow) / 2);
    container->move_by(-grow, 0);
    grow *= 2;
  } else if (alignment_ == layout::HorizontalAlignment::right) {
    container->move_by(-grow, 0);
  }

  // resize container view
  if (!container_watch.destroyed()) {
    container->resize_by(grow, 0);
  }
  if (watch.destroyed()) {
    return false;
  }

  // reposition text view
  text_rect_.offset_to({layout_data_.left_inset, layout_data_.top_inset});

  // scroll rect to start, there is room for full text
  scroll_to_offset(0);

  return true;
}

void TextView::perform_auto_scrolling() {
  // Scroll the view a bit if mouse is outside the view bounds
  const gfx::Rect bounds = this->bounds();
  // Called only while tracking.
  // NOLINTNEXTLINE(bugprone-unchecked-optional-access)
  const gfx::Point where = convert_from_screen(tracking_mouse_->where);
  gfx::Point scroll_by{0, 0};

  // scroll by the distance between the mouse and the border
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

  // NewGUI: the labels in English (the kit ships no catalog of its own
  // texts)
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

  // do we have a horizontal scroll bar?
  if (horizontal_scroll_bar != nullptr) {
    const float data_width = std::ceil(text_width());

    if (details::set_scroll_extent(*horizontal_scroll_bar, bounds.width(),
                                   data_width)) {
      horizontal_scroll_bar->set_steps(details::horizontal_scroll_bar_step,
                                       data_width / 10);
    }
  }

  // how about a vertical scroll bar? Asked for now: the other one's
  // value_changed() may have destroyed it (ADR-150)
  widgets::ScrollBar* vertical_scroll_bar =
      scroll_bar(layout::Orientation::vertical);
  if (vertical_scroll_bar != nullptr) {
    const float data_height = std::ceil(full_text_height());

    if (details::set_scroll_extent(*vertical_scroll_bar, bounds.height(),
                                   data_height)) {
      vertical_scroll_bar->set_steps(details::vertical_scroll_bar_step,
                                     bounds.height());
    }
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

}  // namespace ngui::widgets
