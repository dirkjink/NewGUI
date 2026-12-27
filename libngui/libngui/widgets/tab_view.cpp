// SPDX-FileCopyrightText: 2001-2015 Haiku, Inc. All rights reserved.
// SPDX-FileCopyrightText: 2026 The NewGUI Authors
// SPDX-FileContributor: Marc Flerackers <mflerackers@androme.be>
// SPDX-FileContributor: Jérôme Duval <korli@users.berlios.de>
// SPDX-FileContributor: Stephan Aßmus <superstippi@gmx.de>
// SPDX-FileContributor: Artur Wyszynski
// SPDX-FileContributor: Rene Gollent <rene@gollent.com>
//
// SPDX-License-Identifier: MIT

// Ported from Haiku: src/kits/interface/TabView.cpp (commit b1d497bb69),
// without archiving, scripting and BeOS compatibility. NewGUI:
// - Ownership: the tab view owns its tabs; a tab owns its view while the
//   view is not in the container view (Haiku: the tab owned it always).
// - The geometry is Haiku's in half-open rectangles: tab_frame() covers the
// same pixels, neighboring tabs share one. Sizes are pixel counts.
// - fTabOffset is not ported: Haiku computes it in Select() but never
//   uses it.
// - remove_tab() of the last tab also clears the selection; Haiku kept it,
//   so that the next tab added was never selected.
// - Tab::set_view() of a tab in a tab view with a layout puts the new view
//   into the card layout (Haiku left it out, so the page stayed empty).
// - The views of the tabs lie on the surface the look fills a fancy border
//   with (ControlLook::tab_background(), specification 18.11).
// - The look may set the height of the tabs (ControlLook::control_height(),
//   specification 18.13) unless set_tab_height() set one; the pages are placed
//   anew when the window or its look changes. A fancy box is the look's
//   draw_tab_content_frame().
// - A look may center the tabs and run the box through their middle
//   (ControlLook::tab_bar(), specification 18.12); the label of the selected
//   tab is drawn activated.

#include <libngui/widgets/tab_view.hpp>

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/private/pixel_line.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/card_layout.hpp>
#include <libngui/layout/group_layout.hpp>
#include <libngui/layout/layout.hpp>
#include <libngui/layout/layout_item.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/layout/space_layout_item.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/private/current_event.hpp>
#include <libngui/private/view_private.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/private/view_text.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ngui::widgets {

namespace {

// The tab side as the look's side.
look::Border side_border(TabSide side) {
  switch (side) {
    case TabSide::left:
      return look::Border::left;
    case TabSide::right:
      return look::Border::right;
    case TabSide::top:
      return look::Border::top;
    case TabSide::bottom:
      return look::Border::bottom;
  }
  return look::Border::top;
}

// Takes the empty card of a tab without a view out of \a cards, if card
// \a index is one.
void remove_empty_card(layout::Layout& cards, std::int32_t index) {
  layout::LayoutItem* card = cards.item_at(index);
  if (card != nullptr && card->view() == nullptr) {
    (void)cards.remove_item(index);
  }
}

// The nearest enabled tab of \a tabs beside tab \a from, in steps of
// \a step (1 or -1); -1 if there is none on that side.
std::int32_t enabled_tab_beside(const TabView& tabs, std::int32_t from,
                                std::int32_t step) {
  const std::int32_t count = tabs.count_tabs();
  for (std::int32_t i = from + step; i >= 0 && i < count; i += step) {
    const Tab* tab = tabs.tab_at(i);
    if (tab != nullptr && tab->is_enabled()) {
      return i;
    }
  }
  return -1;
}

bool is_layouted(View* child_view) {
  View* container = child_view->parent();
  if (container != nullptr) {
    return dynamic_cast<layout::CardLayout*>(container->get_layout()) !=
           nullptr;
  }
  return false;
}

}  // namespace

Tab::Tab(std::unique_ptr<View> contents_view)
    : view_(contents_view.get()), owned_view_(std::move(contents_view)) {
  if (view_ != nullptr) {
    label_ = view_->name();
  }
}

Tab::~Tab() {
  if (view_ == nullptr) {
    return;
  }

  // NewGUI: a view it does not own is in the container view.
  if (owned_view_ == nullptr) {
    (void)view_->remove_self();
  }
}

const std::string& Tab::label() const { return label_; }

void Tab::set_label(std::string_view label) {
  if (view_ == nullptr) {
    return;
  }

  label_ = label;

  if (tab_view_ != nullptr) {
    tab_view_->invalidate();
  }
}

bool Tab::is_selected() const { return selected_; }

void Tab::select(View* owner) {
  selected_ = true;

  if (owner == nullptr || view_ == nullptr) {
    return;
  }

  // NOTE: Views are not added/removed, if there is layout,
  // they are made visible/invisible in that case.
  if (owner->get_layout() == nullptr && view_->parent() == nullptr) {
    owner->add_child(std::move(owned_view_));
  }
}

