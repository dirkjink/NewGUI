// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#include <libngui/platform/platform_registry.hpp>

#include <libngui/error.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/platform/headless_platform.hpp>
#include <libngui/private/foundation/environment.hpp>

#include <algorithm>
#include <expected>
#include <memory>
#include <mutex>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

namespace ngui::platform {

PlatformRegistry& PlatformRegistry::get_default() {
  static PlatformRegistry* const registry = [] {
    // never destroyed, like ImageRegistry::get_default()
    // NOLINTNEXTLINE(cppcoreguidelines-owning-memory)
    auto* defaults = new PlatformRegistry();
    // only by name: a program without a display must not run unseen
    (void)defaults->add(
        "headless", -1,
        []() -> std::expected<std::unique_ptr<extension::Platform>, Error> {
          return std::make_unique<HeadlessPlatform>();
        });
    return defaults;
  }();
  return *registry;
}

std::expected<void, Error> PlatformRegistry::add(std::string name, int priority,
                                                 Factory factory) {
  if (name.empty() || !factory) {
    return failure(ErrorCode::invalid_argument, "an empty name or factory");
  }
  const std::scoped_lock lock(lock_);
  if (std::ranges::any_of(
          entries_, [&](const Entry& entry) { return entry.name == name; })) {
    return failure(ErrorCode::already_exists,
                   "the platform \"" + name + "\" is registered");
  }
  entries_.push_back({.name = std::move(name),
                      .priority = priority,
                      .factory = std::move(factory)});
  std::ranges::stable_sort(entries_, std::ranges::greater(), &Entry::priority);
  return {};
}

std::vector<std::string> PlatformRegistry::names() const {
  const std::scoped_lock lock(lock_);
  std::vector<std::string> names;
  names.reserve(entries_.size());
  for (const Entry& entry : entries_) {
    names.push_back(entry.name);
  }
  return names;
}

std::expected<std::unique_ptr<extension::Platform>, Error>
PlatformRegistry::create(std::string_view name) const {
  Factory factory;
  {
    const std::scoped_lock lock(lock_);
    const auto found = std::ranges::find(entries_, name, &Entry::name);
    if (found == entries_.end()) {
      return failure(ErrorCode::not_found,
                     "no such platform: " + std::string(name));
    }
    factory = found->factory;
  }
  // not under the lock: a factory may take its time
  return factory();
}

std::expected<std::unique_ptr<extension::Platform>, Error>
PlatformRegistry::create_preferred(std::string_view preferred) const {
  if (!preferred.empty()) {
    return create(preferred);
  }
  if (const std::optional<std::string> named =
          ngui::details::environment_variable("NGUI_PLATFORM");
      named.has_value() && !named->empty()) {
    return create(*named);
  }
  std::vector<std::string> candidates;
  {
    const std::scoped_lock lock(lock_);
    for (const Entry& entry : entries_) {
      if (entry.priority >= 0) {
        candidates.push_back(entry.name);
      }
    }
  }
  std::optional<Error> last;
  for (const std::string& name : candidates) {
    auto platform = create(name);
    if (platform.has_value()) {
      return platform;
    }
    last = platform.error();
  }
  return failure(
      ErrorCode::not_found,
      last.has_value() ? last->message : std::string("no platform registered"));
}

}  // namespace ngui::platform
