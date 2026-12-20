/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// Ported from Haiku: src/bin/hey.cpp (commit b1d497bb69, public domain, by
// Attila Mezei and others): Hey()'s verbs, add_specifier(), add_data() and
// add_with(), and the printing of replies, over std::string instead of
// argv and with the differences hey.hpp lists.

#include <libngui/remote/details/hey.hpp>

#include <libngui/app_defs.hpp>
#include <libngui/error.hpp>
#include <libngui/message.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <expected>
#include <format>
#include <limits>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ngui::remote::details {

namespace {

bool equals_ignoring_case(std::string_view a, std::string_view b) {
  return a.size() == b.size() &&
         std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) {
           return std::tolower(static_cast<unsigned char>(x)) ==
                  std::tolower(static_cast<unsigned char>(y));
         });
}

bool starts_with_ignoring_case(std::string_view text, std::string_view prefix) {
  return text.size() >= prefix.size() &&
         equals_ignoring_case(text.substr(0, prefix.size()), prefix);
}

Error syntax(std::string message) {
  return {.code = ErrorCode::bad_script_syntax, .message = std::move(message)};
}

// The words of a command and where the parser is.
class Words {
 public:
  explicit Words(std::span<const std::string> words) : words_(words) {}

  // The current word, nullptr at the end.
  [[nodiscard]] const std::string* current() const {
    return at_ < words_.size() ? &words_[at_] : nullptr;
  }

  void next() { at_++; }

  void back() { at_--; }

 private:
  std::span<const std::string> words_;
  std::size_t at_ = 0;
};

bool all_digits(std::string_view text) {
  return !text.empty() &&
         std::ranges::all_of(text, [](char c) { return c >= '0' && c <= '9'; });
}

// The integer at the start of \a text, clamped to \a Integer's range
// (strtoll() stops at the first character that is no digit, as hey's
// atol() does).
template <typename Integer = std::int32_t>
Integer number(std::string_view text) {
  const long long value = std::strtoll(std::string(text).c_str(), nullptr, 10);
  return static_cast<Integer>(
      std::clamp<long long>(value, std::numeric_limits<Integer>::min(),
                            std::numeric_limits<Integer>::max()));
}

// The integer inside "type(…)".
template <typename Integer>
Integer inside(std::string_view text) {
  const std::size_t open = text.find_first_of("([");
  return open == std::string_view::npos
             ? 0
             : number<Integer>(text.substr(open + 1));
}

// Skips the "of", "the" or "of the" in front of \a property: the property
// word, or an error when none follows.
std::expected<const std::string*, Error> skip_article(
    const std::string* property, Words& words) {
  if (equals_ignoring_case(*property, "of") ||
      equals_ignoring_case(*property, "the")) {
    const bool of = equals_ignoring_case(*property, "of");
    property = words.current();
    if (property == nullptr) {
      return std::unexpected(syntax(R"(a property after "of" or "the")"));
    }
    words.next();
    if (of && equals_ignoring_case(*property, "the")) {
      property = words.current();
      if (property == nullptr) {
        return std::unexpected(syntax("a property after \"the\""));
      }
      words.next();
    }
  }
  return property;
}

// Adds the specifier in brackets after \a property: an index, a reverse
// index or a range; true, or an error on bad syntax.
std::expected<bool, Error> add_bracket_specifier(Message& message, Words& words,
                                                 const std::string& property,
                                                 const std::string& specifier) {
  // index, reverse index or range
  if (specifier.size() > 1 && specifier[1] == '-') {
    Message reverse(reverse_index_specifier);
    (void)reverse.add_string("property", property);
    (void)reverse.add_int32("index",
                            number(std::string_view(specifier).substr(2)));
    (void)message.add_specifier(reverse);
    return true;
  }
  const std::string_view inside = std::string_view(specifier).substr(1);
  const std::int32_t first = number(inside);
  if (inside.ends_with(']')) {
    (void)message.add_specifier(property, first);
    return true;
  }
  const std::string* to = words.current();
  if (to == nullptr) {
    (void)message.add_specifier(property, first);
    return true;
  }
  words.next();
  const std::string* end = words.current();
  if (!equals_ignoring_case(*to, "to") || end == nullptr) {
    return std::unexpected(syntax("a range is [<index> to <end>]"));
  }
  words.next();
  const std::int32_t last = number(*end);
  // NewGUI: in 64 bits, the distance of two int32 may not fit one
  const std::int64_t range = std::int64_t{last} - first;
  (void)message.add_specifier(
      property, first,
      range > 0 ? static_cast<std::int32_t>(std::min<std::int64_t>(
                      range, std::numeric_limits<std::int32_t>::max()))
                : 1);
  return true;
}