void Tab::deselect() {
  selected_ = false;

  // NOTE: Views are not added/removed, if there is layout,
  // they are made visible/invisible in that case.
  if (view_ != nullptr && !is_layouted(view_) && view_->parent() != nullptr) {
    // the view's detach hooks may destroy the tab (ADR-150), and the view
    // with it
    const std::weak_ptr<const bool> alive = alive_;
    std::unique_ptr<View> removed = view_->remove_self();
    if (!alive.expired()) {
      owned_view_ = std::move(removed);
    }
  }
}

void Tab::set_enabled(bool enable) {
  if (enabled_ == enable) {
    return;
  }

  enabled_ = enable;

  if (view_ == nullptr || tab_view_ == nullptr) {
    return;
  }

  tab_view_->invalidate();
}

bool Tab::is_enabled() const { return enabled_; }

void Tab::make_focus(bool focus) { focus_ = focus; }

bool Tab::is_focus() const { return focus_; }

std::unique_ptr<View> Tab::set_view(std::unique_ptr<View> view) {
  if (view == nullptr || view_ == view.get()) {
    return nullptr;
  }

  // NewGUI: the card layout the tab has its card in, if any: the old
  // view's, or the empty card of a tab without a view
  layout::CardLayout* cards = nullptr;
  const bool empty_card = view_ == nullptr && tab_view_ != nullptr;
  if (view_ != nullptr && is_layouted(view_)) {
    cards = dynamic_cast<layout::CardLayout*>(view_->parent()->get_layout());
  } else if (empty_card) {
    cards = dynamic_cast<layout::CardLayout*>(
        tab_view_->container_view()->get_layout());
  }

  // NewGUI: the old view goes back to the caller (ADR-138; Haiku deleted it)
  std::unique_ptr<View> old;
  if (owned_view_ != nullptr) {
    old = std::move(owned_view_);
  } else if (view_ != nullptr) {
    old = view_->remove_self();
  }

  view_ = view.get();
  label_ = view_->name();

  if (cards != nullptr && tab_view_ != nullptr) {
    // NewGUI: into the card layout, at the tab's place
    const std::int32_t index = tab_view_->index_of(this);
    if (empty_card) {
      remove_empty_card(*cards, index);
    }
    owned_view_ = std::move(view);
    add_card(*cards, index);
    if (selected_) {
      cards->set_visible_item(index);
    }
    tab_view_->invalidate();
    return old;
  }

  owned_view_ = std::move(view);

  if (tab_view_ != nullptr && selected_) {
    select(tab_view_->container_view());
    tab_view_->invalidate();
  }
  return old;
}

View* Tab::view() { return view_; }

const View* Tab::view() const { return view_; }

void Tab::draw_focus_mark(look::DrawContext& context, gfx::Rect half_open) {
  if (tab_view_ == nullptr) {
    return;
  }

  const float width =
      details::ViewText::width(context.font, context.text, label());
  const gfx::Color color =
      context.palette.get(look::ColorRole::keyboard_navigation);
  // a line as long as the label, in the middle of the tab, from and to a pixel
  const float across = half_open.x0 + half_open.x1 - 1;
  const float down = half_open.y0 + half_open.y1 - 1;
  const float offset = is_selected() ? 3.0F : 2.0F;
  const auto line = [&](gfx::Point first, gfx::Point last) {
    gfx::details::draw_pixel_line(context.canvas, first, last, color);
  };

  switch (tab_view_->tab_side()) {
    case TabSide::top:
      line({(across - width) / 2, half_open.y1 - 1 - offset},
           {(across + width) / 2, half_open.y1 - 1 - offset});
      break;
    case TabSide::bottom:
      line({(across - width) / 2, half_open.y0 + offset},
           {(across + width) / 2, half_open.y0 + offset});
      break;
    case TabSide::left:
      line({half_open.x1 - 1 - offset, (down - width) / 2},
           {half_open.x1 - 1 - offset, (down + width) / 2});
      break;
    case TabSide::right:
      line({half_open.x0 + offset, (down - width) / 2},
           {half_open.x0 + offset, (down + width) / 2});
      break;
  }
}

