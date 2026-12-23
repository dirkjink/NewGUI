/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief LookRegistry: the looks a program can choose from.

#include <libngui/error.hpp>
#include <libngui/export.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/look/control_look.hpp>

#include <atomic>
#include <expected>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ngui::look {

/// Whether a look with \a info runs on a backend with \a caps (rule L9). The
/// levels ConformanceLevel::c1 and ConformanceLevel::c2 need the core profile
/// only, which every backend implements completely, linear gradients included
/// (R3); the conformance levels of 21.4 describe how far a backend is tested,
/// not what it reports. ConformanceLevel::extended needs every capability set
/// in LookInfo::extended_caps.
/// \param info The look's description, with its level and extended
/// capabilities.
/// \param caps The backend's capabilities.
/// \return true if the look can run on the backend, false otherwise.
[[nodiscard]] LIBNGUI_EXPORT bool is_compatible(
    const LookInfo& info, const gfx::extension::Caps& caps);

/// The result of LookRegistry::select_at_start().
struct LookSelection {
  std::string id;  ///< The look that is current now.
  /// Why the setting was not used; empty if it was. For the caller to log.
  std::string warning;
};

/// The result of LookRegistry::load_plugins().
struct LookPluginReport {
  std::vector<std::string> ids;  ///< The looks registered, in order.
  /// The plugins refused and why, for the caller to log.
  std::vector<std::string> warnings;
};

/// The looks a program can choose from, and the current one (specification
/// 18.4). Built-in looks and plugins register a factory; the registry makes
/// each look once, when it is first needed, and keeps it, since looks are
/// immutable (L4). A factory whose look is refused is called again
/// the next time the look is needed (add()).
///
/// Thread-safe (\ref threads). Every member but current() and default_look()
/// takes the registry's lock and may therefore wait while another thread's
/// call runs a look's factory, which the registry calls with that lock held
/// (add(), ids(), backend_caps() as well as the members that find or list
/// looks). current() does not: it copies the shared pointer under a lock of
/// its own, held for that copy only (it is not lock-free). A window
/// takes a snapshot with it at the start of each layout and drawing cycle
/// (L10).
/// set_current() replaces it; the registry of the process then tells every
/// window (msg_look_changed, 18.5), and a window without a look of its own
/// (Window::set_control_look()) lays out and draws anew.
class LIBNGUI_EXPORT LookRegistry {
 public:
  /// Makes a new look.
  using Factory = std::function<std::shared_ptr<const ControlLook>()>;

  /// The look chosen when the setting cannot be used: "be", level C1, runs on
  /// every backend (L9).
  static constexpr std::string_view fallback_id = "be";

  /// The name of the setting that names the look at start.
  static constexpr std::string_view setting_name = "ngui.controlLook";

  /// Empty, without a current look; which looks fit is asked of the preferred
  /// backend.
  LookRegistry() = default;

  /// Not copyable.
  LookRegistry(const LookRegistry&) = delete;
  /// Not copyable.
  LookRegistry& operator=(const LookRegistry&) = delete;
  LookRegistry(LookRegistry&&) = delete;
  LookRegistry& operator=(LookRegistry&&) = delete;
  ~LookRegistry() = default;

  /// The registry of the process, with the built-in looks and "be" as the
  /// current one.
  /// \return The process-wide registry, which lives until the process ends.
  [[nodiscard]] static LookRegistry& get_default();

  /// Adds a look.
  /// \param id The look's id, not empty and not yet registered.
  /// \param factory Makes the look when it is first needed; not empty. The
  /// registry calls it while it holds its lock: it must not call into this
  /// registry. A look it returns is kept; nullptr, or a look whose
  /// LookInfo::id is not \a id, is refused and not remembered, so every later
  /// available(), find() and set_current() calls the factory again.
  /// \return Nothing if the look was registered; ErrorCode::invalid_argument
  /// if \a id or \a factory is empty, ErrorCode::already_exists if \a id is
  /// taken.
  [[nodiscard]] std::expected<void, Error> add(std::string id, Factory factory);
  /// All registered ids, in order of registration. Not names(), as
  /// BackendRegistry and PlatformRegistry have: a look is known by its id
  /// (add(), set_current(), LookInfo::id), and looks have no priority to
  /// order them by (API consistency analysis 2026-12-16T15-02-14, finding 80).
  /// \return The ids, built-in looks and plugins alike; empty if none are
  /// registered.
  [[nodiscard]] std::vector<std::string> ids() const;

  /// The capabilities to check looks against (L9) in place of those
  /// backend_caps() finds, for a program that draws with a backend of its own
  /// (Window::use_backend()) and for tests.
  /// \param caps The capabilities that backend reports.
  void set_backend_caps(const gfx::extension::Caps& caps);
  /// As set; until then the capabilities of the backend the windows draw with,
  /// which is made for the question: the preferred one of
  /// gfx::BackendRegistry::get_default().
  /// \return The capabilities; the core profile if none were set and no
  /// backend can be made.
  [[nodiscard]] gfx::extension::Caps backend_caps() const;