// Adds the specifier \a specifier after \a property that is no bracket.
void add_index_or_name(Message& message, const std::string& property,
                       const std::string& specifier) {
  // an index if only digits (a reverse one with a minus), else a name;
  // a name of digits is quoted
  const bool reverse = specifier.starts_with('-');
  if (all_digits(reverse ? std::string_view(specifier).substr(1) : specifier)) {
    if (reverse) {
      Message reverse_index(reverse_index_specifier);
      (void)reverse_index.add_string("property", property);
      (void)reverse_index.add_int32(
          "index", number(std::string_view(specifier).substr(1)));
      (void)message.add_specifier(reverse_index);
    } else {
      (void)message.add_specifier(property, number(specifier));
    }
    return;
  }
  std::string_view name = specifier;
  if (name.starts_with('"')) {
    name.remove_prefix(1);
    if (name.ends_with('"')) {
      name.remove_suffix(1);
    }
  }
  (void)message.add_specifier(property, name);
}

// hey's add_specifier(): one specifier; false when there are no more
// (the next word is "to", "with" or the end), an error on bad syntax.
std::expected<bool, Error> add_specifier(Message& message, Words& words) {
  const std::string* property = words.current();
  if (property == nullptr) {
    return false;
  }
  words.next();
  if (equals_ignoring_case(*property, "to")) {
    return false;
  }
  if (equals_ignoring_case(*property, "with")) {
    words.back();
    return false;
  }
  const std::expected<const std::string*, Error> named =
      skip_article(property, words);
  if (!named.has_value()) {
    return std::unexpected(named.error());
  }
  property = *named;

  // create is always direct (a "with" after it is no name); otherwise the
  // word after the property
  const std::string* specifier =
      message.what == msg_create_property ? nullptr : words.current();
  if (specifier == nullptr) {
    (void)message.add_specifier(*property);
    return false;
  }
  words.next();
  if (equals_ignoring_case(*specifier, "of")) {
    // NewGUI: an "of" at the end is an error (hey ignores it)
    if (words.current() == nullptr) {
      return std::unexpected(syntax("a specifier after \"of\""));
    }
    (void)message.add_specifier(*property);
    return true;
  }
  if (equals_ignoring_case(*specifier, "to") ||
      equals_ignoring_case(*specifier, "with")) {
    (void)message.add_specifier(*property);
    if (equals_ignoring_case(*specifier, "with")) {
      words.back();
    }
    return false;
  }

  if (specifier->starts_with('[')) {
    return add_bracket_specifier(message, words, *property, *specifier);
  }

  add_index_or_name(message, *property, *specifier);
  return true;
}

// The numbers inside "type(a, b, …)", as floats.
std::vector<float> arguments(std::string_view text) {
  std::vector<float> values;
  const std::size_t open = text.find_first_of("([");
  if (open == std::string_view::npos) {
    return values;
  }
  const std::string inside(text.substr(open + 1));
  std::size_t at = 0;
  while (at < inside.size()) {
    const char* start = &inside[at];
    char* end = nullptr;
    const float value = std::strtof(start, &end);
    if (end == start) {
      break;
    }
    values.push_back(value);
    at += static_cast<std::size_t>(end - start);
    while (at < inside.size() && (inside[at] == ',' || inside[at] == ' ')) {
      at++;
    }
  }
  return values;
}

