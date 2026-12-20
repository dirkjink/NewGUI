/*
 * Copyright 2001-2015 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/ListView.cpp (commit b1d497bb69), the
 * part of ListView that handles scripting: the properties, specifiers and
 * suites of the list.
 *
 * The rest of the class is in list_view.cpp, whose header lists the changes to
 * the original; each is marked with "NewGUI:" in the code.
 *
 * Authors (Haiku):
 *      Ulrich Wimboeck
 *      Marc Flerackers (mflerackers@androme.be)
 *      Stephan Assmus <superstippi@gmx.de>
 *      Axel Dörfler, axeld@pinc-software.de
 *      Rene Gollent (rene@gollent.com)
 *      Stephan Aßmus, superstippi@gmx.de
 *      John Scipione, jscipione@gmail.com
 */

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/clock.hpp>
#include <libngui/compat/private/interface_defs.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/handler.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/invoker.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/private/scripting_support.hpp>
#include <libngui/property_info.hpp>
#include <libngui/text/font.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/list_item.hpp>
#include <libngui/widgets/list_view.hpp>
#include <libngui/widgets/outline_list_view.hpp>
#include <libngui/widgets/scroll_bar.hpp>
#include <libngui/widgets/scroll_view.hpp>
#include <libngui/widgets/string_item.hpp>
#include <libngui/window.hpp>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <iterator>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

