/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "support/address_space_limit.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <expected>
#include <limits>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using namespace ngui;

constexpr std::uint32_t test_what = four_char_code("TEST");

// A message with one field of every flattenable type, the integers at
// their limits, and a nested message.
Message message_with_every_type() {
  Message nested(four_char_code("NEST"));
  (void)nested.add_string("inner", "ä");

  Message message(test_what);
  (void)message.add_bool("bool", true);
  (void)message.add_int8("int8", std::numeric_limits<std::int8_t>::min());
  (void)message.add_uint8("uint8", 255);
  (void)message.add_int16("int16", -32768);
  (void)message.add_uint16("uint16", 65535);
  (void)message.add_int32("int32", std::numeric_limits<std::int32_t>::min());
  (void)message.add_uint32("uint32", 0xdeadbeef);
  (void)message.add_int64("int64", std::numeric_limits<std::int64_t>::min());
  (void)message.add_uint64("uint64", std::numeric_limits<std::uint64_t>::max());
  (void)message.add_float("float", -0.0F);
  (void)message.add_double("double", std::numeric_limits<double>::quiet_NaN());
  (void)message.add_string("string", "Grüße\n");
  (void)message.add_point("point", {1.5F, -2});
  (void)message.add_rect("rect", {0, 0, 10, 20});
  (void)message.add_size("size", {3, 4});
  (void)message.add_color("color", {0.25F, 0.5F, 0.75F, 1});
  (void)message.add_message("message", nested);
  const std::array<std::byte, 3> raw = {std::byte{1}, std::byte{0},
                                        std::byte{255}};
  // an application's own type code, as Haiku allows
  // NOLINTBEGIN(clang-analyzer-optin.core.EnumCastOutOfRange)
  (void)message.add_data("raw", static_cast<TypeCode>(four_char_code("MyTy")),
                         raw);
  // NOLINTEND(clang-analyzer-optin.core.EnumCastOutOfRange)
  return message;
}

TEST(MessageTest, TypedFieldsKeepTheirItems) {
  // What is tested: The Add, Find, Get, Replace and Has methods of several
  // types, with several items in one field.
  // Success criteria: Items come back in the order they were added and
  // with their exact values; Get gives the item or the default; Replace
  // changes one item; Has tells whether an item of that type exists.
  // Why it matters: Message is how every part of the toolkit talks;
  // ported code uses exactly these method families.
  //
  // Given
  Message message(test_what);

  // When
  ASSERT_TRUE(message.add_int32("value", 1).has_value());
  ASSERT_TRUE(message.add_int32("value", 2).has_value());
  ASSERT_TRUE(message.add_string("label", "OK").has_value());
  ASSERT_TRUE(message.add_rect("frame", {1, 2, 30, 40}).has_value());
  ASSERT_TRUE(message.replace_int32("value", 1, 3).has_value());
  ASSERT_TRUE(message.add_pointer("target", &message).has_value());

  // Then
  EXPECT_EQ(message.what, test_what);
  EXPECT_EQ(*message.find_int32("value"), 1);
  EXPECT_EQ(*message.find_int32("value", 1), 3);
  EXPECT_EQ(*message.find_string("label"), "OK");
  EXPECT_EQ(*message.find_rect("frame"), (gfx::Rect{1, 2, 30, 40}));
  EXPECT_EQ(*message.find_pointer("target"), &message);
  EXPECT_EQ(message.get_int32("value", 7), 1);
  EXPECT_EQ(message.get_int32("missing", 7), 7);
  EXPECT_EQ(message.get_string("value", "fallback"), "fallback");
  EXPECT_TRUE(message.has_int32("value", 1));
  EXPECT_FALSE(message.has_int32("value", 2));
  EXPECT_FALSE(message.has_string("value"));
  EXPECT_TRUE(message.has_data("value"));
  EXPECT_TRUE(message.has_data("value", TypeCode::int32, 1));
  EXPECT_FALSE(message.has_data("value", TypeCode::string));
}

TEST(MessageTest, ErrorsMatchHaikusStatusCodes) {
  // What is tested: Find, Add and Replace with a missing field, a missing
  // index, another type and an empty name.
  // Success criteria: not_found (B_NAME_NOT_FOUND), out_of_range
  // (B_BAD_INDEX), bad_type (B_BAD_TYPE) and invalid_argument; a failed Add
  // changes nothing.
  // Why it matters: Haiku code distinguishes these cases, e.g. a missing
  // optional field from a wrong one; the codes map them one to one.
  //
  // Given
  Message message;
  (void)message.add_int32("value", 1);

  // When / Then
  EXPECT_EQ(message.find_int32("missing").error().code, ErrorCode::not_found);
  EXPECT_EQ(message.find_int32("value", 1).error().code,
            ErrorCode::out_of_range);
  EXPECT_EQ(message.find_int32("value", -1).error().code,
            ErrorCode::out_of_range);
  EXPECT_EQ(message.find_string("value").error().code, ErrorCode::bad_type);
  EXPECT_EQ(message.add_string("value", "x").error().code, ErrorCode::bad_type);
  EXPECT_EQ(message.add_int32("", 1).error().code, ErrorCode::invalid_argument);
  EXPECT_EQ(message.replace_int32("missing", 1).error().code,
            ErrorCode::not_found);
  EXPECT_EQ(message.replace_int32("value", 1, 5).error().code,
            ErrorCode::out_of_range);
  EXPECT_EQ(message.replace_float("value", 1.0F).error().code,
            ErrorCode::bad_type);
  EXPECT_EQ(message.get_info("value")->count, 1);
}

TEST(MessageTest, FieldsCanBeListedRenamedAndRemoved) {
  // What is tested: count_names(), fields(), get_info(), rename(),
  // remove_data(), remove_name(), make_empty() and is_empty().
  // Success criteria: Fields are listed in the order they were added,
  // filtered by type; a rename keeps the position and refuses an empty
  // (invalid_argument) or taken name (already_exists); removing the last item
  // removes the field; make_empty() keeps what. Why it matters: Generic code
  // (scripting, the test driver, diagnostics) walks the fields of a message it
  // does not know.
  //
  // Given
  Message message(test_what);
  (void)message.add_int32("a", 1);
  (void)message.add_string("b", "x");
  (void)message.add_int32("c", 2);
  (void)message.add_int32("c", 3);

  // When / Then
  EXPECT_EQ(message.count_names(), 3);
  EXPECT_EQ(message.count_names(TypeCode::int32), 2);
  EXPECT_EQ(message.fields(TypeCode::int32),
            (std::vector<FieldInfo>{{"a", TypeCode::int32, 1},
                                    {"c", TypeCode::int32, 2}}));
  EXPECT_EQ(*message.get_info("b"), (FieldInfo{"b", TypeCode::string, 1}));
  EXPECT_EQ(message.get_info("z").error().code, ErrorCode::not_found);

  EXPECT_TRUE(message.rename("a", "first").has_value());
  EXPECT_EQ(message.rename("first", "b").error().code,
            ErrorCode::already_exists);
  EXPECT_EQ(message.rename("first", "").error().code,
            ErrorCode::invalid_argument);
  EXPECT_EQ(message.fields().front().name, "first");

  EXPECT_TRUE(message.remove_data("c", 0).has_value());
  EXPECT_EQ(*message.find_int32("c"), 3);
  EXPECT_TRUE(message.remove_data("c").has_value());
  EXPECT_FALSE(message.has_data("c"));
  EXPECT_EQ(message.remove_data("c").error().code, ErrorCode::not_found);
  EXPECT_TRUE(message.remove_name("b").has_value());
  EXPECT_EQ(message.count_names(), 1);

  message.make_empty();
  EXPECT_TRUE(message.is_empty());
  EXPECT_EQ(message.what, test_what);
}

TEST(MessageTest, NestedMessagesAndRawDataAreValues) {
  // What is tested: add_message() followed by a change of the original;
  // copying a message; add_data(), find_data() and replace_data() with an
  // application's own type, and with a type that has typed methods.
  // Success criteria: A nested message and a copy are independent values;
  // raw bytes come back exactly; add_data() refuses Int32 and Any with
  // bad_type, find_data() on an Int32 field gives bad_type.
  // Why it matters: Messages are values that travel between threads; a
  // shared nested message changed by its sender would be a data race.
  //
  // Given
  Message inner(four_char_code("INNR"));
  (void)inner.add_int32("x", 1);
  Message outer;
  (void)outer.add_message("inner", inner);
  // an application's own type code, as Haiku allows
  // NOLINTNEXTLINE(clang-analyzer-optin.core.EnumCastOutOfRange)
  const auto own_type = static_cast<TypeCode>(four_char_code("MyTy"));
  const std::array<std::byte, 2> bytes = {std::byte{7}, std::byte{8}};
  const std::array<std::byte, 1> other = {std::byte{9}};

  // When
  (void)inner.replace_int32("x", 2);
  Message copy = outer;
  (void)copy.add_int32("extra", 1);
  (void)outer.add_data("raw", own_type, bytes);
  (void)outer.add_int32("number", 1);

  // Then
  EXPECT_EQ(*outer.find_message("inner")->find_int32("x"), 1);
  EXPECT_EQ(outer.find_message("inner")->what, four_char_code("INNR"));
  EXPECT_FALSE(outer.has_data("extra"));
  const auto found = outer.find_data("raw", own_type);
  ASSERT_TRUE(found.has_value());
  EXPECT_EQ(std::vector<std::byte>(found->begin(), found->end()),
            std::vector<std::byte>(bytes.begin(), bytes.end()));
  EXPECT_TRUE(outer.replace_data("raw", own_type, 0, other).has_value());
  EXPECT_EQ(outer.find_data("raw", TypeCode::any)->size(), 1U);
  EXPECT_EQ(outer.add_data("n", TypeCode::int32, bytes).error().code,
            ErrorCode::bad_type);
  EXPECT_EQ(outer.add_data("n", TypeCode::any, bytes).error().code,
            ErrorCode::bad_type);
  EXPECT_EQ(outer.find_data("number", TypeCode::any).error().code,
            ErrorCode::bad_type);
}

