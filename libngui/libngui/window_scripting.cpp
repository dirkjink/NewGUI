/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The part of Window that handles the scripting of a window: its properties and
// suites. The other parts are in window.cpp and the other window_*.cpp files.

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

// The indices of the entries of window_properties that message_received()
// answers: they have to follow the order of the table.
constexpr std::int32_t active_entry = 0;

constexpr std::int32_t frame_entry = 1;

constexpr std::int32_t hidden_entry = 2;

constexpr std::int32_t title_entry = 3;

// Ported from Haiku: src/kits/interface/Window.cpp (commit b1d497bb69),
// sWindowPropInfo with the properties NewGUI's windows have.
const std::vector<PropertyInfoEntry> window_properties = {
    {.name = "Active",
     .commands = {msg_get_property, msg_set_property},
     .specifiers = {direct_specifier},
     .usage = "Whether it is the active window.",
     .extra_data = 0,
     .types = {TypeCode::boolean}},
    {.name = "Frame",
     .commands = {msg_get_property, msg_set_property},
     .specifiers = {direct_specifier},
     .usage = "Its content area on the screen.",
     .extra_data = 0,
     .types = {TypeCode::rect}},
    {.name = "Hidden",
     .commands = {msg_get_property, msg_set_property},
     .specifiers = {direct_specifier},
     .usage = "Whether it is hidden.",
     .extra_data = 0,
     .types = {TypeCode::boolean}},
    {.name = "Title",
     .commands = {msg_get_property, msg_set_property},
     .specifiers = {direct_specifier},
     .usage = "Its title.",
     .extra_data = 0,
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
  switch (PropertyInfo(window_properties)
              .find_match(*message, specifier->index, specifier->form,
                          specifier->property)) {
    case active_entry:
      result = script_active(*message, get, set, &reply);
      break;
    case frame_entry:
      result = script_frame(*message, get, set, &reply);
      break;
    case hidden_entry:
      result = script_hidden(*message, get, set, &reply);
      break;
    case title_entry:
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
