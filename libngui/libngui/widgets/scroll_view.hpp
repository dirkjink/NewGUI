/*
 * Copyright 2004-2015, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <expected>
#include <memory>
#include <string_view>

#include <libngui/error.hpp>
#include <libngui/export.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/view.hpp>

namespace ngui::widgets {

class ScrollBar;

/*! A target view with a border and a horizontal and/or vertical scroll bar
    that scroll it (Haiku's BScrollView). At a frame, it is as large as the
    target's frame plus the bars and the border; for a layout, it lays out
    the target in the room left by them. A target that supports the layout
    and is not ScrollViewAware gets ranges, steps and proportions of its
    bars from its preferred size whenever the scroll view is resized.

    Differences to Haiku: it owns its target (set_target() gives the old one
    back); there is no resize knob of a document window to leave room for;
    set_target() makes the target as large as the room for it (Haiku: one
    pixel smaller, until the next layout). Sizes are pixel counts, one more
    than Haiku's.
*/
class NGUI_EXPORT ScrollView : public BView {
 public:
  ScrollView(std::string_view name, std::unique_ptr<BView> target,
             BResizingMode resizing_mode = kFollowLeftTop,
             BViewFlags flags = {}, bool horizontal = false,
             bool vertical = false, BBorderStyle border = BBorderStyle::Fancy);
  /*!< A scroll view around \a target (may be nullptr),
       its frame computed from the target's. */
  ScrollView(std::string_view name, std::unique_ptr<BView> target,
             BViewFlags flags, bool horizontal, bool vertical,
             BBorderStyle border = BBorderStyle::Fancy);
  /*!< A scroll view for a layout. */
  ~ScrollView() override;
  /*!< Destroys it with its target and scroll bars. */

  void Draw(look::DrawContext& context) override;
  /*!< The frame around the target and the bars. */
  void FrameResized(float width, float height) override;
  /*!< Sets up the bars for a target that supports the
       layout. */
  void WindowActivated(bool active) override;
  /*!< Draws a highlighted border anew. */
  void AllAttached() override;
  /*!< NewGUI: lays the bars over the target if the
       window's look has them so (18.15). */
  void message_received(Message* message) override;
  /*!< NewGUI: msg_look_changed lays the bars over the target
       or beside it again (18.15). */

  void GetPreferredSize(float* width, float* height) override;
  /*!< PreferredSize(). */
  void ResizeToPreferred() override;
  /*!< Only in a window, as in Haiku. */

  gfx::Size MinSize() override;
  /*!< The target's (or 17 × 17) plus bars and border. */
  gfx::Size MaxSize() override;
  /*!< The target's (or unlimited) plus bars and border. */
  gfx::Size PreferredSize() override;
  /*!< The target's (or 33 × 33) plus bars and border. */

  widgets::ScrollBar* ScrollBar(BOrientation direction) const;
  /*!< Its horizontal or vertical scroll bar, or nullptr. */

  virtual void set_border(BBorderStyle border);
  /*!< Fancy, plain or no border. */
  BBorderStyle border() const;
  /*!< The border style. */

  void set_borders(look::BorderFlags borders);
  /*!< Which sides have a border (only for a layout). */
  look::BorderFlags borders() const;
  /*!< Which sides have a border. */

  virtual std::expected<void, Error> set_border_highlighted(bool highlight);
  /*!< Draws the border as focused; not_supported unless it
       is fancy. */
  bool is_border_highlighted() const;
  /*!< Whether the border is highlighted. */

  std::unique_ptr<BView> set_target(std::unique_ptr<BView> target);
  /*!< A new target (may be nullptr) in the room for it;
       gives the old one back. */
  BView* target() const;
  /*!< The target, or nullptr. */

  // Accessibility

  void GetAccessibleInfo(accessibility::AccessibleInfo* info) const override;
  /*!< Role scroll_view. */

 protected:
  void LayoutInvalidated(bool descendants) override;
  /*!< Nothing to drop. */
  void DoLayout() override;
  /*!< The target in the room left by the bars, the bars
       along its sides. */

 private:
  void init(std::unique_ptr<BView> target, bool horizontal, bool vertical);
  void update_overlay();
  gfx::Rect target_frame(bool overlay) const;

  BView* target_ = nullptr;
  widgets::ScrollBar* horizontal_scroll_bar_ = nullptr;
  widgets::ScrollBar* vertical_scroll_bar_ = nullptr;
  BBorderStyle border_;
  look::BorderFlags borders_ = look::all_borders;
  bool highlighted_ = false;
  bool overlay_ = false;
  // the bars lie over the target (18.15)
};

}  // namespace ngui::widgets