void Tab::draw_label(look::DrawContext& context, gfx::Rect frame) {
  if (tab_view_ == nullptr) {
    return;
  }

  // On the left the label reads from bottom to top, on the right from top
  // to bottom: Haiku turned it by 270 or 90 degrees around the middle of
  // the tab, drawing it in the frame turned the other way. NewGUI turns
  // the text alone (Canvas::set_text_turn()).
  gfx::QuarterTurn turn = gfx::QuarterTurn::none;
  if (tab_view_->tab_side() == TabSide::left) {
    turn = gfx::QuarterTurn::counterclockwise;
  } else if (tab_view_->tab_side() == TabSide::right) {
    turn = gfx::QuarterTurn::clockwise;
  }
  gfx::Canvas& canvas = context.canvas;
  canvas.save();
  if (turn != gfx::QuarterTurn::none) {
    const gfx::Point center = {(frame.x0 + frame.x1) / 2,
                               (frame.y0 + frame.y1) / 2};
    const float half_width = frame.width() / 2;
    const float half_height = frame.height() / 2;
    frame = {center.x - half_height, center.y - half_width,
             center.x + half_height, center.y + half_width};
    canvas.set_text_turn(turn, center);
  }
  const gfx::Color high_color =
      context.palette.get(look::ColorRole::panel_text);
  look::ControlStateFlags flags;
  if (!is_enabled()) {
    flags |= look::ControlState::disabled;
  }
  // NewGUI: the label of the selected tab is activated (18.12), without
  // ControlState::is_control, which only controls have
  if (is_selected()) {
    flags |= look::ControlState::activated;
  }
  tab_view_->look().draw_label(
      context, label(), frame,
      context.palette.get(look::ColorRole::panel_background), flags,
      layout::Alignment{.horizontal = layout::HorizontalAlignment::center,
                        .vertical = layout::VerticalAlignment::middle},
      &high_color);
  canvas.restore();
}

void Tab::draw_tab(look::DrawContext& context, gfx::Rect frame,
                   TabPosition /*unused*/, bool /*unused*/) {
  if (tab_view_ == nullptr) {
    return;
  }

  const gfx::Color base =
      context.palette.get(look::ColorRole::panel_background);
  look::ControlStateFlags flags;
  if (tab_view_->hover_ == tab_view_->index_of(this)) {
    flags |= look::ControlState::hover;
  }
  const look::BorderFlags borders = this->borders(tab_view_, frame);

  const std::int32_t index = tab_view_->index_of(this);
  const std::int32_t selected = tab_view_->selection();
  const std::int32_t first = 0;
  const std::int32_t last = tab_view_->count_tabs() - 1;

  const look::ControlLook& look = tab_view_->look();
  gfx::Rect rect = frame;
  if (index == selected) {
    look.draw_active_tab(context, rect, base, flags, borders,
                         side_border(tab_view_->tab_side()), index, selected,
                         first, last);
  } else {
    look.draw_inactive_tab(context, rect, base, flags, borders,
                           side_border(tab_view_->tab_side()), index, selected,
                           first, last);
  }

  draw_label(context, frame);
}

look::BorderFlags Tab::borders(View* owner, gfx::Rect frame) const {
  look::BorderFlags borders;
  if (owner == nullptr || tab_view_ == nullptr) {
    return borders;
  }

  // NewGUI: half-open frames; equal edges are the same pixels as Haiku's.
  const gfx::Rect bounds = owner->bounds();
  if (tab_view_->tab_side() == TabSide::top ||
      tab_view_->tab_side() == TabSide::bottom) {
    borders = look::Border::top | look::Border::bottom;
    if (frame.x0 == bounds.x0) {
      borders |= look::Border::left;
    }
    if (frame.x1 == bounds.x1) {
      borders |= look::Border::right;
    }
  } else {
    borders = look::Border::left | look::Border::right;
    if (frame.y0 == bounds.y0) {
      borders |= look::Border::top;
    }
    if (frame.y1 == bounds.y1) {
      borders |= look::Border::bottom;
    }
  }

  return borders;
}

void Tab::add_card(layout::Layout& cards, std::int32_t index) {
  // Every tab has one card, so that a tab's index is its card's. Where the
  // layout has no place for a card (its cards were changed past the tab
  // view), the tab keeps its view: handed over, the view would be destroyed
  // with the refused card while view_ went on pointing to it.
  if (index < 0 || index > cards.count_items()) {
    return;
  }
  if (view_ == nullptr) {
    (void)cards.add_item(index, layout::SpaceLayoutItem::create_glue());
    return;
  }
  if (owned_view_ == nullptr) {
    return;
  }
  if (cards.add_view(index, std::move(owned_view_)) == nullptr) {
    // refused all the same: the view went with its card (ADR-138), and the
    // tab has an empty one
    view_ = nullptr;
    (void)cards.add_item(index, layout::SpaceLayoutItem::create_glue());
  }
}

TabView::TabView(std::string_view name, ButtonWidth width, ViewFlags flags)
    : View(name, flags) {
  init_object(true, width);
}

TabView::TabView(gfx::Rect frame, std::string_view name, ButtonWidth width,
                 ResizingMode resizing_mode, ViewFlags flags)
    : View(frame, name, resizing_mode, flags) {
  init_object(false, width);
}

TabView::~TabView() {
  // The tabs take their views out of the container view.
  tab_list_.clear();
}

