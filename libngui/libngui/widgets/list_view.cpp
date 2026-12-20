/*
 * Copyright 2001-2015 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/ListView.cpp (commit b1d497bb69),
 * without archiving. NewGUI:
 * - The list owns its items (std::unique_ptr).
 * - Items get the text color as a parameter (Haiku: SetHighColor()) and
 *   the text system (Haiku: the view's font).
 * - Selection and invocation messages go through invoke() (Haiku:
 *   InvokeNotify()); the view is redrawn whole.
 * - The click time is the Clock's, 500 ms (Haiku: get_click_speed()).
 * - Sizes are pixel counts; an item's frame is half-open, its bottom() is
 *   Haiku's inclusive one. The vertical scroll range is all items' height
 *   less the view's (Haiku: one less), and fixup_scroll_bar() does not
 *   scroll by itself (the scroll bar's range keeps its value in it).
 * - The first and last selected index are taken from the items after
 *   selecting a range and after moving, swapping and replacing items
 *   (update_selection_range()); Haiku's bookkeeping lost track there (a
 *   disabled end of the range, selected items shifted by a move). The
 *   anchor follows a move like any index. remove_items() deselects first.
 * - The selection that follows the pressed mouse is notified with each
 *   change, as every change of the selection (ADR-140); Haiku moved it
 *   silently and notified once, at the release.
 *
 * Authors (Haiku):
 *      Ulrich Wimboeck
 *      Marc Flerackers (mflerackers@androme.be)
 *      Stephan Assmus <superstippi@gmx.de>
 *      Axel Dörfler, axeld@pinc-software.de
 *      Rene Gollent (rene@gollent.com)
 *      Stephan Aßmus, superstippi@gmx.de
 *      John Scipione, jscipione@gmail.com
 */

#include <libngui/widgets/list_view.hpp>

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/clock.hpp>
#include <libngui/compat/private/interface_defs.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/handler.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/invoker.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/private/scripting_support.hpp>
#include <libngui/property_info.hpp>
#include <libngui/text/font.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/list_item.hpp>
#include <libngui/widgets/outline_list_view.hpp>
#include <libngui/widgets/scroll_bar.hpp>
#include <libngui/widgets/scroll_view.hpp>
#include <libngui/widgets/string_item.hpp>
#include <libngui/window.hpp>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <iterator>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

