/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// One pass of the layout, and what hooks invalidated in vain while it ran.
// Internal.

#include <libngui/layout/layout_context.hpp>

#include <vector>

namespace ngui {
class View;
}  // namespace ngui

namespace ngui::layout {
class Layout;
}  // namespace ngui::layout

namespace ngui::layout::details {

// A view or layout that is laying out, or that waits for its turn in the pass,
// takes no invalidation: it is valid at the end of the pass, with sizes from
// before the change of the hook that invalidated it. The pass remembers it,
// and run_layout_passes() invalidates it again afterwards and lays out once
// more. What the hooks invalidate in that second pass is dropped, so that a
// hook that changes a size at every layout does not lay out for ever.
// A pass lives on the stack of the thread that lays out.
class LayoutPass {
 public:
  // With \a remembers false it is the second pass, which remembers nothing.
  explicit LayoutPass(bool remembers);
  ~LayoutPass();
  LayoutPass(const LayoutPass&) = delete;
  LayoutPass& operator=(const LayoutPass&) = delete;
  LayoutPass(LayoutPass&&) = delete;
  LayoutPass& operator=(LayoutPass&&) = delete;

  LayoutContext* context() { return &context_; }

  // Remembers that \a view or \a layout took no invalidation, if a pass that
  // it is part of runs.
  static void dropped(View& view);
  static void dropped(Layout& layout);
  // Forgets \a view or \a layout: it is being destroyed, or lays out anew.
  static void forget(const View* view);
  static void forget(const Layout* layout);

  // Invalidates what the pass remembered; false if that is nothing. Only
  // after the pass.
  bool invalidate_dropped();

 private:
  // The pass of this thread whose context is \a context.
  static LayoutPass* running(const LayoutContext* context);
  static const LayoutContext* context_of(const View* view);

  LayoutContext context_;
  LayoutPass* outer_;
  bool remembers_;
  // nullptr for one that was forgotten
  std::vector<View*> views_;
  std::vector<Layout*> layouts_;
};

// Calls \a lay_out(force, context) for one pass, and once more without force if
// hooks invalidated something in vain meanwhile. \a is_gone tells whether what
// is laid out was destroyed by a hook; it is asked after each step.
template <typename LayOut, typename IsGone>
void run_layout_passes(bool force, LayOut lay_out, IsGone is_gone) {
  {
    LayoutPass pass(true);
    lay_out(force, pass.context());
    if (is_gone() || !pass.invalidate_dropped() || is_gone()) {
      return;
    }
  }
  if (is_gone()) {
    return;
  }
  LayoutPass pass(false);
  lay_out(false, pass.context());
}

}  // namespace ngui::layout::details
