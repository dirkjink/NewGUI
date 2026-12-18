/*
 * Copyright 2006, Ingo Weinhold <bonefish@cs.tu-berlin.de>.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/LayoutContext.cpp (commit
 * b1d497bb69). BList became std::vector.
 */

#include <libngui/layout/layout_context.hpp>

#include <algorithm>

namespace ngui::layout {

// constructor
LayoutContextListener::LayoutContextListener() = default;

// destructor
LayoutContextListener::~LayoutContextListener() = default;

// #pragma mark -

// constructor
LayoutContext::LayoutContext() = default;

// destructor
LayoutContext::~LayoutContext() {
  // notify the listeners
  for (LayoutContextListener* listener : listeners_) {
    listener->layout_context_left(this);
  }
}

// AddListener
void LayoutContext::add_listener(LayoutContextListener* listener) {
  if (listener != nullptr) {
    listeners_.push_back(listener);
  }
}

// remove_listener
void LayoutContext::remove_listener(LayoutContextListener* listener) {
  if (listener != nullptr) {
    const auto found = std::ranges::find(listeners_, listener);
    if (found != listeners_.end()) {
      listeners_.erase(found);
    }
  }
}

}  // namespace ngui::layout
