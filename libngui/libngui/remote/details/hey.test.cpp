// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#include <libngui/remote/details/hey.hpp>

#include "support/fixed_text_system.hpp"
#include "support/on_application.hpp"
#include "support/scoped_default.hpp"
#include "support/scoped_environment.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/details/platform_config.hpp>
#include <libngui/error.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/property_info.hpp>
#include <libngui/remote/install.hpp>
#include <libngui/remote/remote_control.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/widgets/check_box.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <expected>
#include <filesystem>
#include <fstream>
#include <limits>
#include <memory>
#include <sstream>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#if LIBNGUI_IS(OS_WINDOWS)
#  include <process.h>
#else
#  include <stdio.h>   // NOLINT(modernize-deprecated-headers): popen()
#  include <stdlib.h>  // NOLINT(modernize-deprecated-headers): WIFEXITED()
#  include <unistd.h>
#endif

namespace {

using namespace ngui;
using namespace ngui::remote::details;
using namespace ngui::test;
using namespace std::chrono_literals;

// The words of \a command, split at spaces (no quoting of spaces).
std::vector<std::string> split(const std::string& command) {
  std::vector<std::string> words;
  std::istringstream stream(command);
  for (std::string word; stream >> word;) {
    words.push_back(word);
  }
  return words;
}

std::expected<Message, Error> parse(const std::string& command) {
  return parse_hey_command(split(command));
}

// The specifier \a index of \a message.
Message specifier_at(const Message& message, std::int32_t index) {
  return message.find_message("specifiers", index).value_or(Message());
}

namespace {

class HeyTest : public testing::Test {
 protected:
  static void SetUpTestSuite() { remote::install(); }
};

}  // namespace

TEST_F(HeyTest, CommandsBecomeScriptingMessages) {
  // What is tested: parse_hey_command() with hey's forms: a direct and an
  // index specifier; a quoted name of digits and a bare name; "the" and
  // a bare reverse index with BRect; a range in brackets; a string, a
  // bool, an integer and a float as values; create with "with … and …";
  // count and getsuites; an rgb_color.
  // Success criteria: The verbs become msg_get_property …
  // msg_get_supported_suites; the specifiers are added in the order they are
  // read, so that the last word ("Window 0") is resolved first; each specifier
  // has its form and fields as hey makes them ("[1 to 3]" is index 1, range 2);
  // the values land in "data" or the named fields with their types. Why it
  // matters: ngui-hey speaks the language of Haiku's hey (specification 20.7);
  // scripts written for hey must mean the same.
  //
  // When
  const auto title = parse("get Title of Window 0");
  const auto quoted = parse("get Value of View \"42\" of Window Settings");
  const auto frame =
      parse("set Frame of the Window -1 to BRect(10,20,110,220)");
  const auto range = parse("do Selection [1 to 3] of View list");
  const auto label = parse("set Label of View check to \"Save\"");
  const auto flag = parse("set Enabled of View check to false");
  const auto number = parse("set Value of View slider to 42");
  const auto real = parse("set Scale of View zoom to 1.5");
  const auto created =
      parse("create Item with name=\"Five\" and index=int32(4)");
  const auto count = parse("count Window");
  const auto suites = parse("getsuites");
  const auto color = parse("set Color of View box to rgb_color(255,0,0,255)");

  // Then
  ASSERT_TRUE(title.has_value()) << title.error().message;
  EXPECT_EQ(title->what, msg_get_property);
  EXPECT_EQ(title->current_specifier_index(), 1);
  EXPECT_EQ(specifier_at(*title, 0).what, direct_specifier);
  EXPECT_EQ(specifier_at(*title, 0).get_string("property", ""), "Title");
  EXPECT_EQ(specifier_at(*title, 1).what, index_specifier);
  EXPECT_EQ(specifier_at(*title, 1).get_int32("index", -1), 0);

  ASSERT_TRUE(quoted.has_value());
  EXPECT_EQ(specifier_at(*quoted, 1).what, name_specifier);
  EXPECT_EQ(specifier_at(*quoted, 1).get_string("name", ""), "42");
  EXPECT_EQ(specifier_at(*quoted, 2).get_string("name", ""), "Settings");

  ASSERT_TRUE(frame.has_value()) << frame.error().message;
  EXPECT_EQ(frame->what, msg_set_property);
  EXPECT_EQ(specifier_at(*frame, 1).what, reverse_index_specifier);
  EXPECT_EQ(specifier_at(*frame, 1).get_int32("index", 0), 1);
  EXPECT_EQ(frame->get_rect("data", {}), (gfx::Rect{10, 20, 110, 220}));

  ASSERT_TRUE(range.has_value()) << range.error().message;
  EXPECT_EQ(range->what, msg_execute_property);
  EXPECT_EQ(specifier_at(*range, 0).what, range_specifier);
  EXPECT_EQ(specifier_at(*range, 0).get_int32("index", 0), 1);
  EXPECT_EQ(specifier_at(*range, 0).get_int32("range", 0), 2);

  EXPECT_EQ(label->get_string("data", ""), "Save");
  EXPECT_FALSE(flag->get_bool("data", true));
  EXPECT_EQ(number->get_int32("data", 0), 42);
  EXPECT_EQ(real->get_float("data", 0), 1.5F);

  ASSERT_TRUE(created.has_value()) << created.error().message;
  EXPECT_EQ(created->what, msg_create_property);
  EXPECT_EQ(specifier_at(*created, 0).get_string("property", ""), "Item");
  EXPECT_EQ(created->get_string("name", ""), "Five");
  EXPECT_EQ(created->get_int32("index", 0), 4);

  EXPECT_EQ(count->what, msg_count_properties);
  EXPECT_EQ(specifier_at(*count, 0).get_string("property", ""), "Window");
  EXPECT_EQ(suites->what, msg_get_supported_suites);
  EXPECT_FALSE(suites->has_specifiers());
  EXPECT_EQ(color->get_color("data", {}), (gfx::Color{1, 0, 0, 1}));
}

TEST_F(HeyTest, BadCommandsSayWhy) {
  // What is tested: An unknown verb, set without a value, "of" at the
  // end, a range without "to", words after the value, no words, and a
  // field given twice with two types.
  // Success criteria: Each is bad_script_syntax with a message that names
  // the problem.
  // Why it matters: The tool tells the user what is wrong with the
  // command instead of sending something else.
  //
  // When / Then
  const std::vector<std::string> bad = {
      "jump Title",
      "set Title of Window 0",
      "get Title of",
      "do Item [1 x 3]",
      "set Title to x y",
      "",
      "create Item with x=int32(1) and x=\"a\""};
  for (const std::string& command : bad) {
    const auto parsed = parse(command);
    ASSERT_FALSE(parsed.has_value()) << command;
    EXPECT_EQ(parsed.error().code, ErrorCode::bad_script_syntax) << command;
    EXPECT_FALSE(parsed.error().message.empty()) << command;
  }
}

TEST_F(HeyTest, RangesOfExtremeBoundsAreClamped) {
  // What is tested: Ranges whose bounds are the ends of int32, as a
  // shell passes them in one word each: "[<tab>-2147483648 to
  // 2147483647" (strtoll() skips the tab) and "[2147483647 to
  // -2147483648".
  // Success criteria: The first is index -2147483648 with the range
  // 2147483647, the largest int32 (their distance does not fit one); the
  // second, whose end is before its start, has the range 1.
  // Why it matters: The distance of two int32 overflows int32; the
  // number of items must be clamped, not wrap around (undefined
  // behavior) to a range of 1.
  //
  // Given
  const std::vector<std::string> widest = {"get", "Item", "[\t-2147483648",
                                           "to", "2147483647"};
  const std::vector<std::string> backwards = {"get", "Item", "[2147483647",
                                              "to", "-2147483648"};

  // When
  const auto wide = parse_hey_command(widest);
  const auto back = parse_hey_command(backwards);

  // Then
  ASSERT_TRUE(wide.has_value()) << wide.error().message;
  EXPECT_EQ(specifier_at(*wide, 0).what, range_specifier);
  EXPECT_EQ(specifier_at(*wide, 0).get_int32("index", 0),
            std::numeric_limits<std::int32_t>::min());
  EXPECT_EQ(specifier_at(*wide, 0).get_int32("range", 0),
            std::numeric_limits<std::int32_t>::max());
  ASSERT_TRUE(back.has_value()) << back.error().message;
  EXPECT_EQ(specifier_at(*back, 0).get_int32("index", 0),
            std::numeric_limits<std::int32_t>::max());
  EXPECT_EQ(specifier_at(*back, 0).get_int32("range", 0), 1);
}

TEST_F(HeyTest, RepliesArePrintedAsHeyDoes) {
  // What is tested: describe_reply() and result_text() of a reply with a
  // string, an int32 error, a rectangle and a property table, and of one
  // with two int32 results.
  // Success criteria: "Reply Message(B_REPLY):", a line per item with
  // hey's type names (the int32 also in hex), the table with its
  // property, commands, forms and usage; result_text() is the bare values,
  // one per line.
  // Why it matters: People and scripts read the output; -o gives values a
  // shell can use.
  //
  // Given
  Message reply(msg_reply);
  (void)reply.add_string("result", "Settings");
  (void)reply.add_int32("error", 0);
  (void)reply.add_rect("frame", {0, 0, 10, 20});
  const std::vector<PropertyInfoEntry> table = {
      {.name = "Title",
       .commands = {msg_get_property, msg_set_property},
       .specifiers = {direct_specifier},
       .usage = "Its title.",
       .extra_data = 0,
       .types = {TypeCode::string}}};
  (void)reply.add_message("messages", PropertyInfo(table).to_message());
  Message selection(msg_reply);
  (void)selection.add_int32("result", 1);
  (void)selection.add_int32("result", 3);

  // When
  const std::string text = describe_reply(reply);
  const std::string result = result_text(reply);
  const std::string indices = result_text(selection);

  // Then
  EXPECT_NE(text.find("Reply BMessage(B_REPLY):"), std::string::npos) << text;
  EXPECT_NE(text.find("\"result\" (B_STRING_TYPE) : \"Settings\""),
            std::string::npos);
  EXPECT_NE(text.find("\"error\" (B_INT32_TYPE) : 0 (0x00000000)"),
            std::string::npos);
  EXPECT_NE(text.find("BRect(0.0, 0.0, 10.0, 20.0)"), std::string::npos);
  EXPECT_NE(text.find("Title   B_GET_PROPERTY B_SET_PROPERTY"),
            std::string::npos)
      << text;
  EXPECT_NE(text.find("DIRECT"), std::string::npos);
  EXPECT_NE(text.find("Usage: Its title."), std::string::npos);
  EXPECT_EQ(result, "Settings\n");
  EXPECT_EQ(indices, "1\n3\n");
}

TEST_F(HeyTest, ArticlesBracketsAndNamesAreRead) {
  // What is tested: parse_hey_command() with "of the" in front of a
  // property, a reverse index in brackets, an index closed by "]", an
  // open bracket at the end, a bare reverse index, a name with an opening
  // quote only, "to" and "with" right after a property, "to to" for a
  // value after a doubled "to", words in upper case, create with an
  // unnamed value, "of the" after an index, "with" after an index, a
  // lone "[" and a lone "-".
  // Success criteria: "of the" is skipped; "[-2]" is reverse index 2,
  // "[3]" and a trailing "[4" are index 3 and 4; "-5" is reverse index 5;
  // "\"open" is the name "open"; a property followed by "to" or "with" is
  // direct; "set Title to to 5" takes the second "to" as the one before
  // the value; "GET" is get; "create Item with true" adds true to "data";
  // "of the" and "with" after an index are read as after a property; "["
  // is index 0 and "-" a name.
  // Why it matters: hey accepts all these spellings; a script that works
  // with hey must not fail or mean something else here.
  //
  // When
  const auto of_the = parse("get Title of the Window 0");
  const auto reverse = parse("get Item [-2] of View list");
  const auto closed = parse("get Item [3]");
  const auto open_end = parse("get Item [4");
  const auto bare_reverse = parse("get Item -5");
  const auto half_quoted = parse("get View \"open");
  const auto direct_to = parse("set Title to x");
  const auto direct_with = parse("do Reset with flag=bool(true)");
  const auto to_value = parse("set Title to to 5");
  const auto upper = parse("GET Title OF Window 0");
  const auto created = parse("create Item with true");
  const auto index_of_the = parse("get Item 3 of the Window 0");
  const auto index_with = parse("get Item 3 with x=int32(1)");
  const auto lone_bracket = parse("get Item [");
  const auto lone_minus = parse("get Item -");

  // Then
  ASSERT_TRUE(of_the.has_value()) << of_the.error().message;
  EXPECT_EQ(specifier_at(*of_the, 1).get_string("property", ""), "Window");
  EXPECT_EQ(specifier_at(*of_the, 1).get_int32("index", -1), 0);
  ASSERT_TRUE(reverse.has_value()) << reverse.error().message;
  EXPECT_EQ(specifier_at(*reverse, 0).what, reverse_index_specifier);
  EXPECT_EQ(specifier_at(*reverse, 0).get_int32("index", 0), 2);
  ASSERT_TRUE(closed.has_value());
  EXPECT_EQ(specifier_at(*closed, 0).what, index_specifier);
  EXPECT_EQ(specifier_at(*closed, 0).get_int32("index", 0), 3);
  ASSERT_TRUE(open_end.has_value());
  EXPECT_EQ(specifier_at(*open_end, 0).get_int32("index", 0), 4);
  ASSERT_TRUE(bare_reverse.has_value());
  EXPECT_EQ(specifier_at(*bare_reverse, 0).what, reverse_index_specifier);
  EXPECT_EQ(specifier_at(*bare_reverse, 0).get_int32("index", 0), 5);
  ASSERT_TRUE(half_quoted.has_value());
  EXPECT_EQ(specifier_at(*half_quoted, 0).get_string("name", ""), "open");
  ASSERT_TRUE(direct_to.has_value()) << direct_to.error().message;
  EXPECT_EQ(specifier_at(*direct_to, 0).what, direct_specifier);
  EXPECT_EQ(direct_to->get_string("data", ""), "x");
  ASSERT_TRUE(direct_with.has_value()) << direct_with.error().message;
  EXPECT_EQ(specifier_at(*direct_with, 0).what, direct_specifier);
  EXPECT_TRUE(direct_with->get_bool("flag", false));
  ASSERT_TRUE(to_value.has_value()) << to_value.error().message;
  EXPECT_EQ(to_value->get_int32("data", 0), 5);
  ASSERT_TRUE(upper.has_value()) << upper.error().message;
  EXPECT_EQ(upper->what, msg_get_property);
  ASSERT_TRUE(created.has_value()) << created.error().message;
  EXPECT_TRUE(created->get_bool("data", false));
  ASSERT_TRUE(index_of_the.has_value()) << index_of_the.error().message;
  EXPECT_EQ(specifier_at(*index_of_the, 1).get_string("property", ""),
            "Window");
  ASSERT_TRUE(index_with.has_value()) << index_with.error().message;
  EXPECT_EQ(specifier_at(*index_with, 0).get_int32("index", -1), 3);
  EXPECT_EQ(index_with->get_int32("x", 0), 1);
  ASSERT_TRUE(lone_bracket.has_value());
  EXPECT_EQ(specifier_at(*lone_bracket, 0).get_int32("index", -1), 0);
  ASSERT_TRUE(lone_minus.has_value());
  EXPECT_EQ(specifier_at(*lone_minus, 0).get_string("name", ""), "-");
}

TEST_F(HeyTest, EveryValueTypeIsRead) {
  // What is tested: add_hey_value() with int8(), int16(), int32(),
  // int64(), bool() of true, false, a number and 0, float(), double(),
  // BPoint(), BRect without numbers, rgb_color with three numbers, a
  // negative integer, a negative float, a lone minus, a word with digits,
  // a field name, a value starting with "=", a quoted string without its
  // closing quote, "TRUE", a lone "-", a BPoint with spaces and without
  // its closing parenthesis, and an empty value.
  // Success criteria: Each value lands with its type and value ("data"
  // unless named; a named value is typed only by its "type(…)", so
  // "neg=-1.5" is a string); integers are clamped to their type
  // (int8(300) is 127);
  // rgb_color without alpha is opaque; missing numbers are 0; an empty
  // value is bad_script_syntax.
  // Why it matters: hey's value syntax is the only way to give typed
  // values from a shell; each type must arrive as what the property
  // expects.
  //
  // Given
  Message message(msg_set_property);
  const std::vector<std::string> values = {"small=int8(300)",
                                           "short=int16(-5)",
                                           "long=int32(7)",
                                           "huge=int64(9000000000)",
                                           "yes=bool(true)",
                                           "no=bool(false)",
                                           "one=bool(2)",
                                           "zero=bool(0)",
                                           "real=float(2.5)",
                                           "double=double(0.25)",
                                           "at=BPoint(3,4)",
                                           "box=BRect",
                                           "red=rgb_color(255,0,0)",
                                           "neg=-1.5",
                                           "dash=-",
                                           "mixed=12ab",
                                           "quoted=\"open"};

  // When
  bool all_added = true;
  for (const std::string& value : values) {
    all_added = add_hey_value(message, value).has_value() && all_added;
  }
  const auto empty = add_hey_value(message, "");
  const auto alone = [](const std::string& value) {
    Message single(msg_set_property);
    (void)add_hey_value(single, value);
    return single;
  };
  const Message negative = alone("-12");
  const Message negative_real = alone("-1.5");
  const Message equals = alone("=equals");
  const Message loud = alone("TRUE");
  const Message minus = alone("-");
  const Message open_point = alone("BPoint(1 , 2");

  // Then
  EXPECT_TRUE(all_added);
  EXPECT_EQ(message.get_int8("small", 0), 127);
  EXPECT_EQ(message.get_int16("short", 0), -5);
  EXPECT_EQ(message.get_int32("long", 0), 7);
  EXPECT_EQ(message.get_int64("huge", 0), 9000000000);
  EXPECT_TRUE(message.get_bool("yes", false));
  EXPECT_FALSE(message.get_bool("no", true));
  EXPECT_TRUE(message.get_bool("one", false));
  EXPECT_FALSE(message.get_bool("zero", true));
  EXPECT_EQ(message.get_float("real", 0), 2.5F);
  EXPECT_EQ(message.get_double("double", 0), 0.25);
  EXPECT_EQ(message.get_point("at", {0, 0}), (gfx::Point{3, 4}));
  EXPECT_EQ(message.get_rect("box", {1, 1, 1, 1}), (gfx::Rect{0, 0, 0, 0}));
  EXPECT_EQ(message.get_color("red", {}), (gfx::Color{1, 0, 0, 1}));
  EXPECT_EQ(negative.get_int32("data", 0), -12);
  EXPECT_EQ(message.get_string("neg", ""), "-1.5");
  EXPECT_EQ(negative_real.get_float("data", 0), -1.5F);
  EXPECT_EQ(message.get_string("dash", ""), "-");
  EXPECT_EQ(message.get_string("mixed", ""), "12ab");
  EXPECT_EQ(equals.get_string("data", ""), "=equals");
  EXPECT_EQ(message.get_string("quoted", ""), "open");
  EXPECT_TRUE(loud.get_bool("data", false));
  EXPECT_EQ(minus.get_string("data", ""), "-");
  EXPECT_EQ(open_point.get_point("data", {0, 0}), (gfx::Point{1, 2}));
  ASSERT_FALSE(empty.has_value());
  EXPECT_EQ(empty.error().code, ErrorCode::bad_script_syntax);
}

TEST_F(HeyTest, MoreBadCommandsSayWhy) {
  // What is tested: parse_hey_command() with "of" and "the" at the end,
  // "of the" at the end, an open range without its end, "with" without a
  // value, "with … and" without a value, "set … to" without a value, a
  // set value that clashes with the specifiers field, a with value that
  // clashes, "of the" at the end after an index, and two with values
  // without "and".
  // Success criteria: Each is bad_script_syntax with a message.
  // Why it matters: Half a command must be refused with a reason, not
  // sent with a guessed meaning.
  //
  // When / Then
  const std::vector<std::string> bad = {"get Title of Window of",
                                        "get the",
                                        "get of the",
                                        "get Item [1 to",
                                        "do Reset with",
                                        "do Reset with a=1 and",
                                        "set Title to to",
                                        "set Title to",
                                        "set Title to specifiers=int32(1)",
                                        "do Reset with specifiers=int32(1)",
                                        "get Item 3 of the",
                                        "do Reset with a=1 b=2"};
  for (const std::string& command : bad) {
    const auto parsed = parse(command);
    ASSERT_FALSE(parsed.has_value()) << command;
    EXPECT_EQ(parsed.error().code, ErrorCode::bad_script_syntax) << command;
    EXPECT_FALSE(parsed.error().message.empty()) << command;
  }
}

TEST_F(HeyTest, EveryTypeFormAndCodeIsNamed) {
  // What is tested: describe_reply() of a reply with a field of every
  // type (bool, int8, int16, int64, uint8, uint16, uint32, uint64, float,
  // double, point, size, color, pointer, a nested message, raw data and
  // MIME data) and a property table with a long name, an entry without
  // commands and forms, an entry with many commands and every specifier
  // form; message_name() of each named message code and an unknown one;
  // result_text() of a bool result.
  // Success criteria: Each field shows hey's type name (B_BOOL_TYPE …,
  // RGB_FLOAT_TYPE, the four characters of other types) and its value
  // as hey writes it ("TRUE", "FALSE", "2.500", "BPoint(1.0, 2.0)",
  // "rgb_color(255, 0, 0, 255)", "(B_SIZE_TYPE)" for types without a
  // value format); each code has its B_ name or its four characters in
  // quotes; the table pads short names, says "(leads on)" and "(any)" for
  // empty lists and names every form (DIRECT … ID, unknown ones as
  // numbers); result_text() writes the bare bool.
  // Why it matters: hey's output is what users read to understand a
  // reply; every type must be readable, not a crash or an empty line.
  //
  // Given
  Message reply(msg_reply);
  (void)reply.add_bool("result", true);
  (void)reply.add_bool("off", false);
  (void)reply.add_int8("int8", -3);
  (void)reply.add_int16("int16", -300);
  (void)reply.add_int64("int64", 1234567890123);
  (void)reply.add_uint8("uint8", 3);
  (void)reply.add_uint16("uint16", 300);
  (void)reply.add_uint32("uint32", 70000);
  (void)reply.add_uint64("uint64", 5);
  (void)reply.add_float("float", 2.5F);
  (void)reply.add_double("double", 0.125);
  (void)reply.add_point("point", {1, 2});
  (void)reply.add_size("size", {3, 4});
  (void)reply.add_color("color", {1, 0, 0, 1});
  int pointee = 0;
  (void)reply.add_pointer("pointer", &pointee);
  (void)reply.add_message("nested", Message(msg_no_reply));
  const std::array<std::byte, 2> bytes = {std::byte{1}, std::byte{2}};
  (void)reply.add_data("raw", TypeCode::raw, bytes);
  (void)reply.add_data("text/plain", TypeCode::mime, bytes);
  const std::vector<PropertyInfoEntry> entries = {
      {.name = "AVeryLongPropertyName",
       .commands = {msg_get_property, msg_set_property, msg_create_property,
                    msg_delete_property, msg_count_properties},
       .specifiers = {direct_specifier, index_specifier,
                      reverse_index_specifier, range_specifier,
                      reverse_range_specifier, name_specifier, id_specifier,
                      42},
       .usage = "",
       .extra_data = 0,
       .types = {}},
      {.name = "Window",
       .commands = {},
       .specifiers = {},
       .usage = "",
       .extra_data = 0,
       .types = {}}};
  (void)reply.add_message("messages", PropertyInfo(entries).to_message());
  const std::vector<std::uint32_t> codes = {msg_message_not_understood,
                                            msg_no_reply,
                                            msg_get_property,
                                            msg_set_property,
                                            msg_create_property,
                                            msg_delete_property,
                                            msg_count_properties,
                                            msg_execute_property,
                                            msg_get_supported_suites,
                                            msg_mouse_down,
                                            msg_mouse_up,
                                            msg_mouse_moved,
                                            msg_mouse_wheel_changed,
                                            msg_key_down,
                                            msg_key_up,
                                            msg_input_method_event,
                                            msg_window_resized,
                                            msg_window_moved,
                                            msg_window_activated,
                                            msg_quit_requested};

  // When
  const std::string text = describe_reply(reply);
  std::string names;
  for (const std::uint32_t code : codes) {
    names += message_name(code) + " ";
  }
  const std::string unknown = message_name(four_char_code("abcd"));
  const std::string result = result_text(reply);

  // Then
  for (const char* expected :
       {"\"result\" (B_BOOL_TYPE) : TRUE",
        "\"off\" (B_BOOL_TYPE) : FALSE",
        "\"int8\" (B_INT8_TYPE) : -3",
        "\"int16\" (B_INT16_TYPE) : -300",
        "\"int64\" (B_INT64_TYPE) : 1234567890123",
        "\"uint8\" (B_UINT8_TYPE) : (B_UINT8_TYPE)",
        "\"uint16\" (B_UINT16_TYPE) : (B_UINT16_TYPE)",
        "\"uint32\" (B_UINT32_TYPE) : 70000",
        "\"uint64\" (B_UINT64_TYPE) : (B_UINT64_TYPE)",
        "\"float\" (B_FLOAT_TYPE) : 2.500",
        "\"double\" (B_DOUBLE_TYPE) : 0.125",
        "\"point\" (B_POINT_TYPE) : BPoint(1.0, 2.0)",
        "\"size\" (B_SIZE_TYPE) : (B_SIZE_TYPE)",
        "\"color\" (RGB_FLOAT_TYPE) : rgb_color(255, 0, 0, 255)",
        "\"pointer\" ('PNTR') : ('PNTR')",
        "\"nested\" (B_MESSAGE_TYPE) : (B_MESSAGE_TYPE)",
        "\"raw\" ('RAWT') : ('RAWT')",
        "\"text/plain\" ('MIME') : ('MIME')",
        "AVeryLongPropertyName   B_GET_PROPERTY",
        "DIRECT INDEX REV.INDEX RANGE REV.RANGE NAME ID 42",
        "          Window   (leads on)",
        "(any)"}) {
    EXPECT_NE(text.find(expected), std::string::npos) << expected << "\n"
                                                      << text;
  }
  EXPECT_EQ(text.find("Usage:"), std::string::npos);
  EXPECT_EQ(names,
            "B_MESSAGE_NOT_UNDERSTOOD B_NO_REPLY B_GET_PROPERTY "
            "B_SET_PROPERTY B_CREATE_PROPERTY B_DELETE_PROPERTY "
            "B_COUNT_PROPERTIES B_EXECUTE_PROPERTY B_GET_SUPPORTED_SUITES "
            "B_MOUSE_DOWN B_MOUSE_UP B_MOUSE_MOVED B_MOUSE_WHEEL_CHANGED "
            "B_KEY_DOWN B_KEY_UP B_INPUT_METHOD_EVENT B_WINDOW_RESIZED "
            "B_WINDOW_MOVED B_WINDOW_ACTIVATED B_QUIT_REQUESTED ");
  EXPECT_EQ(unknown, "'abcd'");
  EXPECT_EQ(result, "TRUE\n");
}

#ifdef LIBNGUI_TEST_HEY
// What ngui-hey prints for \a arguments, and its exit status.
struct HeyRun {
  std::string output;
  int status;
};

HeyRun run_hey(const std::string& arguments) {
  const std::string command =
      std::string("\"") + LIBNGUI_TEST_HEY + "\" " + arguments;
#  if LIBNGUI_IS(OS_WINDOWS)
  FILE* pipe = _popen(command.c_str(), "r");
#  else
  // The command is the test's own.
  // NOLINTNEXTLINE(bugprone-command-processor)
  FILE* pipe = popen(command.c_str(), "r");
#  endif
  HeyRun run{.output = {}, .status = -1};
  if (pipe == nullptr) {
    return run;
  }
  std::array<char, 256> buffer{};
  while (std::fgets(buffer.data(), static_cast<int>(buffer.size()), pipe) !=
         nullptr) {
    run.output += buffer.data();
  }
#  if LIBNGUI_IS(OS_WINDOWS)
  run.status = _pclose(pipe);
#  else
  const int status = pclose(pipe);
  run.status = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
#  endif
  return run;
}

TEST_F(HeyTest, TheToolScriptsARunningApplication) {
  // What is tested: The built ngui-hey against a running application with
  // remote control in the user's runtime directory (a temporary one):
  // list the applications; get the title of Window 0 with -o; set the
  // check box by name chain and read it back; an application that does
  // not exist; a bad verb; -h, an unknown option, too few words, the
  // errors without -s, the application by its process id, a property the
  // window does not have, a silent get, --help, a process id that no
  // application has, and a name whose only match is a stale socket file.
  // Success criteria: -l lists the process with its signature; the title
  // is "Settings"; after "set … to 1" the value is 1 and the status 0;
  // a missing application is status 1, a bad command status 2; -h prints
  // the usage with status 0, an unknown option or a lone application is
  // status 2; the process id finds the application; a property that is
  // not understood is printed as the reply with status 1; -s prints
  // nothing. --help is status 0; an unknown process id and a socket
  // file nothing listens at are status 1.
  // Why it matters: This is the tool of specification 20.7 end to end:
  // another process, the socket, scripting, the reply on stdout.
  //
  // Given
  const TestEnvironment environment;
  FixedTextSystem text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
#  if LIBNGUI_IS(OS_WINDOWS)
  const std::int64_t process = _getpid();
#  else
  const std::int64_t process = getpid();
#  endif
  const std::filesystem::path runtime =
      std::filesystem::temp_directory_path() / ("nh" + std::to_string(process));
  std::error_code ignored;
  std::filesystem::remove_all(runtime, ignored);
  std::filesystem::create_directories(runtime);
#  if LIBNGUI_IS(OS_WINDOWS)
  const ScopedEnvironment place("LOCALAPPDATA", runtime.string().c_str());
#  else
  std::filesystem::permissions(runtime, std::filesystem::perms::owner_all);
  const ScopedEnvironment place("XDG_RUNTIME_DIR", runtime.string().c_str());
#  endif
  Application app("application/x-vnd.nh-test");
  Driver driver(app);
  auto window = std::make_unique<Window>(gfx::Rect{0, 0, 200, 100}, "Settings",
                                         WindowLook::titled);
  window->add_child(std::make_unique<widgets::CheckBox>(
      gfx::Rect{10, 10, 190, 30}, "check", "Save", nullptr));
  window->show();
  const Messenger window_messenger = *Looper::run(std::move(window));
  (void)driver.wait_for_idle();
  ASSERT_TRUE(on_application(app, [&] {
                return app.enable_remote_control();
              }).has_value());
  const auto directory = remote::default_directory();
  ASSERT_TRUE(directory.has_value()) << directory.error().message;
  // a socket file of a running process that nothing listens at
  std::ofstream(
      remote::endpoint_path(*directory, "application/x-vnd.nh-stale", process))
      << "stale";

  // When
  const HeyRun list = run_hey("-l");
  const HeyRun title = run_hey("-o nh-test get Title of Window 0");
  const HeyRun set =
      run_hey("nh-test set Value of View check of Window Settings to 1");
  const HeyRun value =
      run_hey("-o nh-test get Value of View check of Window Settings");
  const HeyRun missing = run_hey("-s no-such-app get Title of Window 0");
  const HeyRun bad = run_hey("-s nh-test jump Title");
  const HeyRun help = run_hey("-h");
  const HeyRun unknown_option = run_hey("--bogus nh-test get Title");
  const HeyRun too_short = run_hey("nh-test");
  const HeyRun loud_bad = run_hey("nh-test jump Title");
  const HeyRun loud_missing = run_hey("no-such-app get Title of Window 0");
  const HeyRun by_process =
      run_hey("-o " + std::to_string(process) + " get Title of Window 0");
  const HeyRun not_understood = run_hey("nh-test get Nothing of Window 0");
  const HeyRun silent = run_hey("-s nh-test get Title of Window 0");
  const HeyRun long_help = run_hey("--help");
  const HeyRun unknown_process = run_hey("-s 1 get Title of Window 0");
  const HeyRun stale = run_hey("-s nh-stale get Title of Window 0");
  (void)on_application(app, [&] { app.disable_remote_control(); });
  (void)window_messenger.send_message(msg_quit_requested);
  EXPECT_TRUE(window_messenger.wait_for_looper_quit(5s).has_value());
  std::filesystem::remove_all(runtime, ignored);

  // Then
  EXPECT_NE(
      list.output.find(std::to_string(process) + "\tapplication/x-vnd.nh-test"),
      std::string::npos)
      << list.output;
  EXPECT_EQ(title.output, "Settings\n");
  EXPECT_EQ(title.status, 0);
  EXPECT_EQ(set.status, 0) << set.output;
  EXPECT_NE(set.output.find("Reply BMessage(B_REPLY):"), std::string::npos);
  EXPECT_EQ(value.output, "1\n");
  EXPECT_EQ(missing.status, 1);
  EXPECT_EQ(bad.status, 2);
  EXPECT_EQ(help.status, 0);
  EXPECT_NE(help.output.find("usage: ngui-hey"), std::string::npos);
  EXPECT_EQ(unknown_option.status, 2);
  EXPECT_EQ(unknown_option.output, "");
  EXPECT_EQ(too_short.status, 2);
  EXPECT_EQ(loud_bad.status, 2);
  EXPECT_EQ(loud_missing.status, 1);
  EXPECT_EQ(by_process.output, "Settings\n");
  EXPECT_EQ(by_process.status, 0);
  EXPECT_EQ(not_understood.status, 1);
  EXPECT_NE(not_understood.output.find("Reply BMessage("), std::string::npos);
  EXPECT_EQ(silent.status, 0);
  EXPECT_EQ(silent.output, "");
  EXPECT_EQ(long_help.status, 0);
  EXPECT_EQ(unknown_process.status, 1);
  EXPECT_EQ(stale.status, 1);
}
#endif

}  // namespace
