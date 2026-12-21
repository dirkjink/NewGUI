/*
 * Copyright 2009-2012, Axel Dörfler, axeld@pinc-software.de.
 * Copyright 2009, Stephan Aßmus <superstippi@gmx.de>.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// Ported from Haiku: src/kits/interface/ToolTip.cpp and
// src/kits/interface/ToolTipManager.cpp (commit b1d497bb69).
//
// Differences to Haiku:
// - The tooltip is a popup of the window of its view (ToolTipPopup), drawn
//   and fed in that window's thread, not a ToolTipWindow with its own
//   thread; one per window. ToolTipManager keeps the delays and passes
//   show_tip() and hide_tip() to the window.
// - The popup has no window border of the window system: ToolTipView
//   draws the one pixel border of B_BORDERED_WINDOW_LOOK itself, outside
//   the area Haiku's ResetWindowFrame() computes.
// - Shown again for the same owner with another tip (get_tool_tip_at() of a
//   view with several), the new tip replaces the old one; Haiku moved the
//   old one.
// - ResetWindowFrame() cut a tip that reaches out of the screen by the
//   wrong amount: on the left and the top it grew instead (the distance
//   subtracted with the wrong sign), at the bottom it was cut by the
//   distance instead of to the screen's edge. It is cut to the screen
//   (found by the fuzz target ToolTip).
// - No archiving, no locking: a tip's content is changed from the thread of
//   the window that shows it.

#include <libngui/widgets/tool_tip.hpp>

#include <libngui/clock.hpp>
#include <libngui/compat/private/compat_view.hpp>
#include <libngui/compat/private/interface_defs.hpp>
#include <libngui/compat/private/point.hpp>
#include <libngui/compat/private/rect.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/group_layout.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/messenger.hpp>
#include <libngui/private/screen_frame.hpp>
#include <libngui/private/widget_window_access.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/private/tool_tip_popup.hpp>
#include <libngui/widgets/text_view.hpp>
#include <libngui/window.hpp>

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <utility>

namespace ngui::widgets {

namespace {

using compat::Point;
using compat::Rect;

// Haiku's delays: 0.75 s before a tip shows, 0.05 s before it hides.
constexpr std::int64_t default_show_delay_micros = 750'000;
constexpr std::int64_t default_hide_delay_micros = 50'000;

std::atomic<std::int64_t>& show_delay_micros() {
  static std::atomic<std::int64_t> value{default_show_delay_micros};
  return value;
}
std::atomic<std::int64_t>& hide_delay_micros() {
  static std::atomic<std::int64_t> value{default_hide_delay_micros};
  return value;
}

// Guards which popup shows a tooltip and which of the two has its view
// (ToolTip::shown_in_ and owned_view_): views of several windows, each on
// its own thread, may share one tooltip. Held for these two members only,
// never while a hook or a view is called.
std::mutex& showing_lock() {
  static std::mutex lock;
  return lock;
}

// The view of the popup (Haiku's ToolTipView): the tip's view in a group
// layout with half the item spacing around it, and the border.
class ToolTipView : public View {
 public:
  ToolTipView()
      : View({0, 0, 10, 10}, "tool tip", follow_left_top, ViewFlag::will_draw) {
    set_view_color(look::ColorRole::tool_tip_background);
    auto layout =
        std::make_unique<layout::GroupLayout>(layout::Orientation::vertical);
    // NewGUI: one pixel more for the border
    const float inset =
        layout::LayoutUtils::compose_spacing(layout::use_half_item_spacing) + 1;
    layout->set_insets(inset);
    (void)set_layout(std::move(layout));
  }

  void draw(look::DrawContext& context) override {
    // NewGUI: the one pixel border of B_BORDERED_WINDOW_LOOK, as
    // MenuFrame draws it.
    const gfx::Rect bounds = this->bounds();
    compat::CompatView view(context);
    view.set_high_color(compat::tint_color(
        compat::to_rgb_color(
            context.palette.get(look::ColorRole::window_border)),
        look::darken3_tint));
    view.stroke_rect(Rect(bounds.x0, bounds.y0, bounds.x1 - 1, bounds.y1 - 1));
  }
};

}  // namespace

ToolTip::ToolTip(std::unique_ptr<View> view)
    : owned_view_(std::move(view)), view_(owned_view_.get()) {
  const float spacing =
      layout::LayoutUtils::compose_spacing(layout::use_big_spacing);
  relative_location_ = {spacing, spacing};
}

ToolTip::~ToolTip() = default;

View* ToolTip::view() const { return view_; }

void ToolTip::set_sticky(bool enable) { is_sticky_ = enable; }

bool ToolTip::is_sticky() const { return is_sticky_; }

void ToolTip::set_mouse_relative_location(gfx::Point location) {
  relative_location_ = location;
}

gfx::Point ToolTip::mouse_relative_location() const {
  return relative_location_;
}

void ToolTip::set_alignment(layout::Alignment alignment) {
  alignment_ = alignment;
}

layout::Alignment ToolTip::alignment() const { return alignment_; }

void ToolTip::attached_to_window() {}

void ToolTip::detached_from_window() {}

void ToolTip::content_changed() {
  details::ToolTipPopup* popup = nullptr;
  {
    const std::scoped_lock guard(showing_lock());
    popup = shown_in_;
  }
  if (popup != nullptr) {
    popup->content_changed();
  }
}

namespace {

std::unique_ptr<TextView> make_text_view(std::string_view text) {
  auto view = std::make_unique<TextView>("tool tip text");
  view->set_text(text);
  view->make_editable(false);
  view->set_view_color(look::ColorRole::tool_tip_background);
  view->set_text_color(look::ColorRole::tool_tip_text);
  view->set_word_wrap(false);
  // NewGUI: set_word_wrap() scrolled to the caret while the view had no
  // size yet (as Haiku's does); a tooltip shows its text from the start.
  view->scroll_to({0, 0});
  return view;
}

}  // namespace

TextToolTip::TextToolTip(std::string_view text)
    : ToolTip(make_text_view(text)),
      text_view_(dynamic_cast<TextView*>(view())) {}

std::string TextToolTip::text() const {
  return std::string(text_view_->text());
}

void TextToolTip::set_text(std::string_view text) {
  text_view_->set_text(text);
  text_view_->invalidate_layout();
  content_changed();
}

ToolTipManager* ToolTipManager::manager() {
  static ToolTipManager manager;
  return &manager;
}

void
// NOLINTNEXTLINE(performance-unnecessary-value-param): the API in tool_tip.hpp
ToolTipManager::show_tip(std::shared_ptr<widgets::ToolTip> tip,
                         gfx::Point where, const View* owner) {
  if (owner == nullptr || owner->window() == nullptr) {
    return;
  }
  Window* window = owner->window();
  ngui::details::WidgetWindowAccess::make_tool_tip(*window).show(tip, where,
                                                                 owner);
}

void ToolTipManager::hide_tip() {
  Window* window = ngui::details::WidgetWindowAccess::dispatching_window();
  if (details::ToolTipPopup* tip =
          window != nullptr
              ? ngui::details::WidgetWindowAccess::tool_tip(*window)
              : nullptr;
      tip != nullptr) {
    tip->hide();
  }
}

void ToolTipManager::set_show_delay(Clock::Time delay) {
  // between 10ms and 3s
  show_delay_micros() = std::clamp<std::int64_t>(delay.count(), 10000, 3000000);
}

Clock::Time ToolTipManager::show_delay() {
  return Clock::Time(show_delay_micros().load());
}

void ToolTipManager::set_hide_delay(Clock::Time delay) {
  // between 0 and 0.5s
  hide_delay_micros() = std::clamp<std::int64_t>(delay.count(), 0, 500000);
}

Clock::Time ToolTipManager::hide_delay() {
  return Clock::Time(hide_delay_micros().load());
}

details::ToolTipPopup::ToolTipPopup(Window* window) : window_(window) {}

details::ToolTipPopup::~ToolTipPopup() { close(); }

void details::ToolTipPopup::show(const std::shared_ptr<widgets::ToolTip>& tip,
                                 gfx::Point where, const View* owner) {
  if (tip == nullptr || retired_) {
    return;
  }
  if (view_ != nullptr && tip_ == tip) {
    // Haiku's kMsgShowToolTip to the window that shows it
    owner_ = owner;
    reset_frame(where);
    hidden_ = false;
    closer_.reset();
    return;
  }

  close();
  // NewGUI: the tip that just closed showed another one from its hook,
  // which stays
  if (view_ != nullptr) {
    return;
  }
  std::unique_ptr<View> content;
  {
    const std::scoped_lock guard(showing_lock());
    // shown in another window
    if (tip->shown_in_ != nullptr || tip->owned_view_ == nullptr) {
      return;
    }
    content = std::move(tip->owned_view_);
    tip->shown_in_ = this;
  }

  auto root = std::make_unique<ToolTipView>();
  (void)root->add_child(std::move(content));
  tip_ = tip;
  owner_ = owner;
  hidden_ = false;
  view_ = root.get();
  // figure out size and location
  reset_frame(where);
  (void)ngui::details::WidgetWindowAccess::open_popup_surface(
      *window_, std::move(root), true);
  // NewGUI: the hook last, when the popup is whole (Haiku: when the tip's
  // view was attached to its window): it may show another tip, which
  // closes this one, or close it itself.
  tip->attached_to_window();
}

void details::ToolTipPopup::hide() {
  // Haiku's ToolTipView::HideTip()
  if (view_ == nullptr || hidden_) {
    return;
  }

  hidden_ = true;
  const Clock::Time delay = ToolTipManager::hide_delay();
  if (delay > Clock::Time::zero()) {
    closer_ = std::make_unique<MessageRunner>(
        Messenger(window_), Message(details::tool_tip_close), delay, 1);
  } else {
    (void)Messenger(window_).send_message(details::tool_tip_close);
  }
}

void details::ToolTipPopup::close() {
  if (view_ == nullptr) {
    return;
  }

  // NewGUI: the popup has let go of the tip before the tip hears of it: its
  // hook may show a tip again, this one included.
  const std::shared_ptr<widgets::ToolTip> tip = std::move(tip_);
  View* const view = std::exchange(view_, nullptr);
  owner_ = nullptr;
  hidden_ = false;
  closer_.reset();

  std::unique_ptr<View> root =
      ngui::details::WidgetWindowAccess::close_popup_surface(*window_, view);
  // don't delete this one: the tip keeps its view
  std::unique_ptr<View> content =
      root != nullptr ? root->remove_child(tip->view_) : nullptr;
  {
    const std::scoped_lock guard(showing_lock());
    if (root != nullptr) {
      tip->owned_view_ = std::move(content);
    }
    tip->shown_in_ = nullptr;
  }
  if (root != nullptr) {
    ngui::details::WidgetWindowAccess::dispose_later(*window_, std::move(root));
  }
  tip->detached_from_window();
}

void details::ToolTipPopup::close_if_hidden() {
  if (hidden_) {
    close();
  }
}

void details::ToolTipPopup::retire() {
  retired_ = true;
  close();
}

void details::ToolTipPopup::mouse_moved(gfx::Point where) {
  if (view_ == nullptr) {
    return;
  }
  if (tip_->is_sticky()) {
    reset_frame(where);
  } else {
    // close with the preferred delay in case the mouse just moved
    hide();
  }
}

void details::ToolTipPopup::mouse_moved_over(gfx::Point where) {
  if (view_ == nullptr) {
    return;
  }
  if (tip_->is_sticky()) {
    reset_frame(where);
  } else {
    // close instantly if the user managed to enter
    close();
  }
}

void details::ToolTipPopup::key_down() {
  if (view_ != nullptr && !tip_->is_sticky()) {
    hide();
  }
}

void details::ToolTipPopup::view_detached(const View* view) {
  if (view_ != nullptr && view == owner_) {
    close();
  }
}

void details::ToolTipPopup::content_changed() {
  if (view_ == nullptr) {
    return;
  }
  view_->invalidate_layout(true);
  reset_frame(where_);
}

View* details::ToolTipPopup::popup() const { return view_; }

const View* details::ToolTipPopup::owner() const { return owner_; }

namespace {

// The height of a tip of \a width at \a where: cut to the room above or
// below the cursor when there is none beside it.
float height_beside_cursor(float width, float height, Point where, Point offset,
                           const Rect& screen_frame) {
  if (width > where.x - screen_frame.left &&
      width > screen_frame.right - where.x) {
    // There is no space to put the tip to the left or the right of the
    // cursor, it can either be below or above it
    if (height > where.y - screen_frame.top &&
        where.y - screen_frame.top > screen_frame.height() / 2) {
      height = where.y - offset.y - screen_frame.top;
    } else if (height > screen_frame.bottom - where.y &&
               screen_frame.bottom - where.y > screen_frame.height() / 2) {
      height = screen_frame.bottom - where.y - offset.y;
    }
  }
  return height;
}

// Places \a location horizontally by \a horizontal; true if the tip does
// not fit there.
bool place_horizontally(layout::HorizontalAlignment horizontal, float width,
                        Point offset, const Rect& screen_frame,
                        Point& location) {
  bool does_not_fit = false;
  switch (horizontal) {
    case layout::HorizontalAlignment::left:
      location.x -= width + offset.x;
      if (location.x < screen_frame.left) {
        location.x = screen_frame.left;
        does_not_fit = true;
      }
      break;
    case layout::HorizontalAlignment::center:
      location.x -= width / 2 - offset.x;
      if (location.x < screen_frame.left) {
        location.x = screen_frame.left;
        does_not_fit = true;
      } else if (location.x + width > screen_frame.right) {
        location.x = screen_frame.right - width;
        does_not_fit = true;
      }
      break;

    default:
      location.x += offset.x;
      if (location.x + width > screen_frame.right) {
        location.x = screen_frame.right - width;
        does_not_fit = true;
      }
      break;
  }
  return does_not_fit;
}

// Places \a location vertically by \a vertical, on the other side or
// under the cursor if the tip does not fit there.
void place_vertically(layout::VerticalAlignment vertical, float height,
                      Point where, Point offset, const Rect& screen_frame,
                      Point& location) {
  // Adjust the tooltip position in cases where it would be partly out of the
  // screen frame. Try to fit the tooltip on the requested side of the
  // cursor, if that fails, try the opposite side, and if that fails again,
  // give up and leave the tooltip under the mouse cursor.
  bool first_try = true;
  while (true) {
    switch (vertical) {
      case layout::VerticalAlignment::top:
        location.y = where.y - height - offset.y;
        if (location.y < screen_frame.top) {
          vertical = first_try ? layout::VerticalAlignment::bottom
                               : layout::VerticalAlignment::middle;
          first_try = false;
          continue;
        }
        break;

      case layout::VerticalAlignment::middle:
        location.y -= height / 2 - offset.y;
        if (location.y < screen_frame.top) {
          location.y = screen_frame.top;
        } else if (location.y + height > screen_frame.bottom) {
          location.y = screen_frame.bottom - height;
        }
        break;

      default:
        location.y = where.y + offset.y;
        if (location.y + height > screen_frame.bottom) {
          vertical = first_try ? layout::VerticalAlignment::top
                               : layout::VerticalAlignment::middle;
          first_try = false;
          continue;
        }
        break;
    }
    break;
  }
}

// Cuts the tip at \a where of \a width and \a height to \a screen_frame.
void cut_to_screen(const Rect& screen_frame, Point& where, float& width,
                   float& height) {
  // Cut off any out-of-screen areas
  // NewGUI: by the part outside; Haiku subtracted the negative distance on
  // the left and the top (the tip grew) and subtracted the distance at the
  // bottom.
  if (screen_frame.left > where.x) {
    width -= screen_frame.left - where.x;
    where.x = screen_frame.left;
  } else if (screen_frame.right < where.x + width) {
    width = screen_frame.right - where.x;
  }

  if (screen_frame.top > where.y) {
    height -= screen_frame.top - where.y;
    where.y = screen_frame.top;
  } else if (screen_frame.bottom < where.y + height) {
    height = screen_frame.bottom - where.y;
  }
}

}  // namespace

// Tries to find the right frame to show the tool tip in, trying to use the
// alignment that the tool tip specifies. Makes sure the tool tip can be shown
// on screen in its entirety, ie. it will resize the window if necessary.
void details::ToolTipPopup::reset_frame(gfx::Point screen_where) {
  where_ = screen_where;
  if (view_ == nullptr) {
    return;
  }

  // NewGUI: Haiku's sizes are one less than the pixel counts of
  // preferred_size(); the border is outside them.
  const gfx::Size preferred = view_->preferred_size();
  float width = preferred.w - 2 - 1;
  float height = preferred.h - 2 - 1;
  Point where(screen_where.x, screen_where.y);
  const Rect screen_frame =
      ngui::details::screen_frame_at(screen_where).inset_by_self(2, 2);
  const gfx::Point relative = tip_->mouse_relative_location();
  const Point offset(relative.x, relative.y);

  // Ensure that the tip can be placed on screen completely
  width = std::min(width, screen_frame.width());

  height = height_beside_cursor(width, height, where, offset, screen_frame);

  // Find best alignment, starting with the requested one
  layout::Alignment alignment = tip_->alignment();
  Point location = where;
  const bool does_not_fit = place_horizontally(alignment.horizontal, width,
                                               offset, screen_frame, location);

  if ((does_not_fit &&
       alignment.vertical == layout::VerticalAlignment::middle) ||
      (alignment.vertical == layout::VerticalAlignment::middle &&
       alignment.horizontal == layout::HorizontalAlignment::center)) {
    alignment.vertical = layout::VerticalAlignment::bottom;
  }

  place_vertically(alignment.vertical, height, where, offset, screen_frame,
                   location);

  where = location;

  cut_to_screen(screen_frame, where, width, height);

  // Change window frame: NewGUI: the popup with its border around it
  view_->move_to({where.x - 1, where.y - 1});
  view_->resize_to(width + 1 + 2, height + 1 + 2);
}

}  // namespace ngui::widgets
