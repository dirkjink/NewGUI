/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// What the unit tests of recordings share: a login form to record and
// read back, the bytes of a recorded file, a temporary file of the
// process.

#include "support/fixed_text_system.hpp"
#include "support/scoped_environment.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/clock.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/private/byte_view.hpp>
#include <libngui/remote/private/local_socket.hpp>
#include <libngui/remote/private/recorder.hpp>
#include <libngui/remote/recording.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/check_box.hpp>
#include <libngui/widgets/menu.hpp>
#include <libngui/widgets/menu_bar.hpp>
#include <libngui/widgets/menu_field.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/widgets/pop_up_menu.hpp>
#include <libngui/widgets/text_field.hpp>
#include <libngui/widgets/text_view.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <expected>
#include <filesystem>
#include <fstream>
#include <ios>
#include <iterator>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#ifdef _WIN32
#include <process.h>
#else
#include <signal.h>  // NOLINT(modernize-deprecated-headers): SIGXFSZ
#include <stdio.h>   // NOLINT(modernize-deprecated-headers): popen()
#include <stdlib.h>  // NOLINT(modernize-deprecated-headers): WIFEXITED()
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#endif

namespace ngui::test::recording {

using namespace std::chrono_literals;

// A login form: a name, a password, a card number marked private, a check
// box and a menu field of sizes.
class LoginWindow : public Window {
 public:
  LoginWindow() : Window({100, 100, 400, 300}, "Login", WindowLook::titled) {
    add_child(std::make_unique<widgets::TextField>(
        gfx::Rect{10, 10, 290, 30}, "name", "Name:", "", nullptr));
    auto password = std::make_unique<widgets::TextField>(
        gfx::Rect{10, 40, 290, 60}, "password", "Password:", "", nullptr);
    password->text_view()->hide_typing(true);
    add_child(std::move(password));
    auto card = std::make_unique<widgets::TextField>(
        gfx::Rect{10, 70, 290, 90}, "card", "Card:", "", nullptr);
    card->set_input_private(true);
    add_child(std::move(card));
    add_child(std::make_unique<widgets::CheckBox>(
        gfx::Rect{10, 100, 200, 120}, "remember", "Remember me", nullptr));
    auto sizes = std::make_unique<widgets::PopUpMenu>("size");
    for (const char* size : {"Small", "Medium", "Large"}) {
      sizes->add_item(std::make_unique<widgets::MenuItem>(size, nullptr));
    }
    sizes->item_at(0)->set_marked(true);
    add_child(std::make_unique<widgets::MenuField>(
        gfx::Rect{10, 130, 210, 154}, "size", "Size:", std::move(sizes), true));
  }
};

inline Messenger open_login() {
  auto window = std::make_unique<LoginWindow>();
  window->show();
  return *Looper::run(std::move(window));
}

inline void close(const Messenger& window) {
  (void)window.send_message(msg_quit_requested);
  (void)window.wait_for_looper_quit(5s);
}

// What the login form shows.
struct Form {
  std::string name;
  std::string password;
  std::string card;
  std::int32_t remember = -1;
  std::string size;
};

inline Form read(Driver& driver) {
  const WindowRef window = driver.window("Login");
  Form form;
  form.name = window.find("name").text();
  form.password = window.find("password").text();
  form.card = window.find("card").text();
  form.remember = window.find("remember").value().value_or(-1);
  form.size = window.find("size")
                  .with<widgets::MenuField>([](widgets::MenuField& field) {
                    const widgets::MenuItem* marked =
                        field.menu()->find_marked();
                    return marked != nullptr ? marked->label() : std::string();
                  })
                  .value_or("");
  return form;
}

inline std::vector<std::byte> read_bytes(const std::filesystem::path& path) {
  std::ifstream file(path, std::ios::binary);
  std::vector<char> chars((std::istreambuf_iterator<char>(file)),
                          std::istreambuf_iterator<char>());
  const std::span<const std::byte> bytes = std::as_bytes(std::span(chars));
  return {bytes.begin(), bytes.end()};
}

inline bool contains(const std::vector<std::byte>& bytes,
                     std::string_view text) {
  const auto* data = ngui::details::byte_pointer<char>(bytes.data());
  return std::string_view(data, bytes.size()).find(text) !=
         std::string_view::npos;
}

inline std::filesystem::path temporary_file(const char* name) {
#ifdef _WIN32
  const auto process = _getpid();
#else
  const auto process = getpid();
#endif
  return std::filesystem::temp_directory_path() /
         (std::string(name) + "-" + std::to_string(process) + ".ngrec");
}

}  // namespace ngui::test::recording
