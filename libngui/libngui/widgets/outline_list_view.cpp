// SPDX-FileCopyrightText: 2001-2015 Haiku, Inc. All rights reserved.
// SPDX-FileCopyrightText: 2026 The NewGUI Authors
// SPDX-FileContributor: Axel Dörfler <axeld@pinc-software.de>
// SPDX-FileContributor: Rene Gollent <rene@gollent.com>
// SPDX-FileContributor: Philippe Saint-Pierre <stpere@gmail.com>
// SPDX-FileContributor: John Scipione <jscipione@gmail.com>
//
// SPDX-License-Identifier: MIT

// Ported from Haiku: src/kits/interface/OutlineListView.cpp (commit
// b1d497bb69), without archiving and scripting. NewGUI:
// - The ListView owns every item, the hidden ones, too; expanding and
//   collapsing changes only which of them its list shows.
// - The first and last selected index are taken from the items
//   (ListView::update_selection_range()) after expanding, collapsing,
//   swapping and sorting.
// - Expanding a hidden item only marks it expanded (Haiku inserted its
//   subitems at the top of the visible list).
// - Sorting reorders the full list block by block (Haiku: a temporary
//   tree of BLists) and the visible items by their place in it.
// - The latch is Haiku's size: the plain font's size plus one pixel; the
//   item is drawn from its inclusive right edge on, as in Haiku.