void TabView::attached_to_window() {
  View::attached_to_window();

  if (selection_ < 0 && count_tabs() > 0) {
    // the page's attach hooks may destroy this view or take it out (ADR-150)
    const ngui::details::ViewWatch watch(this);
    select(0);
    if (watch.left_window()) {
      return;
    }
  }

  // NewGUI: the window's look may set the height of the tabs (18.13)
  if (!tab_height_.has_value()) {
    layout_container_view(get_layout() != nullptr);
  }
}

void TabView::message_received(Message* message) {
  // NewGUI: the new look may set another height of the tabs (18.13)
  if (message->what == msg_look_changed && !tab_height_.has_value()) {
    layout_container_view(get_layout() != nullptr);
    invalidate();
  }
  View::message_received(message);
}

void TabView::key_down(std::string_view bytes) {
  if (is_hidden()) {
    return;
  }

  if (bytes.empty()) {
    View::key_down(bytes);
    return;
  }

  switch (bytes[0]) {
    case keys::down_arrow:
    case keys::left_arrow: {
      std::int32_t focus = focus_ - 1;
      if (focus < 0) {
        focus = count_tabs() - 1;
      }
      set_focus_tab(focus, true);
      break;
    }

    case keys::up_arrow:
    case keys::right_arrow: {
      std::int32_t focus = focus_ + 1;
      if (focus >= count_tabs()) {
        focus = 0;
      }
      set_focus_tab(focus, true);
      break;
    }

    case keys::enter:
    case keys::space:
      // NewGUI: the user cannot select a disabled tab; the arrows still
      // pass over it (Haiku selected it)
      if (const Tab* tab = tab_at(focus_tab());
          tab != nullptr && tab->is_enabled()) {
        select(focus_tab());
      }
      break;

    default:
      View::key_down(bytes);
  }
}

void TabView::mouse_moved(gfx::Point where, MouseTransit transit,
                          const Message* dragged) {
  // NewGUI: the look learns which tab the mouse is over (18.12)
  std::int32_t over = -1;
  for (std::int32_t i = 0; transit != MouseTransit::exited && i < count_tabs();
       i++) {
    if (tab_frame(i).contains(where)) {
      over = i;
      break;
    }
  }
  if (over != hover_) {
    hover_ = over;
    invalidate();
  }
  View::mouse_moved(where, transit, dragged);
}

void TabView::mouse_down(gfx::Point where) {
  // Which button is pressed?
  const MouseButtons buttons = ngui::details::current_mouse_buttons(*this);

  // NewGUI: the user cannot select a disabled tab, as assistive technology
  // cannot: the back and forward buttons go past it, a click on it does
  // nothing (Haiku selected it)
  if (buttons.has(MouseButton::back)) {
    // The "back" mouse button moves to previous tab
    if (const std::int32_t previous =
            enabled_tab_beside(*this, selection(), -1);
        previous >= 0) {
      select(previous);
    }
  } else if (buttons.has(MouseButton::forward)) {
    // The "forward" mouse button moves to next tab
    if (const std::int32_t next = enabled_tab_beside(*this, selection(), 1);
        next >= 0) {
      select(next);
    }
  } else {
    // Other buttons are used to select a tab by clicking directly on it
    for (std::int32_t i = 0; i < count_tabs(); i++) {
      if (tab_frame(i).contains(where) && i != this->selection()) {
        if (tab_at(i)->is_enabled()) {
          select(i);
        }
        return;
      }
    }
  }

  View::mouse_down(where);
}

void TabView::select(std::int32_t index) {
  // NewGUI: an index out of range changes nothing (Haiku selected the
  // selected tab again, which moved the focus tab; API consistency analysis
  // 2026-12-16T15-02-14, finding 37)
  if (index == selection() || index < 0 || index >= count_tabs()) {
    return;
  }

  // The pages' attach and detach hooks may destroy this view, remove tabs or
  // select another one (ADR-150). The selection is the new one before the
  // first of them runs; what a hook made of it stays.
  const ngui::details::ViewWatch watch(this);
  Tab* const old_tab = tab_at(selection());
  Tab* const new_tab = tab_at(index);
  const auto superseded = [this, &watch, new_tab] {
    return watch.destroyed() || tab_at(selection_) != new_tab;
  };
  selection_ = index;

  if (old_tab != nullptr) {
    old_tab->deselect();
    if (superseded()) {
      return;
    }
  }

  new_tab->select(container_view_);
  if (superseded()) {
    return;
  }

  // make the view visible through the layout if there is one
  auto* layout =
      dynamic_cast<layout::CardLayout*>(container_view_->get_layout());
  if (layout != nullptr) {
    layout->set_visible_item(selection_);
    if (superseded()) {
      return;
    }
  }

  invalidate();

  set_focus_tab(selection_, true);
}

std::int32_t TabView::selection() const { return selection_; }

void TabView::window_activated(bool active) {
  View::window_activated(active);

  if (is_focus()) {
    invalidate();
  }
}

