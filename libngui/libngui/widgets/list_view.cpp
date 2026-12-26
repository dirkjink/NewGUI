// SPDX-FileCopyrightText: 2001-2015 Haiku, Inc. All rights reserved.
// SPDX-FileCopyrightText: 2026 The NewGUI Authors
// SPDX-FileContributor: Ulrich Wimboeck
// SPDX-FileContributor: Marc Flerackers <mflerackers@androme.be>
// SPDX-FileContributor: Stephan Assmus <superstippi@gmx.de>
// SPDX-FileContributor: Axel Dörfler <axeld@pinc-software.de>
// SPDX-FileContributor: Rene Gollent <rene@gollent.com>
// SPDX-FileContributor: Stephan Aßmus <superstippi@gmx.de>
// SPDX-FileContributor: John Scipione <jscipione@gmail.com>
//
// SPDX-License-Identifier: MIT

// Ported from Haiku: src/kits/interface/ListView.cpp (commit b1d497bb69),
// without archiving. NewGUI:
// - The list owns its items (std::unique_ptr).
// - Items get the text color as a parameter (Haiku: SetHighColor()) and
//   the text system (Haiku: the view's font).
// - Selection and invocation messages go through invoke() (Haiku:
//   InvokeNotify()); the view is redrawn whole.
// - The click time is the Clock's, 500 ms (Haiku: get_click_speed()).
// - Sizes are pixel counts; an item's frame is half-open, its bottom() is
//   Haiku's inclusive one. The vertical scroll range is all items' height
//   less the view's (Haiku: one less), and fixup_scroll_bar() does not
//   scroll by itself (the scroll bar's range keeps its value in it).
// - The first and last selected index are taken from the items after
//   selecting a range and after moving, swapping and replacing items
//   (update_selection_range()); Haiku's bookkeeping lost track there (a
//   disabled end of the range, selected items shifted by a move). The
//   anchor follows a move like any index. remove_items() deselects all.
// - remove_item(), remove_items(), make_empty() and sort_items() notify the
//   selection when they are done (ADR-140); Haiku notifies first.
// - The selection that follows the pressed mouse is notified with each
//   change, as every change of the selection (ADR-140); Haiku moved it
//   silently and notified once, at the release.

#include <libngui/widgets/list_view.hpp>

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/clock.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/handler.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/look/private/brightness.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/private/current_event.hpp>
#include <libngui/private/view_private.hpp>
#include <libngui/text/font.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/list_item.hpp>
#include <libngui/widgets/private/click_speed.hpp>
#include <libngui/widgets/private/window_focus.hpp>
#include <libngui/widgets/scroll_view.hpp>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

