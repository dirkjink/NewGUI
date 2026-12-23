/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// Drag and drop in a window (details::WindowDrag): drops, the drag image and
// the drag of the application across its windows. The other parts are
// in window.cpp and the other window_*.cpp files.

#include <libngui/window/private/window_drag.hpp>

#include <libngui/app_defs.hpp>
#include <libngui/cursor.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/layout/layout_item.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/platform/private/drag_data.hpp>
#include <libngui/private/foundation/byte_view.hpp>
#include <libngui/private/looper_port.hpp>
#include <libngui/private/window_list.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/window.hpp>
#include <libngui/window/private/window_drop.hpp>
#include <libngui/window/private/window_internal.hpp>

#include <atomic>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <expected>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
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
    uris += platform::details::file_uri(*path) + "\r\n";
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

namespace details {

void ExternalDrop::add_data(const Message& message) {
  // everything at once, by MIME type
  for (const FieldInfo& field : message.fields(TypeCode::mime)) {
    const auto data = message.find_data(field.name, TypeCode::mime);
    if (!data.has_value()) {
      continue;
    }
    if (field.name == "text/uri-list") {
      const std::string_view list(
          ngui::details::byte_pointer<char>(data->data()), data->size());
      for (std::string& path : platform::details::paths_of(list)) {
        paths_.push_back(std::move(path));
      }
    }
    (void)data_.add_data(field.name, TypeCode::mime, *data);
  }
}

void ExternalDrop::add_path(std::string_view path) {
  paths_.emplace_back(path);
}

void ExternalDrop::add_text(std::string_view text) {
  text_ += text;
  text_seen_ = true;
}

std::optional<Message> ExternalDrop::dropped() const {
  if (paths_.empty() && !text_seen_ && data_.is_empty()) {
    return std::nullopt;
  }
  Message dropped(paths_.empty() ? msg_mime_data : msg_simple_data);
  for (const std::string& path : paths_) {
    (void)dropped.add_string("paths", path);
  }
  if (text_seen_ && !data_.has_data("text/plain", TypeCode::mime)) {
    (void)dropped.add_data(
        "text/plain", TypeCode::mime,
        std::as_bytes(std::span(text_.data(), text_.size())));
  }
  for (const FieldInfo& field : data_.fields(TypeCode::mime)) {
    if (auto data = data_.find_data(field.name, TypeCode::mime);
        data.has_value()) {
      (void)dropped.add_data(field.name, TypeCode::mime, *data);
    }
  }
  return dropped;
}

void WindowDrag::external_event(Message* message) {
  // NewGUI: files and text dragged from other applications.
  // The platform reports them one by one; the drop goes, as Haiku's
  // app_server delivers it, to the view under the drop point as
  // msg_simple_data with the paths, or msg_mime_data with "text/plain".
  const gfx::Point where = message->get_point("where", {0, 0});
  switch (message->what) {
    case msg_drop_begin:
      external_ = std::make_unique<ExternalDrop>();
      return;
    case platform::extension::drop_data:
      external().add_data(*message);
      return;
    case msg_drop_position:
      moved(where, Message(msg_simple_data));
      return;
    case msg_drop_file:
      if (auto path = message->find_string("path")) {
        external().add_path(*path);
      }
      return;
    case msg_drop_text:
      if (auto text = message->find_string("text")) {
        external().add_text(*text);
      }
      return;
    default:
      break;
  }

  // msg_drop_complete: the drag ends over the window
  const Message drag(msg_simple_data);
  if (view_ != nullptr) {
    view_->mouse_moved(view_->convert_from_window(where), MouseTransit::exited,
                       &drag);
    view_ = nullptr;
  }
  const std::unique_ptr<ExternalDrop> drop = std::move(external_);
  std::optional<Message> dropped =
      drop != nullptr ? drop->dropped() : std::nullopt;
  if (!dropped.has_value()) {
    return;
  }
  const gfx::Point screen{where.x + window_.frame_.x0,
                          where.y + window_.frame_.y0};
  window_.deliver_drop(std::move(*dropped), where, screen, {0, 0}, Messenger());
}

// The drop from another application under way, a new one if the platform
// began none (msg_drop_begin).
ExternalDrop& WindowDrag::external() {
  if (external_ == nullptr) {
    external_ = std::make_unique<ExternalDrop>();
  }
  return *external_;
}

void WindowDrag::moved(gfx::Point where, const Message& drag) {
  // Haiku: the views get MouseMoved() with the drag message. NewGUI: from
  // another application the platform tells the content only at the drop,
  // so that message has no fields while dragging.
  Window::move_over(
      view_, view_at(window_.root_.get(), where),
      [where](const View& view) { return view.convert_from_window(where); },
      &drag);
}

void WindowDrag::start(const Message& message,
                       std::unique_ptr<gfx::Bitmap> image, gfx::Point offset,
                       Messenger reply_to) {
  // a drag that is running ends first, without a drop
  end();
  // NewGUI: the view it was over hears that, and its hook may start a drag
  // of its own: that one, started last, goes on
  if (drag_ != nullptr) {
    return;
  }
  drag_ = std::make_unique<Drag>();
  drag_->message = message;
  drag_->reply_to = std::move(reply_to);
  drag_->offset = offset;
  drag_->number = next_drag_number();
  const gfx::Point mouse = window_.last_mouse_.value_or(
      gfx::Point{window_.frame_.x0, window_.frame_.y0});
  if (image != nullptr && image->is_valid()) {
    const gfx::Rect bounds = image->bounds();
    const gfx::Rect frame{mouse.x - offset.x, mouse.y - offset.y,
                          mouse.x - offset.x + bounds.width(),
                          mouse.y - offset.y + bounds.height()};
    // a tooltip's popup: it takes no input, the mouse stays the window's
    drag_->image = window_.open_popup_surface(
        std::make_unique<DragImageView>(frame, std::move(image)), true);
  }
  move_to(mouse, false);
}

// The mouse of a drag at \a screen: the image follows, the window under it
// hears of the drag; \a drop ends it there.
void WindowDrag::move_to(gfx::Point screen, bool drop) {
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
  const Messenger self(&window_);
  const Messenger over = window_at(screen);
  // \a reply_to: where the replies to a drop go, none for the other phases
  const auto send = [this, &self](const Messenger& window, Message& track,
                                  const Messenger& reply_to) {
    // this window at once, in order with its own events
    if (window == self) {
      this->track(&track, reply_to);
    } else {
      (void)window.send_message(track, reply_to);
    }
  };
  Message track(msg_drag_track);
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
  if (!over.is_valid() && !drop && window_.platform_window_ != nullptr &&
      window_.platform_window_->can_drag_to_system()) {
    std::vector<platform::extension::DragItem> items =
        drag_items_of(drag_->message);
    if (!items.empty() &&
        window_.platform_window_->start_system_drag(std::move(items))
            .has_value()) {
      end();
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
    end();
  }
}

// Ends the drag without a drop: the window it is over hears it is gone.
void WindowDrag::end() {
  // NewGUI: taken over first, its image closed, before the views hear it
  // is gone: a hook that ends it once more (quit() does) finds no drag
  std::unique_ptr<Drag> drag = std::move(drag_);
  if (drag == nullptr) {
    return;
  }
  if (drag->image != nullptr) {
    (void)window_.close_popup_surface(drag->image);
  }
  if (drag->over.is_valid()) {
    Message gone(msg_drag_track);
    (void)gone.add_int32(drag_track_phase, drag_gone);
    (void)gone.add_point(drag_track_where,
                         window_.last_mouse_.value_or(gfx::Point{0, 0}));
    (void)gone.add_message(drag_track_message, drag->message);
    if (drag->over == Messenger(&window_)) {
      track(&gone, Messenger());
    } else {
      (void)drag->over.send_message(gone);
    }
  }
}

// A drag of the application over this window (msg_drag_track); the replies
// to a drop go to \a reply_to. Where they go travels with the message of the
// drop, as its reply address (Message::return_address()), set in move_to()
// and attached here: it ends with that message, also when the window it was
// sent to quits before it gets there. NewGUI kept it in a list of the
// process by the drag's number before, which the window of the drop
// cleared; a drop that was never delivered left its entry there for good.
void WindowDrag::track(Message* track, const Messenger& reply_to) {
  const gfx::Point screen = track->get_point(drag_track_where, {0, 0});
  const gfx::Point where{screen.x - window_.frame_.x0,
                         screen.y - window_.frame_.y0};
  const std::int32_t phase = track->get_int32(drag_track_phase, drag_over);
  // read before the views' hooks below, which may take \a track
  // (detach_current_message()) and destroy it
  const gfx::Point drop_offset = track->get_point(drag_track_offset, {0, 0});
  Message drag;
  if (auto found = track->find_message(drag_track_message); found.has_value()) {
    drag = std::move(*found);
  }
  if (phase == drag_over) {
    moved(where, drag);
    over_ = std::move(drag);
    return;
  }
  if (view_ != nullptr) {
    // NewGUI: taken before the hook, which may end the drag once more
    // (quit()): the view hears once that it is gone
    View* const view = std::exchange(view_, nullptr);
    std::optional<Message> over = std::move(over_);
    over_.reset();
    view->mouse_moved(view->convert_from_window(where), MouseTransit::exited,
                      over.has_value() ? &*over : &drag);
  }
  over_.reset();
  if (phase != drag_dropped) {
    return;
  }

  // Haiku's drop: to the view under the mouse, its parents and the window
  // if it does not handle it; replies to the drag's replyTo.
  window_.deliver_drop(std::move(drag), where, screen, drop_offset, reply_to);
}

}  // namespace details

// Hands \a dropped to the view at \a where in the content, \a screen on the
// screen, through the filters as a message of the queue; its parents and the
// window get it if it does not handle it (Handler's next handler). \a offset is
// the mouse in the drag's image, and \a reply_to where replies go, if it is
// valid.
void Window::deliver_drop(Message dropped, gfx::Point where, gfx::Point screen,
                          gfx::Point offset, const Messenger& reply_to) {
  dropped.drop_point_ = screen;
  dropped.drop_offset_ = offset;
  if (reply_to.is_valid()) {
    dropped.delivery_ = std::make_unique<details::MessageDelivery>();
    dropped.delivery_->reply = std::make_unique<details::ReplyToken>(
        std::weak_ptr<details::ReplyWaiter>(), reply_to);
  }
  View* target = details::view_at(root_.get(), where);
  dispatch_nested(std::make_unique<Message>(std::move(dropped)),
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