#include <libngui/widgets/outline_list_view.hpp>

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/private/view_private.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/list_item.hpp>
#include <libngui/widgets/list_view.hpp>

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace ngui::widgets {

namespace {

// Turns A M B, the ranges [a, a_end), [a_end, b) and [b, b_end), into B M A.
template <typename T>
void swap_blocks(std::vector<T>& list, std::size_t a, std::size_t a_end,
                 std::size_t b, std::size_t b_end) {
  const auto begin = list.begin();
  const auto a_size = static_cast<std::ptrdiff_t>(a_end - a);
  const auto b_size = static_cast<std::ptrdiff_t>(b_end - b);
  const auto first = begin + static_cast<std::ptrdiff_t>(a);
  // A M B -> B A M
  std::rotate(first, begin + static_cast<std::ptrdiff_t>(b),
              begin + static_cast<std::ptrdiff_t>(b_end));
  // B A M -> B M A
  std::rotate(first + b_size, first + b_size + a_size,
              begin + static_cast<std::ptrdiff_t>(b_end));
}

}  // namespace

OutlineListView::OutlineListView(gfx::Rect frame, std::string_view name,
                                 ListViewType type, ResizingMode resizing_mode,
                                 ViewFlags flags)
    : ListView(frame, name, type, resizing_mode, flags) {}

OutlineListView::OutlineListView(std::string_view name, ListViewType type,
                                 ViewFlags flags)
    : ListView(name, type, flags) {}

void OutlineListView::mouse_down(gfx::Point where) {
  // the hook of the view that had the focus may destroy this one or take it
  // out (ADR-150)
  const ngui::details::ViewWatch watch(this);
  make_focus();
  if (watch.left_window()) {
    return;
  }

  const std::int32_t index = index_of(where);
  if (index != -1) {
    ListItem* item = item_at(index);

    if (item->has_subitems_ &&
        latch_rect(item_frame(index), static_cast<std::int32_t>(item->level_))
            .contains(where)) {
      if (item->is_expanded()) {
        collapse(item);
      } else {
        expand(item);
      }
    } else {
      ListView::mouse_down(where);
    }
  }
}

void OutlineListView::key_down(std::string_view bytes) {
  if (bytes.size() == 1) {
    const std::int32_t current_sel = current_selection();
    switch (bytes[0]) {
      case keys::right_arrow:
        on_right_arrow(current_sel);
        return;

      case keys::left_arrow:
        on_left_arrow(current_sel);
        return;

      default:
        break;
    }
  }

  ListView::key_down(bytes);
}

// The right arrow: expands the selected item, else selects its first
// subitem.
void OutlineListView::on_right_arrow(std::int32_t current_sel) {
  ListItem* item = item_at(current_sel);
  if (item != nullptr && item->has_subitems_) {
    if (!item->is_expanded()) {
      expand(item);
    } else {
      select(current_sel + 1);
      scroll_to_selection();
    }
  }
}

// The left arrow: collapses the selected item, else selects its superitem.
void OutlineListView::on_left_arrow(std::int32_t current_sel) {
  ListItem* item = item_at(current_sel);
  if (item != nullptr) {
    if (item->has_subitems_ && item->is_expanded()) {
      collapse(item);
    } else {
      item = superitem(item);
      if (item != nullptr) {
        select(index_of(item));
        scroll_to_selection();
      }
    }
  }
}

bool OutlineListView::add_under(std::unique_ptr<ListItem> item,
                                ListItem* super_item) {
  if (super_item == nullptr) {
    return add_item(std::move(item));
  }
  if (item == nullptr) {
    return false;
  }

  const std::int32_t super_index = full_list_index_of(super_item);
  if (super_index < 0) {
    return false;
  }

  ListItem* added = item.get();
  full_list_.insert(full_list_.begin() + super_index + 1, added);

  added->level_ = super_item->outline_level() + 1;
  super_item->has_subitems_ = true;

  // NewGUI: as the first subitem it becomes the superitem of deeper
  // subitems that follow
  const ListItem* next = full_list_item_at(super_index + 2);
  if (next != nullptr && next->level_ > added->level_) {
    added->set_item_visible(false);
    (void)own(std::move(item));
    restructure();
    return true;
  }

  if (super_item->is_item_visible() && super_item->is_expanded()) {
    added->set_item_visible(true);

    const std::int32_t index = ListView::index_of(super_item);

    (void)ListView::add_item(std::move(item), index + 1);
    invalidate();
  } else {
    added->set_item_visible(false);
    (void)own(std::move(item));
  }

  return true;
}

bool OutlineListView::add_item(std::unique_ptr<ListItem> item) {
  return add_item(std::move(item), full_list_count_items());
}

bool OutlineListView::add_item(std::unique_ptr<ListItem> item,
                               std::int32_t full_list_index) {
  // NewGUI: an index out of range is refused, as ListView::add_item()
  // refuses it (ADR-138); Haiku clamped it here only
  if (item == nullptr || full_list_index < 0 ||
      full_list_index > full_list_count_items()) {
    return false;
  }

  ListItem* added = item.get();
  full_list_.insert(full_list_.begin() + full_list_index, added);

  // NewGUI: inserted before deeper items, it becomes their superitem;
  // what is visible and which items have subitems is worked out anew
  const ListItem* next = full_list_item_at(full_list_index + 1);
  if (next != nullptr && next->level_ > added->level_) {
    added->set_item_visible(false);
    (void)own(std::move(item));
    restructure();
    return true;
  }

  if (added->level_ > 0) {
    ListItem* super = superitem_for_index(full_list_index, added->level_);
    if (super != nullptr) {
      const bool had_subitems = super->has_subitems_;
      super->has_subitems_ = true;

      if (!super->is_item_visible() || !super->is_expanded()) {
        added->set_item_visible(false);
        (void)own(std::move(item));
        return true;
      }

      if (!had_subitems) {
        invalidate();
      }
    }
  }

  added->set_item_visible(true);

  const std::int32_t list_index = find_previous_visible_index(full_list_index);
  const std::int32_t index =
      list_index < 0 ? 0 : index_of(full_list_item_at(list_index)) + 1;
  if (!ListView::add_item(std::move(item), index)) {
    full_list_.erase(full_list_.begin() + full_list_index);
    return false;
  }

  return true;
}

bool OutlineListView::add_list(std::vector<std::unique_ptr<ListItem>> items) {
  return add_list(std::move(items), full_list_count_items());
}

bool OutlineListView::add_list(std::vector<std::unique_ptr<ListItem>> items,
                               std::int32_t full_list_index) {
  // NewGUI: all or nothing, as ListView::add_list() (ADR-138); Haiku
  // stopped at the first item it could not add, and a skipped nullptr
  // still took a position
  if (full_list_index < 0 || full_list_index > full_list_count_items() ||
      std::ranges::any_of(items, [](const std::unique_ptr<ListItem>& item) {
        return item == nullptr;
      })) {
    return false;
  }

  for (std::size_t i = 0; i < items.size(); i++) {
    (void)add_item(std::move(items[i]),
                   full_list_index + static_cast<std::int32_t>(i));
  }

  return true;
}

std::unique_ptr<ListItem> OutlineListView::remove_item(ListItem* item) {
  return take_item(item, full_list_index_of(item));
}

std::unique_ptr<ListItem> OutlineListView::remove_item(
    std::int32_t full_list_index) {
  return take_item(full_list_item_at(full_list_index), full_list_index);
}

bool OutlineListView::remove_items(std::int32_t full_list_index,
                                   std::int32_t count) {
  if (full_list_index >= full_list_count_items()) {
    full_list_index = -1;
  }
  // NewGUI: a negative count is refused, as by ListView::remove_items()
  if (full_list_index < 0 || count < 0) {
    return false;
  }

  // one by one, each with its own update of the list (as in Haiku): slow
  // for many items
  while (count-- > 0 && full_list_index < full_list_count_items()) {
    (void)OutlineListView::remove_item(full_list_index);
  }

  return true;
}

ListItem* OutlineListView::full_list_item_at(std::int32_t full_list_index) {
  if (full_list_index < 0 || full_list_index >= full_list_count_items()) {
    return nullptr;
  }
  return full_list_[static_cast<std::size_t>(full_list_index)];
}

const ListItem* OutlineListView::full_list_item_at(
    std::int32_t full_list_index) const {
  if (full_list_index < 0 || full_list_index >= full_list_count_items()) {
    return nullptr;
  }
  return full_list_[static_cast<std::size_t>(full_list_index)];
}

std::int32_t OutlineListView::full_list_index_of(gfx::Point where) const {
  const std::int32_t index = ListView::index_of(where);
  if (index >= 0) {
    return to_full_list_index(index);
  }
  return index;
}

std::int32_t OutlineListView::full_list_index_of(const ListItem* item) const {
  const auto found = std::ranges::find(full_list_, item);
  if (item == nullptr || found == full_list_.end()) {
    return -1;
  }
  return static_cast<std::int32_t>(found - full_list_.begin());
}

ListItem* OutlineListView::full_list_first_item() {
  return full_list_.empty() ? nullptr : full_list_.front();
}

const ListItem* OutlineListView::full_list_first_item() const {
  return full_list_.empty() ? nullptr : full_list_.front();
}

ListItem* OutlineListView::full_list_last_item() {
  return full_list_.empty() ? nullptr : full_list_.back();
}

const ListItem* OutlineListView::full_list_last_item() const {
  return full_list_.empty() ? nullptr : full_list_.back();
}

bool OutlineListView::full_list_has_item(const ListItem* item) const {
  return full_list_index_of(item) != -1;
}

std::int32_t OutlineListView::full_list_count_items() const {
  return static_cast<std::int32_t>(full_list_.size());
}

std::int32_t OutlineListView::full_list_current_selection(
    std::int32_t index) const {
  const std::int32_t i = ListView::current_selection(index);

  const ListItem* item = ListView::item_at(i);
  if (item != nullptr) {
    return full_list_index_of(item);
  }

  return -1;
}

void OutlineListView::make_empty() {
  // NewGUI: the selection is notified last (ADR-140), when both the full list
  // and the visible one are empty; without a selection the base says nothing
  const bool deselected = deselect_all_except(-1, -1);
  full_list_.clear();
  ListView::make_empty();
  if (deselected) {
    notify_selection();
  }
}

bool OutlineListView::full_list_is_empty() const { return full_list_.empty(); }

void OutlineListView::full_list_do_for_each(
    const std::function<bool(ListItem* item)>& function) {
  assert(function &&
         "OutlineListView::full_list_do_for_each() without a function");
  if (!function) {
    return;
  }

  // NewGUI: an index loop, as Haiku's BList::DoForEach(): the function
  // may add or remove items
  for (std::int32_t i = 0; i < full_list_count_items(); i++) {
    if (function(full_list_item_at(i))) {
      break;
    }
  }
}

void OutlineListView::full_list_do_for_each(
    const std::function<bool(const ListItem* item)>& function) const {
  assert(function &&
         "OutlineListView::full_list_do_for_each() without a function");
  if (!function) {
    return;
  }

  // NewGUI: an index loop, as Haiku's BList::DoForEach(): the function
  // may add or remove items
  for (std::int32_t i = 0; i < full_list_count_items(); i++) {
    if (function(full_list_item_at(i))) {
      break;
    }
  }
}

ListItem* OutlineListView::superitem(const ListItem* item) {
  const std::int32_t index = full_list_index_of(item);
  if (index == -1) {
    return nullptr;
  }

  return superitem_for_index(index, item->outline_level());
}

const ListItem* OutlineListView::superitem(const ListItem* item) const {
  const std::int32_t index = full_list_index_of(item);
  if (index == -1) {
    return nullptr;
  }

  return superitem_for_index(index, item->outline_level());
}

void OutlineListView::expand(ListItem* item) { expand_or_collapse(item, true); }

void OutlineListView::collapse(ListItem* item) {
  expand_or_collapse(item, false);
}

bool OutlineListView::is_expanded(std::int32_t full_list_index) const {
  const ListItem* item = full_list_item_at(full_list_index);
  if (item == nullptr) {
    return false;
  }

  return item->is_expanded();
}

void OutlineListView::get_preferred_size(float* width, float* height) {
  const std::int32_t count = count_items();

  if (count > 0) {
    const text::TextSystem& text = text::TextSystem::get_default();
    float max_width = 0.0F;
    for (std::int32_t i = 0; i < count; i++) {
      // The item itself does not take his outline_level into account, so
      // we must make up for that. Also add space for the latch.
      const float item_width =
          item_at(i)->width() + text.font_size(text::FontRole::plain) +
          (static_cast<float>(item_at(i)->outline_level() + 1) *
           look().default_item_spacing(text));
      max_width = std::max(item_width, max_width);
    }

    if (width != nullptr) {
      *width = max_width;
    }
    if (height != nullptr) {
      *height = item_at(count - 1)->bottom() + 1;
    }
  } else {
    // NOLINTNEXTLINE(bugprone-parent-virtual-call): past ListView, as in Haiku
    View::get_preferred_size(width, height);
  }
}

void OutlineListView::sort_items(const ListItemCompare& compare) {
  full_list_sort_items(compare);
}

void OutlineListView::full_list_sort_items(const ListItemCompare& compare) {
  sort_items_under(nullptr, false, compare);
}

void OutlineListView::sort_items_under(ListItem* super_item,
                                       bool one_level_only,
                                       const ListItemCompare& compare) {
  assert(compare &&
         "OutlineListView::sort_items_under() without a compare function");
  if (!compare) {
    return;
  }

  std::int32_t begin = 0;
  std::int32_t end = full_list_count_items();
  if (super_item != nullptr) {
    const std::int32_t super_index = full_list_index_of(super_item);
    if (super_index < 0) {
      return;
    }
    begin = super_index + 1;
    end = subtree_end(super_index);
  }

  // NewGUI: the selection changed if the visible indices of the selected
  // items change, as for a swap; Haiku did not notify
  const std::vector<std::int32_t> selected_before = selected_visible_indices();

  sort_range(begin, end, one_level_only, compare);

  // NewGUI: with levels that skip, an item can end up below a collapsed
  // one, so the structure is worked out anew
  restructure(&selected_before);
}

std::int32_t OutlineListView::count_items_under(const ListItem* super_item,
                                                bool one_level_only) const {
  std::int32_t i = 0;
  std::uint32_t base_level = 0;
  if (!items_under_setup(super_item, i, base_level)) {
    return 0;
  }

  std::int32_t count = 0;
  for (; i < full_list_count_items(); i++) {
    const ListItem* item = full_list_item_at(i);

    // If we jump out of the subtree, return count
    if (item->level_ < base_level) {
      return count;
    }

    // If we are in the right level, increment count
    if (!one_level_only || item->level_ == base_level) {
      count++;
    }
  }

  return count;
}

ListItem* OutlineListView::each_item_under(
    ListItem* super_item, bool one_level_only,
    const std::function<ListItem*(ListItem* item)>& function) {
  assert(function && "OutlineListView::each_item_under() without a function");
  if (!function) {
    return nullptr;
  }

  std::int32_t i = 0;
  std::uint32_t base_level = 0;
  if (!items_under_setup(super_item, i, base_level)) {
    return nullptr;
  }

  while (i < full_list_count_items()) {
    ListItem* item = full_list_item_at(i);

    // If we jump out of the subtree, return nullptr
    if (item->level_ < base_level) {
      return nullptr;
    }

    // If we are in the right level, call the function
    if (!one_level_only || item->level_ == base_level) {
      item = function(item);
      if (item != nullptr) {
        return item;
      }
    }

    i++;
  }

  return nullptr;
}

ListItem* OutlineListView::item_under_at(const ListItem* super_item,
                                         bool one_level_only,
                                         std::int32_t index) {
  return full_list_item_at(index_under(super_item, one_level_only, index));
}

const ListItem* OutlineListView::item_under_at(const ListItem* super_item,
                                               bool one_level_only,
                                               std::int32_t index) const {
  return full_list_item_at(index_under(super_item, one_level_only, index));
}

// The full list index of the \a index-th subitem of \a super_item, or -1.
std::int32_t OutlineListView::index_under(const ListItem* super_item,
                                          bool one_level_only,
                                          std::int32_t index) const {
  std::int32_t i = 0;
  std::uint32_t base_level = 0;
  if (!items_under_setup(super_item, i, base_level)) {
    return -1;
  }

  while (i < full_list_count_items()) {
    const ListItem* item = full_list_item_at(i);

    // If we jump out of the subtree, return -1
    if (item->level_ < base_level) {
      return -1;
    }

    // If we are in the right level, check the index
    if (!one_level_only || item->level_ == base_level) {
      if (index == 0) {
        return i;
      }

      index--;
    }

    i++;
  }

  return -1;
}

bool OutlineListView::do_move_item(std::int32_t /* from*/,
                                   std::int32_t /* to*/) {
  // NewGUI: moving among the visible items would tear the tree
  return false;
}

std::unique_ptr<ListItem> OutlineListView::do_replace_item(
    std::int32_t index, std::unique_ptr<ListItem> item) {
  // NewGUI: the new item takes the old one's place in the tree
  ListItem* old = item_at(index);
  ListItem* replacement = item.get();
  if (old == nullptr || replacement == nullptr) {
    return nullptr;
  }

  const auto full_list_index =
      static_cast<std::size_t>(full_list_index_of(old));
  replacement->level_ = old->level_;
  replacement->has_subitems_ = old->has_subitems_;
  replacement->expanded_ = old->expanded_;
  replacement->set_item_visible(true);
  // in the full list first: the base runs selection_changed(),
  // which may change the outline
  full_list_[full_list_index] = replacement;
  std::unique_ptr<ListItem> replaced =
      ListView::do_replace_item(index, std::move(item));
  if (replaced == nullptr) {
    full_list_[full_list_index] = old;
    return nullptr;
  }

  replaced->has_subitems_ = false;
  return replaced;
}

void OutlineListView::expand_or_collapse(ListItem* item, bool expand) {
  if (item == nullptr || item->is_expanded() == expand ||
      !full_list_has_item(item)) {
    return;
  }

  item->expanded_ = expand;

  // NewGUI: the subitems of a hidden item stay hidden
  if (!item->is_item_visible()) {
    return;
  }

  const std::uint32_t level = item->level_;
  const std::int32_t full_list_index = full_list_index_of(item);
  const std::int32_t end = subtree_end(full_list_index);

  bool selection_changed = false;
  if (expand) {
    show_subitems(item, full_list_index, end);
  } else {
    selection_changed = hide_subitems(item, level);
  }

  // NewGUI: the selection is notified last, when the scroll range is right
  // too (ADR-140)
  invalidate();
  fixup_scroll_bar();
  if (selection_changed) {
    notify_selection();
  }
}

// expand_or_collapse(): shows the subitems of \a item, which are at
// [full_list_index + 1, end) of the full list, except those of collapsed
// subitems.
void OutlineListView::show_subitems(ListItem* item,
                                    std::int32_t full_list_index,
                                    std::int32_t end) {
  const std::int32_t start_index = index_of(item) + 1;
  std::int32_t index = start_index;
  const text::TextSystem& text = text::TextSystem::get_default();

  std::int32_t i = full_list_index + 1;
  while (i < end) {
    ListItem* sub_item = full_list_item_at(i);

    if (!sub_item->is_item_visible()) {
      list_.insert(list_.begin() + index++, sub_item);
      sub_item->set_item_visible(true);
      if (window() != nullptr) {
        sub_item->update(this, text, own_font());
      }
    }

    // skip the subitems of a collapsed subitem
    if (sub_item->has_subitems() && !sub_item->is_expanded()) {
      i = subtree_end(i);
    } else {
      i++;
    }
  }

  const std::int32_t count = index - start_index;
  if (anchor_index_ >= start_index) {
    anchor_index_ += count;
  }

  recalc_item_tops(start_index);
  update_selection_range();
}

// expand_or_collapse(): hides the visible subitems of \a item, those below
// it deeper than \a level. True if the selection changed, which the caller
// notifies.
bool OutlineListView::hide_subitems(ListItem* item, std::uint32_t level) {
  const std::int32_t index = index_of(item);
  std::int32_t count = 0;
  bool selection_changed = false;

  // the visible subitems follow the item
  while (index + 1 < count_items() && item_at(index + 1)->level_ > level) {
    ListItem* sub_item = item_at(index + 1);
    list_.erase(list_.begin() + index + 1);
    sub_item->set_item_visible(false);
    if (sub_item->is_selected()) {
      selection_changed = true;
      sub_item->deselect();
    }
    count++;
  }

  if (anchor_index_ > index + count) {
    anchor_index_ -= count;
  } else if (anchor_index_ > index) {
    anchor_index_ = index;
  }

  recalc_item_tops(index);
  update_selection_range();

  // A hidden selected subitem passes its selection to the item.
  if (selection_changed) {
    (void)do_select(index, true);
  }
  return selection_changed;
}

gfx::Rect OutlineListView::latch_rect(gfx::Rect item_rect,
                                      std::int32_t level) const {
  // NewGUI (18.17): where the look places it, by default Haiku's
  return look()
      .outline_row(text::TextSystem::get_default(), item_rect, level,
                   look_kind())
      .latch;
}

void OutlineListView::draw_latch(look::DrawContext& context,
                                 gfx::Rect item_rect, std::int32_t level,
                                 bool collapsed, bool /* highlighted*/,
                                 bool /* mis_tracked*/) {
  // NewGUI (18.17): the look's latch of the kind of list, by default
  // Haiku's arrow
  const gfx::Rect latch_rect = this->latch_rect(item_rect, level);
  const look::ControlLook& look = this->look();
  const look::ListKind kind = look_kind();
  const gfx::Color base =
      look.list_background(context.palette, kind)
          .value_or(context.palette.get(look::ColorRole::panel_background));
  look.draw_list_latch(context, latch_rect, base, !collapsed, {}, kind);
}

void OutlineListView::draw_item(ListItem* item, look::DrawContext& context,
                                gfx::Rect item_rect, bool complete) {
  const auto level = static_cast<std::int32_t>(item->level_);
  if (item->has_subitems_) {
    draw_latch(context, item_rect, level, !item->is_expanded(),
               item->is_selected() || complete, false);
  }

  // NewGUI (18.17): where the look begins the item; Haiku's moved the left
  // edge to the latch's inclusive right edge
  item_rect.x0 = look()
                     .outline_row(text::TextSystem::get_default(), item_rect,
                                  level, look_kind())
                     .content_left;
  ListView::draw_item(item, context, item_rect, complete);
}

std::int32_t OutlineListView::to_full_list_index(std::int32_t index) const {
  const ListItem* item = item_at(index);

  if (item == nullptr) {
    return -1;
  }

  return full_list_index_of(item);
}

bool OutlineListView::do_swap_items(std::int32_t first, std::int32_t second) {
  if (first < 0 || first >= count_items()) {
    return false;
  }
  if (second < 0 || second >= count_items()) {
    return false;
  }
  // an index out of range is refused first, as ListView's swap refuses it
  if (first == second) {
    return true;
  }

  const std::int32_t first_index = std::min(first, second);
  const std::int32_t second_index = std::max(first, second);
  const ListItem* first_item = item_at(first_index);
  const ListItem* second_item = item_at(second_index);

  // NewGUI: siblings only, of the same level
  if (superitem(first_item) != superitem(second_item) ||
      first_item->level_ != second_item->level_) {
    return false;
  }

  // the full list: each item with all its subitems
  const std::int32_t full_first = full_list_index_of(first_item);
  const std::int32_t full_second = full_list_index_of(second_item);
  swap_blocks(full_list_, static_cast<std::size_t>(full_first),
              static_cast<std::size_t>(subtree_end(full_first)),
              static_cast<std::size_t>(full_second),
              static_cast<std::size_t>(subtree_end(full_second)));

  // the visible list: each item with its visible subitems
  const auto visible_end = [this](std::int32_t index) {
    const std::uint32_t level = item_at(index)->level_;
    std::int32_t end = index + 1;
    while (end < count_items() && item_at(end)->level_ > level) {
      end++;
    }
    return static_cast<std::size_t>(end);
  };
  const std::size_t first_end = visible_end(first_index);
  const std::size_t second_end = visible_end(second_index);
  // NewGUI: the selection changed if a selected visible item gets another
  // index: one in either block or, when the blocks differ in size, between
  // them. It is notified last, hook and message, as ListView's swap does
  // (ADR-140); Haiku did not notify.
  const auto range_end = static_cast<std::int32_t>(second_end);
  const auto selected_indices = [this, first_index, range_end] {
    std::vector<std::int32_t> indices;
    for (std::int32_t i = first_index; i < range_end; i++) {
      if (item_at(i)->is_selected()) {
        indices.push_back(i);
      }
    }
    return indices;
  };
  const std::vector<std::int32_t> selected_before = selected_indices();
  swap_blocks(list_, static_cast<std::size_t>(first_index), first_end,
              static_cast<std::size_t>(second_index), second_end);
  const bool selection_changed = selected_indices() != selected_before;

  recalc_item_tops(first_index);
  update_selection_range();
  invalidate();
  if (selection_changed) {
    notify_selection();
  }
  return true;
}

std::int32_t OutlineListView::subtree_end(std::int32_t full_list_index) const {
  const std::uint32_t level =
      full_list_[static_cast<std::size_t>(full_list_index)]->level_;
  std::int32_t end = full_list_index + 1;
  while (end < full_list_count_items() &&
         full_list_item_at(end)->level_ > level) {
    end++;
  }
  return end;
}

void OutlineListView::sort_range(std::int32_t begin, std::int32_t end,
                                 bool one_level_only,
                                 const ListItemCompare& compare) {
  // NewGUI: the size of each item's subtree within the range, worked out
  // once (sorting keeps subtrees whole), and the ranges still to sort on
  // a stack of their own, not by recursion: deep outlines must neither
  // exhaust the stack nor be walked once per level
  std::unordered_map<const ListItem*, std::int32_t> subtree_size;
  std::vector<std::int32_t> open;
  for (std::int32_t i = begin; i < end; i++) {
    const std::uint32_t level = full_list_item_at(i)->level_;
    while (!open.empty() && full_list_item_at(open.back())->level_ >= level) {
      subtree_size.emplace(full_list_item_at(open.back()), i - open.back());
      open.pop_back();
    }
    open.push_back(i);
  }
  for (const std::int32_t index : open) {
    subtree_size.emplace(full_list_item_at(index), end - index);
  }

  // the blocks of a range: an item with its subitems
  struct Block {
    std::int32_t begin;
    std::int32_t end;
  };
  std::vector<Block> ranges = {{.begin = begin, .end = end}};
  std::vector<Block> blocks;
  std::vector<ListItem*> sorted;
  while (!ranges.empty()) {
    const Block range = ranges.back();
    ranges.pop_back();

    blocks.clear();
    for (std::int32_t i = range.begin; i < range.end;) {
      const std::int32_t block_end = i + subtree_size.at(full_list_item_at(i));
      blocks.push_back({.begin = i, .end = block_end});
      i = block_end;
    }

    if (blocks.size() > 1) {
      std::ranges::stable_sort(blocks,
                               [this, compare](const Block& a, const Block& b) {
                                 return compare(full_list_item_at(a.begin),
                                                full_list_item_at(b.begin)) < 0;
                               });

      sorted.clear();
      for (const Block& block : blocks) {
        sorted.insert(sorted.end(), full_list_.begin() + block.begin,
                      full_list_.begin() + block.end);
      }
      std::ranges::copy(sorted, full_list_.begin() + range.begin);
    }

    if (one_level_only) {
      return;
    }

    // the subitems of each block
    std::int32_t i = range.begin;
    for (const Block& block : blocks) {
      const std::int32_t size = block.end - block.begin;
      if (size > 1) {
        ranges.push_back({.begin = i + 1, .end = i + size});
      }
      i += size;
    }
  }
}

std::vector<std::int32_t> OutlineListView::selected_visible_indices() const {
  std::vector<std::int32_t> indices;
  for (std::size_t i = 0; i < list_.size(); i++) {
    if (list_[i]->is_selected()) {
      indices.push_back(static_cast<std::int32_t>(i));
    }
  }
  return indices;
}

void OutlineListView::restructure(
    const std::vector<std::int32_t>* selected_before) {
  // which items have subitems
  for (std::size_t i = 0; i < full_list_.size(); i++) {
    full_list_[i]->has_subitems_ =
        i + 1 < full_list_.size() &&
        full_list_[i + 1]->level_ > full_list_[i]->level_;
  }

  // which items are visible: those whose superitems are all expanded
  struct Ancestor {
    std::uint32_t level;
    bool shows_subitems;
  };
  std::vector<Ancestor> ancestors;
  std::vector<ListItem*> visible_items;
  std::vector<ListItem*> shown;
  bool selection_lost = false;
  for (ListItem* item : full_list_) {
    while (!ancestors.empty() && ancestors.back().level >= item->level_) {
      ancestors.pop_back();
    }
    const bool visible = ancestors.empty() || ancestors.back().shows_subitems;
    ancestors.push_back({.level = item->level_,
                         .shows_subitems = visible && item->is_expanded()});

    if (visible) {
      visible_items.push_back(item);
    }
    if (visible == item->is_item_visible()) {
      continue;
    }

    item->set_item_visible(visible);
    if (visible) {
      shown.push_back(item);
    } else if (item->is_selected()) {
      item->deselect();
      selection_lost = true;
    }
  }

  list_ = std::move(visible_items);
  if (window() != nullptr) {
    const text::TextSystem& text = text::TextSystem::get_default();
    for (ListItem* item : shown) {
      item->update(this, text, own_font());
    }
  }

  recalc_item_tops(0);
  update_selection_range();
  anchor_index_ = first_selected_;
  const bool moved = selected_before != nullptr &&
                     selected_visible_indices() != *selected_before;

  // NewGUI: the selection is notified last, when the scroll range is right
  // too (ADR-140)
  invalidate();
  fixup_scroll_bar();
  if (selection_lost || moved) {
    notify_selection();
  }
}

std::unique_ptr<ListItem> OutlineListView::take_item(
    ListItem* item, std::int32_t full_list_index) {
  std::vector<std::unique_ptr<ListItem>> subtree =
      take_subtree(item, full_list_index);
  if (subtree.empty()) {
    return nullptr;
  }
  // the item alone: its subitems are destroyed with the rest of the vector
  std::unique_ptr<ListItem> removed = std::move(subtree.front());
  removed->has_subitems_ = false;
  return removed;
}

std::vector<std::unique_ptr<ListItem>> OutlineListView::remove_subtree(
    ListItem* item) {
  return take_subtree(item, full_list_index_of(item));
}

std::vector<std::unique_ptr<ListItem>> OutlineListView::take_subtree(
    ListItem* item, std::int32_t full_list_index) {
  if (item == nullptr || full_list_index < 0 ||
      full_list_index >= full_list_count_items()) {
    return {};
  }

  const std::uint32_t level = item->outline_level();
  std::int32_t super_index = -1;
  ListItem* super = superitem_for_index(full_list_index, level, &super_index);

  // NewGUI: the subitems go also when the item is hidden. The subtree
  // leaves the full list before any item is destroyed (as in Haiku):
  // removing a selected item runs selection_changed(), which may read it.
  const std::int32_t end = subtree_end(full_list_index);
  const std::vector<ListItem*> sub_items(
      full_list_.begin() + full_list_index + 1, full_list_.begin() + end);
  full_list_.erase(full_list_.begin() + full_list_index,
                   full_list_.begin() + end);

  if (super != nullptr) {
    // we might need to change the has_subitems_ field of the parent
    const ListItem* child = full_list_item_at(super_index + 1);
    if (child == nullptr || child->outline_level() <= super->outline_level()) {
      super->has_subitems_ = false;
      invalidate();
    }
  }

  // NewGUI: the hooks (selection_changed(), and those of fixup_scroll_bar(): a
  // scroll bar's value_changed() and an override of get_preferred_size()) run
  // once, after the whole subtree has left: they may change the outline and
  // destroy its items (ADR-150), but these are the caller's by then.
  // The subtree is given back in the order of the full list, so that
  // add_list() can add it again (ADR-138).
  std::vector<std::unique_ptr<ListItem>> subtree(sub_items.size() + 1);
  bool selection_changed = false;
  bool list_changed = false;
  const auto take = [&](ListItem* leaving) {
    selection_changed = selection_changed || leaving->is_selected();
    if (leaving->is_item_visible()) {
      take_from_list(index_of(leaving));
      list_changed = true;
    } else {
      leaving->deselect();
    }
    return release(leaving);
  };
  for (std::size_t i = sub_items.size(); i-- > 0;) {
    subtree[i + 1] = take(sub_items[i]);
  }
  subtree[0] = take(item);
  // they come back visible when added again
  for (const std::unique_ptr<ListItem>& taken : subtree) {
    taken->set_item_visible(true);
  }

  if (list_changed) {
    invalidate();
    fixup_scroll_bar();
  }
  if (selection_changed) {
    notify_selection();
  }
  return subtree;
}

ListItem* OutlineListView::superitem_for_index(
    std::int32_t full_list_index, std::uint32_t level,
    std::int32_t* super_index) const {
  full_list_index--;

  while (full_list_index >= 0) {
    ListItem* item = full_list_[static_cast<std::size_t>(full_list_index)];
    if (item->outline_level() < level) {
      if (super_index != nullptr) {
        *super_index = full_list_index;
      }
      return item;
    }

    full_list_index--;
  }

  return nullptr;
}

std::int32_t OutlineListView::find_previous_visible_index(
    std::int32_t full_list_index) const {
  full_list_index--;

  while (full_list_index >= 0) {
    if (full_list_item_at(full_list_index)->visible_) {
      return full_list_index;
    }

    full_list_index--;
  }

  return -1;
}

bool OutlineListView::items_under_setup(const ListItem* super_item,
                                        std::int32_t& start_index,
                                        std::uint32_t& base_level) const {
  if (super_item != nullptr) {
    start_index = full_list_index_of(super_item) + 1;
    if (start_index == 0) {
      return false;
    }
    base_level = super_item->outline_level() + 1;
  } else {
    start_index = 0;
    base_level = 0;
  }

  return true;
}

void OutlineListView::get_accessible_info(
    accessibility::AccessibleInfo* info) const {
  ListView::get_accessible_info(info);
  if (info != nullptr) {
    info->role = accessibility::AccessibleRole::tree;
  }
}

void OutlineListView::get_accessible_items(
    std::vector<accessibility::AccessibleItem>* items) const {
  if (items == nullptr) {
    return;
  }
  const std::size_t first = items->size();
  ListView::get_accessible_items(items);
  for (std::size_t i = first; i < items->size(); i++) {
    accessibility::AccessibleItem& entry = (*items)[i];
    const ListItem* item = item_at(static_cast<std::int32_t>(i - first));
    entry.info.role = accessibility::AccessibleRole::tree_item;
    entry.info.level = static_cast<std::int32_t>(item->outline_level()) + 1;
    if (item->has_subitems()) {
      if (item->is_expanded()) {
        entry.info.states |= accessibility::AccessibleState::expanded;
        entry.info.actions |= accessibility::AccessibleAction::collapse;
      } else {
        entry.info.states |= accessibility::AccessibleState::collapsed;
        entry.info.actions |= accessibility::AccessibleAction::expand;
      }
    }
  }
}

std::expected<void, Error> OutlineListView::perform_accessible_item_action(
    std::int32_t index, accessibility::AccessibleAction action,
    const Message& data) {
  if (action != accessibility::AccessibleAction::expand &&
      action != accessibility::AccessibleAction::collapse) {
    return ListView::perform_accessible_item_action(index, action, data);
  }
  ListItem* item = item_at(index);
  if (item == nullptr) {
    return failure(ErrorCode::not_found, "no such item");
  }
  if (!item->has_subitems()) {
    return failure(ErrorCode::not_supported, "the item has no subitems");
  }
  if (action == accessibility::AccessibleAction::expand) {
    expand(item);
  } else {
    collapse(item);
  }
  return {};
}

bool OutlineListView::is_outline() const { return true; }

}  // namespace ngui::widgets