namespace ngui::widgets {

using namespace std::chrono_literals;

namespace {

constexpr float double_click_threshold = 6.0F;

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
  measure_anew();
}

// The items take new sizes, from another font or look.
void ListView::measure_anew() {
  update_items();
  fixup_scroll_bar();
  invalidate();
}

void ListView::detached_from_window() {
  // the window drops the mouse capture of a view that leaves, so no release
  // will come for a press: the selection no longer follows the mouse and
  // the next press is a new one
  end_press();
  View::detached_from_window();
}

// The press is over: the selection no longer follows the mouse, and stays.
void ListView::end_press() {
  track_.is_active = false;
  track_.try_drag = false;
  track_.is_dragging = false;
}

void ListView::targeted_by_scroll_view(ScrollView* view) {
  scroll_view_ = view;
}

void ListView::key_down(std::string_view bytes) {
  if (bytes.empty()) {
    return;
  }

  const bool extend =
      selection_mode_ == ListViewType::multiple_selection &&
      ngui::details::current_modifiers(*this).has(Modifier::shift);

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
      if (const ListItem* item = last_item()) {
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
      // NewGUI: what is selected; without a selection nothing is invoked
      // (Haiku sent the message without an index)
      if (first_selected_ >= 0) {
        (void)invoke();
      }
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
    // the hook of the view that had the focus may destroy this one or take
    // it out (ADR-150)
    const ngui::details::ViewWatch watch(this);
    make_focus();
    if (watch.left_window()) {
      return;
    }
  }

  const std::int32_t index = index_of(where);
  const ListItem* const pressed = item_at(index);
  const std::uint64_t serial = pressed != nullptr ? pressed->serial_ : 0;
  const gfx::Point delta = {where.x - track_.drag_start.x,
                            where.y - track_.drag_start.y};
  const Clock::Time now = Clock::get_default().now();

  // was this a double click?
  const bool double_click =
      track_.last_click_time.has_value() &&
      now - *track_.last_click_time < details::click_speed &&
      std::fabs(delta.x) < double_click_threshold &&
      std::fabs(delta.y) < double_click_threshold &&
      track_.item_serial == serial;

  // NewGUI: an item; beside the items, without a selection, Haiku sent the
  // message without an index
  if (double_click && index >= 0 && index >= first_selected_ &&
      index <= last_selected_) {
    track_.drag_start = {1e9F, 1e9F};
    track_.last_click_time.reset();
    // an override may destroy the list (ADR-150)
    const ngui::details::ViewWatch watch(this);
    (void)invoke();
    if (!watch.destroyed()) {
      View::mouse_down(where);
    }
    return;
  }

  if (!double_click) {
    track_.is_active = true;
    track_.drag_start = where;
    track_.last_click_time = now;
    track_.item_serial = serial;
    track_.was_selected = pressed != nullptr && pressed->is_selected();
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

// Where the pressed item is now: -1 if none was pressed, or if it left the
// list since.
std::int32_t ListView::pressed_index() const {
  const auto found = std::ranges::find_if(list_, [this](const ListItem* item) {
    return item->serial_ == track_.item_serial;
  });
  return found != list_.end() ? static_cast<std::int32_t>(found - list_.begin())
                              : -1;
}

void ListView::mouse_up(gfx::Point where) {
  if (!track_.is_active) {
    View::mouse_up(where);
    return;
  }

  const bool was_dragging = track_.is_dragging;

  // drag is over
  end_press();

  // selection updating on drag is for single selection lists only
  // do not alter selection on drag and drop end
  if (selection_mode_ == ListViewType::multiple_selection || was_dragging) {
    View::mouse_up(where);
    return;
  }

  std::int32_t index = index_of(where);
  const std::int32_t pressed = pressed_index();
  if (index == pressed) {
    View::mouse_up(where);
    return;
  }

  if (index == -1) {
    index = pressed;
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

  if (const std::int32_t pressed = track_.try_drag ? pressed_index() : -1;
      pressed >= 0) {
    // initiate a drag if the mouse was moved far enough
    const float dx = where.x - track_.drag_start.x;
    const float dy = where.y - track_.drag_start.y;
    if (std::sqrt((dx * dx) + (dy * dy)) >= 5.0F) {
      track_.try_drag = false;
      track_.is_dragging =
          initiate_drag(track_.drag_start, pressed, track_.was_selected);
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

  // the hook of the view that had the focus may destroy this one or take it
  // out (ADR-150)
  const ngui::details::ViewWatch watch(this);
  View::make_focus(focused);
  if (watch.left_window()) {
    return;
  }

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
  // NewGUI: as ScrollBar's: whether the release still arrives in an inactive
  // window is up to the platform
  if (!active) {
    end_press();
  }
  // NewGUI (18.17): the selected rows may show the focus
  if (is_focus() && look().list_rows_by_look()) {
    invalidate();
  }
}

ListItem* ListView::own(std::unique_ptr<ListItem> item) {
  ListItem* const owned = item.get();
  owned_.emplace(owned, std::move(item));
  return owned;
}

std::unique_ptr<ListItem> ListView::release(const ListItem* item) {
  const auto node = owned_.extract(item);
  return node.empty() ? nullptr : std::move(node.mapped());
}

bool ListView::add_item(std::unique_ptr<ListItem> item, std::int32_t index) {
  if (item == nullptr || index < 0 || index > count_items()) {
    return false;
  }

  ListItem* added = own(std::move(item));
  list_.insert(list_.begin() + index, added);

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
    invalidate();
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
  std::vector<ListItem*> added;
  added.reserve(items.size());
  for (std::unique_ptr<ListItem>& item : items) {
    added.push_back(own(std::move(item)));
  }
  list_.insert(list_.begin() + index, added.begin(), added.end());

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
  if (item_at(index) == nullptr) {
    return nullptr;
  }

  std::unique_ptr<ListItem> removed = release(item_at(index));

  // NewGUI: notified last (ADR-140); Haiku deselects the item in the list and
  // notifies before it leaves
  const bool was_selected = removed->is_selected();
  take_from_list(index);

  invalidate();
  fixup_scroll_bar();

  if (was_selected) {
    notify_selection();
  }

  return removed;
}

// remove_item() without the hooks: the item leaves the list, deselected, and
// the selection, the anchor and the other items follow.
void ListView::take_from_list(std::int32_t index) {
  ListItem* const item = item_at(index);
  list_.erase(list_.begin() + index);

  if (item->is_selected()) {
    item->deselect();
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
  } else if (anchor_index_ >= count_items()) {
    // the anchor was the last item, as in remove_items()
    anchor_index_ = -1;
  }

  recalc_item_tops(index);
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

  // NewGUI: all are deselected (Haiku kept stale indices); notified last
  // (ADR-140)
  const bool deselected = deselect_all_except(-1, -1);

  count = std::min(count, count_items() - index);
  const auto first = list_.begin() + index;
  const std::vector<ListItem*> removed(first, first + count);
  list_.erase(first, first + count);
  for (const ListItem* item : removed) {
    (void)release(item);
  }
  // it may be stale: nothing in it was selected
  update_selection_range();
  if (anchor_index_ >= count_items()) {
    anchor_index_ = -1;
  }
  if (index < count_items()) {
    recalc_item_tops(index);
  }

  invalidate();
  fixup_scroll_bar();

  if (deselected) {
    notify_selection();
  }

  return true;
}

ListItem* ListView::item_at(std::int32_t index) {
  if (index < 0 || index >= count_items()) {
    return nullptr;
  }
  return list_[static_cast<std::size_t>(index)];
}

const ListItem* ListView::item_at(std::int32_t index) const {
  if (index < 0 || index >= count_items()) {
    return nullptr;
  }
  return list_[static_cast<std::size_t>(index)];
}

void ListView::draw_item(ListItem* item, look::DrawContext& context,
                         gfx::Rect item_rect, bool complete) {
  gfx::Color text_color{};
  if (!item->is_enabled()) {
    const gfx::Color text =
        context.palette.get(look::ColorRole::list_item_text);
    text_color = look::tint_color(text, look::details::is_light_by_sum(text)
                                            ? look::darken2_tint
                                            : look::lighten2_tint);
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
    measure_anew();
  } else {
    invalidate();
  }
}

bool ListView::is_sidebar() const { return sidebar_; }

bool ListView::is_outline() const { return false; }

look::ListKind ListView::look_kind() const {
  const bool outline = is_outline();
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
  if (details::has_active_focus(*this)) {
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
                     .item_serial = 0,
                     .selected_click_count = 0,
                     .is_active = false,
                     .was_selected = false,
                     .last_click_time = std::nullopt,
                     .try_drag = false,
                     .is_dragging = false};

  set_view_color(look::ColorRole::list_background);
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
    entry.info.name = item->accessible_name();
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
