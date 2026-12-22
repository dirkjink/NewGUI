/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/platform/private/application_link.hpp>

#include <libngui/gfx/extension/backend.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/messenger.hpp>

#include <atomic>
#include <mutex>

namespace ngui::platform::details {

namespace {

std::mutex& messenger_lock() {
  static std::mutex value;
  return value;
}
Messenger& messenger_setting() {
  static Messenger value;
  return value;
}
std::atomic<CommandKey>& command_key_setting() {
  static std::atomic<CommandKey> value = CommandKey::alt;
  return value;
}
std::atomic<gfx::extension::Blending>& blending_setting() {
  static std::atomic<gfx::extension::Blending> value =
      gfx::extension::Blending::encoded;
  return value;
}

}  // namespace

Messenger application_messenger() {
  const std::scoped_lock lock(messenger_lock());
  return messenger_setting();
}

void set_application_messenger(const Messenger& messenger) {
  const std::scoped_lock lock(messenger_lock());
  messenger_setting() = messenger;
}

CommandKey command_key() { return command_key_setting(); }

CommandKey exchange_command_key(CommandKey key) {
  return command_key_setting().exchange(key);
}

gfx::extension::Blending blending() { return blending_setting(); }

gfx::extension::Blending exchange_blending(gfx::extension::Blending blending) {
  return blending_setting().exchange(blending);
}

}  // namespace ngui::platform::details
