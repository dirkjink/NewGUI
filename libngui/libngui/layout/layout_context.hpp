/*
 * Copyright 2006, Ingo Weinhold <bonefish@cs.tu-berlin.de>.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief LayoutContext: one layout pass, and the listeners that learn when it
/// ends.

#include <vector>

#include <libngui/export.hpp>

namespace ngui::layout {

class LayoutContext;

/// Learns when a layout pass ends (Haiku's BLayoutContextListener); layouts use
/// it to drop what they computed for one pass.
class LIBNGUI_EXPORT LayoutContextListener {
 public:
  LayoutContextListener();
  /// Does not remove itself from contexts; a listener must outlive the contexts
  /// it listens to.
  virtual ~LayoutContextListener();
  LayoutContextListener(const LayoutContextListener&) = delete;
  LayoutContextListener& operator=(const LayoutContextListener&) = delete;
  LayoutContextListener(LayoutContextListener&&) = delete;
  LayoutContextListener& operator=(LayoutContextListener&&) = delete;

  /// \a context ends: the layout pass is over.
  /// \param context The context that ends; it is being destroyed.
  virtual void layout_context_left(LayoutContext* context) = 0;
};

/// One layout pass (Haiku's BLayoutContext): made by View::layout(), given to
/// every view and layout laid out in it, destroyed at its end.
class LIBNGUI_EXPORT LayoutContext {
 public:
  LayoutContext();
  LayoutContext(const LayoutContext&) = delete;
  LayoutContext& operator=(const LayoutContext&) = delete;
  /// Tells the listeners that the pass is over.
  ~LayoutContext();
  LayoutContext(LayoutContext&&) = delete;
  LayoutContext& operator=(LayoutContext&&) = delete;

  /// Adds \a listener; nullptr is ignored.
  /// \param listener Told when the pass ends; not owned, must outlive the
  /// context. nullptr is ignored.
  void add_listener(LayoutContextListener* listener);
  /// Removes \a listener.
  /// \param listener A listener added before; an unknown one or nullptr is
  /// ignored.
  void remove_listener(LayoutContextListener* listener);

 private:
  std::vector<LayoutContextListener*> listeners_;
};

}  // namespace ngui::layout
