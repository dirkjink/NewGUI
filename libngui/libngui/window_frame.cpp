/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The part of Window that handles the frame of a window: the resize cursor and
// hit test, the tracking of the frame by the mouse, the control and frame
// looks, the decorator settings, the window's look, type and feel, and the
// geometry of frame and resize borders. The other parts are in window.cpp and
// the other window_*.cpp files.

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/clock.hpp>
#include <libngui/cursor.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/backend_registry.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/extension/native_window.hpp>
#include <libngui/gfx/int_rect.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/rrect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout.hpp>
#include <libngui/layout/layout_item.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/look/material.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/look/window_decorator.hpp>
#include <libngui/message.hpp>
#include <libngui/message_runner.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/private/application_private.hpp>
#include <libngui/private/byte_view.hpp>
#include <libngui/private/cursor_state.hpp>
#include <libngui/private/drag_data.hpp>
#include <libngui/private/frame_trace.hpp>
#include <libngui/private/looper_port.hpp>
#include <libngui/private/scripting_support.hpp>
#include <libngui/private/view_private.hpp>
#include <libngui/private/window_internal.hpp>
#include <libngui/private/window_list.hpp>
#include <libngui/property_info.hpp>
#include <libngui/remote/private/recorder.hpp>
#include <libngui/standard_cursor.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/button.hpp>
#include <libngui/widgets/menu_bar.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/widgets/private/menu_private.hpp>
#include <libngui/widgets/private/tool_tip_popup.hpp>
#include <libngui/widgets/separator_item.hpp>
#include <libngui/widgets/text_view.hpp>
#include <libngui/widgets/tool_tip.hpp>
#include <libngui/window.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <expected>
#include <format>
#include <functional>
#include <future>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace ngui {

namespace {

// NewGUI (18.9): the cursor over a frame's \a region that resizes; the
// arrow for a region that is no border or corner.
StandardCursor resize_cursor(look::WindowDecorator::Region region) {
  using Region = look::WindowDecorator::Region;
  switch (region) {
    case Region::left_border:
    case Region::right_border:
      return StandardCursor::resize_east_west;
    case Region::top_border:
    case Region::bottom_border:
      return StandardCursor::resize_north_south;
    case Region::left_top_corner:
    case Region::right_bottom_corner:
      return StandardCursor::resize_north_west_south_east;
    case Region::right_top_corner:
    case Region::left_bottom_corner:
      return StandardCursor::resize_north_east_south_west;
    default:
      return StandardCursor::system_default;
  }
}

// NewGUI (18.9): what a press on a frame's \a region that resizes does in
// the window system; nullopt for a region that is no border or corner.
std::optional<platform::extension::WindowFrameHit> resize_hit(
    look::WindowDecorator::Region region) {
  using Region = look::WindowDecorator::Region;
  using Hit = platform::extension::WindowFrameHit;
  switch (region) {
    case Region::left_border:
      return Hit::resize_left;
    case Region::right_border:
      return Hit::resize_right;
    case Region::top_border:
      return Hit::resize_top;
    case Region::bottom_border:
      return Hit::resize_bottom;
    case Region::left_top_corner:
      return Hit::resize_top_left;
    case Region::right_top_corner:
      return Hit::resize_top_right;
    case Region::left_bottom_corner:
      return Hit::resize_bottom_left;
    case Region::right_bottom_corner:
      return Hit::resize_bottom_right;
    default:
      return std::nullopt;
  }
}

// The name of a part of the frame, for the trace (NGUI_TRACE_FRAME). A
// switch without a default, so that the compiler reports a part that has no
// name here (-Wswitch).
const char* frame_region_name(look::WindowDecorator::Region region) {
  using Region = look::WindowDecorator::Region;
  switch (region) {
    case Region::none:
      return "none";
    case Region::title_bar:
      return "title bar";
    case Region::close_button:
      return "close button";
    case Region::zoom_button:
      return "zoom button";
    case Region::minimize_button:
      return "minimize button";
    case Region::left_border:
      return "left border";
    case Region::right_border:
      return "right border";
    case Region::top_border:
      return "top border";
    case Region::bottom_border:
      return "bottom border";
    case Region::left_top_corner:
      return "left top corner";
    case Region::left_bottom_corner:
      return "left bottom corner";
    case Region::right_top_corner:
      return "right top corner";
    case Region::right_bottom_corner:
      return "right bottom corner";
  }
  // a value outside the enumeration, only possible through a cast
  return "unknown";
}

// The borders a resize by the borders moves: those nearest to where it was
// pressed.
struct ResizedBorders {
  bool left = false;
  bool right = false;
  bool top = false;
  bool bottom = false;
};

// The borders nearest to \a region, the part of the frame pressed.
ResizedBorders resized_borders(look::WindowDecorator::Region region) {
  using Region = look::WindowDecorator::Region;
  ResizedBorders borders;
  borders.left = region == Region::left_border ||
                 region == Region::left_top_corner ||
                 region == Region::left_bottom_corner;
  borders.right = region == Region::right_border ||
                  region == Region::right_top_corner ||
                  region == Region::right_bottom_corner;
  borders.top =
      region == Region::top_border || region == Region::title_bar ||
      region == Region::close_button || region == Region::zoom_button ||
      region == Region::minimize_button || region == Region::left_top_corner ||
      region == Region::right_top_corner;
  borders.bottom = region == Region::bottom_border ||
                   region == Region::left_bottom_corner ||
                   region == Region::right_bottom_corner;
  return borders;
}

// The region of the first resize area of \a decorator that contains
// \a where, if one does.
std::optional<look::WindowDecorator::Region> resize_area_at(
    const look::WindowDecorator& decorator, gfx::Point where) {
  for (const look::WindowDecorator::ResizeArea& area :
       decorator.resize_areas()) {
    if (area.rect.contains(where)) {
      return area.region;
    }
  }
  return std::nullopt;
}

// The resize cursor where \a decorator resizes, if it does at \a where.
std::optional<StandardCursor> frame_resize_cursor(
    const look::WindowDecorator& decorator, gfx::Point where) {
  if (const auto region = resize_area_at(decorator, where);
      region.has_value()) {
    return resize_cursor(*region);
  }
  if (decorator.resize_rect().contains(where)) {
    return resize_cursor(look::WindowDecorator::Region::right_bottom_corner);
  }
  return std::nullopt;
}

}  // namespace

