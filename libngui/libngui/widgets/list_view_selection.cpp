/*
 * Copyright 2001-2015 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/ListView.cpp (commit b1d497bb69), the
 * part of ListView that handles the selection and invocation, looking up,
 * scrolling to, sorting, swapping and moving items, and the internals of
 * selection and item order.
 *
 * The rest of the class is in list_view.cpp, whose header lists the changes to
 * the original; each is marked with "NewGUI:" in the code.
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
#include <libngui/widgets/list_view.hpp>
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
  return current != nullptr ? modifiers_of(*current) : ModifierFlags{};
}

}  // namespace ngui::widgets
