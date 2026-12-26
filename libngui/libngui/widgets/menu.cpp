// SPDX-FileCopyrightText: 2001-2025 Haiku, Inc. All rights reserved.
// SPDX-FileCopyrightText: 2026 The NewGUI Authors
// SPDX-FileContributor: Stephan Aßmus <superstippi@gmx.de>
// SPDX-FileContributor: Stefano Ceccherini <stefano.ceccherini@gmail.com>
// SPDX-FileContributor: Adrien Destugues <pulkomandy@pulkomandy.tk>
// SPDX-FileContributor: Marc Flerackers <mflerackers@androme.be>
// SPDX-FileContributor: Rene Gollent <anevilyak@gmail.com>
// SPDX-FileContributor: John Scipione <jscipione@gmail.com>
//
// SPDX-License-Identifier: MIT

// Ported from Haiku: src/kits/interface/Menu.cpp (commit b1d497bb69): the
// items, their layout and drawing, dynamic items and the frame of a
// shown menu. Tracking and keyboard navigation are MenuTracker's;
// scripting is not ported. NewGUI:
// - The menu owns its items; remove_item() gives them back.
// - Item frames are Haiku's inclusive rectangles and the cached preferred
//   size is Haiku's (pixels - 1); the public sizes are pixel counts.
// - draw() lays the items out first if needed and draws them (Haiku
//   invalidated and drew in the next update).
// - A submenu is shown in a popup of its menu bar's window (popups
//   belong to the window, MenuFrame instead of BMenuWindow); while shown,
//   the popup's frame owns it, afterwards its superitem again. A menu
//   higher than the screen scrolls in its frame (MenuFrame's scrollers).
// - The menu font is the view's font (the plain role of
//   TextSystem::get_default() until View::set_font()); triggers are hidden by
//   default, as with Haiku's default menu_info.
// - Automatic triggers: Unicode case folding and spaces only for ASCII
//   and the common Unicode spaces (Haiku: BUnicodeChar).

#include <libngui/widgets/menu.hpp>

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/insets.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/handler.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/private/view_private.hpp>
#include <libngui/private/widget_window_access.hpp>
#include <libngui/private/window_menus.hpp>
#include <libngui/text/font.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/widgets/private/menu_field_bar.hpp>
#include <libngui/widgets/private/menu_private.hpp>
#include <libngui/widgets/private/menu_tracker.hpp>
#include <libngui/widgets/private/view_text.hpp>
#include <libngui/widgets/separator_item.hpp>
#include <libngui/window.hpp>

#include <algorithm>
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

namespace {

// The first item for which \a wanted holds in \a menu and its submenus, depth
// first; written once for Menu and const Menu: the item is as const as the menu
// (ADR-162).
template <typename MenuType, typename Wanted>
auto find_item_in(MenuType& menu, const Wanted& wanted)
    -> decltype(menu.item_at(0)) {
  for (std::int32_t i = 0; i < menu.count_items(); i++) {
    auto* item = menu.item_at(i);
    if (wanted(*item)) {
      return item;
    }
    if (auto* submenu = item->submenu(); submenu != nullptr) {
      if (auto* found = find_item_in(*submenu, wanted)) {
        return found;
      }
    }
  }
  return nullptr;
}

}  // namespace

Menu::Menu(std::string_view name, MenuLayout layout)
    : View({0, 0, 0, 0}, name, follow_left_top, ViewFlag::will_draw),
      layout_(layout) {
  init_data();
}

Menu::Menu(std::string_view name, float /* width*/, float /* height*/)
    : View({0, 0, 0, 0}, name, follow_left_top, ViewFlag::will_draw),
      layout_(MenuLayout::in_matrix) {
  // NewGUI: as in Haiku, the size comes from the items' frames.
  init_data();
}

Menu::Menu(gfx::Rect frame, std::string_view name, ResizingMode resizing_mode,
           ViewFlags flags, MenuLayout layout, bool resize_to_fit)
    : View(frame, name, resizing_mode, flags),
      layout_(layout),
      resize_to_fit_(resize_to_fit) {
  init_data();
}