void TabView::make_focus(bool focus) {
  // the hook of the view that had the focus may destroy this one or take it
  // out (ADR-150)
  const ngui::details::ViewWatch watch(this);
  View::make_focus(focus);
  if (watch.left_window()) {
    return;
  }

  set_focus_tab(selection(), focus);
}

void TabView::set_focus_tab(std::int32_t tab, bool focus) {
  if (tab >= count_tabs()) {
    tab = 0;
  }

  if (tab < 0) {
    tab = count_tabs() - 1;
  }

  if (focus) {
    if (tab == focus_) {
      return;
    }

    if (focus_ != -1) {
      if (tab_at(focus_) != nullptr) {
        tab_at(focus_)->make_focus(false);
      }
      invalidate();
    }
    if (tab_at(tab) != nullptr) {
      tab_at(tab)->make_focus(true);
      invalidate();
      focus_ = tab;
    }
  } else if (focus_ != -1) {
    if (tab_at(focus_) != nullptr) {
      tab_at(focus_)->make_focus(false);
    }
    invalidate();
    focus_ = -1;
  }
}

std::int32_t TabView::focus_tab() const { return focus_; }

void TabView::draw(look::DrawContext& context) {
  // NewGUI: a box the look runs through the tabs lies under them (18.12)
  if (look().tab_bar().over_content) {
    draw_box(context, tab_frame(selection_));
    draw_tabs(context);
  } else {
    draw_tabs(context);
    draw_box(context, tab_frame(selection_));
  }

  if (is_focus() && focus_ != -1) {
    tab_at(focus_)->draw_focus_mark(context, tab_frame(focus_));
  }
}

gfx::Rect TabView::draw_tabs(look::DrawContext& context) {
  gfx::Rect frame = bounds();
  const gfx::Color base =
      context.palette.get(look::ColorRole::panel_background);

  // the area around the tabs; tab_height() is a row less than they take
  if (tab_side_ == TabSide::top || tab_side_ == TabSide::bottom) {
    if (tab_side_ == TabSide::top) {
      frame.y1 = tab_height() + 1;
    } else {
      frame.y0 = frame.y1 - 1 - tab_height();
    }
  } else if (tab_side_ == TabSide::left || tab_side_ == TabSide::right) {
    if (tab_side_ == TabSide::left) {
      frame.x1 = tab_height() + 1;
    } else {
      frame.x0 = frame.x1 - 1 - tab_height();
    }
  }

  // draw frame behind tabs
  look().draw_tab_frame(context, frame, base, {}, look::BorderFlags{},
                        border_style_, side_border(tab_side_));

  // draw the tabs on top of the tab frame
  const std::int32_t tab_count = count_tabs();
  for (std::int32_t i = 0; i < tab_count; i++) {
    TabPosition position = TabPosition::any;
    if (i == selection_) {
      position = TabPosition::front;
    } else if (i == 0) {
      position = TabPosition::first;
    }
    this->tab_at(i)->draw_tab(context, this->tab_frame(i), position,
                              i != selection_ - 1);
  }

  return selection_ < this->count_tabs() ? this->tab_frame(selection_)
                                         : gfx::Rect{};
}

void TabView::draw_box(look::DrawContext& context,
                       gfx::Rect /* selected_tab_rect*/) {
  gfx::Rect frame = bounds();
  look::BorderFlags borders_to_draw = look::all_borders;
  // NewGUI: a look may run the box through the middle of the tabs, then it
  // is closed on every side (18.12)
  const bool over_content = look().tab_bar().over_content;
  const float tabs = over_content ? std::floor(tab_height() / 2) : tab_height();
  switch (tab_side_) {
    case TabSide::top:
      if (!over_content) {
        borders_to_draw =
            borders_to_draw & ~look::BorderFlags(look::Border::top);
      }
      frame.y0 = tabs;
      break;
    case TabSide::bottom:
      if (!over_content) {
        borders_to_draw =
            borders_to_draw & ~look::BorderFlags(look::Border::bottom);
      }
      frame.y1 -= tabs;
      break;
    case TabSide::left:
      if (!over_content) {
        borders_to_draw =
            borders_to_draw & ~look::BorderFlags(look::Border::left);
      }
      frame.x0 = tabs;
      break;
    case TabSide::right:
      if (!over_content) {
        borders_to_draw =
            borders_to_draw & ~look::BorderFlags(look::Border::right);
      }
      frame.x1 -= tabs;
      break;
  }

  const gfx::Color base =
      context.palette.get(look::ColorRole::panel_background);
  // NewGUI: the look may draw it unlike a box (18.13)
  if (border_style_ == BorderStyle::fancy) {
    look().draw_tab_content_frame(context, frame, base, borders_to_draw);
  } else if (border_style_ == BorderStyle::plain) {
    look().draw_border(context, frame, base, BorderStyle::plain, {},
                       borders_to_draw);
  }
  // BorderStyle::none draws no box
}