// hey's add_with(): "with name=value [and name=value]*".
std::expected<void, Error> add_with(Message& message, Words& words) {
  const std::string* with = words.current();
  if (with == nullptr || !equals_ignoring_case(*with, "with")) {
    return {};
  }
  words.next();
  while (true) {
    const std::string* value = words.current();
    if (value == nullptr) {
      return std::unexpected(syntax(R"(a value after "with" or "and")"));
    }
    if (auto added = add_hey_value(message, *value); !added) {
      return std::unexpected(syntax(added.error().message));
    }
    words.next();
    const std::string* and_word = words.current();
    if (and_word == nullptr || !equals_ignoring_case(*and_word, "and")) {
      return {};
    }
    words.next();
  }
}

// Whether \a value has only digits, dots and a minus in front; sets
// \a floating at the first dot before any other character.
bool is_numeric(const std::string& value, bool& floating) {
  bool numeric = true;
  for (std::size_t i = 0; i < value.size(); i++) {
    if (i == 0 && value[i] == '-') {
      continue;
    }
    if (value[i] == '.') {
      floating = true;
    } else if (value[i] < '0' || value[i] > '9') {
      numeric = false;
      break;
    }
  }
  return numeric;
}

// Adds the field \a name of the type "type(…)" in \a text names, or a
// string when \a text names none.
std::expected<void, Error> add_typed_value(Message& message,
                                           const std::string& name,
                                           std::string_view text) {
  const std::vector<float> numbers = arguments(text);
  const auto at = [&](std::size_t i) {
    return i < numbers.size() ? numbers[i] : 0.0F;
  };
  // integers as integers (hey: atol()), clamped to their type
  if (starts_with_ignoring_case(text, "int8(")) {
    return message.add_int8(name, inside<std::int8_t>(text));
  }
  if (starts_with_ignoring_case(text, "int16(")) {
    return message.add_int16(name, inside<std::int16_t>(text));
  }
  if (starts_with_ignoring_case(text, "int32(")) {
    return message.add_int32(name, inside<std::int32_t>(text));
  }
  if (starts_with_ignoring_case(text, "int64(")) {
    return message.add_int64(name, inside<std::int64_t>(text));
  }
  if (starts_with_ignoring_case(text, "bool(")) {
    const std::string_view truth = text.substr(5);
    return message.add_bool(
        name, starts_with_ignoring_case(truth, "true") ||
                  (!starts_with_ignoring_case(truth, "false") && at(0) != 0));
  }
  if (starts_with_ignoring_case(text, "float(")) {
    return message.add_float(name, at(0));
  }
  if (starts_with_ignoring_case(text, "double(")) {
    return message.add_double(name, static_cast<double>(at(0)));
  }
  if (starts_with_ignoring_case(text, "BPoint")) {
    return message.add_point(name, {at(0), at(1)});
  }
  if (starts_with_ignoring_case(text, "BRect")) {
    return message.add_rect(name, {at(0), at(1), at(2), at(3)});
  }
  if (starts_with_ignoring_case(text, "rgb_color")) {
    return message.add_color(name,
                             {at(0) / 255.0F, at(1) / 255.0F, at(2) / 255.0F,
                              numbers.size() > 3 ? at(3) / 255.0F : 1.0F});
  }
  // a string, quoted or not
  std::string_view string = text;
  if (string.starts_with('"')) {
    string.remove_prefix(1);
    if (string.ends_with('"')) {
      string.remove_suffix(1);
    }
  }
  return message.add_string(name, string);
}

}  // namespace