Menu::~Menu() {
  // The items refer to the menu while they are destroyed.
  while (!items_.empty()) {
    std::unique_ptr<MenuItem> item = std::move(items_.back());
    items_.pop_back();
    item->set_super(nullptr);
  }
}

bool Menu::items_leaving() { return true; }

void Menu::items_laid_out() {}

std::int32_t Menu::shown_item_count() const { return count_items(); }

const MenuItem* Menu::trailing_item() const { return nullptr; }

MenuItem* Menu::trailing_item() { return nullptr; }

void Menu::submenu_opening(MenuItem* /*item*/) {}

void Menu::attached_to_window() {
  View::attached_to_window();

  // NewGUI: a stand-alone pop-up menu, shown in a popup of the window,
  // does not install its shortcuts there (Haiku: in its own menu window).
  if (superitem() == nullptr && !standalone_) {
    install(window());
  }

  use_cached_menu_layout_ = false;

  relayout_if_needed();
}

void Menu::detached_from_window() {
  View::detached_from_window();

  if (superitem() == nullptr && !standalone_) {
    uninstall();
  }
}

void Menu::draw(look::DrawContext& context) {
  // NewGUI: lay out and draw in the same pass.
  (void)relayout_if_needed();

  draw_background(context);
  draw_items(context);
}

gfx::Size Menu::min_size() {
  validate_preferred_size();

  const gfx::Size size =
      (get_layout() != nullptr ? get_layout()->min_size()
                               : gfx::Size{preferred_.w + 1, preferred_.h + 1});

  return layout::LayoutUtils::compose_size(explicit_min_size(), size);
}

gfx::Size Menu::max_size() {
  validate_preferred_size();

  const gfx::Size size =
      (get_layout() != nullptr ? get_layout()->max_size()
                               : gfx::Size{preferred_.w + 1, preferred_.h + 1});

  return layout::LayoutUtils::compose_size(explicit_max_size(), size);
}

gfx::Size Menu::preferred_size() {
  validate_preferred_size();

  const gfx::Size size =
      (get_layout() != nullptr ? get_layout()->preferred_size()
                               : gfx::Size{preferred_.w + 1, preferred_.h + 1});

  return layout::LayoutUtils::compose_size(explicit_preferred_size(), size);
}

void Menu::set_font(const text::Font& font, text::FontModeFlags mode) {
  View::set_font(font, mode);
  // the items' sizes follow the font (Haiku: InvalidateLayout())
  use_cached_menu_layout_ = false;
  invalidate();
  invalidate_layout();
}

void Menu::get_preferred_size(float* width, float* height) {
  validate_preferred_size();

  // NewGUI: pixel counts
  if (width != nullptr) {
    *width = preferred_.w + 1;
  }

  if (height != nullptr) {
    *height = preferred_.h + 1;
  }
}

void Menu::do_layout() {
  // If the user set a layout, we let the base class version call its
  // hook.
  if (get_layout() != nullptr) {
    View::do_layout();
    return;
  }

  if (relayout_if_needed()) {
    invalidate();
  }
}

bool Menu::add_item(std::unique_ptr<MenuItem> item) {
  return add_item(std::move(item), count_items());
}

bool Menu::add_item(std::unique_ptr<MenuItem> item, std::int32_t index) {
  // NewGUI: refused (Haiku: debugger())
  if (layout_ == MenuLayout::in_matrix) {
    return false;
  }

  if (item == nullptr) {
    return false;
  }

  if (!insert_item(std::move(item), index)) {
    return false;
  }

  lay_out_changed_items();

  return true;
}

bool Menu::add_item(std::unique_ptr<MenuItem> item, gfx::Rect frame) {
  if (layout_ != MenuLayout::in_matrix) {
    return false;
  }

  if (item == nullptr) {
    return false;
  }

  // Haiku's inclusive rectangle
  item->bounds_ = {frame.x0, frame.y0, frame.x1 - 1, frame.y1 - 1};

  if (!insert_item(std::move(item), count_items())) {
    return false;
  }

  lay_out_shown_items();

  return true;
}

