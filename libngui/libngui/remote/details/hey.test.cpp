/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/remote/details/hey.hpp>

#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <expected>
#include <filesystem>
#include <limits>
#include <memory>
#include <sstream>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/error.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/property_info.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/widgets/check_box.hpp>
#include <libngui/window.hpp>

#ifdef _WIN32
#include <process.h>
#else
#include <stdio.h>   // NOLINT(modernize-deprecated-headers): popen()
#include <stdlib.h>  // NOLINT(modernize-deprecated-headers): WIFEXITED()
#include <unistd.h>
#endif

#include "support/fixed_text_system.hpp"
#include "support/scoped_environment.hpp"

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

TEST(HeyTest, CommandsBecomeScriptingMessages) {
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

TEST(HeyTest, BadCommandsSayWhy) {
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

TEST(HeyTest, RangesOfExtremeBoundsAreClamped) {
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

TEST(HeyTest, RepliesArePrintedAsHeyDoes) {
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

#ifdef LIBNGUI_TEST_HEY
// What ngui-hey prints for \a arguments, and its exit status.
struct HeyRun {
  std::string output;
  int status;
};

HeyRun run_hey(const std::string& arguments) {
  const std::string command =
      std::string("\"") + LIBNGUI_TEST_HEY + "\" " + arguments;
#ifdef _WIN32
  FILE* pipe = _popen(command.c_str(), "r");
#else
  FILE* pipe = popen(command.c_str(), "r");
#endif
  HeyRun run{.output = {}, .status = -1};
  if (pipe == nullptr) {
    return run;
  }
  std::array<char, 256> buffer{};
  while (std::fgets(buffer.data(), static_cast<int>(buffer.size()), pipe) !=
         nullptr) {
    run.output += buffer.data();
  }
#ifdef _WIN32
  run.status = _pclose(pipe);
#else
  const int status = pclose(pipe);
  run.status = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
#endif
  return run;
}

TEST(HeyTest, TheToolScriptsARunningApplication) {
  // What is tested: The built ngui-hey against a running application with
  // remote control in the user's runtime directory (a temporary one):
  // list the applications; get the title of Window 0 with -o; set the
  // check box by name chain and read it back; an application that does
  // not exist; a bad verb.
  // Success criteria: -l lists the process with its signature; the title
  // is "Settings"; after "set … to 1" the value is 1 and the status 0;
  // a missing application is status 1, a bad command status 2.
  // Why it matters: This is the tool of specification 20.7 end to end:
  // another process, the socket, scripting, the reply on stdout.
  //
  // Given
  const TestEnvironment environment;
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
#ifdef _WIN32
  const std::int64_t process = _getpid();
#else
  const std::int64_t process = getpid();
#endif
  const std::filesystem::path runtime =
      std::filesystem::temp_directory_path() / ("nh" + std::to_string(process));
  std::error_code ignored;
  std::filesystem::remove_all(runtime, ignored);
  std::filesystem::create_directories(runtime);
#ifdef _WIN32
  const ScopedEnvironment place("LOCALAPPDATA", runtime.string().c_str());
#else
  std::filesystem::permissions(runtime, std::filesystem::perms::owner_all);
  const ScopedEnvironment place("XDG_RUNTIME_DIR", runtime.string().c_str());
#endif
  Application app("application/x-vnd.nh-test");
  Driver driver(app);
  auto window = std::make_unique<Window>(gfx::Rect{0, 0, 200, 100}, "Settings",
                                         WindowLook::titled);
  window->add_child(std::make_unique<widgets::CheckBox>(
      gfx::Rect{10, 10, 190, 30}, "check", "Save", nullptr));
  window->show();
  const Messenger window_messenger = *Looper::run(std::move(window));
  (void)driver.wait_for_idle();
  ASSERT_TRUE(app.enable_remote_control().has_value());

  // When
  const HeyRun list = run_hey("-l");
  const HeyRun title = run_hey("-o nh-test get Title of Window 0");
  const HeyRun set =
      run_hey("nh-test set Value of View check of Window Settings to 1");
  const HeyRun value =
      run_hey("-o nh-test get Value of View check of Window Settings");
  const HeyRun missing = run_hey("-s no-such-app get Title of Window 0");
  const HeyRun bad = run_hey("-s nh-test jump Title");
  app.disable_remote_control();
  (void)window_messenger.send_message(msg_quit_requested);
  (void)window_messenger.wait_for_looper_quit(5s);
  text::TextSystem::set_default(nullptr);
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
}
#endif

}  // namespace
