// SPDX-FileCopyrightText: 2001-2025 Haiku, Inc. All rights reserved.
// SPDX-FileCopyrightText: 2026 The NewGUI Authors
// SPDX-FileContributor: Stephan Aßmus <superstippi@gmx.de>
// SPDX-FileContributor: Axel Dörfler <axeld@pinc-software.de>
// SPDX-FileContributor: Adrian Oanca <adioanca@cotty.iren.ro>
// SPDX-FileContributor: John Scipione <jscipione@gmail.com>
//
// SPDX-License-Identifier: MIT

// Ported from Haiku: src/kits/interface/Window.cpp (commit
// b1d497bb69), in parts, which the comments below name.

// The part of Window that handles the scripting of a window: its properties and
// suites. The other parts are in window.cpp and the other window_*.cpp files.

#include <libngui/app_defs.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/private/looper_port.hpp>
#include <libngui/private/scripting_support.hpp>
#include <libngui/private/view_private.hpp>
#include <libngui/private/window_list.hpp>
#include <libngui/property_info.hpp>
#include <libngui/view.hpp>
#include <libngui/window.hpp>

#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <expected>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ngui {

namespace {

// The extra_data of the entries of window_properties: what message_received()
// answers; 0 for the views, which the looper and resolve_specifier() take.
constexpr std::uint32_t active_property = 1;
constexpr std::uint32_t frame_property = 2;
constexpr std::uint32_t hidden_property = 3;
constexpr std::uint32_t title_property = 4;

// Ported from Haiku: src/kits/interface/Window.cpp (commit b1d497bb69),
// sWindowPropInfo with the properties NewGUI's windows have.
const std::vector<PropertyInfoEntry> window_properties = {
    {.name = "Active",
     .commands = {msg_get_property, msg_set_property},
     .specifiers = {direct_specifier},
     .usage = "Whether it is the active window.",
     .extra_data = active_property,
     .types = {TypeCode::boolean}},
    {.name = "Frame",
     .commands = {msg_get_property, msg_set_property},
     .specifiers = {direct_specifier},
     .usage = "Its content area on the screen.",
     .extra_data = frame_property,
     .types = {TypeCode::rect}},
    {.name = "Hidden",
     .commands = {msg_get_property, msg_set_property},
     .specifiers = {direct_specifier},
     .usage = "Whether it is hidden.",
     .extra_data = hidden_property,
     .types = {TypeCode::boolean}},
    {.name = "Title",
     .commands = {msg_get_property, msg_set_property},
     .specifiers = {direct_specifier},
     .usage = "Its title.",
     .extra_data = title_property,
     .types = {TypeCode::string}},
    {.name = "View",
     .commands = {msg_count_properties},
     .specifiers = {direct_specifier},
     .usage = "How many top views it has.",
     .extra_data = 0,
     .types = {TypeCode::int32}},
    {.name = "View",
     .commands = {},
     .specifiers = {},
     .usage = "A view by index or name; leads on to its properties.",
     .extra_data = 0,
     .types = {}},
};

}  // namespace

// Scripting "Active": whether it is the active window.
std::expected<void, Error> Window::script_active(const Message& message,
                                                 bool get, bool set,
                                                 Message* reply) {
  if (get) {
    return reply->add_bool("result", is_active());
  }
  if (set) {
    const auto active = message.find_bool("data");
    if (active.has_value()) {
      activate(*active);
    }
    return active.has_value() ? std::expected<void, Error>()
                              : std::unexpected(active.error());
  }
  return {};
}

// Scripting "Frame": its content area on the screen.
std::expected<void, Error> Window::script_frame(const Message& message,
                                                bool get, bool set,
                                                Message* reply) {
  if (get) {
    return reply->add_rect("result", frame());
  }
  if (set) {
    const auto frame = message.find_rect("data");
    if (frame.has_value()) {
      move_to({frame->x0, frame->y0});
      resize_to(frame->width(), frame->height());
    }
    return frame.has_value() ? std::expected<void, Error>()
                             : std::unexpected(frame.error());
  }
  return {};
}

// Scripting "Hidden": whether it is hidden.
std::expected<void, Error> Window::script_hidden(const Message& message,
                                                 bool get, bool set,
                                                 Message* reply) {
  if (get) {
    return reply->add_bool("result", is_hidden());
  }
  if (set) {
    const auto hide = message.find_bool("data");
    if (hide.has_value()) {
      if (*hide && !is_hidden()) {
        this->hide();
      } else if (!*hide && is_hidden()) {
        show();
      }
    }
    return hide.has_value() ? std::expected<void, Error>()
                            : std::unexpected(hide.error());
  }
  return {};
}

// Scripting "Title": its title.
std::expected<void, Error> Window::script_title(const Message& message,
                                                bool get, bool set,
                                                Message* reply) {
  if (get) {
    return reply->add_string("result", title());
  }
  if (set) {
    const auto title = message.find_string("data");
    if (title.has_value()) {
      set_title(*title);
    }
    return title.has_value() ? std::expected<void, Error>()
                             : std::unexpected(title.error());
  }
  return {};
}

void Window::message_received(Message* message) {
  const auto specifier =
      message->has_specifiers()
          ? message->get_current_specifier()
          : std::expected<Specifier, Error>(std::unexpected(
                Error{.code = ErrorCode::bad_script_syntax, .message = ""}));
  if (!specifier.has_value()) {
    Looper::message_received(message);
    return;
  }
  const bool get = message->what == msg_get_property;
  const bool set = message->what == msg_set_property;
  Message reply(msg_reply);
  std::expected<void, Error> result;
  // NewGUI: the setters call hooks (frame_moved(), frame_resized(),
  // minimize()), which may take the current message
  // (detach_current_message()) and destroy it: the reply is then up to
  // whoever took it.
  const details::DispatchedMessage dispatched(this, message);
  switch (details::asked_property(window_properties, *message, *specifier)) {
    case active_property:
      result = script_active(*message, get, set, &reply);
      break;
    case frame_property:
      result = script_frame(*message, get, set, &reply);
      break;
    case hidden_property:
      result = script_hidden(*message, get, set, &reply);
      break;
    case title_property:
      result = script_title(*message, get, set, &reply);
      break;
    default:
      Looper::message_received(message);
      return;
  }
  if (dispatched.taken()) {
    return;
  }
  details::send_scripting_reply(*message, std::move(reply), result);
}

Handler* Window::resolve_specifier(Message* message, std::int32_t index,
                                   const Message& specifier, std::uint32_t form,
                                   std::string_view property) {
  if (PropertyInfo(window_properties)
          .find_match(*message, index, form, property) >= 0) {
    // the root view resolves the same specifier among its children
    if (property == "View") {
      return root_.get();
    }
    return this;
  }
  return Looper::resolve_specifier(message, index, specifier, form, property);
}

std::expected<void, Error> Window::get_supported_suites(Message* data) {
  if (data == nullptr) {
    return failure(ErrorCode::invalid_argument, "no message for the suites");
  }
  if (auto added = data->add_string("suites", "suite/vnd.Be-window"); !added) {
    return added;
  }
  if (auto added = data->add_message(
          "messages", PropertyInfo(window_properties).to_message());
      !added) {
    return added;
  }
  return Looper::get_supported_suites(data);
}

}  // namespace ngui
