/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The part of View that handles the scripting of a view: its properties and
// suites. The other parts are in view.cpp and the other view_*.cpp files.

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/clock.hpp>
#include <libngui/cursor.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/handler.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout_context.hpp>
#include <libngui/layout/layout_item.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/message_runner.hpp>
#include <libngui/private/scripting_support.hpp>
#include <libngui/private/view_private.hpp>
#include <libngui/property_info.hpp>
#include <libngui/text/font.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/private/tool_tip_popup.hpp>
#include <libngui/widgets/range.hpp>
#include <libngui/widgets/scroll_bar.hpp>
#include <libngui/widgets/tool_tip.hpp>
#include <libngui/window.hpp>

#include <algorithm>
#include <cassert>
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

namespace ngui {

namespace {

// The indices of the entries of view_properties that property_result()
// answers: they have to follow the order of the table.
constexpr std::int32_t frame_entry = 0;

constexpr std::int32_t hidden_entry = 1;

constexpr std::int32_t name_entry = 2;

constexpr std::int32_t count_children_entry = 3;

// Ported from Haiku: src/kits/interface/View.cpp (commit b1d497bb69),
// sViewPropInfo without "Shelf" and with "Name" (specification 20.7), in the
// order of BView::MessageReceived().
const std::vector<PropertyInfoEntry> view_properties = {
    {.name = "Frame",
     .commands = {msg_get_property, msg_set_property},
     .specifiers = {direct_specifier},
     .usage = "Its frame in its parent.",
     .extra_data = 0,
     .types = {TypeCode::rect}},
    {.name = "Hidden",
     .commands = {msg_get_property, msg_set_property},
     .specifiers = {direct_specifier},
     .usage = "Whether it is hidden.",
     .extra_data = 0,
     .types = {TypeCode::boolean}},
    {.name = "Name",
     .commands = {msg_get_property},
     .specifiers = {direct_specifier},
     .usage = "Its name.",
     .extra_data = 0,
     .types = {TypeCode::string}},
    {.name = "View",
     .commands = {msg_count_properties},
     .specifiers = {direct_specifier},
     .usage = "How many children it has.",
     .extra_data = 0,
     .types = {TypeCode::int32}},
    {.name = "View",
     .commands = {},
     .specifiers = {index_specifier, reverse_index_specifier, name_specifier},
     .usage = "A child by index or a descendant by name; leads on to its "
              "properties.",
     .extra_data = 0,
     .types = {}},
};

}  // namespace

// The value of \a match among view_properties, got into \a reply or set
// from \a message.
std::expected<void, Error> View::property_result(Message* message,
                                                 std::int32_t match,
                                                 Message& reply) {
  const bool get = message->what == msg_get_property;
  if (match == frame_entry && get) {
    return reply.add_rect("result", frame());
  }
  if (match == frame_entry) {
    const auto frame = message->find_rect("data");
    if (frame.has_value()) {
      move_and_resize_to(*frame);
    }
    return frame.has_value() ? std::expected<void, Error>()
                             : std::unexpected(frame.error());
  }
  if (match == hidden_entry && get) {
    return reply.add_bool("result", is_hidden());
  }
  if (match == hidden_entry) {
    const auto hide = message->find_bool("data");
    if (hide.has_value()) {
      if (*hide) {
        this->hide();
      } else {
        show();
      }
    }
    return hide.has_value() ? std::expected<void, Error>()
                            : std::unexpected(hide.error());
  }
  if (match == name_entry) {
    return reply.add_string("result", name());
  }
  return reply.add_int32("result", count_children());
}

// Answers a scripting request for one of view_properties; false if
// \a message asks for none of them.
bool View::reply_to_property(Message* message) {
  if (!message->has_specifiers()) {
    return false;
  }
  const auto specifier = message->get_current_specifier();
  const std::int32_t match =
      specifier.has_value()
          ? PropertyInfo(view_properties)
                .find_match(*message, specifier->index, specifier->form,
                            specifier->property)
          : -1;
  if (match < frame_entry || match > count_children_entry) {
    return false;
  }
  Message reply(msg_reply);
  // NewGUI: setting "Frame" calls the frame hooks, which may take the
  // window's current message (Looper::detach_current_message()) and destroy
  // it, or the view: the reply is then up to whoever took the message.
  const details::DispatchedMessage dispatched(window(), message);
  const std::expected<void, Error> result =
      property_result(message, match, reply);
  if (dispatched.taken()) {
    return true;
  }
  details::send_scripting_reply(*message, std::move(reply), result);
  return true;
}

Handler* View::resolve_specifier(Message* message, std::int32_t index,
                                 const Message& specifier, std::uint32_t form,
                                 std::string_view property) {
  // Ported from Haiku: src/kits/interface/View.cpp (commit b1d497bb69).
  const std::int32_t match =
      PropertyInfo(view_properties).find_match(*message, index, form, property);
  if (match >= 0 && match <= 3) {
    return this;
  }
  if (match != 4) {
    return Handler::resolve_specifier(message, index, specifier, form,
                                      property);
  }
  View* child = nullptr;
  if (form == name_specifier) {
    child = find_view(specifier.get_string("name", ""));
  } else {
    child =
        child_at(details::specified_index(specifier, form, count_children()));
  }
  if (child == nullptr) {
    reply_scripting_error(
        *message,
        form == name_specifier
            ? Error{.code = ErrorCode::not_found,
                    .message = "no view \"" +
                               std::string(specifier.get_string("name", "")) +
                               "\""}
            : Error{.code = ErrorCode::out_of_range,
                    .message = "view index out of range"});
    return nullptr;
  }
  (void)message->pop_specifier();
  return child;
}

std::expected<void, Error> View::get_supported_suites(Message* data) {
  if (data == nullptr) {
    return failure(ErrorCode::invalid_argument, "no message for the suites");
  }
  if (auto added = data->add_string("suites", "suite/vnd.Be-view"); !added) {
    return added;
  }
  if (auto added = data->add_message(
          "messages", PropertyInfo(view_properties).to_message());
      !added) {
    return added;
  }
  return Handler::get_supported_suites(data);
}

}  // namespace ngui