void Window::take_look() {
  look_ = own_look_ != nullptr ? own_look_ : look::LookRegistry::default_look();
  // the colors too: one palette for the whole frame
  palette_ = look::Palette::current();
}

// The look whose frame the window gets: the application's choice
// (Application::set_window_frames() with a look), if it is registered, fits
// the backend and has a frame; otherwise the window's own look.
std::shared_ptr<const look::ControlLook> Window::frame_look() const {
  const std::string id = Application::window_frames_look();
  if (id.empty()) {
    return look_;
  }
  const gfx::extension::Caps caps =
      backend_ != nullptr ? backend_->capabilities()
                          : look::LookRegistry::get_default().backend_caps();
  auto found = look::LookRegistry::get_default().find(id, caps);
  if (!found.has_value() || *found == nullptr ||
      (*found)->create_window_decorator(text::TextSystem::get_default()) ==
          nullptr) {
    return look_;
  }
  return *found;
}

const look::Palette& Window::frame_palette() const { return palette_; }

std::expected<void, Error> Window::set_control_look(std::string_view id) {
  std::shared_ptr<const look::ControlLook> look;
  if (!id.empty()) {
    const gfx::extension::Caps caps =
        backend_ != nullptr ? backend_->capabilities()
                            : look::LookRegistry::get_default().backend_caps();
    auto found = look::LookRegistry::get_default().find(id, caps);
    if (!found.has_value()) {
      return std::unexpected(found.error());
    }
    look = std::move(*found);
  }
  if (look == own_look_) {
    return {};
  }
  own_look_ = std::move(look);
  look_changed();
  return {};
}

