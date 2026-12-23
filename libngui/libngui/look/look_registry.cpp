/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/look/look_registry.hpp>

#include <libngui/error.hpp>
#include <libngui/gfx/backend_registry.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/look/be_look.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/flat_look.hpp>
#include <libngui/look/haiku_look.hpp>
#include <libngui/look/private/appearance_listener.hpp>
#include <libngui/text/private/role_fonts.hpp>

#include <algorithm>
#include <expected>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace ngui::look {

namespace {

text::details::RoleFont to_role_font(const LookFont& font) {
  return {.family = std::string(font.family), .style = std::string(font.style)};
}

}  // namespace

bool is_compatible(const LookInfo& info, const gfx::extension::Caps& caps) {
  if (!caps.core) {
    return false;
  }
  if (info.required != ConformanceLevel::extended) {
    return true;
  }
  const gfx::extension::Caps& need = info.extended_caps;
  const auto covered = [](bool needed, bool offered) {
    return !needed || offered;
  };
  return covered(need.gpu_surfaces, caps.gpu_surfaces) &&
         covered(need.bezier_paths, caps.bezier_paths) &&
         covered(need.concave_polygons, caps.concave_polygons) &&
         covered(need.linear_blending, caps.linear_blending);
}

LookRegistry& LookRegistry::get_default() {
  static LookRegistry registry;
  static const bool initialized = [] {
    // The built-in looks (18.6).
    (void)registry.add(std::string(fallback_id), create_be_look);
    (void)registry.add("haiku", create_haiku_look);
    (void)registry.add("flat", create_flat_look);
    // the fallback needs the core profile only: no backend is made for it
    const bool selected =
        registry.select(fallback_id, gfx::extension::Caps{}).has_value();
    // from now on, changes reach the text system and the windows
    registry.is_default_ = true;
    return selected;
  }();
  (void)initialized;
  return registry;
}

std::expected<void, Error> LookRegistry::add(std::string id, Factory factory) {
  if (id.empty() || !factory) {
    return failure(ErrorCode::invalid_argument, "an empty id or factory");
  }
  const std::scoped_lock lock(lock_);
  const bool taken = std::ranges::any_of(
      entries_, [&](const Entry& entry) { return entry.id == id; });
  if (taken) {
    return failure(ErrorCode::already_exists,
                   "the look \"" + id + "\" is registered");
  }
  entries_.push_back({std::move(id), std::move(factory), nullptr});
  return {};
}

std::vector<std::string> LookRegistry::ids() const {
  const std::scoped_lock lock(lock_);
  std::vector<std::string> ids;
  ids.reserve(entries_.size());
  for (const Entry& entry : entries_) {
    ids.push_back(entry.id);
  }
  return ids;
}

void LookRegistry::set_backend_caps(const gfx::extension::Caps& caps) {
  const std::scoped_lock lock(lock_);
  caps_ = caps;
}

gfx::extension::Caps LookRegistry::backend_caps() const {
  {
    const std::scoped_lock lock(lock_);
    if (caps_.has_value()) {
      return *caps_;
    }
  }
  // Outside the lock: a backend's factory may take long.
  const auto backend = gfx::BackendRegistry::get_default().create_preferred({});
  return backend.has_value() ? (*backend)->capabilities()
                             : gfx::extension::Caps{};
}

std::shared_ptr<const ControlLook> LookRegistry::look(Entry& entry) {
  // Called with lock_ held. A look whose info().id is not its registered
  // id is refused, so that available() and current() agree.
  if (entry.look == nullptr) {
    std::shared_ptr<const ControlLook> made = entry.factory();
    if (made == nullptr || made->info().id != entry.id) {
      return nullptr;
    }
    entry.look = std::move(made);
  }
  return entry.look;
}

std::vector<LookInfo> LookRegistry::available() const {
  return available(backend_caps());
}

std::vector<LookInfo> LookRegistry::available(
    const gfx::extension::Caps& caps) const {
  const std::scoped_lock lock(lock_);
  std::vector<LookInfo> found;
  for (Entry& entry : entries_) {
    const std::shared_ptr<const ControlLook> made = look(entry);
    if (made != nullptr && is_compatible(made->info(), caps)) {
      found.push_back(made->info());
    }
  }
  return found;
}

std::shared_ptr<const ControlLook> LookRegistry::current() const {
  const std::scoped_lock lock(current_lock_);
  return current_;
}

std::shared_ptr<const ControlLook> LookRegistry::default_look() {
  static const std::shared_ptr<const ControlLook> fallback = create_be_look();
  const std::shared_ptr<const ControlLook> chosen = get_default().current();
  return chosen ? chosen : fallback;
}

std::expected<std::shared_ptr<const ControlLook>, Error> LookRegistry::find(
    std::string_view id, const gfx::extension::Caps& caps) const {
  const std::scoped_lock lock(lock_);
  const auto entry = std::ranges::find_if(
      entries_, [&](const Entry& candidate) { return candidate.id == id; });
  if (entry == entries_.end()) {
    return failure(ErrorCode::not_found, "no look \"" + std::string(id) + "\"");
  }
  std::shared_ptr<const ControlLook> made = look(*entry);
  if (made == nullptr) {
    return failure(ErrorCode::not_supported,
                   "the look \"" + std::string(id) + "\" cannot be made");
  }
  if (!is_compatible(made->info(), caps)) {
    return failure(ErrorCode::not_supported,
                   "the look \"" + std::string(id) +
                       "\" needs capabilities the backend does not have");
  }
  return made;
}

std::expected<void, Error> LookRegistry::set_current(std::string_view id) {
  return select(id, backend_caps());
}

std::expected<void, Error> LookRegistry::select(
    std::string_view id, const gfx::extension::Caps& caps) {
  auto look = find(id, caps);
  if (!look.has_value()) {
    return std::unexpected(look.error());
  }
  std::shared_ptr<const ControlLook> previous;
  bool changed = false;
  {
    const std::scoped_lock lock(current_lock_);
    previous = std::exchange(current_, std::move(*look));
    changed = previous != current_;
    // under the lock, so that the fonts are those of the look set last
    if (is_default_ && changed) {
      const LookFonts fonts = current_->info().fonts;
      text::details::set_role_fonts({.plain = to_role_font(fonts.plain),
                                     .bold = to_role_font(fonts.bold),
                                     .fixed = to_role_font(fonts.fixed)});
    }
  }
  // 18.5, step 3: the windows lay out and draw anew (L11); the
  // application's colors follow the look's (18.10)
  if (is_default_ && changed) {
    details::tell_look_changed();
  }
  return {};
}

std::expected<LookSelection, Error> LookRegistry::select_at_start(
    std::string_view setting) {
  const std::string_view wanted = setting.empty() ? fallback_id : setting;
  const std::expected<void, Error> selected = set_current(wanted);
  if (selected.has_value()) {
    return LookSelection{.id = std::string(wanted), .warning = {}};
  }

  const std::expected<void, Error> fallback =
      select(fallback_id, gfx::extension::Caps{});
  if (!fallback.has_value()) {
    return std::unexpected(fallback.error());
  }
  return LookSelection{
      .id = std::string(fallback_id),
      .warning = std::string(setting_name) + " = \"" + std::string(wanted) +
                 "\": " + selected.error().message + "; using \"" +
                 std::string(fallback_id) + "\""};
}

}  // namespace ngui::look