gfx::Rect TabView::tab_frame(std::int32_t index) const {
  if (index >= count_tabs() || index < 0) {
    return {};
  }

  const text::TextSystem& text = text::TextSystem::get_default();
  const float padding = std::ceil(look().default_label_spacing(text) * 3.3F);
  const float height = tab_height();
  // the tab whose first and last pixels along the side are \a first and
  // \a last
  const auto frame_at = [&](float first, float last) -> gfx::Rect {
    const gfx::Rect bounds = this->bounds();
    switch (tab_side_) {
      case TabSide::top:
        return {first, 0, last + 1, height + 1};
      case TabSide::bottom:
        return {first, bounds.y1 - 1 - height, last + 1, bounds.y1};
      case TabSide::left:
        return {0, first, height + 1, last + 1};
      case TabSide::right:
        return {bounds.x1 - 1 - height, first, bounds.x1, last + 1};
    }
    return {};
  };

  float width = padding * 5.0F;
  switch (tab_width_setting_) {
    case ButtonWidth::from_label: {
      float x = 0.0F;
      float length = 0.0F;
      for (std::int32_t i = 0; i < count_tabs(); i++) {
        const float tab_width = string_width(tab_at(i)->label()) + padding;
        if (i < index) {
          x += tab_width;
        }
        length += tab_width;
      }
      const float offset = tabs_offset(length);

      const float label_width = string_width(tab_at(index)->label());
      return frame_at(offset + x, offset + x + label_width + padding);
    }

    case ButtonWidth::from_widest:
      width = 0.0;
      for (std::int32_t i = 0; i < count_tabs(); i++) {
        const float tab_width = string_width(tab_at(i)->label()) + padding;
        width = std::max(tab_width, width);
      }
      [[fallthrough]];

    case ButtonWidth::as_usual:
    default:
      const float x = tabs_offset(static_cast<float>(count_tabs()) * width) +
                      (static_cast<float>(index) * width);
      return frame_at(x, x + width);
  }
}

gfx::Size TabView::size(gfx::Size container_size) const {
  // Haiku's sizes (pixels - 1), then the pixel count.
  gfx::Size size = tabs_min_size();
  const gfx::Size container{container_size.w - 1 + (2 * border_width()),
                            container_size.h - 1 + (2 * border_width())};
  size.w = std::max(container.w, size.w);
  size.h += container.h;

  return {std::min(size.w + 1, layout::size_unlimited),
          std::min(size.h + 1, layout::size_unlimited)};
}

gfx::Size TabView::min_size() {
  gfx::Size size{};
  if (get_layout() != nullptr) {
    size = get_layout()->min_size();
  } else {
    size = this->size(container_view_->min_size());
  }

  return layout::LayoutUtils::compose_size(explicit_min_size(), size);
}

gfx::Size TabView::max_size() {
  gfx::Size size{};
  if (get_layout() != nullptr) {
    size = get_layout()->max_size();
  } else {
    size = this->size(container_view_->max_size());
  }

  return layout::LayoutUtils::compose_size(explicit_max_size(), size);
}

gfx::Size TabView::preferred_size() {
  gfx::Size size{};
  if (get_layout() != nullptr) {
    size = get_layout()->preferred_size();
  } else {
    size = this->size(container_view_->preferred_size());
  }

  return layout::LayoutUtils::compose_size(explicit_preferred_size(), size);
}

void TabView::add_tab(std::unique_ptr<View> target, std::unique_ptr<Tab> tab) {
  if (tab == nullptr) {
    tab = std::make_unique<Tab>(std::move(target));
  } else {
    // a view the tab had is destroyed, as in Haiku
    (void)tab->set_view(std::move(target));
  }

  if (layout::Layout* cards = container_view_->get_layout()) {
    tab->add_card(*cards, count_tabs());
  }

  Tab* added = tab.get();
  tab_list_.push_back(std::move(tab));
  added->tab_view_ = this;

  // When we haven't had a any tabs before, but are already attached to the
  // window, select this one.
  if (count_tabs() == 1 && window() != nullptr) {
    select(0);
  }
}

std::unique_ptr<Tab> TabView::remove_tab(std::int32_t index) {
  if (index < 0 || index >= count_tabs()) {
    return nullptr;
  }

  std::unique_ptr<Tab> tab =
      std::move(tab_list_[static_cast<std::size_t>(index)]);
  tab_list_.erase(tab_list_.begin() + index);

  // the detach and attach hooks of the pages may destroy this view (ADR-150)
  const ngui::details::ViewWatch watch(this);
  tab->deselect();
  tab->tab_view_ = nullptr;
  if (watch.destroyed()) {
    return tab;
  }

  if (layout::Layout* cards = container_view_->get_layout()) {
    if (tab->view_ == nullptr) {
      remove_empty_card(*cards, index);
    } else if (tab->owned_view_ == nullptr) {
      tab->owned_view_ = cards->remove_view(tab->view_);
    }
  }

  if (count_tabs() == 0) {
    focus_ = -1;
    // NewGUI: no selection either (Haiku kept it)
    selection_ = -1;
  } else if (index <= selection_) {
    // NewGUI: the old index names another tab now; the tab before the
    // removed selected one is selected, or the first (Haiku reached it by
    // selecting -1, which selected the selected index again)
    const std::int32_t next = std::max(selection_ - 1, 0);
    selection_ = -1;
    select(next);
    if (watch.destroyed()) {
      return tab;
    }
  }

  if (focus_ >= 0) {
    if (focus_ == count_tabs() - 1 || count_tabs() == 0) {
      set_focus_tab(focus_, false);
    } else {
      set_focus_tab(focus_, true);
    }
  }

  return tab;
}