// Rule L11: the metrics may have changed, so the layout is redone, and every
// view records its DisplayList anew with the new look, popups included.
void Window::look_changed() {
  take_look();
  // NewGUI's frame follows the look, if the new one has a decorator; a
  // frame of the application's chosen look stays (set_window_frames())
  const std::shared_ptr<const look::ControlLook> frame_look =
      this->frame_look();
  if (decorator_ != nullptr && frame_look != decorator_look_) {
    std::unique_ptr<look::WindowDecorator> next =
        frame_look->create_window_decorator(text::TextSystem::get_default());
    if (next != nullptr) {
      next->set_window_look(decorator_->window_look());
      next->set_flags(decorator_->window_flags());
      next->set_title(decorator_->title());
      next->set_focus(decorator_->is_focus());
      next->set_content_size({frame_.width(), frame_.height()});
      // the old frame goes before the look that made it
      decorator_ = std::move(next);
      decorator_look_ = frame_look;
      // the content stays where it is; the window around it changes
      if (platform_window_ != nullptr) {
        const gfx::Rect outer = platform_frame(frame_);
        platform_window_->move_to({outer.x0, outer.y0});
        platform_window_->resize_to({outer.width(), outer.height()});
        set_size_limits(min_size_.w, max_size_.w, min_size_.h, max_size_.h);
      }
      surface_.reset();
      frame_changed();
    }
  }
  root_->invalidate_layout(true);
  details::for_each_view(root_.get(), [](View* view) { view->invalidate(); });
  // a layout hook may open or close popups (next_popup())
  std::vector<std::int32_t> visited;
  while (const PopupSurface* popup = next_popup(visited)) {
    View* const root = popup->root.get();
    root->invalidate_layout(true);
    // View::layout_invalidated() may have closed this popup
    if (popup_of(root) != nullptr) {
      details::for_each_view(root, [](View* view) { view->invalidate(); });
    }
  }
}

std::expected<void, Error> Window::set_decorator_settings(
    const Message& settings) {
  if (decorator_ == nullptr) {
    return failure(ErrorCode::not_supported,
                   "the window system draws the frame");
  }
  if (const std::expected<float, Error> location =
          settings.find_float("tab location")) {
    if (decorator_->set_tab_offset(*location)) {
      frame_changed();
    }
  }
  return {};
}

std::expected<void, Error> Window::get_decorator_settings(
    Message* settings) const {
  if (decorator_ == nullptr) {
    return failure(ErrorCode::not_supported,
                   "the window system draws the frame");
  }
  if (settings == nullptr) {
    return failure(ErrorCode::invalid_argument, "no message");
  }
  // the tab on the desktop, as Haiku's decorators give it
  const gfx::Rect tab = decorator_->title_bar_rect();
  (void)settings->add_rect(
      "tab frame", {frame_.x0 + tab.x0, frame_.y0 + tab.y0, frame_.x0 + tab.x1,
                    frame_.y0 + tab.y1});
  // the frame's left side, which is the border's width in Haiku's frames
  (void)settings->add_float("border width", -decorator_->bounds().x0);
  (void)settings->add_float("tab location", decorator_->tab_offset());
  return {};
}

void Window::set_look(WindowLook look) {
  if (look == window_look_) {
    return;
  }
  window_look_ = look;
  if (!look_frames_) {
    // the window system's frame
    if (platform_window_ != nullptr) {
      platform_window_->set_decorated(look != WindowLook::no_border);
    }
    return;
  }
  // NewGUI's frame, made, changed or taken away (the window is
  // transparent, so it can go without)
  if (look == WindowLook::no_border) {
    decorator_.reset();
    decorator_look_.reset();
    // its drag and its cursor go with it (finding 30 of the defect
    // analysis of 2026-12-06): the views' cursor at once.
    // Invariant: a hook of the window or its views may get here while
    // frame_tracking_moved() or resize_by_borders() hold a reference to
    // *frame_tracking_ and use decorator_; neither reads them after a call
    // that runs hooks (move_to(), resize_to()).
    frame_tracking_.reset();
    if (frame_cursor_.has_value()) {
      frame_cursor_.reset();
      update_cursor(cursor_view_);
    }
  } else {
    if (decorator_ == nullptr) {
      const std::shared_ptr<const look::ControlLook> frame_look =
          this->frame_look();
      decorator_ =
          frame_look->create_window_decorator(text::TextSystem::get_default());
      if (decorator_ == nullptr) {
        return;
      }
      decorator_look_ = frame_look;
      decorator_->set_flags(flags_);
      decorator_->set_title(title_);
      decorator_->set_focus(active_);
      decorator_->set_content_size({frame_.width(), frame_.height()});
    }
    decorator_->set_window_look(look);
  }
  // the content stays where it is; the window around it changes
  if (platform_window_ != nullptr) {
    const gfx::Rect outer = platform_frame(frame_);
    platform_window_->move_to({outer.x0, outer.y0});
    platform_window_->resize_to({outer.width(), outer.height()});
    set_size_limits(min_size_.w, max_size_.w, min_size_.h, max_size_.h);
    if (decorator_ == nullptr) {
      platform_window_->set_frame_layout({});
    }
  }
  surface_.reset();
  main_update_wanted_ = true;
  frame_changed();
  schedule_update();
}