namespace ngui::widgets {

namespace {

// The indices of the entries of list_view_properties that
// message_received() answers: they have to follow the order of the table.
constexpr std::int32_t count_items_entry = 0;

constexpr std::int32_t execute_items_entry = 1;

constexpr std::int32_t count_selection_entry = 2;

constexpr std::int32_t execute_selection_entry = 3;

constexpr std::int32_t get_selection_entry = 4;

constexpr std::int32_t set_selection_entry = 5;

constexpr std::int32_t set_whole_selection_entry = 6;

// Ported from Haiku: src/kits/interface/ListView.cpp (commit b1d497bb69),
// sProperties.
const std::vector<PropertyInfoEntry> list_view_properties = {
    {.name = "Item",
     .commands = {msg_count_properties},
     .specifiers = {direct_specifier},
     .usage = "Returns the number of BListItems currently in the list.",
     .extra_data = 0,
     .types = {TypeCode::int32}},
    {.name = "Item",
     .commands = {msg_execute_property},
     .specifiers = {index_specifier, reverse_index_specifier, range_specifier,
                    reverse_range_specifier},
     .usage =
         "Select and invoke the specified items, first removing any existing "
         "selection.",
     .extra_data = 0,
     .types = {}},
    {.name = "Selection",
     .commands = {msg_count_properties},
     .specifiers = {direct_specifier},
     .usage = "Returns int32 count of items in the selection.",
     .extra_data = 0,
     .types = {TypeCode::int32}},
    {.name = "Selection",
     .commands = {msg_execute_property},
     .specifiers = {direct_specifier},
     .usage = "Invoke items in selection.",
     .extra_data = 0,
     .types = {}},
    {.name = "Selection",
     .commands = {msg_get_property},
     .specifiers = {direct_specifier},
     .usage = "Returns int32 indices of all items in the selection.",
     .extra_data = 0,
     .types = {TypeCode::int32}},
    {.name = "Selection",
     .commands = {msg_set_property},
     .specifiers = {index_specifier, reverse_index_specifier, range_specifier,
                    reverse_range_specifier},
     .usage = "Extends current selection or deselects specified items. Boolean "
              "field "
              "\"data\" "
              "chooses selection or deselection.",
     .extra_data = 0,
     .types = {TypeCode::boolean}},
    {.name = "Selection",
     .commands = {msg_set_property},
     .specifiers = {direct_specifier},
     .usage = "Select or deselect all items in the selection. Boolean field "
              "\"data\" "
              "chooses "
              "selection or deselection.",
     .extra_data = 0,
     .types = {TypeCode::boolean}},
};

// The items an index or range specifier names: [first, last); empty if
// they are not all in the list (Haiku: B_BAD_INDEX).
std::pair<std::int32_t, std::int32_t> specified_items(const Message& specifier,
                                                      std::uint32_t form,
                                                      std::int32_t count) {
  const std::int32_t first =
      ngui::details::specified_index(specifier, form, count);
  if (form == index_specifier || form == reverse_index_specifier) {
    if (first < 0 || first >= count) {
      return {0, 0};
    }
    return {first, first + 1};
  }
  const std::int32_t range = specifier.get_int32("range", -1);
  // Haiku: beg >= 0 && beg <= end && end < CountItems(), with end =
  // beg + range; NewGUI: compared without computing end first, which
  // can overflow
  if (range < 0 || first < 0 || first >= count || range >= count - first) {
    return {0, 0};
  }
  return {first, first + range};
}

}  // namespace

// Scripting: selects the specified items and invokes them.
std::expected<void, Error> ListView::execute_specified_items(
    const Message& specifier, std::uint32_t form) {
  const auto bad_index = std::unexpected(
      Error{.code = ErrorCode::out_of_range, .message = "no such items"});
  const auto [first, end] = specified_items(specifier, form, count_items());
  if (first >= end) {
    return bad_index;
  }
  if (selection_mode_ != ListViewType::multiple_selection && end - first > 1) {
    return std::unexpected(
        Error{.code = ErrorCode::invalid_argument,
              .message = "a single selection list selects one item"});
  }
  select(first, end - 1, false);
  return invoke();
}

// Scripting: selects or deselects the specified items ("data").
std::expected<void, Error> ListView::set_specified_selection(
    const Message& message, const Message& specifier, std::uint32_t form) {
  const auto bad_index = std::unexpected(
      Error{.code = ErrorCode::out_of_range, .message = "no such items"});
  const auto select = message.find_bool("data");
  const auto [first, end] = specified_items(specifier, form, count_items());
  if (!select.has_value()) {
    return std::unexpected(select.error());
  }
  if (first >= end) {
    return bad_index;
  }
  if (*select) {
    this->select(first, end - 1,
                 selection_mode_ == ListViewType::multiple_selection);
  } else {
    for (std::int32_t i = first; i < end; i++) {
      deselect(i);
    }
  }
  return {};
}

// Scripting: selects or deselects all items ("data").
std::expected<void, Error> ListView::set_whole_selection(
    const Message& message) {
  const auto select = message.find_bool("data");
  if (!select.has_value()) {
    return std::unexpected(select.error());
  }
  if (*select) {
    this->select(0, this->count_items() - 1, false);
  } else {
    deselect_all();
  }
  return {};
}

void ListView::message_received(Message* message) {
  // Ported from Haiku: src/kits/interface/ListView.cpp (commit b1d497bb69).
  const auto specifier =
      message->has_specifiers()
          ? message->get_current_specifier()
          : std::expected<Specifier, Error>(std::unexpected(
                Error{.code = ErrorCode::bad_script_syntax, .message = ""}));
  const std::int32_t match =
      specifier.has_value()
          ? PropertyInfo(list_view_properties)
                .find_match(*message, specifier->index, specifier->form,
                            specifier->property)
          : -1;
  if (match < 0) {
    View::message_received(message);
    return;
  }
  Message reply(msg_reply);
  std::expected<void, Error> result;
  switch (match) {
    case count_items_entry:
      result = reply.add_int32("result", count_items());
      break;
    case execute_items_entry:
      result = execute_specified_items(specifier->specifier, specifier->form);
      break;
    case count_selection_entry: {
      std::int32_t count = 0;
      for (std::int32_t i = 0; i < count_items(); i++) {
        count += item_at(i)->is_selected() ? 1 : 0;
      }
      result = reply.add_int32("result", count);
      break;
    }
    case execute_selection_entry:
      result = invoke();
      break;
    case get_selection_entry:
      for (std::int32_t i = 0; result.has_value() && i < count_items(); i++) {
        if (item_at(i)->is_selected()) {
          result = reply.add_int32("result", i);
        }
      }
      break;
    case set_selection_entry:
      result = set_specified_selection(*message, specifier->specifier,
                                       specifier->form);
      break;
    case set_whole_selection_entry:
      result = set_whole_selection(*message);
      break;
    default:
      break;
  }
  ngui::details::send_scripting_reply(*message, std::move(reply), result);
}

Handler* ListView::resolve_specifier(Message* message, std::int32_t index,
                                     const Message& specifier,
                                     std::uint32_t form,
                                     std::string_view property) {
  if (PropertyInfo(list_view_properties)
          .find_match(*message, 0, form, property) >= 0) {
    return this;
  }
  return View::resolve_specifier(message, index, specifier, form, property);
}

std::expected<void, Error> ListView::get_supported_suites(Message* data) {
  if (data == nullptr) {
    return failure(ErrorCode::invalid_argument, "no message for the suites");
  }
  if (auto added = data->add_string("suites", "suite/vnd.Be-list-view");
      !added) {
    return added;
  }
  if (auto added = data->add_message(
          "messages", PropertyInfo(list_view_properties).to_message());
      !added) {
    return added;
  }
  return View::get_supported_suites(data);
}

}  // namespace ngui::widgets
