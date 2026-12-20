/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The part of Window that handles drag and drop in a window: drops, the drag
// image and the drag of the application across its windows. The other parts are
// in window.cpp and the other window_*.cpp files.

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

// Point: the mouse, on the screen
constexpr std::string_view drag_track_where = "where";

// Message: what is dragged
constexpr std::string_view drag_track_message = "message";

// Point: the mouse in the drag's image, the offset of Message::drop_point()
constexpr std::string_view drag_track_offset = "offset";

// int32: drag_over, drag_dropped or drag_gone; a message without it counts
// as drag_over
constexpr std::string_view drag_track_phase = "phase";

// over the window
constexpr std::int32_t drag_over = 0;

// dropped on it
constexpr std::int32_t drag_dropped = 1;

// gone from it, or ended without a drop
constexpr std::int32_t drag_gone = 2;

// A number for a drag, by which its window tells the drag it runs from one
// that a hook started in its place.
std::int64_t next_drag_number() {
  static std::atomic<std::int64_t> value = 1;
  return value++;
}

// The window of the application in front at \a screen, if any.
Messenger window_at(gfx::Point screen) {
  details::WindowRegistry& registry = details::window_registry();
  const std::scoped_lock lock(registry.lock);
  Messenger found;
  std::uint64_t front = 0;
  for (const details::WindowRecord& record : registry.windows) {
    if (record.shown && record.frame.contains(screen) &&
        record.front >= front) {
      found = record.messenger;
      front = record.front;
    }
  }
  return found;
}

// What of \a message goes to other applications: its MIME
// fields, and its "paths" as a text/uri-list.
std::vector<platform::extension::DragItem> drag_items_of(
    const Message& message) {
  std::vector<platform::extension::DragItem> items;
  for (const FieldInfo& field : message.fields(TypeCode::mime)) {
    if (auto data = message.find_data(field.name, TypeCode::mime);
        data.has_value()) {
      items.push_back(
          {field.name, std::vector<std::byte>(data->begin(), data->end())});
    }
  }
  std::string uris;
  for (std::int32_t i = 0; auto path = message.find_string("paths", i); i++) {
    uris += details::file_uri(*path) + "\r\n";
  }
  if (!uris.empty() && !message.has_data("text/uri-list", TypeCode::mime)) {
    const std::span<const std::byte> bytes = std::as_bytes(std::span(uris));
    items.push_back(
        {"text/uri-list", std::vector<std::byte>(bytes.begin(), bytes.end())});
  }
  return items;
}

// The image of a drag, in a popup under the mouse.
class DragImageView final : public View {
 public:
  DragImageView(gfx::Rect frame, std::unique_ptr<gfx::Bitmap> image)
      : View(frame, "drag image", follow_left_top, ViewFlag::will_draw),
        image_(std::move(image)) {}

  void draw(look::DrawContext& context) override {
    const gfx::Rect bounds = image_->bounds();
    context.canvas.draw_image(image_->image(), bounds, bounds);
  }

 private:
  std::unique_ptr<gfx::Bitmap> image_;
};

}  // namespace

// Notes the data of a drop from another application, and the paths of its
// "text/uri-list".
void Window::take_drop_data(const Message& message) {
  // everything at once, by MIME type
  for (const FieldInfo& field : message.fields(TypeCode::mime)) {
    const auto data = message.find_data(field.name, TypeCode::mime);
    if (!data.has_value()) {
      continue;
    }
    if (field.name == "text/uri-list") {
      const std::string_view list(
          ngui::details::byte_pointer<char>(data->data()), data->size());
      for (std::string& path : details::paths_of(list)) {
        drop_paths_.push_back(std::move(path));
      }
    }
    (void)drop_data_.add_data(field.name, TypeCode::mime, *data);
  }
}

