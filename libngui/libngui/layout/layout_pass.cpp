/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/layout/private/layout_pass.hpp>

#include <libngui/layout/layout.hpp>
#include <libngui/layout/layout_context.hpp>
#include <libngui/view.hpp>

#include <algorithm>
#include <cstddef>
#include <utility>
#include <vector>

namespace ngui::layout::details {

namespace {

// The innermost pass of this thread.
thread_local LayoutPass* innermost_pass = nullptr;

template <typename T>
void remember(std::vector<T*>& dropped, T* one) {
  if (std::ranges::find(dropped, one) == dropped.end()) {
    dropped.push_back(one);
  }
}

}  // namespace

LayoutPass::LayoutPass(bool remembers)
    : outer_(std::exchange(innermost_pass, this)), remembers_(remembers) {}

LayoutPass::~LayoutPass() { innermost_pass = outer_; }

LayoutPass* LayoutPass::running(const LayoutContext* context) {
  LayoutPass* pass = innermost_pass;
  while (pass != nullptr && &pass->context_ != context) {
    pass = pass->outer_;
  }
  return pass;
}

const LayoutContext* LayoutPass::context_of(const View* view) {
  while (view != nullptr && view->layout_context() == nullptr) {
    view = view->parent();
  }
  return view != nullptr ? view->layout_context() : nullptr;
}

void LayoutPass::dropped(View& view) {
  if (innermost_pass == nullptr) {
    return;
  }
  LayoutPass* pass = running(context_of(&view));
  if (pass != nullptr && pass->remembers_) {
    remember(pass->views_, &view);
  }
}

void LayoutPass::dropped(Layout& layout) {
  if (innermost_pass == nullptr) {
    return;
  }
  const Layout* nested = &layout;
  while (nested->layout_context() == nullptr && nested->layout() != nullptr) {
    nested = nested->layout();
  }
  const LayoutContext* context = nested->layout_context();
  LayoutPass* pass =
      running(context != nullptr ? context : context_of(layout.target_view()));
  if (pass != nullptr && pass->remembers_) {
    remember(pass->layouts_, &layout);
  }
}

void LayoutPass::forget(const View* view) {
  for (LayoutPass* pass = innermost_pass; pass != nullptr;
       pass = pass->outer_) {
    std::ranges::replace(pass->views_, view, nullptr);
  }
}

void LayoutPass::forget(const Layout* layout) {
  for (LayoutPass* pass = innermost_pass; pass != nullptr;
       pass = pass->outer_) {
    std::ranges::replace(pass->layouts_, layout, nullptr);
  }
}

bool LayoutPass::invalidate_dropped() {
  // layout_invalidated() is a hook: it may destroy others of them, which are
  // forgotten then; no pass has this context any more, so nothing is added
  bool any = false;
  for (std::size_t i = 0; i < layouts_.size(); i++) {
    if (Layout* const layout = layouts_[i]) {
      any = true;
      layout->invalidate_layout();
    }
  }
  for (std::size_t i = 0; i < views_.size(); i++) {
    if (View* const view = views_[i]) {
      any = true;
      view->invalidate_layout();
    }
  }
  return any;
}

}  // namespace ngui::layout::details