WindowLook Window::window_look() const { return window_look_; }

void Window::set_type(WindowType type) {
  switch (type) {
    case WindowType::titled:
      set_look(WindowLook::titled);
      set_feel(WindowFeel::normal);
      break;
    case WindowType::document:
      set_look(WindowLook::document);
      set_feel(WindowFeel::normal);
      break;
    case WindowType::modal:
      set_look(WindowLook::modal);
      set_feel(WindowFeel::modal_app);
      break;
    case WindowType::bordered:
      set_look(WindowLook::bordered);
      set_feel(WindowFeel::normal);
      break;
    case WindowType::untyped:
      break;
  }
}

WindowType Window::type() const {
  if (feel_ == WindowFeel::normal && window_look_ == WindowLook::titled) {
    return WindowType::titled;
  }
  if (feel_ == WindowFeel::normal && window_look_ == WindowLook::document) {
    return WindowType::document;
  }
  if (feel_ == WindowFeel::modal_app && window_look_ == WindowLook::modal) {
    return WindowType::modal;
  }
  if (feel_ == WindowFeel::normal && window_look_ == WindowLook::bordered) {
    return WindowType::bordered;
  }
  return WindowType::untyped;
}

void Window::set_feel(WindowFeel feel) {
  feel_ = feel;
  update_modal();
  apply_feel();
}

void Window::apply_feel() {
  // floating and modal_all windows lie above the others; floating_app and
  // floating_subset windows hide while they are away, as show() says
  // (Haiku's app_server), is_hidden() unchanged
  const bool on_top =
      feel_ == WindowFeel::floating_app || feel_ == WindowFeel::floating_all ||
      feel_ == WindowFeel::floating_subset || feel_ == WindowFeel::modal_all;
  if (on_top != on_top_ && platform_window_ != nullptr) {
    platform_window_->set_always_on_top(on_top);
  }
  on_top_ = on_top;
  publish_place(false);
  const bool away =
      (feel_ == WindowFeel::floating_app && !details::app_is_active()) ||
      (feel_ == WindowFeel::floating_subset &&
       (!details::app_is_active() || !front_in_subset()));
  if (is_hidden() || away == hidden_by_feel_) {
    return;
  }
  hidden_by_feel_ = away;
  if (platform_window_ != nullptr) {
    if (away) {
      platform_window_->hide();
    } else {
      platform_window_->show();
    }
  }
  publish_place(!away);
}

WindowFeel Window::feel() const { return feel_; }

void Window::resized(float width, float height, float scale) {
  const bool sized = width != frame_.width() || height != frame_.height();
  const bool scaled = scale != scale_;
  if (!sized && !scaled) {
    return;
  }
  frame_ = {frame_.x0, frame_.y0, frame_.x0 + width, frame_.y0 + height};
  publish_place(false);
  scale_ = scale > 0 ? scale : 1;
  surface_.reset();
  if (sized) {
    root_->resize_to(width, height);
    frame_resized(width, height);
  }
  if (scaled) {
    details::for_each_view(root_.get(), [](View* view) { view->invalidate(); });
  }
  add_dirty(bounds());
}

// The window with NewGUI's frame: \a content inside it.
gfx::Rect Window::platform_frame(gfx::Rect content) const {
  if (decorator_ == nullptr) {
    return content;
  }
  const gfx::Rect bounds = decorator_->bounds();
  return {content.x0 + bounds.x0, content.y0 + bounds.y0,
          content.x0 + bounds.x1, content.y0 + bounds.y1};
}

// The content's left top corner in the window, (0, 0) without NewGUI's frame.
gfx::Point Window::content_offset() const {
  if (decorator_ == nullptr) {
    return {0, 0};
  }
  const gfx::Rect bounds = decorator_->bounds();
  return {-bounds.x0, -bounds.y0};
}

// A position of the window system (in the window) in the content's
// coordinates.
void Window::to_content(Message* message) const {
  if (decorator_ == nullptr || !message->has_point("where")) {
    return;
  }
  const gfx::Point offset = content_offset();
  const gfx::Point where = message->get_point("where", {0, 0});
  (void)message->replace_point("where",
                               {where.x - offset.x, where.y - offset.y});
}