std::expected<void, Error> add_hey_value(Message& message,
                                         const std::string& value) {
  if (value.empty()) {
    return std::unexpected(syntax("an empty value"));
  }
  // an integer or a float
  bool floating = false;
  const bool numeric = is_numeric(value, floating);
  if (numeric && value != "-") {
    if (floating) {
      return message.add_float("data", std::strtof(value.c_str(), nullptr));
    }
    return message.add_int32("data", number(value));
  }
  if (equals_ignoring_case(value, "true") ||
      equals_ignoring_case(value, "false")) {
    return message.add_bool("data", equals_ignoring_case(value, "true"));
  }

  // "<name>=" chooses the field
  std::string name = "data";
  std::string_view text = value;
  if (const std::size_t assignment = value.find('=', 1);
      assignment != std::string::npos) {
    name = value.substr(0, assignment);
    text = std::string_view(value).substr(assignment + 1);
  }
  return add_typed_value(message, name, text);
}

std::expected<Message, Error> parse_hey_command(
    std::span<const std::string> words) {
  if (words.empty()) {
    return std::unexpected(syntax("a verb"));
  }
  struct Verb {
    std::string_view word;
    std::uint32_t what;
  };
  static constexpr auto verbs = std::to_array<Verb>(
      {{.word = "do", .what = msg_execute_property},
       {.word = "get", .what = msg_get_property},
       {.word = "set", .what = msg_set_property},
       {.word = "create", .what = msg_create_property},
       {.word = "delete", .what = msg_delete_property},
       {.word = "count", .what = msg_count_properties},
       {.word = "getsuites", .what = msg_get_supported_suites}});
  // NOLINTNEXTLINE(readability-qualified-auto): MSVC's iterator is a class
  const auto verb = std::ranges::find_if(verbs, [&](const Verb& candidate) {
    return equals_ignoring_case(candidate.word, words[0]);
  });
  if (verb == std::end(verbs)) {
    return std::unexpected(syntax("bad verb \"" + words[0] + "\""));
  }

  Message message(verb->what);
  Words rest(words.subspan(1));
  while (true) {
    const auto more = add_specifier(message, rest);
    if (!more.has_value()) {
      return std::unexpected(more.error());
    }
    if (!*more) {
      break;
    }
  }
  // set takes "to <value>" (the "to" was taken with the specifiers)
  if (message.what == msg_set_property) {
    const std::string* value = rest.current();
    if (value == nullptr) {
      return std::unexpected(syntax("set needs \"to <value>\""));
    }
    if (equals_ignoring_case(*value, "to")) {
      rest.next();
      value = rest.current();
      if (value == nullptr) {
        return std::unexpected(syntax("a value after \"to\""));
      }
    }
    if (auto added = add_hey_value(message, *value); !added) {
      return std::unexpected(syntax(added.error().message));
    }
    rest.next();
  }
  if (auto with = add_with(message, rest); !with) {
    return std::unexpected(with.error());
  }
  if (const std::string* extra = rest.current()) {
    return std::unexpected(syntax("unexpected \"" + *extra + "\""));
  }
  return message;
}