bool Menu::add_item(std::unique_ptr<Menu> submenu) {
  return add_item(std::move(submenu), count_items());
}

bool Menu::add_item(std::unique_ptr<Menu> submenu, std::int32_t index) {
  // NewGUI: refused like a nullptr item (Haiku crashes)
  if (submenu == nullptr) {
    return false;
  }
  return add_item(std::make_unique<MenuItem>(std::move(submenu)), index);
}

bool Menu::add_item(std::unique_ptr<Menu> submenu, gfx::Rect frame) {
  if (submenu == nullptr) {
    return false;
  }
  return add_item(std::make_unique<MenuItem>(std::move(submenu)), frame);
}

bool Menu::add_separator_item() {
  return add_item(std::make_unique<SeparatorItem>(), count_items());
}

bool Menu::add_list(std::vector<std::unique_ptr<MenuItem>> items,
                    std::int32_t index) {
  // NewGUI: all or nothing, as ListView::add_list() (ADR-138); Haiku stopped at
  // the first item it could not add. Only these make add_item() at an index
  // fail.
  if (layout_ == MenuLayout::in_matrix || index < 0 || index > count_items() ||
      std::ranges::any_of(items, [](const std::unique_ptr<MenuItem>& item) {
        return item == nullptr;
      })) {
    return false;
  }
  for (std::unique_ptr<MenuItem>& item : items) {
    if (!add_item(std::move(item), index++)) {
      return false;
    }
  }
  return true;
}

bool Menu::add_list(std::vector<std::unique_ptr<MenuItem>> items) {
  return add_list(std::move(items), count_items());
}

std::unique_ptr<MenuItem> Menu::replace_item(std::int32_t index,
                                             std::unique_ptr<MenuItem> item) {
  // NewGUI: Haiku's BMenu has none (API consistency analysis
  // 2026-12-16T15-02-14, finding 79)
  if (item == nullptr || index < 0 || index >= count_items()) {
    return nullptr;
  }
  // remove_item_at() closes a menu bar's menus first, which may change or
  // destroy the bar: then nothing is touched any more
  const ngui::details::ViewWatch watch(this);
  std::int32_t removed_from = index;
  std::unique_ptr<MenuItem> old = remove_item_at(index, &removed_from);
  if (old == nullptr) {
    return nullptr;
  }
  // the layout hooks of the removal may have destroyed the menu (ADR-150)
  if (watch.destroyed()) {
    return old;
  }
  if (layout_ == MenuLayout::in_matrix) {
    item->bounds_ = old->bounds_;
  }
  const std::int32_t at = std::min(removed_from, count_items());
  // cannot fail: the index is within the items
  (void)insert_item(std::move(item), at);
  if (layout_ != MenuLayout::in_matrix) {
    lay_out_changed_items();
  } else {
    lay_out_shown_items();
  }
  return old;
}

bool Menu::add_dynamic_item(AddState /* state*/) {
  // Implemented in subclasses
  return false;
}

void Menu::set_tracking_hook(TrackingHook hook) {
  tracking_hook_ = std::move(hook);
}

// NewGUI: without Haiku's _OkToProceed() (no polling of the mouse here),
// so never aborted.
void Menu::add_dynamic_items() {
  if (add_dynamic_item(AddState::initial_add)) {
    while (add_dynamic_item(AddState::processing)) {
    }
  }
}

std::unique_ptr<MenuItem> Menu::remove_item(MenuItem* item) {
  return remove_item_at(index_of(item));
}

std::unique_ptr<MenuItem> Menu::remove_item(std::int32_t index) {
  return remove_item_at(index);
}