  /// The looks compatible with backend_caps().
  /// \return The looks' descriptions, in order of registration; looks whose
  /// factory fails are left out.
  [[nodiscard]] std::vector<LookInfo> available() const;
  /// The looks compatible with \a caps (L9). A look whose factory fails is left
  /// out.
  /// \param caps The backend's capabilities to check against.
  /// \return The looks' descriptions, in order of registration.
  [[nodiscard]] std::vector<LookInfo> available(
      const gfx::extension::Caps& caps) const;

  /// The look \a id for a backend with \a caps: not_found if it is not
  /// registered, not_supported if it is incompatible with \a caps (L9) or its
  /// factory fails or makes a look with another id.
  /// \param id The look's id.
  /// \param caps The capabilities of the backend the look must run on.
  /// \return The look, made once and shared; ErrorCode::not_found or
  /// ErrorCode::not_supported as described.
  [[nodiscard]] std::expected<std::shared_ptr<const ControlLook>, Error> find(
      std::string_view id, const gfx::extension::Caps& caps) const;
  /// The current look; nullptr until one is selected. The pointer is copied
  /// under a lock held for that copy only (not lock-free).
  /// \return The current look, shared; nullptr until one is selected.
  [[nodiscard]] std::shared_ptr<const ControlLook> current() const;
  /// The current look of get_default(), the BeOS look if none is selected: what
  /// windows take at the start of each layout and drawing cycle (L10).
  /// \return The current look of get_default(), or the BeOS look; never
  /// nullptr.
  [[nodiscard]] static std::shared_ptr<const ControlLook> default_look();
  /// Makes \a id current: not_found if it is not registered, not_supported if
  /// it is incompatible with backend_caps() (L9) or its factory fails or makes
  /// a look with another id. The current look is unchanged on failure. In
  /// get_default(), a change is sent to every window as msg_look_changed
  /// (18.5).
  /// \param id The id of a registered look.
  /// \return Nothing on success; ErrorCode::not_found or
  /// ErrorCode::not_supported as described.
  [[nodiscard]] std::expected<void, Error> set_current(std::string_view id);
  /// The selection at start (18.4): the look named by the setting, fallback_id
  /// if it is empty. If that fails, fallback_id with a warning (L9). Fails only
  /// if the fallback fails as well.
  /// \param setting The value of the setting #setting_name; empty for
  /// #fallback_id.
  /// \return The look made current, with a warning if it is the fallback
  /// instead of \a setting; the fallback's error if it cannot be made current
  /// either.
  [[nodiscard]] std::expected<LookSelection, Error> select_at_start(
      std::string_view setting);

  /// Loads the look plugin \a file (18.6, made with
  /// LIBNGUI_LOOK_PLUGIN(); `dlopen`, under Windows
  /// `LoadLibrary`), makes its look and registers it;
  /// gives its id. The plugin stays loaded while its look
  /// lives. Fails with io_error if the file cannot be
  /// loaded, invalid_argument if it is no look plugin or
  /// its id is empty, already_exists if its id is taken,
  /// not_supported if it was built otherwise
  /// (look_plugin_build_key()) or declines the interface
  /// version (L12). Plugins run with the rights of the
  /// program: load only what the program or its user chose.
  /// \param file The path of the plugin's shared library.
  /// \return The id of the look registered; ErrorCode::io_error,
  /// ErrorCode::invalid_argument, ErrorCode::already_exists or
  /// ErrorCode::not_supported as described.
  [[nodiscard]] std::expected<std::string, Error> load_plugin(
      const std::filesystem::path& file);
  /// load_plugin() for every shared library in \a directory (.so, under Windows
  /// .dll, under macOS .dylib or .so), in the order of their names, not in
  /// subdirectories.
  /// \param directory The directory to search.
  /// \return The ids registered and a warning per plugin refused; a warning
  /// also if \a directory cannot be read.
  [[nodiscard]] LookPluginReport load_plugins(
      const std::filesystem::path& directory);

 private:
  struct LIBNGUI_EXPORT Entry {
    std::string id;
    Factory factory;
    std::shared_ptr<const ControlLook> look;
  };

  [[nodiscard]] static std::shared_ptr<const ControlLook> look(Entry& entry);
  // set_current() for a backend with \a caps
  [[nodiscard]] std::expected<void, Error> select(
      std::string_view id, const gfx::extension::Caps& caps);

  mutable std::mutex lock_;
  mutable std::vector<Entry> entries_;
  // as set; nullopt: the preferred backend's
  std::optional<gfx::extension::Caps> caps_;
  // Workaround (libc++ without __cpp_lib_atomic_shared_ptr, Xcode's): a lock
  // and a pointer, not std::atomic<std::shared_ptr>, which that libc++ does
  // not have. It can go once the oldest libc++ of the matrix (Xcode 16's)
  // defines __cpp_lib_atomic_shared_ptr; no LLVM release did by 2026-12-22
  // (CONVENTION.md, N1).
  mutable std::mutex current_lock_;
  std::shared_ptr<const ControlLook> current_;
  // get_default(): set_current() tells the text system the fonts of the roles
  // and the windows that the look changed.
  bool is_default_ = false;
};

}  // namespace ngui::look