namespace {

std::string code_name(std::uint32_t code) {
  struct Name {
    std::uint32_t code;
    const char* name;
  };
  static constexpr auto names = std::to_array<Name>(
      {{.code = msg_reply, .name = "B_REPLY"},
       {.code = msg_message_not_understood, .name = "B_MESSAGE_NOT_UNDERSTOOD"},
       {.code = msg_no_reply, .name = "B_NO_REPLY"},
       {.code = msg_get_property, .name = "B_GET_PROPERTY"},
       {.code = msg_set_property, .name = "B_SET_PROPERTY"},
       {.code = msg_create_property, .name = "B_CREATE_PROPERTY"},
       {.code = msg_delete_property, .name = "B_DELETE_PROPERTY"},
       {.code = msg_count_properties, .name = "B_COUNT_PROPERTIES"},
       {.code = msg_execute_property, .name = "B_EXECUTE_PROPERTY"},
       {.code = msg_get_supported_suites, .name = "B_GET_SUPPORTED_SUITES"},
       // the events of the platform (ngui-replay)
       {.code = msg_mouse_down, .name = "B_MOUSE_DOWN"},
       {.code = msg_mouse_up, .name = "B_MOUSE_UP"},
       {.code = msg_mouse_moved, .name = "B_MOUSE_MOVED"},
       {.code = msg_mouse_wheel_changed, .name = "B_MOUSE_WHEEL_CHANGED"},
       {.code = msg_key_down, .name = "B_KEY_DOWN"},
       {.code = msg_key_up, .name = "B_KEY_UP"},
       {.code = msg_input_method_event, .name = "B_INPUT_METHOD_EVENT"},
       {.code = msg_window_resized, .name = "B_WINDOW_RESIZED"},
       {.code = msg_window_moved, .name = "B_WINDOW_MOVED"},
       {.code = msg_window_activated, .name = "B_WINDOW_ACTIVATED"},
       {.code = msg_quit_requested, .name = "B_QUIT_REQUESTED"}});
  for (const Name& name : names) {
    if (name.code == code) {
      return name.name;
    }
  }
  std::string text = "'";
  for (int shift = 24; shift >= 0; shift -= 8) {
    text += static_cast<char>((code >> shift) & 0xff);
  }
  return text + "'";
}

std::string type_name(TypeCode type) {
  switch (type) {
    case TypeCode::boolean:
      return "B_BOOL_TYPE";
    case TypeCode::int8:
      return "B_INT8_TYPE";
    case TypeCode::int16:
      return "B_INT16_TYPE";
    case TypeCode::int32:
      return "B_INT32_TYPE";
    case TypeCode::int64:
      return "B_INT64_TYPE";
    case TypeCode::uint8:
      return "B_UINT8_TYPE";
    case TypeCode::uint16:
      return "B_UINT16_TYPE";
    case TypeCode::uint32:
      return "B_UINT32_TYPE";
    case TypeCode::uint64:
      return "B_UINT64_TYPE";
    case TypeCode::float32:
      return "B_FLOAT_TYPE";
    case TypeCode::float64:
      return "B_DOUBLE_TYPE";
    case TypeCode::string:
      return "B_STRING_TYPE";
    case TypeCode::point:
      return "B_POINT_TYPE";
    case TypeCode::rect:
      return "B_RECT_TYPE";
    case TypeCode::size:
      return "B_SIZE_TYPE";
    case TypeCode::color:
      return "RGB_FLOAT_TYPE";
    case TypeCode::message:
      return "B_MESSAGE_TYPE";
    default:
      return code_name(static_cast<std::uint32_t>(type));
  }
}

// One item of a field, as hey's format_data() writes it.
std::string item_text(const Message& message, const FieldInfo& field,
                      std::int32_t index) {
  const std::string_view name = field.name;
  switch (field.type) {
    case TypeCode::boolean:
      return message.find_bool(name, index).value_or(false) ? "TRUE" : "FALSE";
    case TypeCode::int8:
      return std::to_string(message.find_int8(name, index).value_or(0));
    case TypeCode::int16:
      return std::to_string(message.find_int16(name, index).value_or(0));
    case TypeCode::int32: {
      const std::int32_t value = message.find_int32(name, index).value_or(0);
      return std::format("{} (0x{:08x})", value,
                         static_cast<std::uint32_t>(value));
    }
    case TypeCode::int64:
      return std::to_string(message.find_int64(name, index).value_or(0));
    case TypeCode::uint32:
      return std::to_string(message.find_uint32(name, index).value_or(0));
    case TypeCode::float32:
      return std::format(
          "{:.3f}",
          static_cast<double>(message.find_float(name, index).value_or(0)));
    case TypeCode::float64:
      return std::format("{:.3f}",
                         message.find_double(name, index).value_or(0));
    case TypeCode::string:
      return "\"" + std::string(message.find_string(name, index).value_or("")) +
             "\"";
    case TypeCode::point: {
      const gfx::Point point =
          message.find_point(name, index).value_or(gfx::Point{});
      return std::format("BPoint({:.1f}, {:.1f})", static_cast<double>(point.x),
                         static_cast<double>(point.y));
    }
    case TypeCode::rect: {
      const gfx::Rect rect =
          message.find_rect(name, index).value_or(gfx::Rect{});
      return std::format(
          "BRect({:.1f}, {:.1f}, {:.1f}, {:.1f})", static_cast<double>(rect.x0),
          static_cast<double>(rect.y0), static_cast<double>(rect.x1),
          static_cast<double>(rect.y1));
    }
    case TypeCode::color: {
      const gfx::Color color =
          message.find_color(name, index).value_or(gfx::Color{});
      return std::format("rgb_color({:.0f}, {:.0f}, {:.0f}, {:.0f})",
                         static_cast<double>(color.r * 255),
                         static_cast<double>(color.g * 255),
                         static_cast<double>(color.b * 255),
                         static_cast<double>(color.a * 255));
    }
    default:
      return "(" + type_name(field.type) + ")";
  }
}

std::string form_name(std::uint32_t form) {
  switch (form) {
    case direct_specifier:
      return "DIRECT";
    case index_specifier:
      return "INDEX";
    case reverse_index_specifier:
      return "REV.INDEX";
    case range_specifier:
      return "RANGE";
    case reverse_range_specifier:
      return "REV.RANGE";
    case name_specifier:
      return "NAME";
    case id_specifier:
      return "ID";
    default:
      return std::to_string(form);
  }
}

// A property table (PropertyInfo::to_message()), as hey prints it.
std::string property_table(const Message& table) {
  std::string text =
      "        property   commands                            specifiers\n"
      "------------------------------------------------------------------------"
      "--------\n";
  for (std::int32_t i = 0; table.has_message("property", i); i++) {
    const Message property =
        table.find_message("property", i).value_or(Message());
    const std::string name(property.get_string("name", ""));
    std::string line =
        std::string(name.size() < 16 ? 16 - name.size() : 0, ' ') + name +
        "   ";
    std::string commands;
    for (std::int32_t c = 0; property.has_uint32("commands", c); c++) {
      commands +=
          code_name(property.find_uint32("commands", c).value_or(0)) + " ";
    }
    if (commands.empty()) {
      commands = "(leads on) ";
    }
    line += commands +
            std::string(commands.size() < 36 ? 36 - commands.size() : 1, ' ');
    std::string forms;
    for (std::int32_t f = 0; property.has_uint32("specifiers", f); f++) {
      forms +=
          form_name(property.find_uint32("specifiers", f).value_or(0)) + " ";
    }
    text += line + (forms.empty() ? "(any)" : forms) + "\n";
    if (const std::string_view usage = property.get_string("usage", "");
        !usage.empty()) {
      text += "                   Usage: " + std::string(usage) + "\n";
    }
  }
  return text;
}

}  // namespace

