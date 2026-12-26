// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#include <libngui/gfx/backend_registry.hpp>

#include <libngui/error.hpp>
#include <libngui/gfx/dump_backend.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/private/foundation/environment.hpp>

#include <algorithm>
#include <expected>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ngui::gfx {

BackendRegistry& BackendRegistry::get_default() {
  // Never destroyed, like ImageRegistry::get_default().
  static BackendRegistry* const registry = [] {
    // NOLINTNEXTLINE(cppcoreguidelines-owning-memory)
    auto* created = new BackendRegistry();
    (void)created->add("dump", 0,
                       [] { return std::make_unique<DumpBackend>(); });
    return created;
  }();
  return *registry;
}

std::expected<void, Error> BackendRegistry::add(std::string name, int priority,
                                                Factory factory) {
  if (name.empty() || !factory) {
    return failure(ErrorCode::invalid_argument, "an empty name or factory");
  }
  const std::scoped_lock lock(lock_);
  if (std::ranges::find(entries_, name, &Entry::name) != entries_.end()) {
    return failure(ErrorCode::already_exists,
                   "the backend \"" + name + "\" is registered");
  }
  entries_.push_back({.name = std::move(name),
                      .priority = priority,
                      .factory = std::move(factory)});
  // Highest priority first; equal priorities keep the order of
  // registration.
  std::ranges::stable_sort(entries_, std::greater<>(), &Entry::priority);
  return {};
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
  // NewGUI: one contract with PlatformRegistry::create_preferred() (API
  // consistency analysis 2026-12-16T15-02-14, finding 39): a name given or set
  // in NGUI_BACKEND must exist; without one, the backends are tried by priority
  // until one can be made. An unknown name fell back silently, and a failing
  // factory ended the search.
  if (!preferred.empty()) {
    return create(preferred);
  }
  if (const std::optional<std::string> named =
          ngui::details::environment_variable("NGUI_BACKEND");
      named.has_value() && !named->empty()) {
    return create(*named);
  }
  const std::vector<std::string> candidates = names();
  std::optional<Error> last;
  for (const std::string& name : candidates) {
    auto backend = create(name);
    if (backend.has_value()) {
      return backend;
    }
    last = backend.error();
  }
  return failure(
      ErrorCode::not_found,
      last.has_value() ? last->message : std::string("no backend registered"));
}

}  // namespace ngui::gfx
