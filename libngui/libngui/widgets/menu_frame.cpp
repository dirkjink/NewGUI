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

// Ported from Haiku: src/kits/interface/Menu.cpp (commit b1d497bb69), the part
// of Menu that handles the frame of a shown menu: its place on the screen,
// showing and hiding it, selecting and hit testing items, and the popup frame
// with its scrollers (details::MenuFrame, which takes the place of Haiku's
// BMenuWindow, and details::MenuScroller).
//
// The rest of the class is in menu.cpp, whose header lists the changes to the
// original; each is marked with "NewGUI:" in the code.

#include <libngui/gfx/color.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/material.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/private/view_private.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/menu.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/widgets/private/menu_field_bar.hpp>
#include <libngui/widgets/private/menu_private.hpp>
#include <libngui/widgets/private/menu_tracker.hpp>
#include <libngui/widgets/private/screen_frame.hpp>
#include <libngui/widgets/private/view_text.hpp>
#include <libngui/widgets/separator_item.hpp>
#include <libngui/window.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>

namespace ngui::widgets {

namespace {

// calc_frame() of a menu without a supermenu: moves \a frame onto
// \a screen_frame.
void move_onto_screen(gfx::Rect& frame, const gfx::Rect& screen_frame) {
  if (frame.y1 > screen_frame.y1) {
    frame.offset_by(0, screen_frame.y1 - frame.y1);
  } else if (frame.y0 < screen_frame.y0) {
    frame.offset_by(0, screen_frame.y0 - frame.y0);
  }

  if (frame.x1 > screen_frame.x1) {
    frame.offset_by(screen_frame.x1 - frame.x1, 0);
  } else if (frame.x0 < screen_frame.x0) {
    frame.offset_by(screen_frame.x0 - frame.x0, 0);
  }
}

// calc_frame() of a submenu of a column: to the left of its item
// (\a item_frame) if it does not fit to the right.
void place_beside_item(gfx::Rect& frame, const gfx::Rect& screen_frame,
                       const gfx::Rect& item_frame) {
  if (frame.x1 > screen_frame.x1) {
    frame.offset_by(-item_frame.width() - frame.width(), 0);
  }

  // NewGUI: the edge of the screen the menu is on (Haiku: 0, its one screen's)
  if (frame.x0 < screen_frame.x0) {
    frame.offset_by(screen_frame.x0 - frame.x0 + 6, 0);
  }

  if (frame.y1 > screen_frame.y1) {
    frame.offset_by(0, screen_frame.y1 - frame.y1);
  }
}

// calc_frame() of a submenu of a row: above its item (\a item_frame) if it
// does not fit below and there is more space above.
void place_below_item(gfx::Rect& frame, const gfx::Rect& screen_frame,
                      const gfx::Rect& item_frame) {
  if (frame.y1 > screen_frame.y1) {
    const float space_below = screen_frame.y1 - frame.y0;
    const float space_over = frame.y0 - screen_frame.y0 - item_frame.height();
    // the 2 are Haiku's: its sizes are one less than the pixel counts
    if (space_over + 2 > space_below) {
      frame.offset_by(0, -item_frame.height() - frame.height() - 1);
    }
  }

  if (frame.x1 > screen_frame.x1) {
    frame.offset_by(screen_frame.x1 - frame.x1, 0);
  }
}

}  // namespace

gfx::Point Menu::screen_location() {
  const Menu* super_menu = supermenu();
  const MenuItem* super_item = superitem();

  // NewGUI: a menu without supermenu opens where it is (Haiku: debugger())
  if (super_menu == nullptr || super_item == nullptr) {
    return convert_to_screen({0, 0});
  }

  // Haiku's RightTop() + (1, 1) and LeftBottom() + (1, 1) of the inclusive
  // frame
  const gfx::Rect frame = super_item->frame();
  gfx::Point point{};
  if (super_menu->layout() == MenuLayout::in_column) {
    point = {frame.x1, frame.y0 + 1};
  } else {
    point = {frame.x0 + 1, frame.y1};
  }

  return super_menu->convert_to_screen(point);
}

gfx::Rect Menu::calc_frame(gfx::Point where, bool* scroll_on) {
  // Ported from Haiku's _CalcFrame(). NewGUI: no frameShiftedLeft yet.
  gfx::Rect frame = gfx::Rect::from_size(where, bounds().size());
  const gfx::Rect screen_frame = details::screen_frame_at(where);

  Menu* super_menu = supermenu();
  const MenuItem* super_item = superitem();

  // In a MenuField the pop-up menu is the child of a details::MenuFieldBar,
  // which stands in for the menu hierarchy.
  const bool in_menu_field =
      dynamic_cast<details::MenuFieldBar*>(super_menu) != nullptr;

  // Offset the menu field menu window left by the width of the checkmark
  // so that the text when the menu is closed lines up with the text when
  // the menu is open. NewGUI: and by what the look's left margin is wider
  // than Haiku's (18.16).
  if (in_menu_field) {
    const text::TextSystem& text = text::TextSystem::get_default();
    const float wider = item_margins().left -
                        look().look::ControlLook::menu_item_margins(text).left;
    frame.offset_by(-8.0F - wider, 0.0F);
  }

  if (super_menu == nullptr || super_item == nullptr || in_menu_field) {
    // just move the window on screen
    move_onto_screen(frame, screen_frame);
  } else if (super_menu->layout() == MenuLayout::in_column) {
    place_beside_item(frame, screen_frame, super_item->frame());
  } else {
    place_below_item(frame, screen_frame, super_item->frame());
  }

  if (scroll_on != nullptr) {
    // basically, if this returns false, it means
    // that the menu frame won't fit completely inside the screen
    // menus scroll up and down only, not left and right
    *scroll_on = screen_frame.y0 > frame.y0 || screen_frame.y1 < frame.y1;
  }

  return frame;
}

Window* Menu::root_window() const {
  // The window of the menu bar (or menu) at the top of the hierarchy.
  const Menu* menu = this;
  while (menu->supermenu() != nullptr) {
    menu = menu->supermenu();
  }
  return menu->window();
}

bool Menu::show_menu(bool select_first_item, Window* window) {
  if (popup_ != nullptr || this->window() != nullptr) {
    return false;
  }

  // NewGUI: a submenu, lent by its superitem to the popup's frame; a menu
  // without superitem (a PopUpMenu) lent by its owner, in \a window.
  MenuItem* superitem = this->superitem();
  const bool standalone = superitem == nullptr && super_ == nullptr;
  if (!standalone) {
    window = root_window();
    if (superitem == nullptr || superitem->owned_submenu_ == nullptr) {
      return false;
    }
  }
  if (window == nullptr) {
    return false;
  }

  // the items made when the menu opens (Haiku: in AttachedToWindow(),
  // before the menu window was sized)
  add_dynamic_items();

  // lay the items out for the size of the popup (Haiku:
  // _UpdateWindowViewSize())
  cache_font_info();
  use_cached_menu_layout_ = false;
  relayout_if_needed();
  if (count_items() == 0) {
    // room for "<empty>"
    const float width = details::ViewText::width(
        own_font(), text::TextSystem::get_default(), "<empty>");
    const gfx::Insets margins = item_margins();
    resize_to(std::ceil(width + margins.left + margins.right) + 1,
              font_height_ + margins.top + margins.bottom + 1);
  }

  bool scroll = false;
  gfx::Rect frame = calc_frame(screen_location(), &scroll);
  // we currently only support scrolling for B_ITEMS_IN_COLUMN (Haiku's
  // _UpdateWindowViewSize())
  scroll = scroll && count_items() > 0 && layout_ == MenuLayout::in_column;
  if (scroll) {
    // Resize the window to fit the screen without overflowing the
    // frame, and attach scrollers.
    frame = frame & details::screen_frame_at(screen_location());
  }
  // Haiku's border of B_BORDERED_WINDOW_LOOK around the menu, 1 pixel.
  // NewGUI (18.16): none where the look rounds menus; it draws their edge
  // itself (ControlLook::draw_menu_background()), and the border would lie
  // around it.
  const float border = window->look().menu_corner_radius() > 0 ? 0.0F : 1.0F;
  auto popup = std::make_unique<details::MenuFrame>(
      gfx::Rect{frame.x0 - border, frame.y0 - border, frame.x1 + border,
                frame.y1 + border},
      this, border);
  details::MenuFrame* menu_frame = popup.get();
  std::unique_ptr<Menu> self = standalone
                                   ? std::unique_ptr<Menu>(this)
                                   : std::move(superitem->owned_submenu_);
  standalone_ = standalone;
  move_to({border, border});
  popup->add_child(std::move(self));
  if (scroll) {
    float item_height = 0;
    item_at(0)->get_content_size(nullptr, &item_height);
    menu_frame->set_small_step(std::ceil(item_height));
    menu_frame->attach_scrollers();

    const MenuItem* selected_item = find_marked();
    if (selected_item != nullptr) {
      // scroll to the selected item
      if (supermenu() == nullptr) {
        (void)menu_frame->try_scroll_to(selected_item->frame().y0);
      } else {
        const gfx::Point point =
            convert_to_screen({0, selected_item->frame().y0});
        const gfx::Point super_point = this->supermenu()->convert_to_screen(
            {0, this->superitem()->frame().y0});
        (void)menu_frame->try_scroll_to(point.y - super_point.y);
      }
    }
  }
  // NewGUI: known before the hooks of the menu being attached, which may end
  // the menus, or destroy this one with its bar (ADR-150): hide_menu() then
  // closes the popup, and there is nothing left to do here
  popup_ = menu_frame;
  const ngui::details::ViewWatch watch(this);
  (void)window->open_popup(std::move(popup));
  if (watch.destroyed() || popup_ == nullptr) {
    return true;
  }

  if (select_first_item) {
    select_item(item_at(0), false);
  }

  return true;
}

void Menu::hide_menu() {
  if (popup_ == nullptr) {
    return;
  }

  if (selected_ != nullptr) {
    select_item(nullptr);
  }

  Window* window = this->window();
  View* popup = popup_;
  popup_ = nullptr;

  // back to the superitem (or the owner), then the popup closes;
  // unscrolled (Haiku's DetachScrollers())
  scroll_to({0, 0});
  std::unique_ptr<View> self = popup->remove_child(this);
  if (standalone_) {
    (void)self.release();
  } else if (superitem_ != nullptr) {
    superitem_->owned_submenu_.reset(dynamic_cast<Menu*>(self.release()));
  }
  standalone_ = false;
  if (window != nullptr) {
    (void)window->close_popup(popup);
  }
}

bool Menu::is_shown() const { return popup_ != nullptr; }

void Menu::select_item(MenuItem* item, bool show_submenu,
                       bool select_first_item) {
  // Avoid deselecting and reselecting the same item which would cause
  // flickering.
  if (item != selected_) {
    if (selected_ != nullptr) {
      selected_->select(false);
      Menu* sub_menu = selected_->submenu();
      if (sub_menu != nullptr && sub_menu->is_shown()) {
        sub_menu->hide_menu();
      }
    }

    selected_ = item;
    if (selected_ != nullptr) {
      selected_->select(true);
    }
  }

  // NewGUI: the submenu of a disabled item does not open (Haiku opened
  // it with its items disabled, ADR-117)
  if (selected_ != nullptr && show_submenu && selected_->is_enabled()) {
    submenu_opening(selected_);
    Menu* sub_menu = selected_->submenu();
    if (sub_menu != nullptr && !sub_menu->is_shown()) {
      if (!sub_menu->show_menu(select_first_item)) {
        // something went wrong, deselect the item
        selected_->select(false);
        selected_ = nullptr;
      }
    }
  }
}

MenuItem* Menu::hit_test_items(gfx::Point where) {
  // if the point doesn't lie within the menu's
  // bounds, bail out immediately
  if (!bounds().contains(where)) {
    return nullptr;
  }

  // NewGUI: of a menu bar the items that fit, and "»"
  const std::int32_t item_count = shown_item_count();
  for (std::int32_t i = 0; i < item_count; i++) {
    MenuItem* item = item_at(i);
    if (item->frame().contains(where) &&
        dynamic_cast<SeparatorItem*>(item) == nullptr) {
      return item;
    }
  }
  if (MenuItem* overflow = trailing_item();
      overflow != nullptr && overflow->frame().contains(where)) {
    return overflow;
  }

  return nullptr;
}

details::MenuFrame::MenuFrame(gfx::Rect frame, Menu* menu, float border)
    : View(frame, "menu frame", follow_all, ViewFlag::will_draw),
      menu_(menu),
      border_(border) {
  // NewGUI: the menu background is filled in draw(), where it knows
  // whether a material lies behind the menu (18.20)
  set_view_color(std::nullopt);
}

void details::MenuFrame::draw(look::DrawContext& context) {
  const gfx::Rect bounds = this->bounds();
  // Haiku's view color, the menu background; with a material behind the
  // menu (18.20) only the look's tint, once, where the menu draws it
  if (!context.materials) {
    context.canvas.fill_rect(bounds,
                             gfx::Paint{.color = context.palette.get(
                                            look::ColorRole::menu_background)});
  }
  if (menu_ != nullptr && menu_->count_items() == 0) {
    // Haiku's BMenuFrame: an empty menu shows "<empty>", disabled
    gfx::Rect rect = bounds;
    look().draw_menu_background(
        context, rect, context.palette.get(look::ColorRole::menu_background));
    float left = 0.0F;
    float top = 0.0F;
    menu_->get_item_margins(&left, &top, nullptr, nullptr);
    const text::FontHeight height =
        details::ViewText::height(menu_->own_font(), context.text);
    const gfx::Color disabled =
        look::tint_color(context.palette.get(look::ColorRole::menu_background),
                         look::disabled_label_tint);
    const text::ShapedText shaped =
        details::ViewText::shape(menu_->own_font(), context.text, "<empty>");
    shaped.draw(context.canvas, {border_ + left, border_ + top + height.ascent},
                gfx::Paint{.color = disabled});
  }

  // NewGUI: the one pixel border of B_BORDERED_WINDOW_LOOK, which Haiku's
  // DefaultDecorator draws: the window border color, darkened by
  // B_DARKEN_3_TINT (its colors[5]); none where the look rounds menus
  if (border_ <= 0) {
    return;
  }
  context.canvas.stroke_rect(
      bounds,
      gfx::Paint{.color = look::tint_color(
                     context.palette.get(look::ColorRole::window_border),
                     look::darken3_tint)});
}

bool details::MenuFrame::holds_menu() const {
  for (std::int32_t i = 0; i < count_children(); i++) {
    if (dynamic_cast<const Menu*>(child_at(i)) != nullptr) {
      return true;
    }
  }
  return false;
}

bool details::MenuFrame::has_scrollers() const {
  return upper_scroller_ != nullptr && lower_scroller_ != nullptr;
}

void details::MenuFrame::attach_scrollers() {
  // Ported from Haiku's BMenuWindow::AttachScrollers(). NewGUI: inside
  // the border; the menu, laid out at its full height, becomes as high
  // as the room between the scrollers.
  if (menu_ == nullptr || has_scrollers()) {
    return;
  }

  const gfx::Rect bounds = this->bounds();
  const float width = bounds.width() - (2 * border_);
  const float height = bounds.height() - (2 * border_);

  value_ = 0;
  limit_ = std::max(
      menu_->bounds().height() - (height - (2 * details::menu_scroller_height)),
      0.0F);

  upper_scroller_ = dynamic_cast<details::MenuScroller*>(
      add_child(std::make_unique<details::MenuScroller>(
          gfx::Rect{border_, border_, border_ + width,
                    border_ + details::menu_scroller_height},
          true)));
  lower_scroller_ = dynamic_cast<details::MenuScroller*>(
      add_child(std::make_unique<details::MenuScroller>(
          gfx::Rect{border_, border_ + height - details::menu_scroller_height,
                    border_ + width, border_ + height},
          false)));

  upper_scroller_->set_enabled(value_ > 0);
  lower_scroller_->set_enabled(value_ < limit_);

  menu_->move_to({border_, border_ + details::menu_scroller_height});
  menu_->resize_to(width, height - (2 * details::menu_scroller_height));
}

void details::MenuFrame::content_resized(float height) {
  // Haiku's AttachScrollers() with scrollers already attached
  if (!has_scrollers()) {
    return;
  }

  const float new_limit = std::max(height - menu_->bounds().height(), 0.0F);
  if (value_ > new_limit) {
    scroll_items_by(new_limit - value_);
  }

  limit_ = new_limit;
  upper_scroller_->set_enabled(value_ > 0);
  lower_scroller_->set_enabled(value_ < limit_);
}

bool details::MenuFrame::check_for_scrolling(gfx::Point screen) {
  if (!has_scrollers()) {
    return false;
  }

  // Haiku's _Scroll(), without its snooze(5000): the tracking asks for a
  // tick instead.
  const gfx::Point cursor = convert_from_screen(screen);
  const gfx::Rect lower_frame = lower_scroller_->frame();
  const gfx::Rect upper_frame = upper_scroller_->frame();

  std::int32_t delta = 0;
  if (lower_scroller_->is_enabled() && lower_frame.contains(cursor)) {
    delta = 1;
  } else if (upper_scroller_->is_enabled() && upper_frame.contains(cursor)) {
    delta = -1;
  }

  if (delta == 0) {
    return false;
  }

  float small_step = 0.0F;
  get_steps(&small_step, nullptr);
  scroll_items_by(small_step * static_cast<float>(delta));

  return true;
}

bool details::MenuFrame::try_scroll_by(float step) {
  if (!has_scrollers()) {
    return false;
  }

  scroll_items_by(step);
  return true;
}

bool details::MenuFrame::try_scroll_to(float where) {
  if (!has_scrollers()) {
    return false;
  }

  scroll_items_by(where - value_);
  return true;
}

void details::MenuFrame::set_small_step(float step) { scroll_step_ = step; }

void details::MenuFrame::get_steps(float* small_step, float* large_step) const {
  if (small_step != nullptr) {
    *small_step = scroll_step_;
  }
  if (large_step != nullptr) {
    // Haiku: the menu frame's inclusive height less a small step
    if (has_scrollers()) {
      *large_step = menu_->bounds().height() - 1 - scroll_step_;
    } else {
      *large_step = scroll_step_ * 2;
    }
  }
}

void details::MenuFrame::scroll_to_show(float top, float bottom) {
  if (!has_scrollers()) {
    return;
  }

  const float visible = menu_->bounds().height();
  if (top < value_) {
    (void)try_scroll_to(top);
  } else if (bottom > value_ + visible) {
    (void)try_scroll_to(bottom - visible);
  }
}

void details::MenuFrame::scroll_items_by(float step) {
  if (step > 0) {
    if (value_ == 0) {
      upper_scroller_->set_enabled(true);
    }

    if (value_ + step >= limit_) {
      // If we reached the limit, only scroll to the end
      menu_->scroll_by(0, limit_ - value_);
      value_ = limit_;
      lower_scroller_->set_enabled(false);
    } else {
      menu_->scroll_by(0, step);
      value_ += step;
    }
  } else if (step < 0) {
    if (value_ == limit_) {
      lower_scroller_->set_enabled(true);
    }

    if (value_ + step <= 0) {
      menu_->scroll_by(0, -value_);
      value_ = 0;
      upper_scroller_->set_enabled(false);
    } else {
      menu_->scroll_by(0, step);
      value_ += step;
    }
  }
}

details::MenuScroller::MenuScroller(gfx::Rect frame, bool upper)
    : View(frame, "menu scroller", follow_left_top, ViewFlag::will_draw),
      upper_(upper) {
  // NewGUI: filled in draw(), translucent over a material (18.20)
  set_view_color(std::nullopt);
}

bool details::MenuScroller::is_enabled() const { return enabled_; }

void details::MenuScroller::set_enabled(bool enabled) {
  if (enabled == enabled_) {
    return;
  }

  enabled_ = enabled;
  invalidate();
}

void details::MenuScroller::draw(look::DrawContext& context) {
  // Haiku's UpperScroller::Draw() and LowerScroller::draw()
  const gfx::Color background =
      context.palette.get(look::ColorRole::menu_background);
  const gfx::Rect bounds = this->bounds();

  // NewGUI: over a material behind the menu (18.20) the look's tint
  // instead of the darkened background
  if (!context.materials) {
    context.canvas.fill_rect(
        gfx::Rect::from_size({0, 0}, bounds.size()),
        gfx::Paint{.color = look::tint_color(background, look::darken1_tint)});
  } else if (const std::optional<gfx::Color> tint =
                 look().material_tint(look::Material::menu, context.palette)) {
    context.canvas.fill_rect(bounds, gfx::Paint{.color = *tint});
  }

  // NewGUI: the arrow in the color of the items' text, black on a light menu;
  // Haiku's black arrow cannot be seen on a dark one
  const gfx::Color arrow =
      is_enabled() ? context.palette.get(look::ColorRole::menu_item_text)
                   : look::tint_color(background, look::darken2_tint);
  // from pixel center to pixel center, as Haiku's FillTriangle()
  const auto center = [](float x, float y) {
    return gfx::Point{std::floor(x) + 0.5F, std::floor(y) + 0.5F};
  };
  const float middle = (bounds.width() - 1) / 2;
  const float bottom = bounds.height() - 1;
  constexpr float half = details::menu_scroller_height / 2;
  const float tip = upper_ ? half - 3 : bottom - half + 3;
  const float base = upper_ ? half + 2 : bottom - half - 2;
  const std::array<gfx::Point, 3> points = {
      center(middle, tip), center(middle + 5, base), center(middle - 5, base)};
  context.canvas.fill_convex_polygon(points, gfx::Paint{.color = arrow});
}

}  // namespace ngui::widgets
