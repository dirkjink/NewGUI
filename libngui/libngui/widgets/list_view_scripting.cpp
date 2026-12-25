// SPDX-FileCopyrightText: 2001-2015 Haiku, Inc. All rights reserved.
// SPDX-FileCopyrightText: 2026 The NewGUI Authors
// SPDX-FileContributor: Ulrich Wimboeck
// SPDX-FileContributor: Marc Flerackers <mflerackers@androme.be>
// SPDX-FileContributor: Stephan Assmus <superstippi@gmx.de>
// SPDX-FileContributor: Axel Dörfler <axeld@pinc-software.de>
// SPDX-FileContributor: Rene Gollent <rene@gollent.com>
// SPDX-FileContributor: Stephan Aßmus <superstippi@gmx.de>
// SPDX-FileContributor: John Scipione <jscipione@gmail.com>
//
// SPDX-License-Identifier: MIT

// Ported from Haiku: src/kits/interface/ListView.cpp (commit b1d497bb69), the
// part of ListView that handles scripting: the properties, specifiers and
// suites of the list.
//
// The rest of the class is in list_view.cpp, whose header lists the changes to
// the original; each is marked with "NewGUI:" in the code.

#include <libngui/app_defs.hpp>
#include <libngui/error.hpp>
#include <libngui/handler.hpp>
#include <libngui/invoker.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/message.hpp>
#include <libngui/private/scripting_support.hpp>
#include <libngui/property_info.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/list_item.hpp>
#include <libngui/widgets/list_view.hpp>

#include <cassert>
#include <cmath>
#include <cstdint>
#include <expected>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

namespace ngui::widgets {

namespace {

// The extra_data of the entries of list_view_properties: what
// message_received() is asked for.
constexpr std::uint32_t item_count = 1;
constexpr std::uint32_t items_to_invoke = 2;
constexpr std::uint32_t selection_count = 3;
constexpr std::uint32_t selection_to_invoke = 4;
constexpr std::uint32_t selected_indices = 5;
constexpr std::uint32_t items_to_select = 6;
constexpr std::uint32_t whole_selection = 7;

// Ported from Haiku: src/kits/interface/ListView.cpp (commit b1d497bb69),
// sProperties.
const std::vector<PropertyInfoEntry> list_view_properties = {
    {.name = "Item",
     .commands = {msg_count_properties},
     .specifiers = {direct_specifier},
     .usage = "Returns the number of BListItems currently in the list.",
     .extra_data = item_count,
     .types = {TypeCode::int32}},
    {.name = "Item",
     .commands = {msg_execute_property},
     .specifiers = {index_specifier, reverse_index_specifier, range_specifier,
                    reverse_range_specifier},
     .usage =
         "Select and invoke the specified items, first removing any existing "
         "selection.",
     .extra_data = items_to_invoke,
     .types = {}},
    {.name = "Selection",
     .commands = {msg_count_properties},
     .specifiers = {direct_specifier},
     .usage = "Returns int32 count of items in the selection.",
     .extra_data = selection_count,
     .types = {TypeCode::int32}},
    {.name = "Selection",
     .commands = {msg_execute_property},
     .specifiers = {direct_specifier},
     .usage = "Invoke items in selection.",
     .extra_data = selection_to_invoke,
     .types = {}},
    {.name = "Selection",
     .commands = {msg_get_property},
     .specifiers = {direct_specifier},
     .usage = "Returns int32 indices of all items in the selection.",
     .extra_data = selected_indices,
     .types = {TypeCode::int32}},
    {.name = "Selection",
     .commands = {msg_set_property},
     .specifiers = {index_specifier, reverse_index_specifier, range_specifier,
                    reverse_range_specifier},
     .usage = "Extends current selection or deselects specified items. Boolean "
              "field "
              "\"data\" "
              "chooses selection or deselection.",
     .extra_data = items_to_select,
     .types = {TypeCode::boolean}},
    {.name = "Selection",
     .commands = {msg_set_property},
     .specifiers = {direct_specifier},
     .usage = "Select or deselect all items in the selection. Boolean field "
              "\"data\" "
              "chooses "
              "selection or deselection.",
     .extra_data = whole_selection,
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
  // NewGUI: a range may reach to the last item (Haiku: end < CountItems(),
  // with end = beg + range); compared without computing end first, which can
  // overflow
  if (range < 0 || first < 0 || first >= count || range > count - first) {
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
  // NewGUI: the new look may have other fonts and rows of another height:
  // the items are measured as in a window that starts in it (18.7)
  if (message->what == msg_look_changed) {
    measure_anew();
  }

  // Ported from Haiku: src/kits/interface/ListView.cpp (commit b1d497bb69).
  const auto specifier =
      message->has_specifiers()
          ? message->get_current_specifier()
          : std::expected<Specifier, Error>(std::unexpected(
                Error{.code = ErrorCode::bad_script_syntax, .message = ""}));
  const std::uint32_t asked =
      specifier.has_value() ? ngui::details::asked_property(
                                  list_view_properties, *message, *specifier)
                            : 0;
  if (asked == 0) {
    View::message_received(message);
    return;
  }
  Message reply(msg_reply);
  std::expected<void, Error> result;
  switch (asked) {
    case item_count:
      result = reply.add_int32("result", count_items());
      break;
    case items_to_invoke:
      result = execute_specified_items(specifier->specifier, specifier->form);
      break;
    case selection_count: {
      std::int32_t count = 0;
      for (std::int32_t i = 0; i < count_items(); i++) {
        count += item_at(i)->is_selected() ? 1 : 0;
      }
      result = reply.add_int32("result", count);
      break;
    }
    case selection_to_invoke:
      result = invoke();
      break;
    case selected_indices:
      for (std::int32_t i = 0; result.has_value() && i < count_items(); i++) {
        if (item_at(i)->is_selected()) {
          result = reply.add_int32("result", i);
        }
      }
      break;
    case items_to_select:
      result = set_specified_selection(*message, specifier->specifier,
                                       specifier->form);
      break;
    case whole_selection:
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