bool Menu::remove_items(std::int32_t index, std::int32_t count) {
  // NewGUI: a menu bar's menus close before its items leave (see
  // remove_item_at()), and the range is taken from the items left after
  // menus_ended(), which may destroy the bar or change its items
  if (!items_leaving()) {
    return false;
  }

  // NewGUI: as ListView::remove_items() (ADR-138): an index out of range or a
  // negative count is refused; Haiku clamped a negative index to 0, so
  // remove_items(-2, 3) removed item 0
  if (index < 0 || index >= count_items() || count < 0) {
    return false;
  }
  bool success = true;

  // We iterate backwards because it's simpler
  // NewGUI: in 64 bits, so that a large count does not overflow
  std::int64_t i = std::min(static_cast<std::int64_t>(index) + count - 1,
                            static_cast<std::int64_t>(count_items()) - 1);
  for (; i >= index; i--) {
    if (remove_item_at(static_cast<std::int32_t>(i)) == nullptr) {
      success = false;
    }
  }

  return success;
}

void Menu::make_empty() {
  if (count_items() > 0) {
    (void)remove_items(0, count_items());
  }
}

std::unique_ptr<MenuItem> Menu::remove_item(Menu* submenu) {
  return remove_item_at(index_of(submenu));
}

std::int32_t Menu::count_items() const {
  return static_cast<std::int32_t>(items_.size());
}

bool Menu::has_item(const MenuItem* item) const {
  return item != nullptr && index_of(item) >= 0;
}

MenuItem* Menu::item_at(std::int32_t index) {
  if (index < 0 || index >= count_items()) {
    return nullptr;
  }
  return items_[static_cast<std::size_t>(index)].get();
}

const MenuItem* Menu::item_at(std::int32_t index) const {
  if (index < 0 || index >= count_items()) {
    return nullptr;
  }
  return items_[static_cast<std::size_t>(index)].get();
}

Menu* Menu::submenu_at(std::int32_t index) {
  MenuItem* item = item_at(index);
  return item != nullptr ? item->submenu() : nullptr;
}

const Menu* Menu::submenu_at(std::int32_t index) const {
  const MenuItem* item = item_at(index);
  return item != nullptr ? item->submenu() : nullptr;
}

std::int32_t Menu::index_of(const MenuItem* item) const {
  for (std::int32_t i = 0; i < count_items(); i++) {
    if (item_at(i) == item) {
      return i;
    }
  }
  return -1;
}

std::int32_t Menu::index_of(const Menu* submenu) const {
  // NewGUI: a plain item's submenu is nullptr too, which is no submenu
  if (submenu == nullptr) {
    return -1;
  }
  for (std::int32_t i = 0; i < count_items(); i++) {
    if (item_at(i)->submenu() == submenu) {
      return i;
    }
  }

  return -1;
}

MenuItem* Menu::find_item(std::string_view label) {
  return find_item_in(
      *this, [label](const MenuItem& item) { return item.label() == label; });
}

const MenuItem* Menu::find_item(std::string_view label) const {
  return find_item_in(
      *this, [label](const MenuItem& item) { return item.label() == label; });
}

MenuItem* Menu::find_item(std::uint32_t command) {
  return find_item_in(*this, [command](const MenuItem& item) {
    return item.message() != nullptr && item.command() == command;
  });
}

const MenuItem* Menu::find_item(std::uint32_t command) const {
  return find_item_in(*this, [command](const MenuItem& item) {
    return item.message() != nullptr && item.command() == command;
  });
}

std::expected<void, Error> Menu::set_target_for_items(const Handler* handler) {
  std::expected<void, Error> result;
  for (std::int32_t i = 0; i < count_items(); i++) {
    if (auto targeted = item_at(i)->set_target(handler); !targeted) {
      result = std::move(targeted);
    }
  }
  return result;
}

void
// NOLINTNEXTLINE(performance-unnecessary-value-param): Haiku's API
Menu::set_target_for_items(Messenger messenger) {
  for (std::int32_t i = 0; i < count_items(); i++) {
    item_at(i)->set_target(messenger);
  }
}

void Menu::set_enabled(bool enable) {
  if (enabled_ == enable) {
    return;
  }

  enabled_ = enable;

  if (dynamic_cast<details::MenuFieldBar*>(supermenu()) != nullptr) {
    supermenu()->set_enabled(enable);
  }

  if (superitem_ != nullptr) {
    superitem_->set_enabled(enable);
  }

  invalidate();
}

