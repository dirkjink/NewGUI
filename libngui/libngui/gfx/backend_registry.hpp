/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <expected>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

#include <libngui/error.hpp>
#include <libngui/export.hpp>
#include <libngui/gfx/extension/backend.hpp>

namespace ngui::gfx {

/*! The backends a program can choose from (specification 12, M11): each
    registered with a name and a priority. The default registry always has
    "dump" (DumpBackend) with priority 0; Skia and Blend2D register
    themselves with higher priorities when they are built in.
*/
class LIBNGUI_EXPORT BackendRegistry {
 public:
  /*! Creates a new backend. */
  using Factory = std::function<std::unique_ptr<extension::Backend>()>;

  BackendRegistry() = default;
  /*!< An empty registry; normally get_default() is used. */

  BackendRegistry(const BackendRegistry&) = delete;
  /*!< Not copyable. */
  BackendRegistry& operator=(const BackendRegistry&) = delete;
  /*!< Not copyable. */

  static BackendRegistry& get_default();
  /*!< The registry of the process, with "dump". */

  bool add(std::string name, int priority, Factory factory);
  /*!< Adds a backend; false if \a name is taken or empty or
       \a factory is empty. */
  std::vector<std::string> names() const;
  /*!< The registered names, highest priority first. */

  std::expected<std::unique_ptr<extension::Backend>, Error> create(
      std::string_view name) const;
  /*!< A new backend \a name; ErrorCode::not_found if there
       is none, ErrorCode::not_supported if its factory fails. */
  std::expected<std::unique_ptr<extension::Backend>, Error> create_preferred(
      std::string_view preferred) const;
  /*!< The backend \a preferred if it is registered (for a
       setting); without one, the backend the environment
       variable NGUI_BACKEND names if it is registered;
       otherwise the one with the highest priority. */

 private:
  struct LIBNGUI_EXPORT Entry {
    std::string name;
    int priority;
    Factory factory;
  };

  mutable std::mutex lock_;
  std::vector<Entry> entries_;
};

}  // namespace ngui::gfx