// The frame changed (its size, title, focus or a button): it is drawn
// anew, and the window system hears where the content lies.
void Window::frame_changed() {
  if (decorator_ == nullptr) {
    return;
  }
  frame_dirty_ = true;
  main_update_wanted_ = true;
  if (platform_window_ != nullptr) {
    platform::extension::WindowFrameLayout layout;
    layout.content_offset = content_offset();
    layout.content_size = {frame_.width(), frame_.height()};
    const gfx::Point offset = layout.content_offset;
    const auto moved = [offset](const gfx::Rect& area) {
      return gfx::Rect{area.x0 + offset.x, area.y0 + offset.y,
                       area.x1 + offset.x, area.y1 + offset.y};
    };
    for (const gfx::Rect& area : decorator_->footprint()) {
      layout.shape.push_back(moved(area));
    }
    // the mouse only on the frame and the content, not on a shadow
    // around them (18.16)
    layout.input = layout.shape;
    layout.input.push_back(moved({0, 0, frame_.width(), frame_.height()}));
    // for a window system that moves and resizes by itself (Wayland):
    // the buttons for the window, the corner resizes, the rest moves
    using Region = look::WindowDecorator::Region;
    for (const Region region :
         {Region::close_button, Region::zoom_button, Region::minimize_button}) {
      const gfx::Rect button = decorator_->button_rect(region);
      if (button.x1 > button.x0 && button.y1 > button.y0) {
        layout.areas.push_back(
            {moved(button), platform::extension::WindowFrameHit::normal});
      }
    }
    if (const gfx::Rect corner = decorator_->resize_rect();
        corner.x1 > corner.x0 && corner.y1 > corner.y0) {
      layout.areas.push_back(
          {moved(corner),
           platform::extension::WindowFrameHit::resize_bottom_right});
    }
    // NewGUI (18.9): the borders and corners that resize, before the
    // frame's parts that move
    if (decorator_->is_resizable()) {
      for (const look::WindowDecorator::ResizeArea& area :
           decorator_->resize_areas()) {
        if (const std::optional<platform::extension::WindowFrameHit> hit =
                resize_hit(area.region)) {
          layout.areas.push_back({moved(area.rect), *hit});
        }
      }
    }
    for (const gfx::Rect& area : layout.shape) {
      layout.areas.push_back({area, platform::extension::WindowFrameHit::move});
    }
    platform_window_->set_frame_layout(layout);
  }
  schedule_update();
}

// \a content inside NewGUI's frame, as the window shows them.
gfx::DisplayListRef Window::with_frame(const gfx::DisplayListRef& content,
                                       const DrawEnvironment& environment) {
  const gfx::Rect outer =
      platform_frame({0, 0, frame_.width(), frame_.height()});
  const gfx::Point offset = content_offset();
  gfx::Canvas canvas({0, 0, outer.width(), outer.height()});
  look::DrawContext context{.canvas = canvas,
                            .caps = environment.caps,
                            .palette = environment.palette,
                            .text = environment.text,
                            .scale = environment.scale};
  canvas.save();
  canvas.translate(offset.x, offset.y);
  decorator_->draw(context);
  canvas.restore();
  if (content != nullptr) {
    // the content leaves out what the frame covers (a document window's
    // resize knob), as Haiku's footprint does
    canvas.save();
    if (const gfx::Rect cutout = decorator_->content_cutout();
        cutout.x1 > cutout.x0) {
      canvas.clip_out_rect({cutout.x0 + offset.x, cutout.y0 + offset.y,
                            cutout.x1 + offset.x, cutout.y1 + offset.y});
    }
    // NewGUI: cut to the frame's rounded corners (18.16)
    if (const gfx::RRect shape = decorator_->content_shape();
        !shape.rect.is_empty()) {
      canvas.clip_rrect(
          {.rect = {shape.rect.x0 + offset.x, shape.rect.y0 + offset.y,
                    shape.rect.x1 + offset.x, shape.rect.y1 + offset.y},
           .radii = shape.radii});
    }
    canvas.draw_list(content, offset);
    canvas.restore();
  }
  return canvas.finish();
}