namespace ngui::widgets {

using namespace std::chrono_literals;

namespace {

constexpr float double_click_threshold = 6.0F;
// Haiku's default click speed (get_click_speed())
constexpr Clock::Time click_speed = 500ms;

}  // namespace

ListView::ListView(gfx::Rect frame, std::string_view name, ListViewType type,
                   ResizingMode resizing_mode, ViewFlags flags)
    : View(frame, name, resizing_mode, flags) {
  init_object(type);
}

ListView::ListView(std::string_view name, ListViewType type, ViewFlags flags)
    : View(name, flags) {
  init_object(type);
}

void ListView::draw(look::DrawContext& context) {
  const gfx::Rect bounds = this->bounds();
  const look::ControlLook& look = this->look();
  const look::ListKind kind = look_kind();
  // NewGUI (18.17): the look's background of the kind of list, over the
  // whole list
  gfx::Color base = view_color().value_or(
      context.palette.get(look::ColorRole::list_background));
  if (const std::optional<gfx::Color> background =
          look.list_background(context.palette, kind)) {
    base = *background;
    context.canvas.fill_rect(bounds, {.color = base});
  }

  const std::int32_t count = count_items();
  if (count == 0) {
    return;
  }

  // NewGUI (18.17): the look may draw the selected rows, across the whole
  // row, before the items
  const bool rows_by_look = look.list_rows_by_look();
  for (std::int32_t i = 0; i < count; i++) {
    ListItem* item = item_at(i);
    const gfx::Rect item_frame = {bounds.x0, item->top(), bounds.x1,
                                  item->top() + std::ceil(item->height())};
    if (item_frame.y1 > bounds.y0 && item_frame.y0 < bounds.y1) {
      if (rows_by_look) {
        // and whether the next row continues the selection
        look::ControlStateFlags flags = row_flags(item);
        if (item->is_selected() && i + 1 < count &&
            item_at(i + 1)->is_selected()) {
          flags |= look::ControlState::selected_below;
        }
        look.draw_list_row(context, item_frame, base, flags, kind);
      }
      draw_item(item, context, item_frame);
    }
  }
}

void ListView::attached_to_window() {
  View::attached_to_window();
  update_items();

  if (!messenger().is_valid()) {
    set_target(Messenger(window()));
  }

  fixup_scroll_bar();
}

void ListView::frame_resized(float /* newWidth*/, float /* newHeight*/) {
  fixup_scroll_bar();
  update_items();
}

void ListView::set_font(const text::Font& font, text::FontModeFlags mode) {
  View::set_font(font, mode);
  update_items();
  fixup_scroll_bar();
  invalidate();
}

void ListView::detached_from_window() {
  // the window drops the mouse capture of a view that leaves, so no release
  // will come for a press: the selection no longer follows the mouse and
  // the next press is a new one
  track_.is_active = false;
  track_.try_drag = false;
  track_.is_dragging = false;
  View::detached_from_window();
}

void ListView::targeted_by_scroll_view(ScrollView* view) {
  scroll_view_ = view;
}

void ListView::key_down(std::string_view bytes) {
  if (bytes.empty()) {
    return;
  }

  const bool extend = selection_mode_ == ListViewType::multiple_selection &&
                      modifiers().has(Modifier::shift);

  if (first_selected_ == -1 &&
      (bytes[0] == keys::up_arrow || bytes[0] == keys::down_arrow)) {
    // nothing is selected yet, select the first enabled item
    select_first_enabled();
    return;
  }

  switch (bytes[0]) {
    case keys::up_arrow:
      on_up_arrow(extend);
      break;

    case keys::down_arrow:
      on_down_arrow(extend);
      break;

    case keys::home:
      if (extend) {
        select(0, anchor_index_, true);
        anchor_index_ = 0;
      } else {
        // select the first enabled item
        select_first_enabled();
      }

      scroll_to_selection();
      break;

    case keys::end:
      if (extend) {
        select(anchor_index_, count_items() - 1, true);
        anchor_index_ = count_items() - 1;
      } else {
        // select the last enabled item
        select_last_enabled();
      }

      scroll_to_selection();
      break;

    case keys::page_up: {
      gfx::Point scroll_offset{bounds().x0, bounds().y0};
      scroll_offset.y = std::max(0.0F, scroll_offset.y - bounds().height());
      scroll_to(scroll_offset);
      break;
    }

    case keys::page_down: {
      gfx::Point scroll_offset{bounds().x0, bounds().y0};
      if (ListItem* item = last_item()) {
        scroll_offset.y += bounds().height();
        // NewGUI: up to the end of the last item (Haiku's Bottom()
        // is inclusive)
        scroll_offset.y =
            std::min(item->bottom() + 1 - bounds().height(), scroll_offset.y);
      }
      scroll_to(scroll_offset);
      break;
    }

    case keys::enter:
    case keys::space:
      (void)invoke();
      break;

    default:
      View::key_down(bytes);
  }
}

// Selects the first enabled item, if any.
void ListView::select_first_enabled() {
  const std::int32_t last_item = count_items() - 1;
  for (std::int32_t i = 0; i <= last_item; i++) {
    if (item_at(i)->is_enabled()) {
      select(i, false);
      return;
    }
  }
}

// Selects the last enabled item, if any.
void ListView::select_last_enabled() {
  for (std::int32_t i = count_items() - 1; i >= 0; i--) {
    if (item_at(i)->is_enabled()) {
      select(i, false);
      return;
    }
  }
}

// The up arrow: selects the previous enabled item or shrinks an extended
// selection, then scrolls to the selection.
void ListView::on_up_arrow(bool extend) {
  if (anchor_index_ > 0) {
    if (!extend || anchor_index_ <= first_selected_) {
      for (std::int32_t i = 1; anchor_index_ - i >= 0; i++) {
        if (item_at(anchor_index_ - i)->is_enabled()) {
          // Select the previous enabled item
          select(anchor_index_ - i, extend);
          break;
        }
      }
    } else {
      deselect(anchor_index_);
      // NewGUI: selection_changed() may have changed the list
      // (and the anchor with it)
      if (anchor_index_ > 0) {
        anchor_index_--;
        while (anchor_index_ > 0 && !item_at(anchor_index_)->is_enabled()) {
          anchor_index_--;
        }
      }
    }
  }

  scroll_to_selection();
}

// The down arrow: selects the next enabled item or shrinks an extended
// selection, then scrolls to the selection.
void ListView::on_down_arrow(bool extend) {
  const std::int32_t last_item = count_items() - 1;
  if (anchor_index_ < last_item) {
    if (!extend || anchor_index_ >= last_selected_) {
      for (std::int32_t i = 1; anchor_index_ + i <= last_item; i++) {
        if (item_at(anchor_index_ + i)->is_enabled()) {
          // Select the next enabled item
          select(anchor_index_ + i, extend);
          break;
        }
      }
    } else {
      deselect(anchor_index_);
      // NewGUI: selection_changed() may have changed the list
      // (and the anchor with it)
      const std::int32_t last = count_items() - 1;
      if (anchor_index_ < last) {
        anchor_index_++;
        while (anchor_index_ < last && !item_at(anchor_index_)->is_enabled()) {
          anchor_index_++;
        }
      }
    }
  }

  scroll_to_selection();
}

void ListView::mouse_down(gfx::Point where) {
  if (track_.is_active) {
    View::mouse_down(where);
    return;
  }

  if (!is_focus()) {
    make_focus();
  }

  const std::int32_t index = index_of(where);
  const gfx::Point delta = {where.x - track_.drag_start.x,
                            where.y - track_.drag_start.y};
  const Clock::Time now = Clock::get_default().now();

  // was this a double click?
  const bool double_click = track_.last_click_time.has_value() &&
                            now - *track_.last_click_time < click_speed &&
                            std::fabs(delta.x) < double_click_threshold &&
                            std::fabs(delta.y) < double_click_threshold &&
                            track_.item_index == index;

  if (double_click && index >= first_selected_ && index <= last_selected_) {
    track_.drag_start = {1e9F, 1e9F};
    track_.last_click_time.reset();
    (void)invoke();
    View::mouse_down(where);
    return;
  }

  if (!double_click) {
    track_.is_active = true;
    track_.drag_start = where;
    track_.last_click_time = now;
    track_.item_index = index;
    track_.was_selected = index >= 0 ? item_at(index)->is_selected() : false;
    track_.try_drag = true;
    set_mouse_event_mask(EventMask::pointer);
  }

  if (track_.was_selected) {
    track_.selected_click_count++;
  } else {
    track_.selected_click_count = 0;
  }

  do_selection(index);

  View::mouse_down(where);
}

void ListView::mouse_up(gfx::Point where) {
  if (!track_.is_active) {
    View::mouse_up(where);
    return;
  }

  const bool was_dragging = track_.is_dragging;

  // drag is over
  track_.is_active = false;
  track_.try_drag = false;
  track_.is_dragging = false;

  // selection updating on drag is for single selection lists only
  // do not alter selection on drag and drop end
  if (selection_mode_ == ListViewType::multiple_selection || was_dragging) {
    View::mouse_up(where);
    return;
  }

  std::int32_t index = index_of(where);
  if (index == track_.item_index) {
    View::mouse_up(where);
    return;
  }

  if (index == -1) {
    index = track_.item_index;
  }

  if (index == -1) {
    View::mouse_up(where);
    return;
  }

  // NewGUI: the selection followed the mouse and each change was notified
  // (ADR-140), so the release only selects what no move has selected yet,
  // and an unchanged selection is not notified again. Haiku undid its
  // silent selection here (item->Deselect()) to get the one notification of
  // the whole drag out of _DoSelection().
  const ListItem* item = item_at(index);
  if (item != nullptr) {
    if (item->is_enabled()) {
      select(index);
    } else {
      // as a click on a disabled item
      deselect_all();
    }
  }

  View::mouse_up(where);
}

void ListView::mouse_moved(gfx::Point where, MouseTransit transit,
                           const Message* drag_message) {
  if (!track_.is_active) {
    View::mouse_moved(where, transit, drag_message);
    return;
  }

  if (track_.item_index >= 0 && track_.try_drag) {
    // initiate a drag if the mouse was moved far enough
    const float dx = where.x - track_.drag_start.x;
    const float dy = where.y - track_.drag_start.y;
    if (std::sqrt((dx * dx) + (dy * dy)) >= 5.0F) {
      track_.try_drag = false;
      track_.is_dragging = initiate_drag(track_.drag_start, track_.item_index,
                                         track_.was_selected);
    }
  }

  std::int32_t index = index_of(where);
  if (index == -1) {
    // If where is above top, scroll to the first item,
    // else if where is below bottom, scroll to the last item.
    if (where.y < bounds().y0) {
      index = 0;
    } else if (where.y >= bounds().y1) {
      index = count_items() - 1;
    }
  }

  const std::int32_t last_index = first_selected_;
  if (index == -1) {
    View::mouse_moved(where, transit, drag_message);
    return;
  }

  if (where.x < bounds().x0 || where.x >= bounds().x1) {
    View::mouse_moved(where, transit, drag_message);
    return;
  }

  scroll_to(index);

  if (!track_.is_dragging &&
      selection_mode_ != ListViewType::multiple_selection && last_index != -1 &&
      index != last_index) {
    const ListItem* item = item_at(index);
    if (item != nullptr && item->is_enabled()) {
      // NewGUI: through select(), so that the hook and the selection message
      // follow every change (ADR-140). Haiku changed the two items directly
      // and notified once, at the release, so that current_selection()
      // named an item nobody had been told about. The hook may change the
      // list: nothing of it is used afterwards.
      select(index);
    }
  } else {
    invalidate();
  }

  View::mouse_moved(where, transit, drag_message);
}

bool ListView::initiate_drag(gfx::Point /* where*/, std::int32_t /* index*/,
                             bool /* was_selected*/) {
  return false;
}

void ListView::get_preferred_size(float* width, float* height) {
  const std::int32_t count = count_items();

  if (count > 0) {
    float max_width = 0.0F;
    for (std::int32_t i = 0; i < count; i++) {
      const float item_width = item_at(i)->width();
      max_width = std::max(item_width, max_width);
    }

    if (width != nullptr) {
      *width = max_width;
    }
    if (height != nullptr) {
      // NewGUI: a pixel count
      *height = item_at(count - 1)->bottom() + 1;
    }
  } else {
    View::get_preferred_size(width, height);
  }
}

gfx::Size ListView::min_size() {
  // We need a stable min size: View's implementation uses
  // get_preferred_size(), which by default just returns the current size.
  return layout::LayoutUtils::compose_size(explicit_min_size(), {10, 10});
}

gfx::Size ListView::preferred_size() {
  // We need a stable preferred size: View's implementation uses
  // get_preferred_size(), which by default just returns the current size.
  return layout::LayoutUtils::compose_size(explicit_preferred_size(),
                                           {100, 50});
}

void ListView::make_focus(bool focused) {
  if (is_focus() == focused) {
    return;
  }

  View::make_focus(focused);

  if (scroll_view_ != nullptr) {
    (void)scroll_view_->set_border_highlighted(focused);
  }
  // NewGUI (18.17): the selected rows may show the focus
  if (look().list_rows_by_look()) {
    invalidate();
  }
}

void ListView::window_activated(bool active) {
  View::window_activated(active);
  // NewGUI (18.17): the selected rows may show the focus
  if (is_focus() && look().list_rows_by_look()) {
    invalidate();
  }
}

bool ListView::add_item(std::unique_ptr<ListItem> item, std::int32_t index) {
  if (item == nullptr || index < 0 || index > count_items()) {
    return false;
  }

  ListItem* added = item.get();
  list_.insert(list_.begin() + index, std::move(item));

  if (first_selected_ != -1 && index <= first_selected_) {
    first_selected_++;
  }

  if (last_selected_ != -1 && index <= last_selected_) {
    last_selected_++;
  }

  if (anchor_index_ != -1 && index <= anchor_index_) {
    anchor_index_++;
  }

  if (window() != nullptr) {
    added->set_top((index > 0) ? item_at(index - 1)->bottom() + 1.0F : 0.0F);

    added->update(this, text::TextSystem::get_default(), own_font());
    recalc_item_tops(index + 1);

    fixup_scroll_bar();
    invalidate_from(index);
  }

  return true;
}

bool ListView::add_item(std::unique_ptr<ListItem> item) {
  return add_item(std::move(item), count_items());
}

bool ListView::add_list(std::vector<std::unique_ptr<ListItem>> items,
                        std::int32_t index) {
  if (index < 0 || index > count_items() ||
      std::ranges::any_of(items, [](const std::unique_ptr<ListItem>& item) {
        return item == nullptr;
      })) {
    return false;
  }

  const auto count = static_cast<std::int32_t>(items.size());
  list_.insert(list_.begin() + index, std::make_move_iterator(items.begin()),
               std::make_move_iterator(items.end()));

  // NewGUI: also at the selected index, as add_item() (Haiku: index <)
  if (first_selected_ != -1 && index <= first_selected_) {
    first_selected_ += count;
  }

  if (last_selected_ != -1 && index <= last_selected_) {
    last_selected_ += count;
  }

  if (anchor_index_ != -1 && index <= anchor_index_) {
    anchor_index_ += count;
  }

  if (window() != nullptr) {
    for (std::int32_t i = index; i <= (index + count - 1); i++) {
      item_at(i)->set_top((i > 0) ? item_at(i - 1)->bottom() + 1.0F : 0.0F);
      item_at(i)->update(this, text::TextSystem::get_default(), own_font());
    }

    recalc_item_tops(index + count - 1);

    fixup_scroll_bar();
    invalidate();
  }

  return true;
}

bool ListView::add_list(std::vector<std::unique_ptr<ListItem>> items) {
  return add_list(std::move(items), count_items());
}

std::unique_ptr<ListItem> ListView::remove_item(std::int32_t index) {
  ListItem* item = item_at(index);
  if (item == nullptr) {
    return nullptr;
  }

  if (item->is_selected()) {
    const std::uint64_t removing = item->serial_;
    deselect(index);
    // selection_changed() may have changed the list: the item is looked
    // up again (Haiku: by its pointer), by its serial, as a new item
    // may have the address of one the hook destroyed
    const auto found = std::ranges::find_if(
        list_, [removing](const std::unique_ptr<ListItem>& candidate) {
          return candidate->serial_ == removing;
        });
    if (found == list_.end()) {
      return nullptr;
    }
    index = static_cast<std::int32_t>(found - list_.begin());
  }

  std::unique_ptr<ListItem> removed =
      std::move(list_[static_cast<std::size_t>(index)]);
  list_.erase(list_.begin() + index);

  // NewGUI: the hook may have selected the item again; it leaves
  // deselected, the range is taken from the items left, and the hook
  // learns of it last
  const bool selected_again = removed->is_selected();
  if (selected_again) {
    removed->deselect();
    update_selection_range();
  } else {
    if (first_selected_ != -1 && index < first_selected_) {
      first_selected_--;
    }

    if (last_selected_ != -1 && index < last_selected_) {
      last_selected_--;
    }
  }

  if (anchor_index_ != -1 && index < anchor_index_) {
    anchor_index_--;
  }

  recalc_item_tops(index);

  invalidate_from(index);
  fixup_scroll_bar();

  if (selected_again) {
    notify_selection();
  }

  return removed;
}

std::unique_ptr<ListItem> ListView::remove_item(ListItem* item) {
  return ListView::remove_item(index_of(item));
}

bool ListView::remove_items(std::int32_t index, std::int32_t count) {
  if (index >= count_items()) {
    index = -1;
  }

  if (index < 0 || count < 0) {
    return false;
  }

  if (anchor_index_ != -1 && index < anchor_index_) {
    anchor_index_ = index;
  }

  // NewGUI: the selection is deselected first (Haiku kept stale indices)
  if (deselect_all_except(-1, -1)) {
    notify_selection();
  }

  // selection_changed() may have changed the list
  index = std::min(index, count_items());
  count = std::min(count, count_items() - index);
  const auto first = list_.begin() + index;
  const auto last = first + count;
  // an item the hook selected again leaves like the others, and the hook
  // learns of it last
  const bool selected_again = std::ranges::any_of(
      first, last, [](const std::unique_ptr<ListItem>& item) {
        return item->is_selected();
      });
  list_.erase(first, last);
  // the selection range from the items: it may be stale (nothing in it
  // was selected), or the hook may have selected items
  update_selection_range();
  if (anchor_index_ >= count_items()) {
    anchor_index_ = -1;
  }
  if (index < count_items()) {
    recalc_item_tops(index);
  }

  invalidate();
  fixup_scroll_bar();

  if (selected_again) {
    notify_selection();
  }

  return true;
}

void ListView::set_selection_message(std::unique_ptr<Message> message) {
  select_message_ = std::move(message);
}

void ListView::set_invocation_message(std::unique_ptr<Message> message) {
  Invoker::set_message(std::move(message));
}

Message* ListView::invocation_message() const { return Invoker::message(); }

std::uint32_t ListView::invocation_command() const {
  return Invoker::command();
}

Message* ListView::selection_message() const { return select_message_.get(); }

std::uint32_t ListView::selection_command() const {
  if (select_message_ != nullptr) {
    return select_message_->what;
  }

  return 0;
}

void ListView::set_selection_mode(ListViewType mode) {
  if (selection_mode_ == ListViewType::multiple_selection &&
      mode == ListViewType::single_selection) {
    select(current_selection(0));
  }

  selection_mode_ = mode;
}

ListViewType ListView::selection_mode() const { return selection_mode_; }

ListItem* ListView::item_at(std::int32_t index) const {
  if (index < 0 || index >= count_items()) {
    return nullptr;
  }
  return list_[static_cast<std::size_t>(index)].get();
}

std::int32_t ListView::index_of(const ListItem* item) const {
  if (item == nullptr) {
    return -1;
  }
  for (std::size_t i = 0; i < list_.size(); i++) {
    if (list_[i].get() == item) {
      return static_cast<std::int32_t>(i);
    }
  }
  return -1;
}

std::int32_t ListView::index_of(gfx::Point point) const {
  std::int32_t low = 0;
  std::int32_t high = count_items() - 1;

  // binary search the list
  while (high >= low) {
    const std::int32_t mid = (low + high) / 2;
    const float frame_top = item_at(mid)->top();
    // NewGUI: half-open
    const float frame_bottom = item_at(mid)->bottom() + 1;
    if (point.y < frame_top) {
      high = mid - 1;
    } else if (point.y >= frame_bottom) {
      low = mid + 1;
    } else {
      return mid;
    }
  }

  return -1;
}

ListItem* ListView::first_item() const {
  return list_.empty() ? nullptr : list_.front().get();
}

ListItem* ListView::last_item() const {
  return list_.empty() ? nullptr : list_.back().get();
}

bool ListView::has_item(const ListItem* item) const {
  return index_of(item) != -1;
}

std::int32_t ListView::count_items() const {
  return static_cast<std::int32_t>(list_.size());
}

std::span<const std::unique_ptr<ListItem>> ListView::items() const {
  return list_;
}

void ListView::make_empty() {
  if (list_.empty()) {
    return;
  }

  if (deselect_all_except(-1, -1)) {
    notify_selection();
  }

  // an item the hook selected again leaves like the others, and the hook
  // learns of it last
  const bool selected_again =
      std::ranges::any_of(list_, [](const std::unique_ptr<ListItem>& item) {
        return item->is_selected();
      });
  list_.clear();
  // NewGUI: also when nothing in the range was selected
  first_selected_ = last_selected_ = -1;
  anchor_index_ = -1;

  if (window() != nullptr) {
    fixup_scroll_bar();
    invalidate();
  }

  if (selected_again) {
    notify_selection();
  }
}

bool ListView::is_empty() const { return list_.empty(); }

void ListView::do_for_each(
    const std::function<bool(ListItem* item)>& function) const {
  assert(function && "ListView::do_for_each() without a function");
  if (!function) {
    return;
  }

  // NewGUI: an index loop, as Haiku's BList::DoForEach(): the function
  // may add or remove items
  for (std::int32_t i = 0; i < count_items(); i++) {
    if (function(item_at(i))) {
      break;
    }
  }
}

void ListView::invalidate_item(std::int32_t /* index*/) {
  // NewGUI: views are redrawn whole
  invalidate();
}

void ListView::scroll_to(std::int32_t index) {
  index = std::max(index, 0);
  index = std::min(index, count_items() - 1);
  if (index < 0) {
    return;
  }

  const gfx::Rect item_frame = this->item_frame(index);
  const gfx::Rect bounds = this->bounds();
  if (item_frame.y0 < bounds.y0) {
    View::scroll_to({item_frame.x0, item_frame.y0});
  } else if (item_frame.y1 > bounds.y1) {
    View::scroll_to({0, item_frame.y1 - bounds.height()});
  }
}

void ListView::scroll_to_selection() {
  const std::int32_t selection = current_selection(0);
  if (selection < 0) {
    return;
  }

  const gfx::Rect item_frame = this->item_frame(selection);
  const gfx::Rect bounds = this->bounds();
  if (item_frame.y0 < bounds.y0 || item_frame.height() > bounds.height()) {
    scroll_by(0, item_frame.y0 - bounds.y0);
  } else if (item_frame.y1 > bounds.y1) {
    scroll_by(0, item_frame.y1 - bounds.y1);
  }
}

void ListView::select(std::int32_t index, bool extend) {
  if (do_select(index, extend)) {
    notify_selection();
  }
}

void ListView::select(std::int32_t start, std::int32_t finish, bool extend) {
  if (do_select(start, finish, extend)) {
    notify_selection();
  }
}

bool ListView::is_item_selected(std::int32_t index) const {
  ListItem* item = item_at(index);
  if (item != nullptr) {
    return item->is_selected();
  }

  return false;
}

std::int32_t ListView::current_selection(std::int32_t index) const {
  if (first_selected_ == -1) {
    return -1;
  }

  if (index == 0) {
    return first_selected_;
  }

  for (std::int32_t i = first_selected_; i <= last_selected_; i++) {
    if (item_at(i)->is_selected()) {
      if (index == 0) {
        return i;
      }

      index--;
    }
  }

  return -1;
}

std::expected<void, Error> ListView::invoke(const Message* message) {
  if (message == nullptr) {
    message = this->message();
  }
  if (message == nullptr) {
    return failure(ErrorCode::invalid_argument, "no message to send");
  }

  Message clone = *message;
  (void)clone.add_int64("when", Clock::get_default().now().count());
  (void)clone.add_pointer("source", this);

  if (selection_mode_ == ListViewType::single_selection) {
    (void)clone.add_int32("index", first_selected_);
  } else {
    if (first_selected_ >= 0) {
      for (std::int32_t i = first_selected_; i <= last_selected_; i++) {
        if (item_at(i)->is_selected()) {
          (void)clone.add_int32("index", i);
        }
      }
    }
  }

  return Invoker::invoke(&clone);
}

void ListView::deselect_all() {
  if (deselect_all_except(-1, -1)) {
    notify_selection();
  }
}

void ListView::deselect_except(std::int32_t except_from,
                               std::int32_t except_to) {
  if (except_from > except_to || except_from < 0 || except_to < 0) {
    return;
  }

  if (deselect_all_except(except_from, except_to)) {
    notify_selection();
  }
}

void ListView::deselect(std::int32_t index) {
  if (do_deselect(index)) {
    notify_selection();
  }
}

void ListView::selection_changed() {
  // Hook method to be implemented by subclasses
}

void ListView::sort_items(const ListItemCompare& compare) {
  assert(compare && "ListView::sort_items() without a compare function");
  if (!compare) {
    return;
  }

  if (deselect_all_except(-1, -1)) {
    notify_selection();
  }

  std::ranges::stable_sort(list_,
                           [compare](const std::unique_ptr<ListItem>& a,
                                     const std::unique_ptr<ListItem>& b) {
                             return compare(a.get(), b.get()) < 0;
                           });

  // selection_changed() may have selected items, which the sort has moved:
  // the range and the anchor are taken from the items
  update_selection_range();
  anchor_index_ = first_selected_;

  recalc_item_tops(0);
  invalidate();
}

bool ListView::swap_items(std::int32_t a, std::int32_t b) {
  MiscData data{.a = a, .b = b, .item = nullptr};
  return do_miscellaneous(MiscCode::swap, &data);
}

bool ListView::move_item(std::int32_t from, std::int32_t to) {
  MiscData data{.a = from, .b = to, .item = nullptr};
  return do_miscellaneous(MiscCode::move, &data);
}

std::unique_ptr<ListItem> ListView::replace_item(
    std::int32_t index, std::unique_ptr<ListItem> item) {
  MiscData data{.a = index, .b = 0, .item = std::move(item)};
  if (!do_miscellaneous(MiscCode::replace, &data)) {
    return nullptr;
  }
  return std::move(data.item);
}

gfx::Rect ListView::item_frame(std::int32_t index) const {
  gfx::Rect frame = bounds();
  if (index < 0 || index >= count_items()) {
    frame.y0 = 0;
    frame.y1 = 0;
  } else {
    ListItem* item = item_at(index);
    frame.y0 = item->top();
    frame.y1 = item->bottom() + 1;
  }
  return frame;
}

bool ListView::do_miscellaneous(MiscCode code, MiscData* data) {
  switch (code) {
    case MiscCode::no_op:
      break;

    case MiscCode::replace: {
      std::unique_ptr<ListItem> old =
          do_replace_item(data->a, std::move(data->item));
      if (old == nullptr) {
        return false;
      }
      data->item = std::move(old);
      return true;
    }

    case MiscCode::move:
      return do_move_item(data->a, data->b);

    case MiscCode::swap:
      return do_swap_items(data->a, data->b);
  }

  return false;
}

void ListView::draw_item(ListItem* item, look::DrawContext& context,
                         gfx::Rect item_rect, bool complete) {
  gfx::Color text_color{};
  if (!item->is_enabled()) {
    const compat::RgbColor text = compat::to_rgb_color(
        context.palette.get(look::ColorRole::list_item_text));
    compat::RgbColor disabled_color{};
    if (text.red + text.green + text.blue > 128 * 3) {
      disabled_color = compat::tint_color(text, look::darken2_tint);
    } else {
      disabled_color = compat::tint_color(text, look::lighten2_tint);
    }
    text_color = compat::to_color(disabled_color);
  } else {
    // NewGUI (18.17): as the look has it, selected or not, focused or not
    text_color = look().list_item_text_color(context.palette, row_flags(item),
                                             look_kind());
  }

  item->draw_item(this, context, item_rect, text_color, complete);
}

void ListView::set_sidebar(bool sidebar) {
  if (sidebar_ == sidebar) {
    return;
  }
  sidebar_ = sidebar;
  // the look may give the items another height and text inset
  if (window() != nullptr) {
    update_items();
  }
  invalidate();
}

bool ListView::is_sidebar() const { return sidebar_; }

look::ListKind ListView::look_kind() const {
  const bool outline = dynamic_cast<const OutlineListView*>(this) != nullptr;
  if (sidebar_) {
    return outline ? look::ListKind::sidebar_outline
                   : look::ListKind::sidebar_list;
  }
  return outline ? look::ListKind::outline : look::ListKind::list;
}

// NewGUI (18.17): \a item's state for the look: ControlState::activated when it
// is selected, focused while the list has the focus in the active window.
look::ControlStateFlags ListView::row_flags(const ListItem* item) const {
  look::ControlStateFlags flags;
  if (item->is_selected()) {
    flags |= look::ControlState::activated;
  }
  if (is_focus() && window() != nullptr && window()->is_active()) {
    flags |= look::ControlState::focused;
  }
  return flags;
}

void ListView::init_object(ListViewType type) {
  selection_mode_ = type;
  first_selected_ = -1;
  last_selected_ = -1;
  anchor_index_ = -1;
  scroll_view_ = nullptr;

  track_ = TrackData{.drag_start = {0, 0},
                     .item_index = -1,
                     .selected_click_count = 0,
                     .is_active = false,
                     .was_selected = false,
                     .last_click_time = std::nullopt,
                     .try_drag = false,
                     .is_dragging = false};

  set_view_color(look::ColorRole::list_background);
}

void ListView::fixup_scroll_bar() {
  widgets::ScrollBar* vert_scroller = scroll_bar(layout::Orientation::vertical);
  if (vert_scroller != nullptr) {
    const gfx::Rect bounds = this->bounds();
    const std::int32_t count = count_items();

    // NewGUI: the pixel count of all items
    float item_height = 0.0F;
    if (count > 0) {
      item_height = item_at(count - 1)->bottom() + 1;
    }

    if (bounds.height() >= item_height) {
      // no scrolling
      vert_scroller->set_range(0.0F, 0.0F);
      vert_scroller->set_value(0.0F);
    } else {
      vert_scroller->set_range(0.0F, item_height - bounds.height());
      vert_scroller->set_proportion(bounds.height() / item_height);
    }

    if (count != 0) {
      vert_scroller->set_steps(std::ceil(first_item()->height()),
                               bounds.height());
    }
  }

  widgets::ScrollBar* horizontal_scroller =
      scroll_bar(layout::Orientation::horizontal);
  if (horizontal_scroller != nullptr) {
    float w = 0.0F;
    get_preferred_size(&w, nullptr);
    const gfx::Rect scroll_bar_size = horizontal_scroller->bounds();

    if (w <= scroll_bar_size.width()) {
      // no scrolling
      horizontal_scroller->set_range(0.0F, 0.0F);
      horizontal_scroller->set_value(0.0F);
    } else {
      horizontal_scroller->set_range(0, w - scroll_bar_size.width());
      horizontal_scroller->set_proportion(scroll_bar_size.width() / w);
    }
  }
}

void ListView::invalidate_from(std::int32_t /* index*/) {
  // NewGUI: views are redrawn whole
  invalidate();
}

void ListView::update_items() {
  const text::TextSystem& text = text::TextSystem::get_default();
  for (std::int32_t i = 0; i < count_items(); i++) {
    item_at(i)->set_top((i > 0) ? item_at(i - 1)->bottom() + 1.0F : 0.0F);
    item_at(i)->update(this, text, own_font());
  }
}

bool ListView::do_select(std::int32_t index, bool extend) {
  if (index < 0 || index >= count_items()) {
    return false;
  }

  // NewGUI: a single selection list keeps one item selected; Haiku's
  // _Select() did not look at the list type (API consistency analysis
  // 2026-12-16T15-02-14, finding 30)
  if (selection_mode_ == ListViewType::single_selection) {
    extend = false;
  }

  bool changed = false;

  if (!extend && first_selected_ != -1) {
    changed = deselect_all_except(index, index);
  }

  anchor_index_ = index;

  ListItem* item = item_at(index);
  if (!item->is_enabled() || item->is_selected()) {
    // if the item is already selected, or can't be selected,
    // we're done here
    return changed;
  }

  // keep track of first and last selected item
  if (first_selected_ == -1) {
    // no previous selection
    first_selected_ = index;
    last_selected_ = index;
  } else if (index < first_selected_) {
    first_selected_ = index;
  } else if (index > last_selected_) {
    last_selected_ = index;
  }

  item->select();
  if (window() != nullptr) {
    invalidate_item(index);
  }

  return true;
}

bool ListView::do_select(std::int32_t from, std::int32_t to, bool extend) {
  if (to < from) {
    return false;
  }

  // NewGUI: within the list
  from = std::max(from, 0);
  to = std::min(to, count_items() - 1);
  if (to < from) {
    return false;
  }

  // NewGUI: a single selection list selects the first item of the range
  if (selection_mode_ == ListViewType::single_selection) {
    return do_select(from, false);
  }

  bool changed = false;

  if (first_selected_ != -1 && !extend) {
    changed = deselect_all_except(from, to);
  }

  for (std::int32_t i = from; i <= to; ++i) {
    ListItem* item = item_at(i);
    if (item != nullptr && !item->is_selected() && item->is_enabled()) {
      item->select();
      if (window() != nullptr) {
        invalidate_item(i);
      }
      changed = true;
    }
  }

  // NewGUI: the first and last item that are selected (Haiku took from
  // and to, even when disabled)
  update_selection_range();

  return changed;
}

bool ListView::do_deselect(std::int32_t index) {
  if (index < 0 || index >= count_items()) {
    return false;
  }

  ListItem* item = item_at(index);

  // NewGUI: an item that is not selected changes nothing, so nothing is
  // notified (Haiku notified for any valid index)
  if (item == nullptr || !item->is_selected()) {
    return false;
  }

  item->deselect();

  if (first_selected_ == index && last_selected_ == index) {
    first_selected_ = -1;
    last_selected_ = -1;
  } else {
    if (first_selected_ == index) {
      first_selected_ = calc_first_selected(index);
    }

    if (last_selected_ == index) {
      last_selected_ = calc_last_selected(index);
    }
  }

  if (window() != nullptr) {
    invalidate_item(index);
  }

  return true;
}

bool ListView::deselect_all_except(std::int32_t except_from,
                                   std::int32_t except_to) {
  if (first_selected_ == -1) {
    return false;
  }

  bool changed = false;

  for (std::int32_t index = first_selected_; index <= last_selected_; index++) {
    // don't deselect the items we shouldn't deselect
    if (except_from != -1 && except_from <= index && except_to >= index) {
      continue;
    }

    ListItem* item = item_at(index);
    if (item != nullptr && item->is_selected()) {
      item->deselect();
      invalidate_item(index);
      changed = true;
    }
  }

  if (!changed) {
    return false;
  }

  if (except_from != -1) {
    first_selected_ = calc_first_selected(except_from);
    last_selected_ = calc_last_selected(except_to);
  } else {
    first_selected_ = last_selected_ = -1;
  }

  return true;
}

std::int32_t ListView::calc_first_selected(std::int32_t after) const {
  if (after >= count_items()) {
    return -1;
  }

  const std::int32_t count = count_items();
  for (std::int32_t i = std::max(after, 0); i < count; i++) {
    if (item_at(i)->is_selected()) {
      return i;
    }
  }

  return -1;
}

std::int32_t ListView::calc_last_selected(std::int32_t before) const {
  if (before < 0) {
    return -1;
  }

  before = std::min(count_items() - 1, before);

  for (std::int32_t i = before; i >= 0; i--) {
    if (item_at(i)->is_selected()) {
      return i;
    }
  }

  return -1;
}

void ListView::update_selection_range() {
  first_selected_ = calc_first_selected(0);
  last_selected_ = calc_last_selected(count_items() - 1);
}

void ListView::notify_selection() {
  selection_changed();
  if (select_message_ != nullptr) {
    (void)invoke(select_message_.get());
  }
}

bool ListView::do_swap_items(std::int32_t a, std::int32_t b) {
  // remember frames of items before anything happens,
  // the tricky situation is when the two items have
  // a different height
  const gfx::Rect a_frame = item_frame(a);
  const gfx::Rect b_frame = item_frame(b);

  if (item_at(a) == nullptr || item_at(b) == nullptr) {
    return false;
  }

  std::swap(list_[static_cast<std::size_t>(a)],
            list_[static_cast<std::size_t>(b)]);

  if (a == b) {
    // nothing to do, but success nevertheless
    return true;
  }

  // track anchor item
  if (anchor_index_ == a) {
    anchor_index_ = b;
  } else if (anchor_index_ == b) {
    anchor_index_ = a;
  }

  // track selection
  // NOTE: this is only important if the selection status
  // of both items is not the same
  const std::int32_t first = std::min(a, b);
  const std::int32_t last = std::max(a, b);
  const bool selection_changed =
      item_at(a)->is_selected() != item_at(b)->is_selected();
  if (selection_changed) {
    // NewGUI: from the items (Haiku rescanned only beyond the range)
    update_selection_range();
  }

  item_at(a)->set_top(a_frame.y0);
  item_at(b)->set_top(b_frame.y0);

  // take care of invalidation
  if (a_frame.height() != b_frame.height()) {
    recalc_item_tops(first, last);
  }

  if (window() != nullptr) {
    invalidate();
  }

  // though the actually selected items stayed the same, the selection
  // has still changed; NewGUI: notified last, hook and message, as every
  // change of the selection (ADR-140); the hook may change the list
  if (selection_changed) {
    notify_selection();
  }

  return true;
}

bool ListView::do_move_item(std::int32_t from, std::int32_t to) {
  if (item_at(from) == nullptr || to < 0 || to >= count_items()) {
    return false;
  }

  std::unique_ptr<ListItem> moved =
      std::move(list_[static_cast<std::size_t>(from)]);
  list_.erase(list_.begin() + from);
  list_.insert(list_.begin() + to, std::move(moved));

  // track anchor item
  // NewGUI: also when the items between from and to shift
  if (anchor_index_ == from) {
    anchor_index_ = to;
  } else if (from < anchor_index_ && anchor_index_ <= to) {
    anchor_index_--;
  } else if (to <= anchor_index_ && anchor_index_ < from) {
    anchor_index_++;
  }

  // track selection
  // NewGUI: the selected items between from and to shift as well (Haiku
  // rescanned only when the moved item was selected)
  update_selection_range();
  const bool selection_changed = item_at(to)->is_selected();

  recalc_item_tops((to > from) ? from : to);

  // take care of invalidation
  if (window() != nullptr) {
    invalidate();
  }

  // though the actually selected items stayed the same, the selection has
  // still changed; NewGUI: notified last, hook and message (ADR-140)
  if (selection_changed) {
    notify_selection();
  }

  return true;
}

std::unique_ptr<ListItem> ListView::do_replace_item(
    std::int32_t index, std::unique_ptr<ListItem> item) {
  if (item == nullptr) {
    return nullptr;
  }

  ListItem* old = item_at(index);
  if (old == nullptr) {
    return nullptr;
  }

  const gfx::Rect frame = item_frame(index);

  const bool selection_changed = old->is_selected() != item->is_selected();

  // replace item
  std::unique_ptr<ListItem> replaced =
      std::move(list_[static_cast<std::size_t>(index)]);
  list_[static_cast<std::size_t>(index)] = std::move(item);
  if (window() != nullptr) {
    item_at(index)->update(this, text::TextSystem::get_default(), own_font());
  }

  // track selection; NewGUI: the old item comes back deselected, as from
  // remove_item() (API consistency analysis 2026-12-16T15-02-14, finding 35)
  if (replaced->is_selected()) {
    replaced->deselect();
  }
  if (selection_changed) {
    update_selection_range();
  }
  recalc_item_tops(index);

  const bool item_height_changed = frame != item_frame(index);

  // take care of invalidation
  if (window() != nullptr) {
    invalidate();
  }

  if (item_height_changed) {
    fixup_scroll_bar();
  }

  // NewGUI: notified last, hook and message, as every change of the
  // selection (ADR-140; Haiku called the hook only, before the layout)
  if (selection_changed) {
    notify_selection();
  }

  return replaced;
}

void ListView::recalc_item_tops(std::int32_t start, std::int32_t end) const {
  std::int32_t count = count_items();
  if ((start < 0) || (start >= count)) {
    return;
  }

  if (end >= 0) {
    count = end + 1;
  }

  float top = (start == 0) ? 0.0F : item_at(start - 1)->bottom() + 1.0F;

  for (std::int32_t i = start; i < count; i++) {
    ListItem* item = item_at(i);
    item->set_top(top);
    top += std::ceil(item->height());
  }
}

void ListView::do_selection(std::int32_t index) {
  ListItem* item = item_at(index);

  // don't alter selection if invalid item clicked
  if (index < 0 || item == nullptr) {
    return;
  }

  // deselect all items if disabled item clicked
  if (!item->is_enabled()) {
    deselect_all();
    return;
  }

  const ModifierFlags modifiers = this->modifiers();
  if (selection_mode_ == ListViewType::multiple_selection) {
    // multiple-selection list
    do_multiple_selection(index, *item, modifiers);
  } else {
    // single-selection list

    // toggle selection state
    if (modifiers.has(Modifier::command) && item->is_selected()) {
      deselect(index);
    } else {
      select(index);
    }
  }
}

// do_selection() in a multiple-selection list: Shift extends or contracts,
// Command toggles, a plain click selects.
void ListView::do_multiple_selection(std::int32_t index, const ListItem& item,
                                     ModifierFlags modifiers) {
  if (modifiers.has(Modifier::shift)) {
    if (index >= first_selected_ && index < last_selected_) {
      // clicked inside of selected items block, deselect all
      // except from the first selected index to item index
      deselect_except(first_selected_, index);
    } else {
      // extend or contract selection
      select(std::min(index, first_selected_ == -1 ? index : first_selected_),
             std::max(index, last_selected_));
    }
  } else if (modifiers.has(Modifier::command)) {
    // toggle selection state
    if (item.is_selected()) {
      deselect(index);
    } else {
      select(index, true);
    }
  } else if (track_.selected_click_count != 1) {
    select(index);  // eat a click on selected for drag and drop
  }
}

ModifierFlags ListView::modifiers() const {
  // Haiku's modifiers(): those of the event being handled
  const Message* current =
      window() != nullptr ? window()->current_message() : nullptr;
  return ModifierFlags::from_raw(static_cast<std::uint32_t>(
      current != nullptr ? current->get_int32("modifiers", 0) : 0));
}

namespace {

// The indices of the entries of list_view_properties that
// message_received() answers: they have to follow the order of the table.
constexpr std::int32_t count_items_entry = 0;
constexpr std::int32_t execute_items_entry = 1;
constexpr std::int32_t count_selection_entry = 2;
constexpr std::int32_t execute_selection_entry = 3;
constexpr std::int32_t get_selection_entry = 4;
constexpr std::int32_t set_selection_entry = 5;
constexpr std::int32_t set_whole_selection_entry = 6;

// Ported from Haiku: src/kits/interface/ListView.cpp (commit b1d497bb69),
// sProperties.
const std::vector<PropertyInfoEntry> list_view_properties = {
    {.name = "Item",
     .commands = {msg_count_properties},
     .specifiers = {direct_specifier},
     .usage = "Returns the number of BListItems currently in the list.",
     .extra_data = 0,
     .types = {TypeCode::int32}},
    {.name = "Item",
     .commands = {msg_execute_property},
     .specifiers = {index_specifier, reverse_index_specifier, range_specifier,
                    reverse_range_specifier},
     .usage =
         "Select and invoke the specified items, first removing any existing "
         "selection.",
     .extra_data = 0,
     .types = {}},
    {.name = "Selection",
     .commands = {msg_count_properties},
     .specifiers = {direct_specifier},
     .usage = "Returns int32 count of items in the selection.",
     .extra_data = 0,
     .types = {TypeCode::int32}},
    {.name = "Selection",
     .commands = {msg_execute_property},
     .specifiers = {direct_specifier},
     .usage = "Invoke items in selection.",
     .extra_data = 0,
     .types = {}},
    {.name = "Selection",
     .commands = {msg_get_property},
     .specifiers = {direct_specifier},
     .usage = "Returns int32 indices of all items in the selection.",
     .extra_data = 0,
     .types = {TypeCode::int32}},
    {.name = "Selection",
     .commands = {msg_set_property},
     .specifiers = {index_specifier, reverse_index_specifier, range_specifier,
                    reverse_range_specifier},
     .usage = "Extends current selection or deselects specified items. Boolean "
              "field "
              "\"data\" "
              "chooses selection or deselection.",
     .extra_data = 0,
     .types = {TypeCode::boolean}},
    {.name = "Selection",
     .commands = {msg_set_property},
     .specifiers = {direct_specifier},
     .usage = "Select or deselect all items in the selection. Boolean field "
              "\"data\" "
              "chooses "
              "selection or deselection.",
     .extra_data = 0,
     .types = {TypeCode::boolean}},
};

// The items an index or range specifier names: [first, last); empty if
// they are not all in the list (Haiku: B_BAD_INDEX).
std::pair<std::int32_t, std::int32_t> specified_items(const Message& specifier,
                                                      std::uint32_t form,
                                                      std::int32_t count) {
  const std::int32_t first =
      ngui::details::specified_index(specifier, form, count);
  if (form == index_specifier || form == reverse_index_specifier) {
    if (first < 0 || first >= count) {
      return {0, 0};
    }
    return {first, first + 1};
  }
  const std::int32_t range = specifier.get_int32("range", -1);
  // Haiku: beg >= 0 && beg <= end && end < CountItems(), with end =
  // beg + range; NewGUI: compared without computing end first, which
  // can overflow
  if (range < 0 || first < 0 || first >= count || range >= count - first) {
    return {0, 0};
  }
  return {first, first + range};
}

}  // namespace

// Scripting: selects the specified items and invokes them.
std::expected<void, Error> ListView::execute_specified_items(
    const Message& specifier, std::uint32_t form) {
  const auto bad_index = std::unexpected(
      Error{.code = ErrorCode::out_of_range, .message = "no such items"});
  const auto [first, end] = specified_items(specifier, form, count_items());
  if (first >= end) {
    return bad_index;
  }
  if (selection_mode_ != ListViewType::multiple_selection && end - first > 1) {
    return std::unexpected(
        Error{.code = ErrorCode::invalid_argument,
              .message = "a single selection list selects one item"});
  }
  select(first, end - 1, false);
  return invoke();
}

// Scripting: selects or deselects the specified items ("data").
std::expected<void, Error> ListView::set_specified_selection(
    const Message& message, const Message& specifier, std::uint32_t form) {
  const auto bad_index = std::unexpected(
      Error{.code = ErrorCode::out_of_range, .message = "no such items"});
  const auto select = message.find_bool("data");
  const auto [first, end] = specified_items(specifier, form, count_items());
  if (!select.has_value()) {
    return std::unexpected(select.error());
  }
  if (first >= end) {
    return bad_index;
  }
  if (*select) {
    this->select(first, end - 1,
                 selection_mode_ == ListViewType::multiple_selection);
  } else {
    for (std::int32_t i = first; i < end; i++) {
      deselect(i);
    }
  }
  return {};
}

// Scripting: selects or deselects all items ("data").
std::expected<void, Error> ListView::set_whole_selection(
    const Message& message) {
  const auto select = message.find_bool("data");
  if (!select.has_value()) {
    return std::unexpected(select.error());
  }
  if (*select) {
    this->select(0, this->count_items() - 1, false);
  } else {
    deselect_all();
  }
  return {};
}

void ListView::message_received(Message* message) {
  // Ported from Haiku: src/kits/interface/ListView.cpp (commit b1d497bb69).
  const auto specifier =
      message->has_specifiers()
          ? message->get_current_specifier()
          : std::expected<Specifier, Error>(std::unexpected(
                Error{.code = ErrorCode::bad_script_syntax, .message = ""}));
  const std::int32_t match =
      specifier.has_value()
          ? PropertyInfo(list_view_properties)
                .find_match(*message, specifier->index, specifier->form,
                            specifier->property)
          : -1;
  if (match < 0) {
    View::message_received(message);
    return;
  }
  Message reply(msg_reply);
  std::expected<void, Error> result;
  switch (match) {
    case count_items_entry:
      result = reply.add_int32("result", count_items());
      break;
    case execute_items_entry:
      result = execute_specified_items(specifier->specifier, specifier->form);
      break;
    case count_selection_entry: {
      std::int32_t count = 0;
      for (std::int32_t i = 0; i < count_items(); i++) {
        count += item_at(i)->is_selected() ? 1 : 0;
      }
      result = reply.add_int32("result", count);
      break;
    }
    case execute_selection_entry:
      result = invoke();
      break;
    case get_selection_entry:
      for (std::int32_t i = 0; result.has_value() && i < count_items(); i++) {
        if (item_at(i)->is_selected()) {
          result = reply.add_int32("result", i);
        }
      }
      break;
    case set_selection_entry:
      result = set_specified_selection(*message, specifier->specifier,
                                       specifier->form);
      break;
    case set_whole_selection_entry:
      result = set_whole_selection(*message);
      break;
    default:
      break;
  }
  ngui::details::send_scripting_reply(*message, std::move(reply), result);
}

Handler* ListView::resolve_specifier(Message* message, std::int32_t index,
                                     const Message& specifier,
                                     std::uint32_t form,
                                     std::string_view property) {
  if (PropertyInfo(list_view_properties)
          .find_match(*message, 0, form, property) >= 0) {
    return this;
  }
  return View::resolve_specifier(message, index, specifier, form, property);
}

std::expected<void, Error> ListView::get_supported_suites(Message* data) {
  if (data == nullptr) {
    return failure(ErrorCode::invalid_argument, "no message for the suites");
  }
  if (auto added = data->add_string("suites", "suite/vnd.Be-list-view");
      !added) {
    return added;
  }
  if (auto added = data->add_message(
          "messages", PropertyInfo(list_view_properties).to_message());
      !added) {
    return added;
  }
  return View::get_supported_suites(data);
}

void ListView::get_accessible_info(accessibility::AccessibleInfo* info) const {
  View::get_accessible_info(info);
  if (info != nullptr) {
    info->role = accessibility::AccessibleRole::list;
  }
}

void ListView::get_accessible_items(
    std::vector<accessibility::AccessibleItem>* items) const {
  if (items == nullptr) {
    return;
  }
  for (std::int32_t i = 0; i < count_items(); i++) {
    const ListItem* item = item_at(i);
    accessibility::AccessibleItem entry;
    entry.info.role = accessibility::AccessibleRole::list_item;
    if (const auto* text = dynamic_cast<const StringItem*>(item)) {
      entry.info.name = text->text();
    }
    if (is_item_selected(i)) {
      entry.info.states |= accessibility::AccessibleState::selected;
    }
    if (!item->is_enabled()) {
      entry.info.states |= accessibility::AccessibleState::disabled;
    } else {
      entry.info.actions |= accessibility::AccessibleAction::click;
    }
    entry.frame = item_frame(i);
    items->push_back(std::move(entry));
  }
}

std::expected<void, Error> ListView::perform_accessible_item_action(
    std::int32_t index, accessibility::AccessibleAction action,
    const Message& data) {
  if (index < 0 || index >= count_items()) {
    return failure(ErrorCode::not_found, "no such item");
  }
  if (action != accessibility::AccessibleAction::click) {
    return View::perform_accessible_item_action(index, action, data);
  }
  if (!item_at(index)->is_enabled()) {
    return failure(ErrorCode::not_supported, "the item is disabled");
  }
  select(index);
  scroll_to_selection();
  return {};
}

}  // namespace ngui::widgets
