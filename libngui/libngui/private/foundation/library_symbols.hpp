/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// The functions of a library opened with dlopen() (ADR-075): each is looked
// up by its name with dlsym() and set into its function pointer, a missing
// one as nullptr. POSIX only.

#include <libngui/private/foundation/function_symbol.hpp>

#include <dlfcn.h>

namespace ngui::details {

// Sets \a function to the function \a name of \a library, nullptr if the
// library has none; whether it has it.
template <typename Function>
bool bind_symbol(void* library, Function& function, const char* name) {
  void* symbol = dlsym(library, name);
  function = function_from_symbol<Function>(symbol);
  return symbol != nullptr;
}

// Binds the functions of one library one after the other, as
// bind(function, "name"), and keeps whether every one was there.
class SymbolBinder {
 public:
  explicit SymbolBinder(void* library) : library_(library) {}

  template <typename Function>
  void operator()(Function& function, const char* name) {
    complete_ = bind_symbol(library_, function, name) && complete_;
  }

  // Whether the library had every function bound so far.
  [[nodiscard]] bool complete() const { return complete_; }

 private:
  void* library_;
  bool complete_ = true;
};

}  // namespace ngui::details