// DefaultWindowBehaviour::MouseDown(): the action of the primary button on
// \a region of \a decorator.
Window::FrameTracking::Action Window::FrameTracking::primary_action(
    const look::WindowDecorator& decorator,
    look::WindowDecorator::Region region, ModifierFlags modifiers) {
  using Region = look::WindowDecorator::Region;
  switch (region) {
    case Region::title_bar:
      // tab sliding in any case if either shift key is held down
      if (modifiers.has(Modifier::shift)) {
        return Action::slide_tab;
      }
      break;
    case Region::close_button:
      if (decorator.is_closable()) {
        return Action::button;
      }
      break;
    case Region::zoom_button:
      if (decorator.is_zoomable()) {
        return Action::button;
      }
      break;
    case Region::minimize_button:
      if (decorator.is_minimizable()) {
        return Action::button;
      }
      break;
    case Region::right_bottom_corner:
      if (decorator.is_resizable()) {
        return Action::resize;
      }
      break;
    default:
      break;
  }
  return Action::drag;
}

// The window resized by the borders nearest to where the frame was
// pressed, by \a dx, \a dy since then (frame_tracking_).
void Window::resize_by_borders(float dx, float dy) {
  // not read after move_to() or resize_to(): a hook may drop the frame
  // (the invariant at set_look())
  const FrameTracking& tracking = *frame_tracking_;
  const ResizedBorders borders = resized_borders(tracking.region);
  float width = tracking.frame.width();
  float height = tracking.frame.height();
  if (borders.left) {
    width -= dx;
  } else if (borders.right) {
    width += dx;
  }
  if (borders.top) {
    height -= dy;
  } else if (borders.bottom) {
    height += dy;
  }
  width = std::clamp(width, min_size_.w, max_size_.w);
  height = std::clamp(height, min_size_.h, max_size_.h);
  const float x = borders.left ? tracking.frame.x1 - width : tracking.frame.x0;
  const float y = borders.top ? tracking.frame.y1 - height : tracking.frame.y0;
  if (x != frame_.x0 || y != frame_.y0) {
    move_to({x, y});
  }
  resize_to(width, height);
}

// The mouse moved while the frame tracks it: the window moves or resizes,
// the tab slides, or a pressed button shows whether the mouse is on it.
void Window::frame_tracking_moved(gfx::Point where, gfx::Point screen) {
  using Action = FrameTracking::Action;
  // not read after move_to(), resize_to() or resize_by_borders(): a hook may
  // drop the frame (the invariant at set_look())
  FrameTracking const& tracking = *frame_tracking_;
  const float dx = screen.x - tracking.start.x;
  const float dy = screen.y - tracking.start.y;
  switch (tracking.action) {
    case Action::drag:
      move_to({tracking.frame.x0 + dx, tracking.frame.y0 + dy});
      break;
    case Action::resize:
      resize_to(tracking.frame.width() + dx, tracking.frame.height() + dy);
      break;
    case Action::resize_border:
      resize_by_borders(dx, dy);
      break;
    case Action::slide_tab:
      if (decorator_->set_tab_offset(tracking.tab_offset + dx)) {
        frame_changed();
      }
      break;
    case Action::button: {
      const bool inside = decorator_->region_at(where) == tracking.region;
      if (inside != decorator_->is_pressed(tracking.region)) {
        decorator_->set_pressed(tracking.region, inside);
        frame_changed();
      }
      break;
    }
  }
}

// The buttons are up while the frame tracks the mouse: the tracking ends,
// a pressed button acts.
void Window::frame_tracking_released() {
  using Region = look::WindowDecorator::Region;
  using Action = FrameTracking::Action;
  std::unique_ptr<FrameTracking> ended = std::move(frame_tracking_);
  details::frame_trace(std::format("release: content {} x {} at ({}, {})",
                                   frame_.width(), frame_.height(), frame_.x0,
                                   frame_.y0));
  if (ended->action == Action::button &&
      decorator_->is_pressed(ended->region)) {
    decorator_->set_pressed(ended->region, false);
    frame_changed();
    if (ended->region == Region::close_button) {
      // the user's request, as the window system's close event
      Message quit(msg_quit_requested);
      (void)quit.add_int64("when", Clock::get_default().now().count());
      (void)quit.add_bool(user_close_field, true);
      (void)post_message(quit, this);
    } else if (ended->region == Region::zoom_button) {
      zoom();
    } else if (ended->region == Region::minimize_button) {
      minimize(true);
    }
  }
}

