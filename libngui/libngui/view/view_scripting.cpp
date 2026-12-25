// SPDX-FileCopyrightText: 2001-2019 Haiku, Inc. All rights reserved.
// SPDX-FileCopyrightText: 2026 The NewGUI Authors
// SPDX-FileContributor: Stephan Aßmus <superstippi@gmx.de>
// SPDX-FileContributor: Axel Dörfler <axeld@pinc-software.de>
// SPDX-FileContributor: Adrian Oanca <adioanca@cotty.iren.ro>
// SPDX-FileContributor: Ingo Weinhold <ingo_weinhold@gmx.de>
// SPDX-FileContributor: Julian Harnath <julian.harnath@rwth-aachen.de>
// SPDX-FileContributor: Joseph Groover <looncraz@looncraz.net>
//
// SPDX-License-Identifier: MIT

// Ported from Haiku: src/kits/interface/View.cpp (commit
// b1d497bb69), in parts, which the comments below name.

// The part of View that handles the scripting of a view: its properties and
// suites. The other parts are in view.cpp and the other view_*.cpp files.

#include <libngui/app_defs.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/handler.hpp>
#include <libngui/layout/layout_item.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/message.hpp>
#include <libngui/private/scripting_support.hpp>
#include <libngui/private/view_private.hpp>
#include <libngui/property_info.hpp>
#include <libngui/view.hpp>
#include <libngui/window.hpp>  // IWYU pragma: keep, Window* as Looper*

#include <cassert>
#include <cmath>
#include <cstdint>
#include <expected>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ngui {

namespace {

// The extra_data of the entries of view_properties: what the specifier names.
// property_result() answers all but a child, which resolve_specifier() finds.
constexpr std::uint32_t frame_property = 1;
constexpr std::uint32_t hidden_property = 2;
constexpr std::uint32_t name_property = 3;
constexpr std::uint32_t child_count = 4;
constexpr std::uint32_t one_child = 5;

// Ported from Haiku: src/kits/interface/View.cpp (commit b1d497bb69),
// sViewPropInfo without "Shelf" and with "Name" (specification 20.7), in the
// order of BView::MessageReceived().
const std::vector<PropertyInfoEntry> view_properties = {
    {.name = "Frame",
     .commands = {msg_get_property, msg_set_property},
     .specifiers = {direct_specifier},
     .usage = "Its frame in its parent.",
     .extra_data = frame_property,
     .types = {TypeCode::rect}},
    {.name = "Hidden",
     .commands = {msg_get_property, msg_set_property},
     .specifiers = {direct_specifier},
     .usage = "Whether it is hidden.",
     .extra_data = hidden_property,
     .types = {TypeCode::boolean}},
    {.name = "Name",
     .commands = {msg_get_property},
     .specifiers = {direct_specifier},
     .usage = "Its name.",
     .extra_data = name_property,
     .types = {TypeCode::string}},
    {.name = "View",
     .commands = {msg_count_properties},
     .specifiers = {direct_specifier},
     .usage = "How many children it has.",
     .extra_data = child_count,
     .types = {TypeCode::int32}},
    {.name = "View",
     .commands = {},
     .specifiers = {index_specifier, reverse_index_specifier, name_specifier},
     .usage = "A child by index or a descendant by name; leads on to its "
              "properties.",
     .extra_data = one_child,
     .types = {}},
};

}  // namespace

// The value of \a match among view_properties, got into \a reply or set
// from \a message.
std::expected<void, Error> View::property_result(Message* message,
                                                 std::uint32_t asked,
                                                 Message& reply) {
  const bool get = message->what == msg_get_property;
  if (asked == frame_property && get) {
    return reply.add_rect("result", frame());
  }
  if (asked == frame_property) {
    const auto frame = message->find_rect("data");
    if (frame.has_value()) {
      move_and_resize_to(*frame);
    }
    return frame.has_value() ? std::expected<void, Error>()
                             : std::unexpected(frame.error());
  }
  if (asked == hidden_property && get) {
    return reply.add_bool("result", is_hidden());
  }
  if (asked == hidden_property) {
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
  if (asked == name_property) {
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
  const std::uint32_t asked =
      specifier.has_value()
          ? details::asked_property(view_properties, *message, *specifier)
          : 0;
  if (asked == 0 || asked == one_child) {
    return false;
  }
  Message reply(msg_reply);
  // NewGUI: setting "Frame" calls the frame hooks, which may take the
  // window's current message (Looper::detach_current_message()) and destroy
  // it, or the view: the reply is then up to whoever took the message.
  const details::DispatchedMessage dispatched(window(), message);
  const std::expected<void, Error> result =
      property_result(message, asked, reply);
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
  std::uint32_t asked = 0;
  if (PropertyInfo(view_properties)
          .find_match(*message, index, form, property, &asked) < 0) {
    return Handler::resolve_specifier(message, index, specifier, form,
                                      property);
  }
  if (asked != one_child) {
    return this;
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
