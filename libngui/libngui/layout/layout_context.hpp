/*
 * Copyright 2006, Ingo Weinhold <bonefish@cs.tu-berlin.de>.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <vector>

#include <libngui/export.hpp>

namespace ngui::layout {

class LayoutContext;

/*! Learns when a layout pass ends (Haiku's BLayoutContextListener); layouts
    use it to drop what they computed for one pass. */
class LIBNGUI_EXPORT LayoutContextListener {
 public:
  LayoutContextListener();
  virtual ~LayoutContextListener();
  /*!< Does not remove itself from contexts; a listener
       must outlive the contexts it listens to. */

  virtual void layout_context_left(LayoutContext* context) = 0;
  /*!< \a context ends: the layout pass is over. */
};

/*! One layout pass (Haiku's BLayoutContext): made by View::layout(), given
    to every view and layout laid out in it, destroyed at its end. */
class LIBNGUI_EXPORT LayoutContext {
 public:
  LayoutContext();
  LayoutContext(const LayoutContext&) = delete;
  LayoutContext& operator=(const LayoutContext&) = delete;
  ~LayoutContext();
  /*!< Tells the listeners that the pass is over. */

  void add_listener(LayoutContextListener* listener);
  /*!< Adds \a listener; nullptr is ignored. */
  void remove_listener(LayoutContextListener* listener);
  /*!< Removes \a listener. */

 private:
  std::vector<LayoutContextListener*> listeners_;
};

}  // namespace ngui::layout