TEST(MessageTest, FlatteningIsCanonical) {
  // What is tested: flatten() and from_flattened() of a message with every
  // flattenable type, -0.0, NaN, the integer limits, UTF-8 strings and a
  // nested message; the exact bytes of a small message; pointers.
  // Success criteria: The round trip gives an equal message and flattening
  // it again gives the same bytes; the small message has exactly the
  // documented layout; a pointer field, also nested, gives not_supported.
  // Why it matters: Flattened messages go to the clipboard, through drag
  // and drop and to remote control (specification 20.7); a canonical form
  // makes them comparable and testable.
  //
  // Given
  const Message message = message_with_every_type();
  Message small(four_char_code("abcd"));
  (void)small.add_bool("b", true);
  Message with_pointer;
  (void)with_pointer.add_pointer("p", &small);
  Message nested_pointer;
  (void)nested_pointer.add_message("m", with_pointer);

  // When
  const auto bytes = message.flatten();
  ASSERT_TRUE(bytes.has_value());
  const auto restored = Message::from_flattened(*bytes);

  // Then
  ASSERT_TRUE(restored.has_value()) << restored.error().message;
  EXPECT_EQ(*restored, message);
  EXPECT_EQ(*restored->flatten(), *bytes);
  EXPECT_TRUE(std::isnan(*restored->find_double("double")));
  EXPECT_TRUE(std::signbit(*restored->find_float("float")));
  EXPECT_EQ(*restored->find_string("string"), "Grüße\n");

  const std::vector<std::uint8_t> expected = {
      'N', 'G', 'M', 'S', 1,    // magic, version
      'd', 'c', 'b', 'a',       // what, little-endian
      1,   0,   0,   0,         // one field
      1,   0,   0,   0,   'b',  // name
      'L', 'O', 'O', 'B',       // type 'BOOL', little-endian
      1,   0,   0,   0,         // one item
      1};                       // true
  const auto small_bytes = *small.flatten();
  std::vector<std::uint8_t> actual;
  actual.reserve(small_bytes.size());
  for (const std::byte byte : small_bytes) {
    actual.push_back(static_cast<std::uint8_t>(byte));
  }
  EXPECT_EQ(actual, expected);

  EXPECT_EQ(with_pointer.flatten().error().code, ErrorCode::not_supported);
  EXPECT_EQ(nested_pointer.flatten().error().code, ErrorCode::not_supported);
}

TEST(MessageTest, DamagedFlattenedDataIsRefused) {
  // What is tested: unflatten() of every proper prefix of a flattened
  // message, of the message with a trailing byte, a wrong magic, a wrong
  // version, a bool of 2, a repeated field name, a field count that the
  // data cannot hold, and 65 nested levels.
  // Success criteria: bad_data for all of them, out_of_range for the
  // nesting; the message being unflattened into is unchanged.
  // Why it matters: Flattened messages come from other processes; damaged
  // or forged data must neither crash nor allocate without bound.
  //
  // Given
  const std::vector<std::byte> good = *message_with_every_type().flatten();
  Message target(four_char_code("KEEP"));
  (void)target.add_int32("kept", 1);
  const Message before = target;
  const auto refused = [&](std::vector<std::byte> data) {
    const auto result = target.unflatten(data);
    return result.has_value() ? ErrorCode{} : result.error().code;
  };
  const auto changed = [&](std::size_t offset, std::uint8_t value) {
    std::vector<std::byte> data = good;
    data[offset] = static_cast<std::byte>(value);
    return data;
  };

  // When / Then
  for (std::size_t length = 0; length < good.size(); length++) {
    const std::vector<std::byte> prefix(
        good.begin(), good.begin() + static_cast<std::ptrdiff_t>(length));
    ASSERT_EQ(refused(prefix), ErrorCode::bad_data) << "length " << length;
  }
  std::vector<std::byte> trailing = good;
  trailing.push_back(std::byte{0});
  EXPECT_EQ(refused(trailing), ErrorCode::bad_data);
  EXPECT_EQ(refused(changed(0, 'X')), ErrorCode::bad_data);
  EXPECT_EQ(refused(changed(4, 2)), ErrorCode::bad_data);
  // The first field is "bool": name length at 13, name at 17, type at 21,
  // count at 25, the item at 29.
  EXPECT_EQ(refused(changed(29, 2)), ErrorCode::bad_data);
  EXPECT_EQ(refused(changed(9, 0xff)), ErrorCode::bad_data);

  Message twice;
  (void)twice.add_int32("a", 1);
  (void)twice.add_int32("b", 2);
  std::vector<std::byte> repeated = *twice.flatten();
  // The second field starts at 13 + (4 + 1 + 4 + 4 + 4) = 30, its name
  // after the length at 34.
  ASSERT_EQ(repeated[34], std::byte{'b'});
  repeated[34] = std::byte{'a'};
  EXPECT_EQ(refused(repeated), ErrorCode::bad_data);
  EXPECT_NE(Message::from_flattened(repeated).error().message.find("repeated"),
            std::string::npos);

  Message deep;
  for (int level = 0; level < 65; level++) {
    Message outer;
    (void)outer.add_message("m", deep);
    deep = outer;
  }
  EXPECT_EQ(refused(*deep.flatten()), ErrorCode::out_of_range);
  EXPECT_EQ(target, before);
}

TEST(MessageTest, ToStringListsTheFields) {
  // What is tested: to_string() of a message with an int32, a string and a
  // nested message.
  // Success criteria: what and the types as four-character codes, every
  // item, the nested message indented.
  // Why it matters: The test driver prints pending messages when a test
  // does not become idle (specification 20.4, T3).
  //
  // Given
  Message nested(four_char_code("NEST"));
  (void)nested.add_bool("on", true);
  Message message(four_char_code("ABCD"));
  (void)message.add_int32("n", -1);
  (void)message.add_int32("n", 2);
  (void)message.add_string("s", "x");
  (void)message.add_message("m", nested);

  // When / Then
  EXPECT_EQ(message.to_string(),
            "BMessage('ABCD') {\n"
            "  n 'LONG': -1 2\n"
            "  s 'CSTR': \"x\"\n"
            "  m 'MSGG': BMessage('NEST') {\n"
            "    on 'BOOL': true\n"
            "  }\n"
            "}\n");
}

TEST(MessageTest, ToStringEscapesStrings) {
  // What is tested: to_string() of a message with the strings
  // say "hi"\, two\nlines, tab\there, a bell \x07 and "Grüße".
  // Success criteria: Each in double quotes, with \", \\, \n, \t and
  // \x07 escaped; the UTF-8 of "Grüße" as it is.
  // Why it matters: A message monitor or a log shows to_string(); a quote
  // or a line break in a value made it look like the end of the item or
  // of the field.
  //
  // Given
  Message message(four_char_code("ABCD"));
  (void)message.add_string("s", R"(say "hi"\)");
  (void)message.add_string("s", "two\nlines");
  (void)message.add_string("s", "tab\there");
  (void)message.add_string("s", "a bell \x07");
  (void)message.add_string("s", "Grüße");

  // When / Then
  EXPECT_EQ(message.to_string(),
            "BMessage('ABCD') {\n"
            "  s 'CSTR': \"say \\\"hi\\\"\\\\\" \"two\\nlines\" "
            "\"tab\\there\" \"a bell \\x07\" \"Grüße\"\n"
            "}\n");
}