Tab* TabView::tab_at(std::int32_t index) {
  if (index < 0 || index >= count_tabs()) {
    return nullptr;
  }
  return tab_list_[static_cast<std::size_t>(index)].get();
}

const Tab* TabView::tab_at(std::int32_t index) const {
  if (index < 0 || index >= count_tabs()) {
    return nullptr;
  }
  return tab_list_[static_cast<std::size_t>(index)].get();
}

void TabView::set_tab_width(ButtonWidth width) {
  tab_width_setting_ = width;
  invalidate();
}

ButtonWidth TabView::tab_width() const { return tab_width_setting_; }

void TabView::set_tab_height(float height) {
  // NewGUI: a size outside its domain is normalized (ADR-138): no finite
  // number keeps the old height, a negative one is 0.
  if (!std::isfinite(height)) {
    return;
  }
  height = std::max(height, 0.0F);
  if (tab_height_ == height) {
    return;
  }

  tab_height_ = height;
  layout_container_view(get_layout() != nullptr);

  invalidate();
}

float TabView::tab_height() const {
  if (tab_height_.has_value()) {
    return *tab_height_;
  }
  // NewGUI: the look's height, a pixel count (18.13), else Haiku's, both
  // measured each time, since the font changes with the look
  const text::TextSystem& text = text::TextSystem::get_default();
  if (const std::optional<float> height =
          look().control_height(look::ControlKind::tab_bar, text)) {
    return *height - 1;
  }
  const text::FontHeight fh = details::ViewText::height(own_font(), text);
  return std::ceil(fh.ascent + fh.descent + fh.leading +
                   (look().default_label_spacing(text) * 1.3F));
}

void TabView::set_border(BorderStyle border_style) {
  if (border_style_ == border_style) {
    return;
  }

  border_style_ = border_style;

  layout_container_view(flags().has(ViewFlag::supports_layout));
  invalidate();
  // NewGUI: the tabs' views lie on the surface of a fancy border or not
  // (18.11)
  ngui::details::invalidate_descendants(*this);
}

BorderStyle TabView::border() const { return border_style_; }

void TabView::set_tab_side(TabSide tab_side) {
  if (tab_side_ == tab_side) {
    return;
  }

  tab_side_ = tab_side;
  layout_container_view(flags().has(ViewFlag::supports_layout));
  invalidate();
}

TabSide TabView::tab_side() const { return tab_side_; }

View* TabView::container_view() { return container_view_; }

const View* TabView::container_view() const { return container_view_; }

std::int32_t TabView::count_tabs() const {
  return static_cast<std::int32_t>(tab_list_.size());
}

View* TabView::view_for_tab(std::int32_t tab_index) {
  Tab* tab = tab_at(tab_index);
  if (tab != nullptr) {
    return tab->view();
  }

  return nullptr;
}

const View* TabView::view_for_tab(std::int32_t tab_index) const {
  const Tab* tab = tab_at(tab_index);
  if (tab != nullptr) {
    return tab->view();
  }

  return nullptr;
}

std::int32_t TabView::index_of(const Tab* tab) const {
  if (tab != nullptr) {
    const std::int32_t tab_count = count_tabs();
    for (std::int32_t index = 0; index < tab_count; index++) {
      if (tab_at(index) == tab) {
        return index;
      }
    }
  }

  return -1;
}

void TabView::init_object(bool layouted, ButtonWidth width) {
  tab_width_setting_ = width;
  selection_ = -1;
  focus_ = -1;
  border_style_ = BorderStyle::fancy;
  tab_side_ = TabSide::top;

  set_view_color(look::ColorRole::panel_background);

  init_container_view(layouted);
}

void TabView::init_container_view(bool layouted) {
  std::unique_ptr<View> container;
  if (layouted) {
    if (get_layout() == nullptr) {
      set_layout(std::make_unique<layout::GroupLayout>(
          layout::Orientation::horizontal));
    }
    container = std::make_unique<View>("view container", ViewFlag::will_draw);
    container->set_layout(std::make_unique<layout::CardLayout>());
  } else {
    container = std::make_unique<View>(bounds(), "view container", follow_all,
                                       ViewFlag::will_draw);
  }

  container_view_ = container.get();
  layout_container_view(layouted);
  container_view_->set_view_color(look::ColorRole::panel_background);
  add_child(std::move(container));
}

