/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/look/look_registry.hpp>

#include <libngui/app_defs.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/look/be_look.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/flat_look.hpp>
#include <libngui/look/haiku_look.hpp>
#include <libngui/private/application_private.hpp>
#include <libngui/private/window_list.hpp>

#include <algorithm>
#include <expected>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace ngui::look {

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
         covered(need.affine_transform, caps.affine_transform) &&
         covered(need.path_clip, caps.path_clip) &&
         covered(need.bezier_paths, caps.bezier_paths) &&
         covered(need.concave_polygons, caps.concave_polygons) &&
         covered(need.radial_gradient, caps.radial_gradient) &&
         covered(need.conic_gradient, caps.conic_gradient) &&
         covered(need.blend_modes, caps.blend_modes) &&
         covered(need.offscreen_targets, caps.offscreen_targets) &&
         covered(need.blur_filter, caps.blur_filter) &&
         covered(need.linear_blending, caps.linear_blending);
}

LookRegistry& LookRegistry::get_default() {
  static LookRegistry registry;
  static const bool initialized = [] {
    // The built-in looks (18.6).
    (void)registry.add(std::string(fallback_id), create_be_look);
    (void)registry.add("haiku", create_haiku_look);
    (void)registry.add("flat", create_flat_look);
    const bool selected = registry.set_current(fallback_id).has_value();
    // from now on, changes reach the windows
    registry.tells_windows_ = true;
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
  const std::scoped_lock lock(lock_);
  return caps_;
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
  auto look = find(id, backend_caps());
  if (!look.has_value()) {
    return std::unexpected(look.error());
  }
  std::shared_ptr<const ControlLook> previous;
  bool changed = false;
  {
    const std::scoped_lock lock(current_lock_);
    previous = std::exchange(current_, std::move(*look));
    changed = previous != current_;
  }
  // 18.5, step 3: the windows lay out and draw anew (L11); the
  // application's colors follow the look's (18.10)
  if (tells_windows_ && changed) {
    ngui::details::apply_color_scheme();
    ngui::details::post_to_windows(msg_look_changed);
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

  const std::expected<void, Error> fallback = set_current(fallback_id);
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