std::string describe_reply(const Message& reply) {
  return "Reply BMessage(" + code_name(reply.what) + "):\n" +
         describe_fields(reply, "   ");
}

std::string message_name(std::uint32_t what) { return code_name(what); }

std::string describe_fields(const Message& reply, std::string_view indent) {
  std::string text;
  for (const FieldInfo& field : reply.fields()) {
    for (std::int32_t i = 0; i < field.count; i++) {
      if (field.type == TypeCode::message && field.name == "messages") {
        text += std::string(indent) + "\"messages\" (property table) :\n" +
                property_table(
                    reply.find_message("messages", i).value_or(Message()));
        continue;
      }
      text += std::string(indent) + "\"" + field.name + "\" (" +
              type_name(field.type) + ") : " + item_text(reply, field, i) +
              "\n";
    }
  }
  return text;
}

std::string result_text(const Message& reply) {
  std::string text;
  for (const FieldInfo& field : reply.fields()) {
    if (field.name != "result") {
      continue;
    }
    for (std::int32_t i = 0; i < field.count; i++) {
      std::string item = item_text(reply, field, i);
      // the bare value, as hey -o prints it
      if (field.type == TypeCode::string && item.size() >= 2) {
        item = item.substr(1, item.size() - 2);
      } else if (field.type == TypeCode::int32) {
        item = item.substr(0, item.find(' '));
      }
      text += item + "\n";
    }
  }
  return text;
}

}  // namespace ngui::remote::details