gfx::Size TabView::tabs_min_size() const {
  // Haiku's size: the height of the tabs, the width of the first two
  gfx::Size size{0.0F, tab_height()};
  const std::int32_t count = std::min(2, count_tabs());
  for (std::int32_t i = 0; i < count; i++) {
    size.w += tab_frame(i).width() - 1;
  }

  return size;
}

std::optional<gfx::Color> TabView::child_surface(
    const View& child, const look::Palette& palette) const {
  // NewGUI: the views of the tabs lie on the surface of the box the look
  // fills (18.11)
  if (border_style_ != BorderStyle::fancy || &child != container_view_) {
    return std::nullopt;
  }
  return look().tab_background(palette);
}

// Where the first tab begins along the tab side: after the window spacing,
// as in Haiku, or, if the look centers the tabs (18.12), so that tabs
// \a length long lie in the middle of the side.
float TabView::tabs_offset(float length) const {
  if (!look().tab_bar().centered) {
    return layout::LayoutUtils::compose_spacing(layout::use_window_spacing);
  }
  const gfx::Rect bounds = this->bounds();
  const bool across = tab_side_ == TabSide::top || tab_side_ == TabSide::bottom;
  const float side = across ? bounds.width() : bounds.height();
  return std::max(0.0F, std::floor((side - length) / 2));
}

float TabView::border_width() const {
  switch (border_style_) {
    default:
    case BorderStyle::fancy:
      return 3.0F;
    case BorderStyle::plain:
      return 1.0F;
    case BorderStyle::none:
      return 0.0F;
  }
}

void TabView::layout_container_view(bool layouted) {
  const float border_width = this->border_width();
  if (layouted) {
    float top_border_offset = 0.0F;
    switch (border_style_) {
      default:
      case BorderStyle::fancy:
        top_border_offset = 1.0F;
        break;
      case BorderStyle::plain:
        top_border_offset = 0.0F;
        break;
      case BorderStyle::none:
        top_border_offset = -1.0F;
        break;
    }
    auto* layout = dynamic_cast<layout::GroupLayout*>(get_layout());
    if (layout != nullptr) {
      const float inset = border_width + tab_height() - top_border_offset;
      switch (tab_side_) {
        case TabSide::top:
          layout->set_insets(border_width, inset, border_width, border_width);
          break;
        case TabSide::bottom:
          layout->set_insets(border_width, border_width, border_width, inset);
          break;
        case TabSide::left:
          layout->set_insets(inset, border_width, border_width, border_width);
          break;
        case TabSide::right:
          layout->set_insets(border_width, border_width, inset, border_width);
          break;
      }
    }
  } else {
    gfx::Rect bounds = this->bounds();
    switch (tab_side_) {
      case TabSide::top:
        bounds.y0 += tab_height();
        break;
      case TabSide::bottom:
        bounds.y1 -= tab_height();
        break;
      case TabSide::left:
        bounds.x0 += tab_height();
        break;
      case TabSide::right:
        bounds.x1 -= tab_height();
        break;
    }
    bounds.inset_by(border_width, border_width);

    container_view_->move_to(bounds.left_top());
    container_view_->resize_to(bounds.width(), bounds.height());
  }
}

void TabView::get_accessible_info(accessibility::AccessibleInfo* info) const {
  View::get_accessible_info(info);
  if (info != nullptr) {
    info->role = accessibility::AccessibleRole::tab_list;
  }
}

void TabView::get_accessible_items(
    std::vector<accessibility::AccessibleItem>* items) const {
  if (items == nullptr) {
    return;
  }
  for (std::int32_t i = 0; i < count_tabs(); i++) {
    const Tab* tab = tab_at(i);
    accessibility::AccessibleItem entry;
    entry.info.role = accessibility::AccessibleRole::tab;
    entry.info.name = tab->label();
    if (i == selection()) {
      entry.info.states |= accessibility::AccessibleState::selected;
    }
    if (!tab->is_enabled()) {
      entry.info.states |= accessibility::AccessibleState::disabled;
    } else {
      entry.info.actions |= accessibility::AccessibleAction::click;
    }
    entry.frame = tab_frame(i);
    items->push_back(std::move(entry));
  }
}

std::expected<void, Error> TabView::perform_accessible_item_action(
    std::int32_t index, accessibility::AccessibleAction action,
    const Message& data) {
  const Tab* tab = tab_at(index);
  if (tab == nullptr) {
    return failure(ErrorCode::not_found, "no such tab");
  }
  if (action != accessibility::AccessibleAction::click) {
    return View::perform_accessible_item_action(index, action, data);
  }
  if (!tab->is_enabled()) {
    return failure(ErrorCode::not_supported, "the tab is disabled");
  }
  select(index);
  return {};
}

}  // namespace ngui::widgets