void Menu::set_radio_mode(bool on) {
  radio_mode_ = on;
  if (!on) {
    set_label_from_marked(false);
  }
}

void Menu::set_triggers_enabled(bool enable) {
  trigger_enabled_ = enable;
  invalidate();
}

void Menu::set_max_content_width(float width) { max_content_width_ = width; }

void Menu::set_label_from_marked(bool on) {
  dynamic_name_ = on;
  if (on) {
    set_radio_mode(true);
  }
}

bool Menu::is_label_from_marked() const { return dynamic_name_; }

bool Menu::is_enabled() const {
  if (!enabled_) {
    return false;
  }

  return (super_ != nullptr) ? super_->is_enabled() : true;
}

bool Menu::is_radio_mode() const { return radio_mode_; }

bool Menu::are_triggers_enabled() const { return trigger_enabled_; }

bool Menu::is_redraw_after_sticky() { return false; }

float Menu::max_content_width() const { return max_content_width_; }

MenuItem* Menu::find_marked() { return item_at(find_marked_index()); }

const MenuItem* Menu::find_marked() const {
  return item_at(find_marked_index());
}

std::int32_t Menu::find_marked_index() const {
  for (std::int32_t i = 0; i < count_items(); i++) {
    const MenuItem* item = item_at(i);

    if (item->is_marked()) {
      return i;
    }
  }

  return -1;
}

Menu* Menu::supermenu() { return super_; }

const Menu* Menu::supermenu() const { return super_; }

MenuItem* Menu::superitem() { return superitem_; }

const MenuItem* Menu::superitem() const { return superitem_; }

void Menu::set_item_margins(float left, float top, float right, float bottom) {
  item_margins_ = {.left = left, .top = top, .right = right, .bottom = bottom};
}

// NewGUI: the look's margins (18.16; Haiku's by default)
gfx::Insets Menu::item_margins() const {
  return item_margins_.has_value()
             ? *item_margins_
             : look().menu_item_margins(text::TextSystem::get_default());
}

void Menu::get_item_margins(float* left, float* top, float* right,
                            float* bottom) const {
  const gfx::Insets margins = item_margins();
  if (left != nullptr) {
    *left = margins.left;
  }
  if (top != nullptr) {
    *top = margins.top;
  }
  if (right != nullptr) {
    *right = margins.right;
  }
  if (bottom != nullptr) {
    *bottom = margins.bottom;
  }
}

MenuLayout Menu::layout() const { return layout_; }

void Menu::draw_background(look::DrawContext& context) {
  const gfx::Color base = context.palette.get(look::ColorRole::menu_background);
  look::ControlStateFlags flags;
  if (!is_enabled()) {
    flags |= look::ControlState::disabled;
  }

  if (is_focus()) {
    flags |= look::ControlState::focused;
  }

  gfx::Rect rect = bounds();
  look::BorderFlags borders = look::Border::left | look::Border::right;
  // The popup case kept apart from Haiku's else.
  // NOLINTNEXTLINE(bugprone-branch-clone)
  if (dynamic_cast<details::MenuFrame*>(parent()) != nullptr) {
    // NewGUI: in its popup, which it fills (Haiku: in its menu window)
    borders |= look::Border::top | look::Border::bottom;
  } else if (window() != nullptr && parent() != nullptr) {
    if (parent()->frame().y0 == window()->bounds().y0) {
      borders |= look::Border::top;
    }

    if (parent()->frame().y1 == window()->bounds().y1) {
      borders |= look::Border::bottom;
    }
  } else {
    borders |= look::Border::top | look::Border::bottom;
  }

  look().draw_menu_background(context, rect, base, flags, borders);
}

void Menu::draw_items(look::DrawContext& context) {
  // NewGUI: a menu bar draws the items that fit, then "»" for the others
  const std::int32_t item_count = shown_item_count();
  for (std::int32_t i = 0; i < item_count; i++) {
    item_at(i)->draw(context);
  }
  if (MenuItem* overflow = trailing_item(); overflow != nullptr) {
    overflow->draw(context);
  }
}

