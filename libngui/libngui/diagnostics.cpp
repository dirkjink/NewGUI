// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#include <libngui/diagnostics.hpp>

#include <libngui/private/foundation/report_diagnostic.hpp>

#include <cstdio>
#include <format>
#include <memory>
#include <mutex>
#include <string_view>
#include <utility>

namespace ngui {

namespace {

// The handler set_diagnostic_handler() set, nullptr for stderr; shared, so that
// it runs without the lock and lives until it returned.
struct HandlerSetting {
  std::mutex lock;
  std::shared_ptr<const DiagnosticHandler> current;
};

HandlerSetting& handler_setting() {
  static HandlerSetting value;
  return value;
}

}  // namespace

void set_diagnostic_handler(DiagnosticHandler handler) {
  std::shared_ptr<const DiagnosticHandler> next;
  if (handler) {
    next = std::make_shared<const DiagnosticHandler>(std::move(handler));
  }
  // the one before ends without the lock: what it owns is the application's
  const std::scoped_lock lock(handler_setting().lock);
  handler_setting().current.swap(next);
}

void details::report_diagnostic(std::string_view message) {
  std::shared_ptr<const DiagnosticHandler> handler;
  {
    const std::scoped_lock lock(handler_setting().lock);
    handler = handler_setting().current;
  }
  if (handler != nullptr) {
    (*handler)(message);
    return;
  }
  std::fputs(std::format("ngui: {}\n", message).c_str(), stderr);
}

}  // namespace ngui
