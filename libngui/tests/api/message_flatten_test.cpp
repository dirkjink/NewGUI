/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// Flattened messages and their text: canonical flattening, damaged and
// forged input that unflattening refuses or keeps small, the flattened
// size, the time many fields take, and to_string().

#include "api/message_fields.hpp"
#include "support/address_space_limit.hpp"
#include "support/code_of.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>

#include <gtest/gtest.h>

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

using ngui::test::code_of;

using namespace ngui;
using namespace ngui::test::message;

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

TEST(MessageFlattenTest, FlatteningIsCanonical) {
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

  EXPECT_EQ(code_of(with_pointer.flatten()), ErrorCode::not_supported);
  EXPECT_EQ(code_of(nested_pointer.flatten()), ErrorCode::not_supported);
}

TEST(MessageFlattenTest, DamagedFlattenedDataIsRefused) {
  // What is tested: unflatten() of every proper prefix of a flattened
  // message, of the message with a trailing byte, a wrong magic, a wrong
  // version, a bool of 2, a repeated field name, a field count that the
  // data cannot hold, and 64 and 65 nested levels.
  // Success criteria: bad_data for all of them, out_of_range for the 65
  // levels, while 64 are read; the message being unflattened into is unchanged.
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
  for (int level = 0; level < 64; level++) {
    Message outer;
    (void)outer.add_message("m", deep);
    deep = outer;
  }
  EXPECT_TRUE(Message::from_flattened(*deep.flatten()).has_value());
  Message too_deep;
  (void)too_deep.add_message("m", deep);
  EXPECT_EQ(refused(*too_deep.flatten()), ErrorCode::out_of_range);
  EXPECT_EQ(target, before);
}

TEST(MessageFlattenTest, ToStringListsTheFields) {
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

TEST(MessageFlattenTest, ToStringEscapesStrings) {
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

TEST(MessageFlattenTest, RawDataAndDamagedInputAreChecked) {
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
  EXPECT_EQ(code_of(message.replace_data("raw", TypeCode::int32, 0, other)),
            ErrorCode::bad_type);
  EXPECT_EQ(code_of(message.replace_data("raw", TypeCode::any, 0, other)),
            ErrorCode::bad_type);
  EXPECT_FALSE(message.unflatten(damaged).has_value());
  EXPECT_TRUE(message.has_data("raw"));
  EXPECT_EQ(message.what, test_what);
  EXPECT_EQ(code_of(message.remove_name("missing")), ErrorCode::not_found);
  EXPECT_EQ(code_of(message.remove_data("raw", 3)), ErrorCode::out_of_range);
  EXPECT_TRUE(message.rename("raw", "raw").has_value());
}

TEST(MessageFlattenTest, ToStringShowsEveryType) {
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

TEST(MessageFlattenTest, SystemCodesAndTheFlattenedSize) {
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
  EXPECT_EQ(code_of(pointer_size), ErrorCode::not_supported);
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

TEST(MessageFlattenTest, ForgedItemCountsReserveLittle) {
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

TEST(MessageFlattenTest, ManyFieldsUnflattenInLinearTime) {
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
  EXPECT_EQ(code_of(refused), ErrorCode::bad_data);
}

TEST(MessageFlattenTest, NestedScriptingMessagesStartAtTheirLastSpecifier) {
  // What is tested: A message with a nested scripting message of two
  // specifiers, flattened and read back.
  // Success criteria: The nested message's current specifier is its last one,
  // as in the message read back alone.
  // Why it matters: A scripting message is answered from its last specifier
  // on; one that came nested in another had none (defect analysis
  // 2026-12-21T19-00-10, finding 8).
  //
  // Given
  Message scripting(msg_get_property);
  (void)scripting.add_specifier("Label");
  (void)scripting.add_specifier("View", 0);
  Message outer(four_char_code("OUTR"));
  (void)outer.add_message("inner", scripting);

  // When
  const auto alone = Message::from_flattened(*scripting.flatten());
  const auto read = Message::from_flattened(*outer.flatten());

  // Then
  ASSERT_TRUE(alone.has_value());
  ASSERT_TRUE(read.has_value());
  const auto inner = read->find_message("inner");
  ASSERT_TRUE(inner.has_value());
  EXPECT_EQ(alone->current_specifier_index(), 1);
  EXPECT_EQ(inner->current_specifier_index(), 1);
}

}  // namespace