void Window::drop_event(Message* message) {
  // NewGUI: files and text dragged from other applications.
  // The platform reports them one by one; the drop goes, as Haiku's
  // app_server delivers it, to the view under the drop point as
  // msg_simple_data with the paths, or msg_mime_data with "text/plain".
  const gfx::Point where = message->get_point("where", {0, 0});
  switch (message->what) {
    case msg_drop_begin:
      drop_paths_.clear();
      drop_text_.clear();
      drop_text_seen_ = false;
      drop_data_.make_empty();
      return;
    case platform::extension::drop_data:
      take_drop_data(*message);
      return;
    case msg_drop_position:
      drag_moved(where, Message(msg_simple_data));
      return;
    case msg_drop_file:
      if (auto path = message->find_string("path")) {
        drop_paths_.emplace_back(*path);
      }
      return;
    case msg_drop_text:
      if (auto text = message->find_string("text")) {
        drop_text_ += *text;
        drop_text_seen_ = true;
      }
      return;
    default:
      break;
  }

  // msg_drop_complete: the drag ends over the window
  const Message drag(msg_simple_data);
  if (drag_view_ != nullptr) {
    drag_view_->mouse_moved(drag_view_->convert_from_window(where),
                            MouseTransit::exited, &drag);
    drag_view_ = nullptr;
  }
  if (drop_paths_.empty() && !drop_text_seen_ && drop_data_.is_empty()) {
    return;
  }

  // files as msg_simple_data with "paths", other data as msg_mime_data; the
  // MIME fields of the drop are kept in both
  Message dropped(drop_paths_.empty() ? msg_mime_data : msg_simple_data);
  for (const std::string& path : drop_paths_) {
    (void)dropped.add_string("paths", path);
  }
  if (drop_text_seen_ && !drop_data_.has_data("text/plain", TypeCode::mime)) {
    (void)dropped.add_data(
        "text/plain", TypeCode::mime,
        std::as_bytes(std::span(drop_text_.data(), drop_text_.size())));
  }
  for (const FieldInfo& field : drop_data_.fields(TypeCode::mime)) {
    if (auto data = drop_data_.find_data(field.name, TypeCode::mime);
        data.has_value()) {
      (void)dropped.add_data(field.name, TypeCode::mime, *data);
    }
  }
  drop_data_.make_empty();
  dropped.drop_point_ = gfx::Point{where.x + frame_.x0, where.y + frame_.y0};
  drop_paths_.clear();
  drop_text_.clear();
  drop_text_seen_ = false;

  // to the view under the drop point, through the filters as a message
  // of the queue; its parents and the window get it if it does not handle
  // it (Handler's next handler)
  View* target = details::view_at(root_.get(), where);
  dispatch_nested(std::make_unique<Message>(std::move(dropped)),
                  target != nullptr ? static_cast<Handler*>(target) : this);
}

void Window::drag_moved(gfx::Point where, const Message& drag) {
  // Haiku: the views get MouseMoved() with the drag message. NewGUI: from
  // another application the platform tells the content only at the drop,
  // so that message has no fields while dragging.
  View* under = details::view_at(root_.get(), where);
  if (under != drag_view_) {
    // noted before the hook: should it remove the view, view_detached()
    // clears it
    View* previous = drag_view_;
    drag_view_ = under;
    if (previous != nullptr) {
      previous->mouse_moved(previous->convert_from_window(where),
                            MouseTransit::exited, &drag);
    }
    if (under != nullptr && drag_view_ == under) {
      under->mouse_moved(under->convert_from_window(where),
                         MouseTransit::entered, &drag);
    }
  } else if (under != nullptr) {
    under->mouse_moved(under->convert_from_window(where), MouseTransit::inside,
                       &drag);
  }
}

void Window::start_drag(const Message& message,
                        std::unique_ptr<gfx::Bitmap> image, gfx::Point offset,
                        Messenger reply_to) {
  // a drag that is running ends first, without a drop
  end_drag();
  drag_ = std::make_unique<Drag>();
  drag_->message = message;
  drag_->reply_to = std::move(reply_to);
  drag_->offset = offset;
  drag_->number = next_drag_number();
  const gfx::Point mouse =
      last_mouse_.value_or(gfx::Point{frame_.x0, frame_.y0});
  if (image != nullptr && image->is_valid()) {
    const gfx::Rect bounds = image->bounds();
    const gfx::Rect frame{mouse.x - offset.x, mouse.y - offset.y,
                          mouse.x - offset.x + bounds.width(),
                          mouse.y - offset.y + bounds.height()};
    // a tooltip's popup: it takes no input, the mouse stays the window's
    drag_->image = open_popup_surface(
        std::make_unique<DragImageView>(frame, std::move(image)), true);
  }
  drag_to(mouse, false);
}

// The mouse of a drag at \a screen: the image follows, the window under it
// hears of the drag; \a drop ends it there.
void Window::drag_to(gfx::Point screen, bool drop) {
  if (drag_ == nullptr) {
    return;
  }
  // NewGUI: what this window's views hear of the drag may end it (quit()
  // does) or start another; then this one is not touched again
  const std::int64_t number = drag_->number;
  const auto ended = [this, number] {
    return drag_ == nullptr || drag_->number != number;
  };
  if (drag_->image != nullptr) {
    drag_->image->move_to(
        {screen.x - drag_->offset.x, screen.y - drag_->offset.y});
  }
  const Messenger self(this);
  const Messenger over = window_at(screen);
  // \a reply_to: where the replies to a drop go, none for the other phases
  const auto send = [this, &self](const Messenger& window, Message& track,
                                  const Messenger& reply_to) {
    // this window at once, in order with its own events
    if (window == self) {
      drag_track(&track, reply_to);
    } else {
      (void)window.send_message(track, reply_to);
    }
  };
  Message track(details::msg_drag_track);
  (void)track.add_point(drag_track_where, screen);
  (void)track.add_message(drag_track_message, drag_->message);
  (void)track.add_point(drag_track_offset, drag_->offset);
  if (drag_->over.is_valid() && !(drag_->over == over)) {
    Message gone(track);
    (void)gone.add_int32(drag_track_phase, drag_gone);
    send(drag_->over, gone, Messenger());
    if (ended()) {
      return;
    }
  }
  drag_->over = over;
  // out of the application's windows: to the system, if it takes the data
  if (!over.is_valid() && !drop && platform_window_ != nullptr &&
      platform_window_->can_drag_to_system()) {
    std::vector<platform::extension::DragItem> items =
        drag_items_of(drag_->message);
    if (!items.empty() &&
        platform_window_->start_system_drag(std::move(items)).has_value()) {
      end_drag();
      return;
    }
  }
  (void)track.add_int32(drag_track_phase, drop ? drag_dropped : drag_over);
  if (over.is_valid()) {
    // copied: what the views of this window hear of the drop may end the
    // drag while the message is under way
    const Messenger reply_to = drop ? drag_->reply_to : Messenger();
    send(over, track, reply_to);
    if (ended()) {
      return;
    }
  }
  if (drop) {
    // the window of the drop has heard of it, or will: it is not told
    // that the drag is gone
    drag_->over = Messenger();
    end_drag();
  }
}