// Every method of one type family on a field "f" with two items, \a first
// and \a second, next to a field "raw" of raw data.
#define LIBNGUI_CHECK_FAMILY(Name, first, second)                            \
  {                                                                          \
    SCOPED_TRACE(#Name);                                                     \
    Message message(test_what);                                              \
    EXPECT_TRUE(message.add_##Name("f", first).has_value());                 \
    EXPECT_TRUE(message.add_##Name("f", second).has_value());                \
    EXPECT_EQ(message.find_##Name("f", 1), (second));                        \
    EXPECT_TRUE(message.replace_##Name("f", 1, first).has_value());          \
    EXPECT_TRUE(message.replace_##Name("f", second).has_value());            \
    EXPECT_EQ(message.find_##Name("f"), (second));                           \
    EXPECT_EQ(message.find_##Name("f", 1), (first));                         \
    EXPECT_TRUE(message.has_##Name("f", 1));                                 \
    EXPECT_FALSE(message.has_##Name("f", 2));                                \
    EXPECT_EQ(message.find_##Name("f", 2).error().code,                      \
              ErrorCode::out_of_range);                                      \
    EXPECT_EQ(message.find_##Name("missing").error().code,                   \
              ErrorCode::not_found);                                         \
    EXPECT_EQ(message.replace_##Name("missing", first).error().code,         \
              ErrorCode::not_found);                                         \
    EXPECT_EQ(message.replace_##Name("f", 5, first).error().code,            \
              ErrorCode::out_of_range);                                      \
    (void)message.add_data("raw", TypeCode::raw, raw_bytes);                 \
    EXPECT_EQ(message.find_##Name("raw").error().code, ErrorCode::bad_type); \
    EXPECT_FALSE(message.has_##Name("raw"));                                 \
    EXPECT_EQ(message.add_##Name("raw", first).error().code,                 \
              ErrorCode::bad_type);                                          \
    EXPECT_EQ(message.replace_##Name("raw", first).error().code,             \
              ErrorCode::bad_type);                                          \
    Message copy = message;                                                  \
    EXPECT_EQ(copy, message);                                                \
    (void)copy.replace_##Name("f", first);                                   \
    EXPECT_FALSE(copy == message);                                           \
  }

// get_##Name with a missing field and with an item.
#define LIBNGUI_CHECK_GET(Name, value, fallback)                    \
  {                                                                 \
    SCOPED_TRACE(#Name);                                            \
    Message message;                                                \
    (void)message.add_##Name("f", value);                           \
    EXPECT_EQ(message.get_##Name("f", fallback), (value));          \
    EXPECT_EQ(message.get_##Name("missing", fallback), (fallback)); \
  }

constexpr std::array<std::byte, 3> raw_bytes = {std::byte{1}, std::byte{2},
                                                std::byte{3}};

TEST(MessageTest, EveryTypeHasTheWholeFamily) {
  // What is tested: For each of the 18 types (bool to nested message):
  // Add twice, Find, Replace by index and the first, Has, Get with and
  // without the field; Find, Replace and Has out of range, of a missing
  // field and of a field of raw data; a copy and a changed copy.
  // Success criteria: The items come back as added and replaced; a
  // missing index is out_of_range, a missing field not_found, another type
  // bad_type (also for Add to it); a copy is equal, a changed copy is not.
  // Why it matters: The methods of each type are generated by one macro;
  // each type's instance is its own code that ported code calls (the
  // coverage showed most of them untested).
  //
  // Given
  Message nested_a(four_char_code("NSTA"));
  (void)nested_a.add_int32("n", 1);
  const Message nested_b(four_char_code("NSTB"));
  int pointee = 0;

  // When / Then
  LIBNGUI_CHECK_FAMILY(bool, true, false);
  LIBNGUI_CHECK_FAMILY(int8, std::int8_t{-8}, std::int8_t{8});
  LIBNGUI_CHECK_FAMILY(uint8, std::uint8_t{8}, std::uint8_t{250});
  LIBNGUI_CHECK_FAMILY(int16, std::int16_t{-16}, std::int16_t{16});
  LIBNGUI_CHECK_FAMILY(uint16, std::uint16_t{16}, std::uint16_t{65000});
  LIBNGUI_CHECK_FAMILY(int32, -32, 32);
  LIBNGUI_CHECK_FAMILY(uint32, 32U, 4000000000U);
  LIBNGUI_CHECK_FAMILY(int64, std::int64_t{-64}, std::int64_t{1} << 40);
  LIBNGUI_CHECK_FAMILY(uint64, std::uint64_t{64}, std::uint64_t{1} << 63);
  LIBNGUI_CHECK_FAMILY(float, 0.5F, -1.25F);
  LIBNGUI_CHECK_FAMILY(double, 0.25, -2.5);
  LIBNGUI_CHECK_FAMILY(pointer, static_cast<const void*>(&pointee),
                       static_cast<const void*>(&nested_a));
  LIBNGUI_CHECK_FAMILY(string, "one", "two");
  LIBNGUI_CHECK_FAMILY(point, (gfx::Point{1, 2}), (gfx::Point{3, 4}));
  LIBNGUI_CHECK_FAMILY(rect, (gfx::Rect{1, 2, 3, 4}), (gfx::Rect{5, 6, 7, 8}));
  LIBNGUI_CHECK_FAMILY(size, (gfx::Size{1, 2}), (gfx::Size{3, 4}));
  LIBNGUI_CHECK_FAMILY(color, (gfx::Color{1, 0, 0, 1}),
                       (gfx::Color{0, 0, 1, 0.5F}));
  LIBNGUI_CHECK_FAMILY(message, nested_a, nested_b);

  LIBNGUI_CHECK_GET(bool, true, false);
  LIBNGUI_CHECK_GET(int8, std::int8_t{-8}, std::int8_t{0});
  LIBNGUI_CHECK_GET(uint8, std::uint8_t{8}, std::uint8_t{0});
  LIBNGUI_CHECK_GET(int16, std::int16_t{-16}, std::int16_t{0});
  LIBNGUI_CHECK_GET(uint16, std::uint16_t{16}, std::uint16_t{0});
  LIBNGUI_CHECK_GET(uint32, 32U, 0U);
  LIBNGUI_CHECK_GET(int64, std::int64_t{-64}, std::int64_t{0});
  LIBNGUI_CHECK_GET(uint64, std::uint64_t{64}, std::uint64_t{0});
  LIBNGUI_CHECK_GET(float, 0.5F, 0.0F);
  LIBNGUI_CHECK_GET(double, 0.25, 0.0);
  LIBNGUI_CHECK_GET(pointer, static_cast<const void*>(&pointee),
                    static_cast<const void*>(nullptr));
  LIBNGUI_CHECK_GET(size, (gfx::Size{1, 2}), (gfx::Size{0, 0}));
  LIBNGUI_CHECK_GET(color, (gfx::Color{1, 0, 0, 1}), (gfx::Color{0, 0, 0, 0}));
}

#undef LIBNGUI_CHECK_GET
#undef LIBNGUI_CHECK_FAMILY

TEST(MessageTest, RawDataAndDamagedInputAreChecked) {
  // What is tested: replace_data() of raw data, with a typed type and with
  // Any; unflatten() of damaged data into a message with a field;
  // remove_name() and remove_data() of what is not there; rename() to the
  // same name.
  // Success criteria: Raw data is replaced; typed types and Any are
  // bad_type, as for add_data(). Damaged data is refused and leaves the
  // message as it was. A missing field is not_found, a missing item
  // out_of_range; renaming a field to its own name is fine.
  // Why it matters: Messages come from other code and, flattened, from
  // outside; every way in has to refuse what does not fit.
  //
  // Given
  Message message(test_what);
  (void)message.add_data("raw", TypeCode::raw, raw_bytes);
  const std::array<std::byte, 1> other = {std::byte{9}};
  const std::array<std::byte, 4> damaged = {std::byte{'N'}, std::byte{'G'},
                                            std::byte{'M'}, std::byte{'S'}};

  // When / Then
  EXPECT_TRUE(message.replace_data("raw", TypeCode::raw, 0, other).has_value());
  EXPECT_EQ(message.find_data("raw", TypeCode::raw)->size(), 1U);
  EXPECT_EQ(message.replace_data("raw", TypeCode::int32, 0, other).error().code,
            ErrorCode::bad_type);
  EXPECT_EQ(message.replace_data("raw", TypeCode::any, 0, other).error().code,
            ErrorCode::bad_type);
  EXPECT_FALSE(message.unflatten(damaged).has_value());
  EXPECT_TRUE(message.has_data("raw"));
  EXPECT_EQ(message.what, test_what);
  EXPECT_EQ(message.remove_name("missing").error().code, ErrorCode::not_found);
  EXPECT_EQ(message.remove_data("raw", 3).error().code,
            ErrorCode::out_of_range);
  EXPECT_TRUE(message.rename("raw", "raw").has_value());
}

TEST(MessageTest, ToStringShowsEveryType) {
  // What is tested: to_string() of a message with a negative and an
  // unsigned integer, a float, a point, a rect, a size, a color, raw data
  // and a bool, and what with a byte that cannot be printed.
  // Success criteria: Each item in its form (sizes as "WxH", raw data as
  // its length in bytes), and a '?' for the byte in what.
  // Why it matters: The test driver prints pending messages when a test
  // hangs (specification 20.4, T3); every type must be readable there.
  //
  // Given
  Message message(0x41420143);  // 'AB', 0x01, 'C'
  (void)message.add_int8("i", -3);
  (void)message.add_uint64("u", 7);
  (void)message.add_float("f", 0.5F);
  (void)message.add_point("p", {1, 2});
  (void)message.add_rect("r", {1, 2, 3, 4});
  (void)message.add_size("s", {5, 6});
  (void)message.add_color("c", {1, 0, 0, 1});
  (void)message.add_data("d", TypeCode::raw, raw_bytes);
  (void)message.add_bool("b", false);

  // When
  const std::string text = message.to_string();

  // Then
  EXPECT_NE(text.find("BMessage('AB?C')"), std::string::npos);
  EXPECT_NE(text.find(" -3"), std::string::npos);
  EXPECT_NE(text.find(" 7"), std::string::npos);
  EXPECT_NE(text.find(" 0.5"), std::string::npos);
  EXPECT_NE(text.find(" (1 2)"), std::string::npos);
  EXPECT_NE(text.find(" [1 2 3 4]"), std::string::npos);
  EXPECT_NE(text.find(" 5x6"), std::string::npos);
  EXPECT_NE(text.find(" (1 0 0 1)"), std::string::npos);
  EXPECT_NE(text.find(" 3 bytes"), std::string::npos);
  EXPECT_NE(text.find(" false"), std::string::npos);
}

TEST(MessageTest, SetReplacesTheFirstItemOrAdds) {
  // What is tested: set_int32() on a message without the field, then twice
  // on it after a second item was added; set_string(), set_point(),
  // set_alignment() and set_data() (an own type) the same way; set_int32() on
  // a field of strings.
  // Success criteria: The first Set adds the field; later ones replace
  // item 0 and leave the others (Haiku's SetData(): ReplaceData(), else
  // AddData()); a field of another type is bad_type and stays.
  // Why it matters: Ported code sets fields without asking first whether
  // they exist.
  //
  // Given
  Message message(test_what);
  const std::array<std::byte, 2> first = {std::byte{1}, std::byte{2}};
  const std::array<std::byte, 1> second = {std::byte{9}};
  // an application's own type code, as Haiku allows
  // NOLINTNEXTLINE(clang-analyzer-optin.core.EnumCastOutOfRange)
  const auto own = static_cast<TypeCode>(four_char_code("MyTy"));

  // When
  ASSERT_TRUE(message.set_int32("count", 1).has_value());
  (void)message.add_int32("count", 2);
  ASSERT_TRUE(message.set_int32("count", 3).has_value());
  ASSERT_TRUE(message.set_string("name", "a").has_value());
  ASSERT_TRUE(message.set_string("name", "b").has_value());
  ASSERT_TRUE(message.set_point("where", {1, 2}).has_value());
  ASSERT_TRUE(message
                  .set_alignment("align", {layout::HorizontalAlignment::left,
                                           layout::VerticalAlignment::top})
                  .has_value());
  ASSERT_TRUE(message
                  .set_alignment("align", {layout::HorizontalAlignment::right,
                                           layout::VerticalAlignment::bottom})
                  .has_value());
  ASSERT_TRUE(message.set_data("raw", own, first).has_value());
  ASSERT_TRUE(message.set_data("raw", own, second).has_value());
  const auto wrong = message.set_int32("name", 5);

  // Then
  EXPECT_EQ(message.find_int32("count", 0).value_or(-1), 3);
  EXPECT_EQ(message.find_int32("count", 1).value_or(-1), 2);
  EXPECT_EQ(message.get_string("name", ""), "b");
  EXPECT_EQ(message.get_point("where", {}), (gfx::Point{1, 2}));
  EXPECT_EQ(message.get_alignment("align", {}),
            (layout::Alignment{layout::HorizontalAlignment::right,
                               layout::VerticalAlignment::bottom}));
  ASSERT_TRUE(message.find_data("raw", own).has_value());
  EXPECT_EQ(message.find_data("raw", own)->size(), 1U);
  ASSERT_FALSE(wrong.has_value());
  EXPECT_EQ(wrong.error().code, ErrorCode::bad_type);
  EXPECT_EQ(message.get_string("name", ""), "b");
}

TEST(MessageTest, AlignmentsFlattenMessengersDoNot) {
  // What is tested: An alignment field (two items) flattened and read
  // back; its bytes with a horizontal part of 9; a messenger field: Add,
  // Find, Get, Replace, Has, flatten(); bytes that name a messenger field.
  // Success criteria: The alignments come back equal; 9 is no
  // HorizontalAlignment, bad_data; a messenger is found as added, its
  // field cannot be flattened (not_supported, as pointers), and data that
  // claims one is bad_data.
  // Why it matters: Haiku's messages carry alignments (B_ALIGNMENT_TYPE)
  // and messengers (B_MESSENGER_TYPE) for replies to other handlers;
  // messengers point into this process and must not travel.
  //
  // Given
  Message message(test_what);
  (void)message.add_alignment(
      "align", {.horizontal = layout::HorizontalAlignment::center,
                .vertical = layout::VerticalAlignment::middle});
  (void)message.add_alignment(
      "align", {.horizontal = layout::HorizontalAlignment::use_full_width,
                .vertical = layout::VerticalAlignment::unset});
  Message with_messenger(test_what);
  const Messenger none;

  // When
  const std::vector<std::byte> bytes = *message.flatten();
  const auto back = Message::from_flattened(bytes);
  std::vector<std::byte> bad = bytes;
  // the first item behind the header (13: "NGMS", version, what, field
  // count), the name (4 + 5), type and count (8)
  bad[13 + 4 + 5 + 8] = std::byte{9};
  const auto refused = Message::from_flattened(bad);
  ASSERT_TRUE(with_messenger.add_messenger("reply", none).has_value());
  const bool has = with_messenger.has_messenger("reply");
  const Messenger found = with_messenger.get_messenger("reply", Messenger());
  ASSERT_TRUE(with_messenger.replace_messenger("reply", none).has_value());
  const auto flattened = with_messenger.flatten();
  std::vector<std::byte> forged = *message.flatten();
  // the field's type: 'ALGN' becomes 'MSNG' (little-endian)
  const std::uint32_t messenger_type = four_char_code("MSNG");
  std::memcpy(&forged.at(13 + 4 + 5), &messenger_type, 4);
  const auto forged_back = Message::from_flattened(forged);

  // Then
  ASSERT_TRUE(back.has_value()) << back.error().message;
  EXPECT_EQ(*back, message);
  ASSERT_FALSE(refused.has_value());
  EXPECT_EQ(refused.error().code, ErrorCode::bad_data);
  EXPECT_EQ(refused.error().message, "an alignment out of range");
  EXPECT_TRUE(has);
  EXPECT_EQ(found, none);
  EXPECT_FALSE(with_messenger.has_alignment("reply"));
  ASSERT_FALSE(flattened.has_value());
  EXPECT_EQ(flattened.error().code, ErrorCode::not_supported);
  ASSERT_FALSE(forged_back.has_value());
  EXPECT_EQ(forged_back.error().code, ErrorCode::bad_data);
  EXPECT_EQ(forged_back.error().message, "a field of type 'MSNG'");
}

TEST(MessageTest, StringListsComparingAndAppending) {
  // What is tested: add_strings() and find_strings(); has_same_data() of
  // messages that differ in what, in the order of their fields, and in a
  // nested message's field order, with and without ignoring the order
  // and deep; append() of a message to one that shares a field, to
  // itself, and to one with that field in another type; print_to_stream().
  // Success criteria: The strings come back in order, find_strings() of
  // another type is bad_type. what does not count; the field order counts
  // only without ignore_field_order; nested messages are compared exactly
  // unless deep. append() adds each item to the field of its name (the
  // shared field gets both), doubles a message appended to itself, and
  // stops with bad_type at a field of another type. print_to_stream() writes
  // to_string().
  // Why it matters: Haiku's BMessage offers these for ported code
  // (settings, scripting replies, tests of their own).
  //
  // Given
  const std::vector<std::string> names = {"a", "b", "c"};
  Message list(test_what);
  Message ab(1);
  (void)ab.add_int32("a", 1);
  (void)ab.add_string("b", "x");
  Message ba(2);
  (void)ba.add_string("b", "x");
  (void)ba.add_int32("a", 1);
  Message outer_ab(3);
  (void)outer_ab.add_message("inner", ab);
  Message outer_ba(3);
  (void)outer_ba.add_message("inner", ba);
  Message target(4);
  (void)target.add_int32("a", 0);
  Message clash(5);
  (void)clash.add_string("a", "text");

  // When
  ASSERT_TRUE(list.add_strings("names", names).has_value());
  const auto strings = list.find_strings("names");
  (void)list.add_int32("number", 1);
  const auto wrong_type = list.find_strings("number");
  ASSERT_TRUE(target.append(ab).has_value());
  Message doubled = ab;
  ASSERT_TRUE(doubled.append(doubled).has_value());
  const auto clashed = clash.append(ab);
  testing::internal::CaptureStdout();
  ab.print_to_stream();
  const std::string printed = testing::internal::GetCapturedStdout();

  // Then
  ASSERT_TRUE(strings.has_value());
  EXPECT_EQ(*strings, names);
  ASSERT_FALSE(wrong_type.has_value());
  EXPECT_EQ(wrong_type.error().code, ErrorCode::bad_type);
  EXPECT_TRUE(ab.has_same_data(ba));
  EXPECT_FALSE(ab.has_same_data(ba, false));
  EXPECT_FALSE(ab == ba);
  EXPECT_FALSE(outer_ab.has_same_data(outer_ba));
  EXPECT_TRUE(outer_ab.has_same_data(outer_ba, true, true));
  EXPECT_FALSE(outer_ab.has_same_data(outer_ba, false, true));
  EXPECT_EQ(target.find_int32("a", 0).value_or(-1), 0);
  EXPECT_EQ(target.find_int32("a", 1).value_or(-1), 1);
  EXPECT_EQ(target.get_string("b", ""), "x");
  EXPECT_EQ(doubled.find_int32("a", 1).value_or(-1), 1);
  EXPECT_TRUE(doubled.find_string("b", 1).has_value());
  ASSERT_FALSE(clashed.has_value());
  EXPECT_EQ(clashed.error().code, ErrorCode::bad_type);
  EXPECT_EQ(printed, ab.to_string());
}

TEST(MessageTest, AFailedAppendAddsNothing) {
  // What is tested: A message with the fields "a" (int32 1) and "b"
  // (string "x"), to which a message with "a" (int32 2), "b" (int32 3) and
  // "c" (int32 4) is appended.
  // Success criteria: append() fails with bad_type, and the message is as
  // before: "a" has one item, "b" its string, and there is no "c".
  // Why it matters: A batch is all or nothing (ADR-138). append() added
  // the fields before the one of another type and then failed, so "a" had
  // two items after a call that reported failure.
  //
  // Given
  Message target(test_what);
  (void)target.add_int32("a", 1);
  (void)target.add_string("b", "x");
  const Message before = target;
  Message other(test_what);
  (void)other.add_int32("a", 2);
  (void)other.add_int32("b", 3);
  (void)other.add_int32("c", 4);

  // When
  const auto appended = target.append(other);

  // Then
  ASSERT_FALSE(appended.has_value());
  EXPECT_EQ(appended.error().code, ErrorCode::bad_type);
  EXPECT_EQ(target, before);
  EXPECT_FALSE(target.find_int32("a", 1).has_value());
  EXPECT_FALSE(target.has_int32("c"));
}

// set_##Name on a missing field, on the field and on a field of raw data.
#define LIBNGUI_CHECK_SET(Name, first, second)                \
  {                                                           \
    SCOPED_TRACE(#Name);                                      \
    Message message(test_what);                               \
    EXPECT_TRUE(message.set_##Name("f", first).has_value());  \
    EXPECT_TRUE(message.add_##Name("f", first).has_value());  \
    EXPECT_TRUE(message.set_##Name("f", second).has_value()); \
    EXPECT_EQ(message.find_##Name("f", 0), (second));         \
    EXPECT_EQ(message.find_##Name("f", 1), (first));          \
    (void)message.add_data("raw", TypeCode::raw, raw_bytes);  \
    EXPECT_EQ(message.set_##Name("raw", first).error().code,  \
              ErrorCode::bad_type);                           \
    EXPECT_EQ(message.find_##Name("f", -1).error().code,      \
              ErrorCode::out_of_range);                       \
    EXPECT_EQ(message.add_##Name("", first).error().code,     \
              ErrorCode::invalid_argument);                   \
  }

TEST(MessageTest, SetWorksForEveryType) {
  // What is tested: For each type with a Set method (bool to alignment):
  // Set on a message without the field, Add, Set again, Set on a field of
  // raw data; Find with index -1 and Add with an empty name.
  // Success criteria: The first Set adds, the second replaces item 0 and
  // keeps item 1; Set on raw data is bad_type; index -1 is out_of_range;
  // an empty name is invalid_argument.
  // Why it matters: Each type's Set is its own generated method (Haiku's
  // SetBool() to SetAlignment()); ported code calls them for settings
  // without checking first.
  //
  // Given
  int pointee = 0;
  const int other = 0;

  // When / Then
  LIBNGUI_CHECK_SET(bool, true, false);
  LIBNGUI_CHECK_SET(int8, std::int8_t{-8}, std::int8_t{8});
  LIBNGUI_CHECK_SET(uint8, std::uint8_t{8}, std::uint8_t{250});
  LIBNGUI_CHECK_SET(int16, std::int16_t{-16}, std::int16_t{16});
  LIBNGUI_CHECK_SET(uint16, std::uint16_t{16}, std::uint16_t{65000});
  LIBNGUI_CHECK_SET(int32, -32, 32);
  LIBNGUI_CHECK_SET(uint32, 32U, 4000000000U);
  LIBNGUI_CHECK_SET(int64, std::int64_t{-64}, std::int64_t{1} << 40);
  LIBNGUI_CHECK_SET(uint64, std::uint64_t{64}, std::uint64_t{1} << 63);
  LIBNGUI_CHECK_SET(float, 0.5F, -1.25F);
  LIBNGUI_CHECK_SET(double, 0.25, -2.5);
  LIBNGUI_CHECK_SET(pointer, static_cast<const void*>(&pointee),
                    static_cast<const void*>(&other));
  LIBNGUI_CHECK_SET(string, "one", "two");
  LIBNGUI_CHECK_SET(point, (gfx::Point{1, 2}), (gfx::Point{3, 4}));
  LIBNGUI_CHECK_SET(rect, (gfx::Rect{1, 2, 3, 4}), (gfx::Rect{5, 6, 7, 8}));
  LIBNGUI_CHECK_SET(size, (gfx::Size{1, 2}), (gfx::Size{3, 4}));
  LIBNGUI_CHECK_SET(color, (gfx::Color{1, 0, 0, 1}),
                    (gfx::Color{0, 0, 1, 0.5F}));
  LIBNGUI_CHECK_SET(
      alignment,
      (layout::Alignment{.horizontal = layout::HorizontalAlignment::left,
                         .vertical = layout::VerticalAlignment::top}),
      (layout::Alignment{.horizontal = layout::HorizontalAlignment::right,
                         .vertical = layout::VerticalAlignment::bottom}));
}

#undef LIBNGUI_CHECK_SET

TEST(MessageTest, MessengersMessagesAndStringsCanBeSet) {
  // What is tested: set_messenger() of a new and of an existing field and
  // of an int32 field; get_message() with and without the field;
  // set_message() of a new and of an existing field; get_strings() of two
  // strings, of a missing field with and without a default, of an int32
  // field; set_strings() of a new field, again with one string, with none,
  // and of an int32 field.
  // Success criteria: set_*() replace item 0 or add the field, bad_type
  // for another type; get_message() gives item 0 or the default.
  // get_strings() gives the strings, else the default (empty without one);
  // set_strings() leaves exactly the strings given, removes the field for
  // none and refuses another type with bad_type.
  // Why it matters: these types lacked set_ (messenger, message), get_
  // (message) or both (strings), which all other types have (API
  // consistency analysis 2026-12-16T15-02-14, finding 81).
  //
  // Given
  Looper first_looper("first");
  Looper second_looper("second");
  const Messenger first(&first_looper);
  const Messenger second(&second_looper);
  const Message nested_a(four_char_code("NSTA"));
  const Message nested_b(four_char_code("NSTB"));
  const Message fallback(four_char_code("FALL"));
  const std::vector<std::string> two{"one", "two"};
  const std::vector<std::string> three{"three"};
  const std::vector<std::string> defaults{"default"};
  Message message(test_what);
  (void)message.add_int32("number", 1);

  // When
  const auto messenger_added = message.set_messenger("m", first);
  const auto messenger_replaced = message.set_messenger("m", second);
  const auto messenger_wrong = message.set_messenger("number", first);
  const Message no_message = message.get_message("n", fallback);
  const auto message_added = message.set_message("n", nested_a);
  const auto message_replaced = message.set_message("n", nested_b);
  const Message got_message = message.get_message("n", fallback);
  const auto strings_added = message.set_strings("s", two);
  const std::vector<std::string> got_two = message.get_strings("s");
  const auto strings_replaced = message.set_strings("s", three);
  const std::vector<std::string> got_three = message.get_strings("s");
  const std::vector<std::string> missing = message.get_strings("x");
  const std::vector<std::string> missing_default =
      message.get_strings("x", defaults);
  const std::vector<std::string> wrong_default =
      message.get_strings("number", defaults);
  const auto strings_wrong = message.set_strings("number", two);
  const auto strings_none = message.set_strings("s", {});

  // Then
  EXPECT_TRUE(messenger_added.has_value());
  EXPECT_TRUE(messenger_replaced.has_value());
  EXPECT_EQ(message.find_messenger("m"), second);
  EXPECT_FALSE(message.has_messenger("m", 1));
  ASSERT_FALSE(messenger_wrong.has_value());
  EXPECT_EQ(messenger_wrong.error().code, ErrorCode::bad_type);
  EXPECT_EQ(no_message.what, four_char_code("FALL"));
  EXPECT_TRUE(message_added.has_value());
  EXPECT_TRUE(message_replaced.has_value());
  EXPECT_EQ(got_message.what, four_char_code("NSTB"));
  EXPECT_FALSE(message.has_message("n", 1));
  EXPECT_TRUE(strings_added.has_value());
  EXPECT_EQ(got_two, two);
  EXPECT_TRUE(strings_replaced.has_value());
  EXPECT_EQ(got_three, three);
  EXPECT_TRUE(missing.empty());
  EXPECT_EQ(missing_default, defaults);
  EXPECT_EQ(wrong_default, defaults);
  ASSERT_FALSE(strings_wrong.has_value());
  EXPECT_EQ(strings_wrong.error().code, ErrorCode::bad_type);
  EXPECT_EQ(message.get_int32("number", 0), 1);
  EXPECT_TRUE(strings_none.has_value());
  EXPECT_FALSE(message.has_string("s"));
}

TEST(MessageTest, ANameMayBeAViewIntoTheMessage) {
  // What is tested: Messages with a string field whose name and value are
  // the same 64 characters: set_strings() with the view find_string()
  // gave as the name; remove_data() of the only item with that view as
  // the name.
  // Success criteria: The field keeps its name and holds the two new
  // strings; after remove_data() the message is empty.
  // Why it matters: Finding 4 of the defect analysis 2026-12-19T12-40-14: both
  // destroyed the field's value and then read the name from it (a heap use
  // after free); a view found in a message is valid until the message changes,
  // so it is a valid argument of the call that changes it.
  //
  // Given
  const std::string text(64, 'n');
  const std::vector<std::string> two = {"one", "two"};
  Message set;
  (void)set.add_string(text, text);
  Message removed;
  (void)removed.add_string(text, text);

  // When
  const auto strings_set = set.set_strings(*set.find_string(text), two);
  const auto data_removed = removed.remove_data(*removed.find_string(text), 0);

  // Then
  EXPECT_TRUE(strings_set.has_value());
  EXPECT_EQ(set.count_names(TypeCode::any), 1);
  EXPECT_EQ(set.get_strings(text), two);
  EXPECT_TRUE(data_removed.has_value());
  EXPECT_EQ(removed.count_names(TypeCode::any), 0);
}

TEST(MessageTest, AddStringsTakesANameThatIsAViewIntoTheMessage) {
  // What is tested: A message whose string field "name" holds the string
  // "name": add_strings() of two strings with the view find_string() gave
  // as the name.
  // Success criteria: The call succeeds and the one field holds "name",
  // "one" and "two".
  // Why it matters: A short string lies within the field's items. Adding
  // the first string moved the items, and the second string was then
  // looked up by a name read from the freed items (a heap use after free).
  // A view found in a message is a valid argument of the call that changes
  // it, as for set_strings() and remove_data().
  //
  // Given
  const std::vector<std::string> two = {"one", "two"};
  Message message;
  (void)message.add_string("name", "name");

  // When
  const auto added = message.add_strings(*message.find_string("name"), two);

  // Then
  EXPECT_TRUE(added.has_value());
  EXPECT_EQ(message.count_names(TypeCode::any), 1);
  EXPECT_EQ(message.get_strings("name"),
            (std::vector<std::string>{"name", "one", "two"}));
}

TEST(MessageTest, AlignmentsAndMessengersHaveTheWholeFamily) {
  // What is tested: Alignment and messenger fields: Add twice, Find,
  // Replace by index, Get; messages compared that hold messengers to the
  // same and to different loopers; to_string() of a message with an
  // int16, uint8, uint16, uint32, int64, double, a null pointer, an
  // alignment, a valid and an invalid messenger and a nested message.
  // Success criteria: The items come back as added and replaced;
  // messages with the same messenger are equal, with another one not;
  // to_string() shows every item in its form, the nested message
  // indented, the messengers as valid or invalid.
  // Why it matters: Replies to other handlers travel as messengers in
  // messages (Haiku's B_MESSENGER_TYPE); a test that hangs prints its
  // pending messages with to_string() (rule T3).
  //
  // Given
  Looper first_looper("first");
  Looper second_looper("second");
  const Messenger first(&first_looper);
  const Messenger second(&second_looper);
  const layout::Alignment left_top{
      .horizontal = layout::HorizontalAlignment::left,
      .vertical = layout::VerticalAlignment::top};
  const layout::Alignment center{
      .horizontal = layout::HorizontalAlignment::center,
      .vertical = layout::VerticalAlignment::middle};
  Message message(test_what);
  Message same(test_what);
  Message other(test_what);
  Message nested(four_char_code("NEST"));
  (void)nested.add_int32("n", 1);

  // When
  (void)message.add_alignment("a", left_top);
  (void)message.add_alignment("a", left_top);
  const auto replaced_alignment = message.replace_alignment("a", 1, center);
  (void)message.add_messenger("m", first);
  (void)message.add_messenger("m", first);
  const auto replaced_messenger = message.replace_messenger("m", 1, second);
  (void)same.add_messenger("m", first);
  (void)other.add_messenger("m", second);
  const Message copy = same;
  Message text_message(test_what);
  (void)text_message.add_int16("i16", -16);
  (void)text_message.add_uint8("u8", 8);
  (void)text_message.add_uint16("u16", 16);
  (void)text_message.add_uint32("u32", 32);
  (void)text_message.add_int64("i64", -64);
  (void)text_message.add_double("d", 0.25);
  (void)text_message.add_pointer("p", nullptr);
  (void)text_message.add_alignment("a", center);
  (void)text_message.add_messenger("valid", first);
  (void)text_message.add_messenger("invalid", Messenger());
  (void)text_message.add_message("nested", nested);
  const std::string text = text_message.to_string();

  // Then
  EXPECT_TRUE(replaced_alignment.has_value());
  EXPECT_EQ(message.find_alignment("a", 1), center);
  EXPECT_EQ(message.get_alignment("a", center), left_top);
  EXPECT_TRUE(replaced_messenger.has_value());
  EXPECT_EQ(message.find_messenger("m", 1), second);
  EXPECT_EQ(message.get_messenger("m", Messenger()), first);
  EXPECT_EQ(copy, same);
  EXPECT_FALSE(same == other);
  EXPECT_FALSE(same.has_same_data(other));
  EXPECT_NE(text.find("i16 'SHRT': -16"), std::string::npos) << text;
  EXPECT_NE(text.find(" 8\n"), std::string::npos) << text;
  EXPECT_NE(text.find(" 16\n"), std::string::npos) << text;
  EXPECT_NE(text.find(" 32\n"), std::string::npos) << text;
  EXPECT_NE(text.find(" -64\n"), std::string::npos) << text;
  EXPECT_NE(text.find(" 0.25\n"), std::string::npos) << text;
  EXPECT_NE(text.find(" 0x0\n"), std::string::npos) << text;
  EXPECT_NE(text.find(" (2 1)\n"), std::string::npos) << text;
  EXPECT_NE(text.find(" messenger\n"), std::string::npos) << text;
  EXPECT_NE(text.find(" invalid messenger\n"), std::string::npos) << text;
  EXPECT_NE(text.find("BMessage('NEST') {\n    n 'LONG': 1\n  }"),
            std::string::npos)
      << text;
}

TEST(MessageTest, ListsComparisonsAndSpecifiersRefuseWhatDoesNotFit) {
  // What is tested: add_strings() into a field of int32 and find_strings()
  // of a missing field; has_same_data() of a message with itself, with
  // one of more fields, ignoring the order with a name the other lacks,
  // and deep with nested messages that differ; rename() of a missing
  // field; unflatten() of good data into a message with fields;
  // from_flattened() of a message whose "specifiers" field holds
  // strings; add_specifier() of each form with an empty property and with
  // "specifiers" taken by strings; set_current_specifier() out of range.
  // Success criteria: Each refusal has its code (bad_type, not_found,
  // invalid_argument, out_of_range) and leaves the message; comparisons
  // are true only for the same data; unflatten() replaces what and the
  // fields; a "specifiers" field of strings is no specifier.
  // Why it matters: Messages come from other code and from outside;
  // every way in must refuse what does not fit, as Haiku's BMessage does.
  //
  // Given
  Message numbers(test_what);
  (void)numbers.add_int32("n", 1);
  Message two_fields(test_what);
  (void)two_fields.add_int32("n", 1);
  (void)two_fields.add_int32("m", 2);
  Message other_name(test_what);
  (void)other_name.add_int32("x", 1);
  Message inner_a(1);
  (void)inner_a.add_int32("v", 1);
  Message inner_b(1);
  (void)inner_b.add_int32("v", 2);
  Message outer_a(2);
  (void)outer_a.add_message("inner", inner_a);
  Message outer_b(2);
  (void)outer_b.add_message("inner", inner_b);
  Message source(four_char_code("SRCE"));
  (void)source.add_string("s", "x");
  const std::vector<std::byte> source_bytes = *source.flatten();
  Message fake_specifiers(test_what);
  (void)fake_specifiers.add_string("specifiers", "not one");
  const std::vector<std::byte> fake_bytes = *fake_specifiers.flatten();
  const std::vector<std::string> strings = {"a"};

  // When
  const auto into_numbers = numbers.add_strings("n", strings);
  const auto missing_strings = numbers.find_strings("missing");
  const auto renamed = numbers.rename("missing", "other");
  Message target = two_fields;
  const auto unflattened = target.unflatten(source_bytes);
  const auto with_fake = Message::from_flattened(fake_bytes);
  Message specifiers(msg_get_property);
  const auto empty_index = specifiers.add_specifier("", 1);
  const auto empty_range = specifiers.add_specifier("", 1, 2);
  const auto empty_name = specifiers.add_specifier("", "name");
  Message taken = fake_specifiers;
  const auto onto_strings = taken.add_specifier("Frame");
  const auto out_of_range = specifiers.set_current_specifier(0);

  // Then
  EXPECT_EQ(into_numbers.error().code, ErrorCode::bad_type);
  EXPECT_EQ(numbers.find_int32("n", 1).error().code, ErrorCode::out_of_range);
  EXPECT_EQ(missing_strings.error().code, ErrorCode::not_found);
  EXPECT_EQ(renamed.error().code, ErrorCode::not_found);
  EXPECT_TRUE(numbers.has_same_data(numbers));
  EXPECT_FALSE(numbers.has_same_data(two_fields));
  EXPECT_FALSE(numbers.has_same_data(other_name, true));
  EXPECT_FALSE(outer_a.has_same_data(outer_b, true, true));
  ASSERT_TRUE(unflattened.has_value());
  EXPECT_EQ(target.what, four_char_code("SRCE"));
  EXPECT_FALSE(target.has_int32("n"));
  EXPECT_EQ(target.get_string("s", ""), "x");
  ASSERT_TRUE(with_fake.has_value());
  EXPECT_EQ(with_fake->current_specifier_index(), -1);
  EXPECT_FALSE(with_fake->has_message("specifiers"));
  EXPECT_EQ(empty_index.error().code, ErrorCode::invalid_argument);
  EXPECT_EQ(empty_range.error().code, ErrorCode::invalid_argument);
  EXPECT_EQ(empty_name.error().code, ErrorCode::invalid_argument);
  EXPECT_EQ(onto_strings.error().code, ErrorCode::bad_type);
  EXPECT_EQ(taken.current_specifier_index(), -1);
  EXPECT_EQ(out_of_range.error().code, ErrorCode::out_of_range);
}

TEST(MessageTest, SystemCodesAndTheFlattenedSize) {
  // What is tested: is_system() of msg_quit_requested ('_QRQ'), of 'TEST', of
  // '_qrq' and of '_QR1'; flattened_size() of a message with every
  // flattenable type and of one with a pointer.
  // Success criteria: Only '_' with three capital letters is a system
  // code; flattened_size() is the size flatten() gives, and a pointer field
  // is not_supported as in flatten().
  // Why it matters: Haiku's code tells its own messages from the
  // system's with is_system(), and sizes buffers with flattened_size().
  //
  // Given
  const Message every_type = message_with_every_type();
  Message with_pointer(test_what);
  int target = 0;
  (void)with_pointer.add_pointer("pointer", &target);

  // When
  const auto size = every_type.flattened_size();
  const auto pointer_size = with_pointer.flattened_size();

  // Then
  EXPECT_TRUE(Message(msg_quit_requested).is_system());
  EXPECT_FALSE(Message(test_what).is_system());
  EXPECT_FALSE(Message(four_char_code("_qrq")).is_system());
  EXPECT_FALSE(Message(four_char_code("_QR1")).is_system());
  ASSERT_TRUE(size.has_value());
  EXPECT_EQ(*size, every_type.flatten()->size());
  ASSERT_FALSE(pointer_size.has_value());
  EXPECT_EQ(pointer_size.error().code, ErrorCode::not_supported);
}

// A flattened message of \a levels nested levels, each with one message
// field whose item count claims all the bytes left (four per item, the
// least an item of a message takes), but holds a single item; the
// innermost message ends in \a padding bytes too many.
std::vector<std::byte> nested_count_lies(int levels, std::size_t padding) {
  // the length of each level: 30 bytes of its own and the level inside
  std::vector<std::uint32_t> lengths(static_cast<std::size_t>(levels) + 1);
  lengths.back() = static_cast<std::uint32_t>(13 + padding);
  for (auto level = static_cast<std::size_t>(levels); level-- > 0;) {
    lengths[level] = 30 + lengths[level + 1];
  }
  std::vector<std::byte> data;
  data.reserve(lengths.front());
  const auto put = [&data](std::uint32_t value) {
    for (int shift = 0; shift < 32; shift += 8) {
      data.push_back(static_cast<std::byte>((value >> shift) & 0xff));
    }
  };
  const auto header = [&](std::uint32_t field_count) {
    for (const char c : {'N', 'G', 'M', 'S', '\x01'}) {
      data.push_back(static_cast<std::byte>(c));
    }
    put(test_what);
    put(field_count);
  };
  for (std::size_t level = 0; std::cmp_less(level, levels); level++) {
    header(1);
    put(1);
    data.push_back(std::byte{'m'});
    put(static_cast<std::uint32_t>(TypeCode::message));
    put((4 + lengths[level + 1]) / 4);
    put(lengths[level + 1]);
  }
  header(0);
  data.resize(data.size() + padding);
  return data;
}

// Reads nested_count_lies() of 60 levels and 4 MiB with the address space
// limited to 256 MiB more than the process maps; 0 if it is refused as bad
// data without running out of memory.
int read_nested_count_lies() {
  const std::vector<std::byte> data =
      nested_count_lies(60, static_cast<std::size_t>(4 * 1024 * 1024));
  if (!test::limit_address_space(static_cast<std::size_t>(256 * 1024 * 1024))) {
    return 2;
  }
  const auto message = Message::from_flattened(data);
  if (message.has_value() || message.error().code != ErrorCode::bad_data) {
    return 3;
  }
  return 0;
}

TEST(MessageTest, ForgedItemCountsReserveLittle) {
  // What is tested: from_flattened() of a 4 MiB message nested 60 levels
  // deep whose item counts each claim a quarter of the bytes left, in a
  // death test's child whose address space has 256 MiB to spare.
  // Success criteria: It is refused as bad_data; the child does not run
  // out of memory.
  // Why it matters: Remote control reads frames of up to 16 MiB from
  // other processes. A reservation by the forged counts took about ten
  // times the bytes on every level, gigabytes in all, and std::bad_alloc
  // ended the process.
  //
  // Given
  if (!test::can_limit_address_space()) {
    GTEST_SKIP() << "the address space cannot be limited here";
  }
  GTEST_FLAG_SET(death_test_style, "threadsafe");

  // When / Then
  EXPECT_EXIT(std::_Exit(read_nested_count_lies()),
              ::testing::ExitedWithCode(0), "");
}

// A flattened message with \a count bool fields "f0000000", "f0000001",
// ...; the last one repeats the first name if \a repeat_first.
std::vector<std::byte> many_fields(std::uint32_t count, bool repeat_first) {
  std::vector<std::byte> data;
  const auto put = [&data](std::string_view bytes) {
    for (const char byte : bytes) {
      data.push_back(static_cast<std::byte>(byte));
    }
  };
  const auto put32 = [&data](std::uint32_t value) {
    for (int shift = 0; shift < 32; shift += 8) {
      data.push_back(static_cast<std::byte>((value >> shift) & 0xff));
    }
  };
  put(std::string_view("NGMS\x01", 5));
  put32(four_char_code("MANY"));
  put32(count);
  for (std::uint32_t f = 0; f < count; f++) {
    const std::uint32_t number = repeat_first && f == count - 1 ? 0U : f;
    std::string name = std::to_string(number);
    // Readable test data.
    // NOLINTNEXTLINE(performance-inefficient-string-concatenation)
    name = "f" + std::string(7 - name.size(), '0') + name;
    put32(static_cast<std::uint32_t>(name.size()));
    put(name);
    put32(static_cast<std::uint32_t>(TypeCode::boolean));
    put32(1);
    data.push_back(std::byte{1});
  }
  return data;
}

TEST(MessageTest, ManyFieldsUnflattenInLinearTime) {
  // What is tested: from_flattened() of a forged message with 200000
  // fields of distinct names, and of the same message whose last name
  // repeats the first.
  // Success criteria: Both take less than 30 s together (linear: about
  // 0.2 s optimized, 6 s in the Debug build with coverage instrumentation
  // of the docs workflow); the first gives all 200000 fields, the second
  // is refused as bad_data.
  // Why it matters: Remote control reads frames of up to 16 MiB from
  // other processes, room for about a million fields. The check for a
  // repeated name compared every name with all before it, about 5 * 10^11
  // comparisons, minutes in which the remote thread was stuck and the
  // application could not end; 30 s still tells that apart in every
  // configuration the CI builds.
  //
  // Given
  constexpr std::uint32_t fields = 200000;
  const std::vector<std::byte> distinct = many_fields(fields, false);
  const std::vector<std::byte> repeated = many_fields(fields, true);

  // When
  const auto start = std::chrono::steady_clock::now();
  const std::expected<Message, Error> read = Message::from_flattened(distinct);
  const std::expected<Message, Error> refused =
      Message::from_flattened(repeated);
  const auto took = std::chrono::steady_clock::now() - start;

  // Then
  EXPECT_LT(took, std::chrono::seconds(30));
  ASSERT_TRUE(read.has_value());
  EXPECT_EQ(read->count_names(), static_cast<std::int32_t>(fields));
  EXPECT_TRUE(read->get_bool("f0199999", false));
  ASSERT_FALSE(refused.has_value());
  EXPECT_EQ(refused.error().code, ErrorCode::bad_data);
}

TEST(MessageTest, GeometryComparesByEachComponentAndPrintsInItsForm) {
  // What is tested: Messages with a point, a rect, a size and a color
  // compared with copies in which one component differs at a time; two
  // messages whose only field differs in name, in type or in its count;
  // to_string() of a message with a bool true and false, an int8, a
  // uint64, a float, a string, a point, a rect, a size, a color, raw data
  // and a what of bytes that cannot be printed.
  // Success criteria: A copy is equal, a copy with any one component
  // changed is not; a field of another name, type or count makes the
  // messages unequal; to_string() shows each value in its form ("true",
  // "(1 2)", "[1 2 3 4]", "5x6", "(0.5 0.25 0 1)", "3 bytes") and the
  // unprintable bytes of what as "?".
  // Why it matters: Message equality decides whether a recorded event
  // replays as the same (Record & Replay); a component that is not
  // compared would let two different frames pass as one, and to_string()
  // is what a failing test prints.
  //
  // Given
  Message base(test_what);
  (void)base.add_point("p", {1, 2});
  (void)base.add_rect("r", {1, 2, 3, 4});
  (void)base.add_size("s", {5, 6});
  (void)base.add_color("c", {0.5F, 0.25F, 0, 1});
  const auto changed = [&base](const auto& change) {
    Message copy = base;
    change(copy);
    return copy == base;
  };

  // When
  const std::vector<bool> equal = {
      changed([](Message&) {}),
      changed([](Message& m) { (void)m.replace_point("p", {9, 2}); }),
      changed([](Message& m) { (void)m.replace_point("p", {1, 9}); }),
      changed([](Message& m) { (void)m.replace_rect("r", {9, 2, 3, 4}); }),
      changed([](Message& m) { (void)m.replace_rect("r", {1, 9, 3, 4}); }),
      changed([](Message& m) { (void)m.replace_rect("r", {1, 2, 9, 4}); }),
      changed([](Message& m) { (void)m.replace_rect("r", {1, 2, 3, 9}); }),
      changed([](Message& m) { (void)m.replace_size("s", {9, 6}); }),
      changed([](Message& m) { (void)m.replace_size("s", {5, 9}); }),
      changed(
          [](Message& m) { (void)m.replace_color("c", {0.75F, 0.25F, 0, 1}); }),
      changed(
          [](Message& m) { (void)m.replace_color("c", {0.5F, 0.75F, 0, 1}); }),
      changed([](Message& m) {
        (void)m.replace_color("c", {0.5F, 0.25F, 0.75F, 1});
      }),
      changed([](Message& m) {
        (void)m.replace_color("c", {0.5F, 0.25F, 0, 0.75F});
      }),
  };
  Message one(test_what);
  (void)one.add_int32("x", 1);
  Message renamed(test_what);
  (void)renamed.add_int32("y", 1);
  Message retyped(test_what);
  (void)retyped.add_int64("x", 1);
  Message longer(test_what);
  (void)longer.add_int32("x", 1);
  (void)longer.add_int32("x", 1);
  Message text_message(0x01414243);
  (void)text_message.add_bool("yes", true);
  (void)text_message.add_bool("no", false);
  (void)text_message.add_int8("i8", -8);
  (void)text_message.add_uint64("u64", 64);
  (void)text_message.add_float("f", 0.5F);
  (void)text_message.add_string("s", "text");
  (void)text_message.add_point("p", {1, 2});
  (void)text_message.add_rect("r", {1, 2, 3, 4});
  (void)text_message.add_size("z", {5, 6});
  (void)text_message.add_color("c", {0.5F, 0.25F, 0, 1});
  const std::array<std::byte, 3> raw{};
  (void)text_message.add_data("raw", TypeCode::raw, raw);
  const std::string text = text_message.to_string();

  // Then
  EXPECT_EQ(equal,
            (std::vector<bool>{true, false, false, false, false, false, false,
                               false, false, false, false, false, false}));
  EXPECT_FALSE(one == renamed);
  EXPECT_FALSE(one == retyped);
  EXPECT_FALSE(one == longer);
  EXPECT_NE(text.find("BMessage('?ABC')"), std::string::npos) << text;
  EXPECT_NE(text.find(" true\n"), std::string::npos) << text;
  EXPECT_NE(text.find(" false\n"), std::string::npos) << text;
  EXPECT_NE(text.find(" -8\n"), std::string::npos) << text;
  EXPECT_NE(text.find(" 64\n"), std::string::npos) << text;
  EXPECT_NE(text.find(" 0.5\n"), std::string::npos) << text;
  EXPECT_NE(text.find(" \"text\"\n"), std::string::npos) << text;
  EXPECT_NE(text.find(" (1 2)\n"), std::string::npos) << text;
  EXPECT_NE(text.find(" [1 2 3 4]\n"), std::string::npos) << text;
  EXPECT_NE(text.find(" 5x6\n"), std::string::npos) << text;
  EXPECT_NE(text.find(" (0.5 0.25 0 1)\n"), std::string::npos) << text;
  EXPECT_NE(text.find(" 3 bytes\n"), std::string::npos) << text;
}

TEST(MessageTest, UndeliveredMessagesHaveNoSenderAndNoDrop) {
  // What is tested: A message that was never sent: was_delivered(),
  // is_source_waiting(), is_reply(), return_address(), drop_point() with
  // an offset, is_system() for '_ABC', '_aBC', 'ABCD'; a message assigned
  // to itself.
  // Success criteria: It is not delivered, nobody waits, it is no reply,
  // its return address is invalid; drop_point() gives (0, 0) for point and
  // offset; only '_ABC' is a system message; assigned to itself it keeps
  // its fields.
  // Why it matters: Hooks ask these of any message, also of one the
  // program made itself and passed on directly (Haiku's
  // MessageReceived(&message)); none of them may assume a delivery.
  //
  // Given
  Message message(test_what);
  (void)message.add_int32("kept", 7);
  gfx::Point offset{3, 4};

  // When
  const gfx::Point drop = message.drop_point(&offset);
  const Message& same = message;
  message = same;

  // Then
  EXPECT_FALSE(message.was_delivered());
  EXPECT_FALSE(message.is_source_waiting());
  EXPECT_FALSE(message.is_reply());
  EXPECT_FALSE(message.return_address().is_valid());
  EXPECT_EQ(drop, (gfx::Point{0, 0}));
  EXPECT_EQ(offset, (gfx::Point{0, 0}));
  EXPECT_TRUE(Message(four_char_code("_ABC")).is_system());
  EXPECT_FALSE(Message(four_char_code("_aBC")).is_system());
  EXPECT_FALSE(Message(four_char_code("ABCD")).is_system());
  EXPECT_EQ(message.get_int32("kept", 0), 7);
}

TEST(MessageTest, AnAddedSpecifierMovesTheCurrentIndexOnByOne) {
  // What is tested: current_specifier_index() after three add_specifier()
  // calls on a new message, after set_current_specifier(0) and one more
  // add_specifier(), and after remove_name("specifiers") and one more.
  // Success criteria: Every add moves the index on by one, whatever it
  // was: 0, 1 and 2 on the new message; 1 after it was set back to 0,
  // although the specifier added has index 3; 2 after the field was
  // removed, where the specifier added has index 0.
  // Why it matters: As Haiku's AddSpecifier(), add_specifier() counts and
  // does not look, so the specifier added is the current one only as long
  // as specifiers are only added. A handler that pops or sets the current
  // specifier and then adds one to forward the message has to set the
  // current one itself.
  //
  // Given
  Message message(msg_get_property);

  // When
  (void)message.add_specifier("Frame");
  const std::int32_t after_first = message.current_specifier_index();
  (void)message.add_specifier("View", 1);
  const std::int32_t after_second = message.current_specifier_index();
  (void)message.add_specifier("Window", "main");
  const std::int32_t after_third = message.current_specifier_index();
  const auto set_back = message.set_current_specifier(0);
  (void)message.add_specifier("Fourth");
  const std::int32_t after_set_back = message.current_specifier_index();
  const std::int32_t specifiers = message.get_info("specifiers")->count;
  const auto removed = message.remove_name("specifiers");
  (void)message.add_specifier("Alone");
  const std::int32_t after_removal = message.current_specifier_index();
  const std::int32_t left = message.get_info("specifiers")->count;

  // Then
  EXPECT_EQ(after_first, 0);
  EXPECT_EQ(after_second, 1);
  EXPECT_EQ(after_third, 2);
  EXPECT_TRUE(set_back.has_value());
  EXPECT_EQ(after_set_back, 1);
  EXPECT_EQ(specifiers, 4);
  EXPECT_TRUE(removed.has_value());
  EXPECT_EQ(after_removal, 2);
  EXPECT_EQ(left, 1);
}

TEST(MessageTest, NoOperationLeavesAFieldWithoutItems) {
  // What is tested: The ways a field can lose its items: remove_data() of
  // the only item of a field and of both items of another, one by one;
  // set_strings() with an empty list; and unflatten() of data whose only
  // field claims 0 items.
  // Success criteria: A field that lost its last item is gone, and after
  // every step each field that fields() lists has a count of at least 1;
  // the data with a count of 0 is refused with bad_data and changes
  // nothing.
  // Why it matters: "A field is never empty" is what FieldInfo::count ("at
  // least 1") and the forms of replace and set for item 0, which report no
  // out_of_range, rely on. Separate functions keep it, and none of them
  // may stop doing so unnoticed.
  //
  // Given
  Message message(test_what);
  (void)message.add_int32("one", 1);
  (void)message.add_int32("two", 1);
  (void)message.add_int32("two", 2);
  (void)message.add_strings("strings", std::vector<std::string>{"a", "b"});
  (void)message.add_bool("kept", true);
  const auto every_field_has_an_item = [&message] {
    return std::ranges::all_of(message.fields(), [](const FieldInfo& field) {
      return field.count >= 1;
    });
  };
  Message single(test_what);
  (void)single.add_int32("f", 7);
  std::vector<std::byte> no_items = *single.flatten();
  // "NGMS", version, what, field count, name length, "f", type: the item
  // count follows
  constexpr std::size_t item_count_at = 4 + 1 + 4 + 4 + 4 + 1 + 4;
  ASSERT_GT(no_items.size(), item_count_at + 4);
  ASSERT_EQ(no_items[item_count_at], std::byte{1});
  no_items[item_count_at] = std::byte{0};

  // When / Then
  ASSERT_TRUE(message.remove_data("one", 0).has_value());
  EXPECT_FALSE(message.get_info("one").has_value());
  EXPECT_TRUE(every_field_has_an_item());

  ASSERT_TRUE(message.remove_data("two", 1).has_value());
  EXPECT_EQ(message.get_info("two")->count, 1);
  ASSERT_TRUE(message.remove_data("two", 0).has_value());
  EXPECT_FALSE(message.get_info("two").has_value());
  EXPECT_TRUE(every_field_has_an_item());

  ASSERT_TRUE(message.set_strings("strings", {}).has_value());
  EXPECT_FALSE(message.get_info("strings").has_value());
  EXPECT_TRUE(every_field_has_an_item());
  EXPECT_EQ(message.count_names(), 1);

  const auto unflattened = message.unflatten(no_items);
  ASSERT_FALSE(unflattened.has_value());
  EXPECT_EQ(unflattened.error().code, ErrorCode::bad_data);
  EXPECT_EQ(message.fields(),
            (std::vector<FieldInfo>{{"kept", TypeCode::boolean, 1}}));
}

TEST(MessageTest, TheModifiersOfAnEventComeBackAsAdded) {
  // What is tested: add_modifiers() and modifiers_of(), the int32
  // "modifiers" of mouse and key events, with Shift and Command, with
  // no_command (bit 30) and on a message without the field.
  // Success criteria: The keys come back as added; the field holds the
  // bits as an int32; a message without the field has no keys.
  // Why it matters: Views, the window, the recorder and the platforms read
  // and write the field only through this pair, so a wrong conversion
  // would change every key and mouse event at once.
  //
  // Given
  Message key(msg_key_down);
  Message shortcut(msg_key_down);
  const Message none(msg_key_down);
  const ModifierFlags shift_command = Modifier::shift | Modifier::command;

  // When
  ASSERT_TRUE(add_modifiers(key, shift_command).has_value());
  ASSERT_TRUE(add_modifiers(shortcut, Modifier::option | Modifier::no_command)
                  .has_value());

  // Then
  EXPECT_EQ(modifiers_of(key), shift_command);
  EXPECT_EQ(key.get_int32("modifiers", 0), 3);
  EXPECT_EQ(modifiers_of(shortcut), Modifier::option | Modifier::no_command);
  EXPECT_TRUE(modifiers_of(none).is_empty());
}

TEST(MessageTest, TheMouseButtonsOfAnEventComeBackAsAdded) {
  // What is tested: add_mouse_buttons() and mouse_buttons_of(), the int32
  // "buttons" of mouse events, with the primary and the tertiary button,
  // with the back and forward buttons, and on a message without the field,
  // read with and without a set to take then.
  // Success criteria: The buttons come back as added; the field holds
  // Haiku's bits (1 primary, 4 tertiary); a message without the field has
  // the set it is read with, by default none.
  // Why it matters: The window, the menus, the controls and the platforms
  // read and write the field through this pair, and Haiku's bit values
  // are what other senders of mouse events put there.
  //
  // Given
  Message down(msg_mouse_down);
  Message side(msg_mouse_down);
  const Message none(msg_mouse_up);
  const MouseButtons primary_tertiary =
      MouseButton::primary | MouseButton::tertiary;

  // When
  ASSERT_TRUE(add_mouse_buttons(down, primary_tertiary).has_value());
  ASSERT_TRUE(add_mouse_buttons(side, MouseButton::back | MouseButton::forward)
                  .has_value());

  // Then
  EXPECT_EQ(mouse_buttons_of(down), primary_tertiary);
  EXPECT_EQ(down.get_int32("buttons", 0), 5);
  EXPECT_EQ(mouse_buttons_of(side), MouseButton::back | MouseButton::forward);
  EXPECT_EQ(side.get_int32("buttons", 0), 24);
  EXPECT_TRUE(mouse_buttons_of(none).is_empty());
  EXPECT_EQ(mouse_buttons_of(none, MouseButton::primary), MouseButton::primary);
}

}  // namespace