void Menu::sort_items(const MenuItemCompare& compare) {
  std::ranges::stable_sort(items_,
                           [compare](const std::unique_ptr<MenuItem>& a,
                                     const std::unique_ptr<MenuItem>& b) {
                             return compare(a.get(), b.get()) < 0;
                           });

  lay_out_changed_items();
}

bool Menu::swap_items(std::int32_t index_a, std::int32_t index_b) {
  if (item_at(index_a) == nullptr || item_at(index_b) == nullptr) {
    return false;
  }

  std::swap(items_[static_cast<std::size_t>(index_a)],
            items_[static_cast<std::size_t>(index_b)]);

  lay_out_changed_items();

  return true;
}

bool Menu::move_item(std::int32_t index_from, std::int32_t index_to) {
  if (item_at(index_from) == nullptr || item_at(index_to) == nullptr) {
    return false;
  }

  std::unique_ptr<MenuItem> item =
      std::move(items_[static_cast<std::size_t>(index_from)]);
  items_.erase(items_.begin() + index_from);
  items_.insert(items_.begin() + index_to, std::move(item));

  lay_out_changed_items();

  return true;
}

void Menu::layout_invalidated(bool /* descendants*/) {
  use_cached_menu_layout_ = false;
  preferred_ = {layout::size_unset, layout::size_unset};
}

void Menu::init_data() {
  last_resizing_mode_ = resizing_mode();

  // Haiku: the low color is the menu background, the view color
  // transparent.
  set_view_color(std::nullopt);
}

bool Menu::insert_item(std::unique_ptr<MenuItem> item, std::int32_t index) {
  if (index < 0 || index > count_items()) {
    return false;
  }

  MenuItem* added = item.get();
  items_.insert(items_.begin() + index, std::move(item));

  // NewGUI: marked once it is in the menu (Haiku: before)
  if (added->is_marked()) {
    item_marked(added);
  }

  // install the item on the supermenu's window
  // or onto our window, if we are a root menu
  Window* window = nullptr;
  if (superitem() != nullptr) {
    window = superitem()->window_;
  } else {
    window = this->window();
  }

  if (window != nullptr) {
    added->install(window);
  }

  added->set_super(this);
  return true;
}

std::unique_ptr<MenuItem> Menu::remove_item_at(std::int32_t index,
                                               std::int32_t* removed_from) {
  if (index < 0 || index >= count_items()) {
    return nullptr;
  }

  // NewGUI: a menu bar's item leaves with its submenu, which the overflow
  // menu may have borrowed. Its menus close first; menus_ended() may then
  // have destroyed the bar or changed its items: the item is looked up
  // again by its serial (nullptr if it is gone). Not by its pointer: a
  // new item may have its address.
  const std::uint64_t removing = item_at(index)->serial_;
  if (!items_leaving()) {
    return nullptr;
  }
  if (index >= count_items() ||
      items_[static_cast<std::size_t>(index)]->serial_ != removing) {
    const auto found = std::ranges::find_if(
        items_, [removing](const std::unique_ptr<MenuItem>& item) {
          return item->serial_ == removing;
        });
    if (found == items_.end()) {
      return nullptr;
    }
    index = static_cast<std::int32_t>(found - items_.begin());
  }

  if (removed_from != nullptr) {
    *removed_from = index;
  }

  // NewGUI: deselected first, so that its open submenus close and go
  // back to their superitems (it was only forgotten)
  if (items_[static_cast<std::size_t>(index)].get() == selected_) {
    select_item(nullptr);
  }

  std::unique_ptr<MenuItem> item =
      std::move(items_[static_cast<std::size_t>(index)]);
  items_.erase(items_.begin() + index);

  item->uninstall();
  item->set_super(nullptr);

  if (ngui::details::invalidate_layout_of(*this) && window() != nullptr) {
    invalidate();
    layout_items();
  }

  return item;
}

// After items came, went or moved: the layout hooks may
// destroy the menu (ADR-150), so the caller must not use it afterwards.
void Menu::lay_out_changed_items() {
  if (ngui::details::invalidate_layout_of(*this)) {
    lay_out_shown_items();
  }
}