// Ends the drag without a drop: the window it is over hears it is gone.
void Window::end_drag() {
  // NewGUI: taken over first, its image closed, before the views hear it
  // is gone: a hook that ends it once more (quit() does) finds no drag
  std::unique_ptr<Drag> drag = std::move(drag_);
  if (drag == nullptr) {
    return;
  }
  if (drag->image != nullptr) {
    (void)close_popup_surface(drag->image);
  }
  if (drag->over.is_valid()) {
    Message gone(details::msg_drag_track);
    (void)gone.add_int32(drag_track_phase, drag_gone);
    (void)gone.add_point(drag_track_where,
                         last_mouse_.value_or(gfx::Point{0, 0}));
    (void)gone.add_message(drag_track_message, drag->message);
    if (drag->over == Messenger(this)) {
      drag_track(&gone, Messenger());
    } else {
      (void)drag->over.send_message(gone);
    }
  }
}

// A drag of the application over this window (msg_drag_track); the replies
// to a drop go to \a reply_to. Where they go travels with the message of the
// drop, as its reply address (Message::return_address()), set in drag_to()
// and attached here: it ends with that message, also when the window it was
// sent to quits before it gets there. NewGUI kept it in a list of the
// process by the drag's number before, which the window of the drop
// cleared; a drop that was never delivered left its entry there for good.
void Window::drag_track(Message* track, const Messenger& reply_to) {
  const gfx::Point screen = track->get_point(drag_track_where, {0, 0});
  const gfx::Point where{screen.x - frame_.x0, screen.y - frame_.y0};
  const std::int32_t phase = track->get_int32(drag_track_phase, drag_over);
  // read before the views' hooks below, which may take \a track
  // (detach_current_message()) and destroy it
  const gfx::Point drop_offset = track->get_point(drag_track_offset, {0, 0});
  Message drag;
  if (auto found = track->find_message(drag_track_message); found.has_value()) {
    drag = std::move(*found);
  }
  if (phase == drag_over) {
    drag_moved(where, drag);
    drag_over_ = std::move(drag);
    return;
  }
  if (drag_view_ != nullptr) {
    // NewGUI: taken before the hook, which may end the drag once more
    // (quit()): the view hears once that it is gone
    View* const view = std::exchange(drag_view_, nullptr);
    std::optional<Message> over = std::move(drag_over_);
    drag_over_.reset();
    view->mouse_moved(view->convert_from_window(where), MouseTransit::exited,
                      over.has_value() ? &*over : &drag);
  }
  drag_over_.reset();
  if (phase != drag_dropped) {
    return;
  }

  // Haiku's drop: to the view under the mouse, its parents and the window
  // if it does not handle it; replies to the drag's replyTo.
  drag.drop_point_ = screen;
  drag.drop_offset_ = drop_offset;
  if (reply_to.is_valid()) {
    drag.delivery_ = std::make_unique<details::MessageDelivery>();
    drag.delivery_->reply = std::make_unique<details::ReplyToken>(
        std::weak_ptr<details::ReplyWaiter>(), reply_to);
  }
  View* target = details::view_at(root_.get(), where);
  dispatch_nested(std::make_unique<Message>(std::move(drag)),
                  target != nullptr ? static_cast<Handler*>(target) : this);
}

void Window::publish_place(bool to_front) {
  const Messenger self(this);
  details::WindowRegistry& registry = details::window_registry();
  const std::scoped_lock lock(registry.lock);
  details::WindowRecord* const own = registry.find(self);
  if (own == nullptr) {
    return;
  }
  own->frame = frame_;
  own->shown = !is_hidden() && !minimized_ && !hidden_by_feel_;
  own->feel = feel_;
  if (to_front) {
    own->front = registry.next_front++;
  }
}

}  // namespace ngui
