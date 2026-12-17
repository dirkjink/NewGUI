/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// ngui-hey: scripting messages to a running NewGUI application from the
// command line (specification 20.7), in the language of Haiku's hey. The
// application must allow it (Application::enable_remote_control() or
// NGUI_REMOTE_CONTROL=1).

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <libngui/message.hpp>
#include <libngui/property_info.hpp>
#include <libngui/remote/remote_control.hpp>

#include <libngui/remote/details/hey.hpp>

namespace ngui_hey_app {

namespace {

using namespace ngui;

constexpr const char* usage =
    "usage: ngui-hey [-s] [-o] <app> <verb> <specifier> [of <specifier>]*\n"
    "                [to <value>] [with name=<value> [and name=<value>]*]\n"
    "       ngui-hey -l\n"
    "where  <app>       : a process id, a signature, or the end of one "
    "(ngui-demo)\n"
    "       <verb>      : do | get | set | count | create | delete | "
    "getsuites\n"
    "       <specifier> : [the] <property> [ <index> | -<index> | [<index>] | "
    "[-<index>]\n"
    "                     | [<index> to <end>] | <name> | \"<name>\" ]\n"
    "       <value>     : \"string\" | <integer> | <float> | true | false | "
    "int8(v)\n"
    "                     | int16(v) | int32(v) | int64(v) | bool(v) | "
    "float(v)\n"
    "                     | double(v) | BPoint(x,y) | BRect(x0,y0,x1,y1)\n"
    "                     | rgb_color(r,g,b,a)\n"
    "options: -s: silent\n"
    "         -o: output the result only, for scripts\n"
    "         -l: list the applications that allow remote control\n"
    "The application must allow remote control: "
    "Application::enable_remote_control()\n"
    "or NGUI_REMOTE_CONTROL=1.\n";

std::string lower(std::string_view text) {
  std::string lower(text);
  std::ranges::transform(lower, lower.begin(), [](unsigned char c) {
    return static_cast<char>(std::tolower(c));
  });
  return lower;
}

// The applications \a name stands for: its process id, its signature, or
// the end of its signature, ignoring case.
std::vector<remote::Endpoint> matching(
    const std::vector<remote::Endpoint>& endpoints, std::string_view name) {
  std::vector<remote::Endpoint> matching;
  const bool digits = !name.empty() && std::ranges::all_of(name, [](char c) {
    return c >= '0' && c <= '9';
  });
  const std::string wanted = lower(name);
  for (const remote::Endpoint& endpoint : endpoints) {
    const std::string signature = lower(endpoint.signature);
    if ((digits && std::to_string(endpoint.process) == name) ||
        signature == wanted || signature.ends_with(wanted)) {
      matching.push_back(endpoint);
    }
  }
  return matching;
}

// The options in front of the application and where it is in argv.
struct Options {
  bool silent = false;
  bool output = false;
  int at = 1;
};

// Reads the options into \a options; the exit status when an option ends
// the program (-l, -h or an unknown one), else nothing.
std::optional<int> read_options(int argc, char** argv, Options& options) {
  const std::span<char* const> arguments(argv, static_cast<std::size_t>(argc));
  int& at = options.at;
  for (; at < argc && std::string_view(arguments[static_cast<std::size_t>(at)])
                          .starts_with('-');
       at++) {
    const std::string_view option = arguments[static_cast<std::size_t>(at)];
    if (option == "-s") {
      options.silent = true;
    } else if (option == "-o") {
      options.output = true;
    } else if (option == "-l") {
      for (const remote::Endpoint& endpoint : remote::list_applications()) {
        std::fputs(
            std::format("{}\t{}\n", static_cast<long long>(endpoint.process),
                        endpoint.signature)
                .c_str(),
            stdout);
      }
      return EXIT_SUCCESS;
    } else if (option == "-h" || option == "--help") {
      std::fputs(usage, stdout);
      return EXIT_SUCCESS;
    } else {
      std::fputs(usage, stderr);
      return 2;
    }
  }
  return std::nullopt;
}

// Sends \a message to each of \a targets until one succeeds; the exit
// status.
int send_to(const std::vector<remote::Endpoint>& targets,
            const Message& message, const Options& options) {
  const bool silent = options.silent;
  const bool output = options.output;
  // as hey 1.2.7: on to the next application of the name while one fails
  int status = 1;
  for (const remote::Endpoint& target : targets) {
    auto client = remote::Client::connect(target.path);
    if (!client.has_value()) {
      continue;
    }
    const auto reply = client->send(message);
    if (!reply.has_value()) {
      if (!silent) {
        std::fputs(std::format("ngui-hey: {}\n", reply.error().message).c_str(),
                   stderr);
      }
      continue;
    }
    if (!silent) {
      const std::string text = output ? remote::details::result_text(*reply)
                                      : remote::details::describe_reply(*reply);
      std::fputs(text.c_str(), stdout);
    }
    status = scripting_result(*reply).has_value() ? EXIT_SUCCESS : 1;
    if (status == EXIT_SUCCESS) {
      break;
    }
  }
  return status;
}

int run(int argc, char** argv) {
  Options options;
  if (const std::optional<int> status = read_options(argc, argv, options);
      status.has_value()) {
    return *status;
  }
  const bool silent = options.silent;
  const int at = options.at;
  if (argc - at < 2) {
    std::fputs(usage, stderr);
    return 2;
  }

  const std::span<char* const> arguments(argv, static_cast<std::size_t>(argc));
  const std::span<char* const> command =
      arguments.subspan(static_cast<std::size_t>(at) + 1);
  const std::vector<std::string> words(command.begin(), command.end());
  const char* application = arguments[static_cast<std::size_t>(at)];
  const auto message = remote::details::parse_hey_command(words);
  if (!message.has_value()) {
    if (!silent) {
      std::fputs(std::format("ngui-hey: {}\n", message.error().message).c_str(),
                 stderr);
    }
    return 2;
  }
  const std::vector<remote::Endpoint> targets =
      matching(remote::list_applications(), application);
  if (targets.empty()) {
    if (!silent) {
      std::fputs(std::format("ngui-hey: no application \"{}\" allows remote "
                             "control (see ngui-hey -l)\n",
                             application)
                     .c_str(),
                 stderr);
    }
    return 1;
  }

  return send_to(targets, *message, options);
}

}  // namespace

}  // namespace ngui_hey_app

int main(int argc, char** argv) { return ngui_hey_app::run(argc, argv); }
