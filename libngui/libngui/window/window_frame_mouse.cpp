// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

// The mouse on the frame NewGUI draws (details::FrameMouse): the part under
// the mouse, the resize cursor, and the tracking of the frame by the mouse.
// The rest of the frame is in window_frame.cpp.

#include <libngui/window/private/window_frame_mouse.hpp>

#include <libngui/app_defs.hpp>
#include <libngui/clock.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/window_decorator.hpp>
#include <libngui/message.hpp>
#include <libngui/private/foundation/frame_trace.hpp>
#include <libngui/standard_cursor.hpp>
#include <libngui/window.hpp>
#include <libngui/window/private/look_frame.hpp>

#include <algorithm>
#include <format>
#include <memory>
#include <optional>
#include <utility>

namespace ngui::details {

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

// Whether \a region is one of the frame's buttons.
bool is_button(look::WindowDecorator::Region region) {
  using Region = look::WindowDecorator::Region;
  return region == Region::close_button || region == Region::zoom_button ||
         region == Region::minimize_button;
}

// The region of the first resize area of \a decorator that contains
// \a where, if one does. None on a button: a button over an edge that
// resizes stays a button, as LookFrame::layout() tells the window system.
std::optional<look::WindowDecorator::Region> resize_area_at(
    const look::WindowDecorator& decorator, gfx::Point where) {
  if (is_button(decorator.region_at(where))) {
    return std::nullopt;
  }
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

// DefaultWindowBehaviour::MouseDown(): the action of the primary button on
// \a region of \a decorator.
FrameTracking::Action FrameTracking::primary_action(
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
// pressed, by \a dx, \a dy since then (LookFrame::tracking()).
void FrameMouse::resize_by_borders(Window& window, float dx, float dy) {
  // not read after window.move_to() or window.resize_to(): a hook may drop the
  // frame (the invariant at LookFrame::remove())
  const FrameTracking& tracking = *window.look_frame_->tracking();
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
  width = std::clamp(width, window.min_size_.w, window.max_size_.w);
  height = std::clamp(height, window.min_size_.h, window.max_size_.h);
  const float x = borders.left ? tracking.frame.x1 - width : tracking.frame.x0;
  const float y = borders.top ? tracking.frame.y1 - height : tracking.frame.y0;
  if (x != window.frame_.x0 || y != window.frame_.y0) {
    window.move_to({x, y});
  }
  window.resize_to(width, height);
}

// The mouse moved while the frame tracks it: the window moves or resizes,
// the tab slides, or a pressed button shows whether the mouse is on it.
void FrameMouse::tracking_moved(Window& window, gfx::Point where,
                                gfx::Point screen) {
  using Action = FrameTracking::Action;
  // not read after window.move_to(), window.resize_to() or resize_by_borders():
  // a hook may drop the frame (the invariant at LookFrame::remove())
  FrameTracking const& tracking = *window.look_frame_->tracking();
  const float dx = screen.x - tracking.start.x;
  const float dy = screen.y - tracking.start.y;
  switch (tracking.action) {
    case Action::drag:
      window.move_to({tracking.frame.x0 + dx, tracking.frame.y0 + dy});
      break;
    case Action::resize:
      window.resize_to(tracking.frame.width() + dx,
                       tracking.frame.height() + dy);
      break;
    case Action::resize_border:
      resize_by_borders(window, dx, dy);
      break;
    case Action::slide_tab:
      if (window.look_frame_->decorator()->set_tab_offset(tracking.tab_offset +
                                                          dx)) {
        window.frame_changed();
      }
      break;
    case Action::button: {
      const bool inside =
          window.look_frame_->decorator()->region_at(where) == tracking.region;
      if (inside !=
          window.look_frame_->decorator()->is_pressed(tracking.region)) {
        window.look_frame_->decorator()->set_pressed(tracking.region, inside);
        window.frame_changed();
      }
      break;
    }
  }
}

// The buttons are up while the frame tracks the mouse: the tracking ends,
// a pressed button acts.
void FrameMouse::tracking_released(Window& window) {
  using Region = look::WindowDecorator::Region;
  using Action = FrameTracking::Action;
  std::unique_ptr<FrameTracking> ended = window.look_frame_->end_tracking();
  details::frame_trace(
      std::format("release: content {} x {} at ({}, {})", window.frame_.width(),
                  window.frame_.height(), window.frame_.x0, window.frame_.y0));
  if (ended->action == Action::button &&
      window.look_frame_->decorator()->is_pressed(ended->region)) {
    window.look_frame_->decorator()->set_pressed(ended->region, false);
    window.frame_changed();
    if (ended->region == Region::close_button) {
      // the user's request, as the window system's close event
      Message quit(msg_quit_requested);
      (void)quit.add_int64("when", Clock::get_default().now().count());
      (void)quit.add_bool(user_close_field, true);
      (void)window.post_message(quit, &window);
    } else if (ended->region == Region::zoom_button) {
      window.zoom();
    } else if (ended->region == Region::minimize_button) {
      window.minimize(true);
    }
  }
}

// The mouse moved over the frame, nothing pressed on it: the part under the
// mouse, and the resize cursor where it resizes.
void FrameMouse::moved(Window& window, const Message& message,
                       gfx::Point where) {
  using Region = look::WindowDecorator::Region;
  // NewGUI: the part of the frame under the mouse, for frames that
  // show their buttons then (macOS); the views hear the move as well
  const bool exited = message.get_bool("be:exited", false);
  const Region hover =
      exited ? Region::none : window.look_frame_->decorator()->region_at(where);
  if (hover != window.look_frame_->decorator()->hover()) {
    if (details::frame_trace_on()) {
      details::frame_trace(std::format("hover ({}, {}): {}", where.x, where.y,
                                       frame_region_name(hover)));
    }
    window.look_frame_->decorator()->set_hover(hover);
    window.frame_changed();
  }
  // NewGUI (18.9): the resize cursor where the frame resizes, also where
  // the window system does not show its own (SDL under macOS); the
  // cursor of the views elsewhere (update_cursor())
  std::optional<StandardCursor> cursor;
  if (!exited && window.look_frame_->decorator()->is_resizable()) {
    cursor = frame_resize_cursor(*window.look_frame_->decorator(), where);
  }
  window.look_frame_->set_cursor(cursor);
}

// The mouse pressed on the window: true if the frame takes it, and tracks
// the mouse then.
bool FrameMouse::down(Window& window, const Message& message, gfx::Point where,
                      gfx::Point screen) {
  using Region = look::WindowDecorator::Region;
  using Action = FrameTracking::Action;
  const Region region = window.look_frame_->decorator()->region_at(where);
  const MouseButtons buttons = mouse_buttons_of(message, MouseButton::primary);

  // NewGUI (18.9): where the frame resizes by a border or corner with the
  // primary button, also beyond the parts region_at() names
  std::optional<Region> resizing;
  if (buttons.has(MouseButton::primary) &&
      window.look_frame_->decorator()->is_resizable()) {
    resizing = resize_area_at(*window.look_frame_->decorator(), where);
  }
  if (region == Region::none && !resizing.has_value()) {
    // beside the tab, where the window is transparent
    details::frame_trace(
        std::format("press ({}, {}) buttons {}: no part of the frame", where.x,
                    where.y, buttons.raw()));
    return !window.bounds().contains(where);
  }

  // DefaultWindowBehaviour::MouseDown(): the region's action
  const ModifierFlags modifiers = modifiers_of(message);
  Action action = Action::drag;
  Region tracked_region = region;
  if (resizing.has_value()) {
    action = Action::resize_border;
    tracked_region = *resizing;
  } else if (buttons.has(MouseButton::primary)) {
    action = FrameTracking::primary_action(*window.look_frame_->decorator(),
                                           region, modifiers);
  } else if (buttons.has(MouseButton::secondary)) {
    if (!window.look_frame_->decorator()->is_resizable()) {
      return true;
    }
    action = Action::resize_border;
  } else {
    return true;
  }

  // activate the window, except for resizing by the borders
  if (action != Action::resize_border && !window.active_) {
    window.activate();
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
  tracking->frame = window.frame_;
  tracking->tab_offset = window.look_frame_->decorator()->tab_offset();
  if (action == Action::button) {
    window.look_frame_->decorator()->set_pressed(region, true);
    window.frame_changed();
  }
  window.look_frame_->start_tracking(std::move(tracking));
  return true;
}

// The mouse on NewGUI's frame (Haiku's DefaultWindowBehaviour): true if the
// frame takes \a message, false if it is for the views.
bool FrameMouse::event(Window& window, Message* message) {
  if (!message->has_point("where")) {
    return false;
  }
  const gfx::Point where = message->get_point("where", {0, 0});
  const gfx::Point screen = {where.x + window.frame_.x0,
                             where.y + window.frame_.y0};

  if (window.look_frame_->tracking() != nullptr) {
    if (message->what == msg_mouse_moved) {
      tracking_moved(window, where, screen);
      return true;
    }
    if (message->what == msg_mouse_up) {
      if (!mouse_buttons_of(*message).is_empty()) {
        return true;
      }
      tracking_released(window);
      return true;
    }
    return true;
  }

  if (message->what == msg_mouse_moved) {
    moved(window, *message, where);
    return false;
  }
  if (message->what != msg_mouse_down) {
    return false;
  }
  return down(window, *message, where, screen);
}

}  // namespace ngui::details
