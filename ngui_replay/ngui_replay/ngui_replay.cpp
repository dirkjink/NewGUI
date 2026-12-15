/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// ngui-replay: shows what a recording of NewGUI holds (specification 20.8),
// so that one can see what was recorded before passing it on (rule T5).
// A recording is played back in a test, by test::Driver::replay().
//
//   ngui-replay --dump <file>
//
// Exit status: 0, 1 if the file is no recording, 2 for wrong arguments.

#include <cstdio>
#include <format>
#include <span>
#include <string>
#include <string_view>

#include <libngui/remote/recording.hpp>

#include <libngui/remote/details/hey.hpp>

namespace ngui_replay_app {

namespace {

void usage(std::FILE* out) {
  std::fputs(
      "usage: ngui-replay --dump <file>\n"
      "Prints the start and the events of a NewGUI recording "
      "(NGUI_RECORD=<file>,\n"
      "BApplication::StartRecording()). Typing into password fields and "
      "private\n"
      "views is masked. Tests play recordings back with "
      "test::Driver::Replay().\n",
      out);
}

std::string plural(std::size_t count, const char* one, const char* many) {
  return std::to_string(count) + " " + (count == 1 ? one : many);
}

int run(int argc, char** argv) {
  const std::span<char* const> arguments(argv, static_cast<std::size_t>(argc));
  const std::string_view first = argc > 1 ? arguments[1] : "";
  if (argc == 2 && (first == "-h" || first == "--help")) {
    usage(stdout);
    return 0;
  }
  if (argc != 3 || first != "--dump") {
    usage(stderr);
    return 2;
  }
  const auto recording = ngui::remote::Recording::load(arguments[2]);
  if (!recording.has_value()) {
    std::fputs(
        std::format("ngui-replay: {}\n", recording.error().message).c_str(),
        stderr);
    return 1;
  }

  using ngui::remote::details::describe_fields;
  using ngui::remote::details::message_name;
  const ngui::remote::RecordingStart& start = recording->start;
  std::string languages;
  for (const std::string& language : start.languages) {
    languages += (languages.empty() ? "" : ", ") + language;
  }
  std::fputs(std::format("Recording of {}, look \"{}\", languages {}\n",
                         start.signature, start.look,
                         languages.empty() ? "-" : languages)
                 .c_str(),
             stdout);
  std::fputs(std::format("{} at the start, {}:\n",
                         plural(start.windows.size(), "window", "windows"),
                         plural(recording->events.size(), "event", "events"))
                 .c_str(),
             stdout);
  for (std::size_t i = 0; i < start.windows.size(); i++) {
    std::fputs(std::format("   window {}: \"{}\"\n", std::to_string(i),
                           start.windows[i].title)
                   .c_str(),
               stdout);
  }
  for (const ngui::remote::RecordedEvent& event : recording->events) {
    std::string where = event.window < 0
                            ? std::string("application")
                            : "window " + std::to_string(event.window);
    if (event.popup >= 0) {
      where += ", popup " + std::to_string(event.popup);
    }
    const double seconds = static_cast<double>(event.time.count()) / 1e6;
    std::fputs(std::format("{:10.3f} s  {:<20} {}{}\n", seconds, where,
                           message_name(event.message.what),
                           event.masked ? "  (masked)" : "")
                   .c_str(),
               stdout);
    std::fputs(describe_fields(event.message, "      ").c_str(), stdout);
  }
  return 0;
}

}  // namespace

}  // namespace ngui_replay_app

int main(int argc, char** argv) { return ngui_replay_app::run(argc, argv); }
