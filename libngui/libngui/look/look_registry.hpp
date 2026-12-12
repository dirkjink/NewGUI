/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <atomic>
#include <expected>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

#include <libngui/error.hpp>
#include <libngui/export.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/look/control_look.hpp>

namespace ngui::look {

/*! Whether a look with \a info runs on a backend with \a caps (rule L9).
    Levels C1 and C2 need the core profile only, which every backend
    implements completely, linear gradients included (R3); the conformance
    levels of 21.4 describe how far a backend is tested, not what it
    reports. Level Extended needs every capability set in
    LookInfo::extended_caps. */
LIBNGUI_EXPORT
bool is_compatible(const LookInfo& info, const gfx::extension::Caps& caps);

/*! The result of LookRegistry::select_at_start(). */
struct LookSelection {
  std::string id;      /*!< The look that is current now. */
  std::string warning; /*!< Why the setting was not used; empty if
                            it was. For the caller to log. */
};

/*! The result of LookRegistry::load_plugins(). */
struct LookPluginReport {
  std::vector<std::string> ids;      /*!< The looks registered, in order. */
  std::vector<std::string> warnings; /*!< The plugins refused and why, for the
                                          caller to log. */
};

/*! The looks a program can choose from, and the current one
    (specification 18.4, module M17a). Built-in looks and plugins register
    a factory; the registry makes each look once, when it is first needed,
    and keeps it, since looks are immutable (L4).

    current() is read atomically and may be called from any thread; a
    window takes a snapshot at the start of each layout and drawing cycle
    (L10). set_current() replaces it; the registry of the process then tells
    every window (msg_look_changed, 18.5, module M17b), and a window without a
    look of its own (Window::set_control_look()) lays out and draws anew.
*/
class LIBNGUI_EXPORT LookRegistry {
 public:
  /*! Makes a new look. */
  using Factory = std::function<std::shared_ptr<const ControlLook>()>;

  /*! The look chosen when the setting cannot be used: "be", level C1,
      runs on every backend (L9). */
  static constexpr std::string_view fallback_id = "be";

  /*! The name of the setting that names the look at start. */
  static constexpr std::string_view setting_name = "ngui.controlLook";

  LookRegistry() = default;
  /*!< Empty, for a backend with the core profile, without
       a current look. */

  LookRegistry(const LookRegistry&) = delete;
  /*!< Not copyable. */
  LookRegistry& operator=(const LookRegistry&) = delete;
  /*!< Not copyable. */

  static LookRegistry& get_default();
  /*!< The registry of the process, with the built-in looks
       and "be" as the current one. */

  bool add(std::string id, Factory factory);
  /*!< Adds a look; false if \a id is taken or empty or
       \a factory is empty. */
  std::vector<std::string> ids() const;
  /*!< All registered ids, in order of registration. */

  void set_backend_caps(const gfx::extension::Caps& caps);
  /*!< The capabilities of the active backend, for L9. */
  gfx::extension::Caps backend_caps() const;
  /*!< As set; the core profile by default. */

  std::vector<LookInfo> available() const;
  /*!< The looks compatible with backend_caps(). */
  std::vector<LookInfo> available(const gfx::extension::Caps& caps) const;
  /*!< The looks compatible with \a caps (L9). A look whose
       factory fails is left out. */

  std::expected<std::shared_ptr<const ControlLook>, Error> find(
      std::string_view id, const gfx::extension::Caps& caps) const;
  /*!< The look \a id for a backend with \a caps: not_found
       if it is not registered, not_supported if it is
       incompatible with \a caps (L9) or its factory fails or
       makes a look with another id. */
  std::shared_ptr<const ControlLook> current() const;
  /*!< The current look, atomically; nullptr until one is
       selected. */
  static std::shared_ptr<const ControlLook> default_look();
  /*!< The current look of get_default(), the BeOS look if none
       is selected: what windows take at the start of each
       layout and drawing cycle (L10). */
  std::expected<void, Error> set_current(std::string_view id);
  /*!< Makes \a id current: not_found if it is not
       registered, not_supported if it is incompatible with
       backend_caps() (L9) or its factory fails or makes a
       look with another id. The current look is unchanged
       on failure. In get_default(), a change is sent to every
       window as msg_look_changed (18.5). */
  std::expected<LookSelection, Error> select_at_start(std::string_view setting);
  /*!< The selection at start (18.4): the look named by
       the setting, fallback_id if it is empty. If that
       fails, fallback_id with a warning (L9). Fails only if
       the fallback fails as well. */

  std::expected<std::string, Error> load_plugin(
      const std::filesystem::path& file);
  /*!< Loads the look plugin \a file (18.6, made with
       LIBNGUI_LOOK_PLUGIN(); `dlopen`, under Windows
       `LoadLibrary`), makes its look and registers it;
       gives its id. The plugin stays loaded while its look
       lives. Fails with not_found if the file cannot be
       loaded, invalid_argument if it is no look plugin or
       its id is taken, not_supported if it was built
       otherwise (look_plugin_build_key()) or declines the
       interface version (L12). Plugins run with the rights
       of the program: load only what the program or its
       user chose. */
  LookPluginReport load_plugins(const std::filesystem::path& directory);
  /*!< load_plugin() for every shared library in
       \a directory (.so, under Windows .dll, under macOS
       .dylib or .so), in the order of their names, not in
       subdirectories. */

 private:
  struct LIBNGUI_EXPORT Entry {
    std::string id;
    Factory factory;
    std::shared_ptr<const ControlLook> look;
  };

  std::shared_ptr<const ControlLook> look(Entry& entry) const;

  mutable std::mutex lock_;
  mutable std::vector<Entry> entries_;
  gfx::extension::Caps caps_;
  // Not std::atomic<std::shared_ptr>: libc++ (Xcode's) does not have it.
  mutable std::mutex current_lock_;
  std::shared_ptr<const ControlLook> current_;
  bool tells_windows_ = false;
  // get_default(): set_current() sends msg_look_changed.
};

}  // namespace ngui::look