void Menu::lay_out_shown_items() {
  if (window() != nullptr && !window()->is_hidden()) {
    invalidate();
    layout_items();
  }
}

bool Menu::relayout_if_needed() {
  if (!use_cached_menu_layout_) {
    use_cached_menu_layout_ = true;
    cache_font_info();
    layout_items();
    return true;
  }
  return false;
}

void Menu::cache_font_info() {
  const text::FontHeight fh =
      details::ViewText::height(own_font(), text::TextSystem::get_default());
  ascent_ = fh.ascent;
  descent_ = fh.descent;
  font_height_ = std::ceil(fh.ascent + fh.descent + fh.leading);
}

void Menu::item_marked(MenuItem* item) {
  if (is_radio_mode()) {
    for (std::int32_t i = 0; i < count_items(); i++) {
      if (item_at(i) != item) {
        item_at(i)->set_marked(false);
      }
    }
  }

  if (is_label_from_marked() && superitem() != nullptr) {
    superitem()->set_label(item->label());
  }
}

void Menu::install(Window* target) {
  for (std::int32_t i = 0; i < count_items(); i++) {
    item_at(i)->install(target);
  }
}

void Menu::uninstall() {
  for (std::int32_t i = 0; i < count_items(); i++) {
    item_at(i)->uninstall();
  }
}

void Menu::get_accessible_info(accessibility::AccessibleInfo* info) const {
  View::get_accessible_info(info);
  if (info == nullptr) {
    return;
  }
  info->role = accessibility::AccessibleRole::menu;
  // an open menu is called as the item it opened from
  if (info->name.empty() && superitem() != nullptr) {
    info->name = superitem()->label();
  }
  if (!is_enabled()) {
    info->states |= accessibility::AccessibleState::disabled;
  }
}

void Menu::get_accessible_items(
    std::vector<accessibility::AccessibleItem>* items) const {
  if (items == nullptr) {
    return;
  }
  for (std::int32_t i = 0; i < count_items(); i++) {
    const MenuItem* item = item_at(i);
    accessibility::AccessibleItem entry;
    entry.frame = item->frame();
    if (dynamic_cast<const SeparatorItem*>(item) != nullptr) {
      entry.info.role = accessibility::AccessibleRole::splitter;
      items->push_back(std::move(entry));
      continue;
    }
    entry.info.role = accessibility::AccessibleRole::menu_item;
    entry.info.name = item->label();
    if (item->is_marked()) {
      entry.info.states |= accessibility::AccessibleState::checked;
    }
    if (item->is_selected()) {
      entry.info.states |= accessibility::AccessibleState::selected;
    }
    if (const Menu* submenu = item->submenu()) {
      entry.info.states |= submenu->is_shown()
                               ? accessibility::AccessibleState::expanded
                               : accessibility::AccessibleState::collapsed;
    }
    if (!item->is_enabled() || !is_enabled()) {
      entry.info.states |= accessibility::AccessibleState::disabled;
    } else {
      entry.info.actions |= accessibility::AccessibleAction::click;
    }
    items->push_back(std::move(entry));
  }
}

std::expected<void, Error> Menu::perform_accessible_item_action(
    std::int32_t index, accessibility::AccessibleAction action,
    const Message& data) {
  MenuItem* item = item_at(index);
  if (item == nullptr) {
    return failure(ErrorCode::not_found, "no such item");
  }
  if (action != accessibility::AccessibleAction::click) {
    return View::perform_accessible_item_action(index, action, data);
  }
  if (!item->is_enabled() || !is_enabled() ||
      dynamic_cast<SeparatorItem*>(item) != nullptr) {
    return failure(ErrorCode::not_supported, "the item is disabled");
  }
  const Window* window = root_window();
  if (window == nullptr ||
      ngui::details::WidgetWindowAccess::menu_tracking(*window) == nullptr ||
      !ngui::details::WidgetWindowAccess::menu_tracking(*window)->choose(
          item)) {
    return failure(ErrorCode::not_supported, "the menu is not open");
  }
  return {};
}

}  // namespace ngui::widgets
