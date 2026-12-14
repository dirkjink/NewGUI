/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/gfx/backend_registry.hpp>

#include <algorithm>
#include <expected>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <libngui/error.hpp>
#include <libngui/gfx/dump_backend.hpp>
#include <libngui/gfx/extension/backend.hpp>

#include <libngui/private/environment.hpp>

namespace ngui::gfx {

BackendRegistry& BackendRegistry::get_default() {
  // Never destroyed, like ImageRegistry::get_default().
  static BackendRegistry* const registry = [] {
    // NOLINTNEXTLINE(cppcoreguidelines-owning-memory)
    auto* created = new BackendRegistry();
    created->add("dump", 0, [] { return std::make_unique<DumpBackend>(); });
    return created;
  }();
  return *registry;
}

bool BackendRegistry::add(std::string name, int priority, Factory factory) {
  if (name.empty() || !factory) {
    return false;
  }
  const std::scoped_lock lock(lock_);
  if (std::ranges::find(entries_, name, &Entry::name) != entries_.end()) {
    return false;
  }
  entries_.push_back({std::move(name), priority, std::move(factory)});
  // Highest priority first; equal priorities keep the order of
  // registration.
  std::ranges::stable_sort(entries_, std::greater<>(), &Entry::priority);
  return true;
}

std::vector<std::string> BackendRegistry::names() const {
  const std::scoped_lock lock(lock_);
  std::vector<std::string> names;
  names.reserve(entries_.size());
  for (const Entry& entry : entries_) {
    names.push_back(entry.name);
  }
  return names;
}

std::expected<std::unique_ptr<extension::Backend>, Error>
BackendRegistry::create(std::string_view name) const {
  Factory factory;
  {
    const std::scoped_lock lock(lock_);
    const auto found = std::ranges::find(entries_, name, &Entry::name);
    if (found == entries_.end()) {
      return failure(ErrorCode::not_found,
                     "no backend named " + std::string(name));
    }
    factory = found->factory;
  }
  // Outside the lock: a factory may take long (GPU setup) or register.
  std::unique_ptr<extension::Backend> backend = factory();
  if (backend == nullptr) {
    return failure(ErrorCode::not_supported,
                   "backend " + std::string(name) + " failed");
  }
  return backend;
}

std::expected<std::unique_ptr<extension::Backend>, Error>
BackendRegistry::create_preferred(std::string_view preferred) const {
  std::string name;
  // the user's choice, as NGUI_PLATFORM for the platform
  std::string wanted(preferred);
  if (wanted.empty()) {
    wanted = ngui::details::environment_variable("NGUI_BACKEND").value_or("");
  }
  {
    const std::scoped_lock lock(lock_);
    if (entries_.empty()) {
      return failure(ErrorCode::not_found, "no backend registered");
    }
    const auto found = std::ranges::find(entries_, wanted, &Entry::name);
    name = found != entries_.end() ? found->name : entries_.front().name;
  }
  return create(name);
}

}  // namespace ngui::gfx