// The mouse moved over the frame, nothing pressed on it: the part under the
// mouse, and the resize cursor where it resizes.
void Window::frame_mouse_moved(const Message& message, gfx::Point where) {
  using Region = look::WindowDecorator::Region;
  // NewGUI: the part of the frame under the mouse, for frames that
  // show their buttons then (macOS); the views hear the move as well
  const bool exited = message.get_bool("be:exited", false);
  const Region hover = exited ? Region::none : decorator_->region_at(where);
  if (hover != decorator_->hover()) {
    if (details::frame_trace_on()) {
      details::frame_trace(std::format("hover ({}, {}): {}", where.x, where.y,
                                       frame_region_name(hover)));
    }
    decorator_->set_hover(hover);
    frame_changed();
  }
  // NewGUI (18.9): the resize cursor where the frame resizes, also where
  // the window system does not show its own (SDL under macOS); the
  // cursor of the views elsewhere (update_cursor())
  std::optional<StandardCursor> cursor;
  if (!exited && decorator_->is_resizable()) {
    cursor = frame_resize_cursor(*decorator_, where);
  }
  frame_cursor_ = cursor;
}

// The mouse pressed on the window: true if the frame takes it, and tracks
// the mouse then.
bool Window::frame_mouse_down(const Message& message, gfx::Point where,
                              gfx::Point screen) {
  using Region = look::WindowDecorator::Region;
  using Action = FrameTracking::Action;
  const Region region = decorator_->region_at(where);
  const MouseButtons buttons = mouse_buttons_of(message, MouseButton::primary);

  // NewGUI (18.9): where the frame resizes by a border or corner with the
  // primary button, also beyond the parts region_at() names
  std::optional<Region> resizing;
  if (buttons.has(MouseButton::primary) && decorator_->is_resizable()) {
    resizing = resize_area_at(*decorator_, where);
  }
  if (region == Region::none && !resizing.has_value()) {
    // beside the tab, where the window is transparent
    details::frame_trace(
        std::format("press ({}, {}) buttons {}: no part of the frame", where.x,
                    where.y, buttons.raw()));
    return !bounds().contains(where);
  }

  // DefaultWindowBehaviour::MouseDown(): the region's action
  const ModifierFlags modifiers = modifiers_of(message);
  Action action = Action::drag;
  Region tracked_region = region;
  if (resizing.has_value()) {
    action = Action::resize_border;
    tracked_region = *resizing;
  } else if (buttons.has(MouseButton::primary)) {
    action = FrameTracking::primary_action(*decorator_, region, modifiers);
  } else if (buttons.has(MouseButton::secondary)) {
    if (!decorator_->is_resizable()) {
      return true;
    }
    action = Action::resize_border;
  } else {
    return true;
  }

  // activate the window, except for resizing by the borders
  if (action != Action::resize_border && !active_) {
    activate();
  }

  if (details::frame_trace_on()) {
    details::frame_trace(std::format(
        "press ({}, {}) buttons {}: {}, {}{}", where.x, where.y, buttons.raw(),
        frame_region_name(region), FrameTracking::action_name(action),
        resizing.has_value() ? std::format(" (resize area: {})",
                                           frame_region_name(tracked_region))
                             : ""));
  }

  auto tracking = std::make_unique<FrameTracking>();
  tracking->action = action;
  tracking->region = tracked_region;
  tracking->start = screen;
  tracking->frame = frame_;
  tracking->tab_offset = decorator_->tab_offset();
  if (action == Action::button) {
    decorator_->set_pressed(region, true);
    frame_changed();
  }
  frame_tracking_ = std::move(tracking);
  return true;
}

// The mouse on NewGUI's frame (Haiku's DefaultWindowBehaviour): true if the
// frame takes \a message, false if it is for the views.
bool Window::frame_mouse(Message* message) {
  if (!message->has_point("where")) {
    return false;
  }
  const gfx::Point where = message->get_point("where", {0, 0});
  const gfx::Point screen = {where.x + frame_.x0, where.y + frame_.y0};

  if (frame_tracking_ != nullptr) {
    if (message->what == msg_mouse_moved) {
      frame_tracking_moved(where, screen);
      return true;
    }
    if (message->what == msg_mouse_up) {
      if (!mouse_buttons_of(*message).is_empty()) {
        return true;
      }
      frame_tracking_released();
      return true;
    }
    return true;
  }

  if (message->what == msg_mouse_moved) {
    frame_mouse_moved(*message, where);
    return false;
  }
  if (message->what != msg_mouse_down) {
    return false;
  }
  return frame_mouse_down(*message, where, screen);
}

}  // namespace ngui
