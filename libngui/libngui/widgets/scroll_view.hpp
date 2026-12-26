// SPDX-FileCopyrightText: 2004-2015 Haiku, Inc. All rights reserved.
// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

/// \file
/// \brief ScrollView: a target view with a border and scroll bars.

#include <libngui/error.hpp>
#include <libngui/export.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/view.hpp>

#include <expected>
#include <memory>
#include <string_view>

namespace ngui::widgets {

class ScrollBar;

/// A target view with a border and a horizontal and/or vertical scroll bar that
/// scroll it (Haiku's BScrollView). At a frame, it is as large as the target's
/// frame plus the bars and the border; for a layout, it lays out the target in
/// the room left by them. A target that supports the layout and is not
/// scroll_view_aware gets ranges, steps and proportions of its bars from its
/// preferred size whenever the scroll view is resized.
///
/// Differences to Haiku: it owns its target (set_target() gives the old one
/// back); there is no resize knob of a document window to leave room for;
/// set_target() makes the target as large as the room for it (Haiku: one pixel
/// smaller, until the next layout). Sizes are pixel counts, one more than
/// Haiku's.
///
/// The target is a child and may also leave as one, with remove_child() or
/// remove_self(): the scroll view then has no target, its bars scroll nothing
/// and the view is told so (View::targeted_by_scroll_view(nullptr)). The
/// scroll bars are parts of the scroll view and must stay its children
/// (View::remove_child()).
class LIBNGUI_EXPORT ScrollView : public View {
 public:
  /// A scroll view around \a target (may be nullptr), its frame computed from
  /// the target's.
  /// \param name Its name, as find_view() and scripting look it up.
  /// \param target The view to scroll, taken over by the scroll view. nullptr
  /// for none.
  /// \param resizing_mode How it follows its parent's size (resizing_mode()).
  /// \param flags What it asks of its window (flags()).
  /// \param horizontal true for a horizontal scroll bar.
  /// \param vertical true for a vertical scroll bar.
  /// \param border The style of the border around the target and the bars.
  ScrollView(std::string_view name, std::unique_ptr<View> target,
             ResizingMode resizing_mode = follow_left_top, ViewFlags flags = {},
             bool horizontal = false, bool vertical = false,
             BorderStyle border = BorderStyle::fancy);
  /// A scroll view for a layout.
  /// \param name Its name, as find_view() and scripting look it up.
  /// \param target The view to scroll, taken over by the scroll view. nullptr
  /// for none.
  /// \param flags What it asks of its window (flags()).
  /// \param horizontal true for a horizontal scroll bar.
  /// \param vertical true for a vertical scroll bar.
  /// \param border The style of the border around the target and the bars.
  ScrollView(std::string_view name, std::unique_ptr<View> target,
             ViewFlags flags, bool horizontal, bool vertical,
             BorderStyle border = BorderStyle::fancy);

  /// The frame around the target and the bars.
  /// \param context The canvas, look and environment to draw with, valid for
  /// this call only.
  void draw(look::DrawContext& context) override;
  /// Sets up the bars for a target that supports the layout.
  /// \param width The frame's new width, in logical pixels.
  /// \param height The frame's new height, in logical pixels.
  void frame_resized(float width, float height) override;
  /// Draws a highlighted border anew.
  /// \param active true if the window became active, false if inactive.
  void window_activated(bool active) override;
  /// NewGUI: lays the bars over the target if the window's look has them so
  /// (18.15).
  void all_attached() override;
  /// NewGUI: msg_look_changed lays the bars over the target or beside it again
  /// (18.15).
  /// \param message The message to handle; owned by the looper, not nullptr.
  void message_received(Message* message) override;

  /// preferred_size().
  /// \param width Receives the preferred width, in logical pixels; may be
  /// nullptr.
  /// \param height Receives the preferred height, in logical pixels; may be
  /// nullptr.
  void get_preferred_size(float* width, float* height) override;
  /// Only in a window, as in Haiku.
  void resize_to_preferred() override;

  /// The target's (or 17 × 17) plus bars and border.
  /// \return The minimum size, in logical pixels.
  gfx::Size min_size() override;
  /// The target's (or unlimited) plus bars and border.
  /// \return The maximum size, in logical pixels.
  gfx::Size max_size() override;
  /// The target's (or 33 × 33) plus bars and border.
  /// \return The preferred size, in logical pixels.
  gfx::Size preferred_size() override;

  /// Its horizontal or vertical scroll bar, or nullptr.
  /// \param direction horizontal or vertical: which of the bars.
  /// \return The scroll bar, a child owned by the scroll view, which must stay
  /// one (View::remove_child()); nullptr if it has no bar in that direction.
  // The bars it owns; View's are those that scroll the view itself.
  // NOLINTNEXTLINE(bugprone-derived-method-shadowing-base-method)
  [[nodiscard]] widgets::ScrollBar* scroll_bar(layout::Orientation direction);
  /// As above, for a view that is only read (ADR-162).
  /// \param direction horizontal or vertical: which of the bars.
  /// \return The scroll bar, a child owned by the scroll view, which must stay
  /// one (View::remove_child()); nullptr if it has no bar in that direction.
  // As above.
  // NOLINTNEXTLINE(bugprone-derived-method-shadowing-base-method)
  [[nodiscard]] const widgets::ScrollBar* scroll_bar(
      layout::Orientation direction) const;

  /// Fancy, plain or no border.
  /// \param border The new border style.
  virtual void set_border(BorderStyle border);
  /// The border style.
  /// \return The border style.
  [[nodiscard]] BorderStyle border() const;

  /// Which sides have a border (only for a layout).
  /// \param borders The sides that get a border; ignored unless the scroll view
  /// supports the layout.
  void set_borders(look::BorderFlags borders);
  /// Which sides have a border.
  /// \return The sides with a border; all sides by default.
  [[nodiscard]] look::BorderFlags borders() const;

  /// Draws the border as focused; not_supported unless it is fancy.
  /// \param highlight true to draw the border (and the bars' borders) as
  /// focused, false to draw it normally.
  /// \return Nothing on success; ErrorCode::not_supported if \a highlight
  /// changes the state and the border is not fancy.
  [[nodiscard]] virtual std::expected<void, Error> set_border_highlighted(
      bool highlight);
  /// Whether the border is highlighted.
  /// \return true if the border is drawn as focused, false otherwise.
  [[nodiscard]] bool is_border_highlighted() const;

  /// A new target (may be nullptr) in the room for it; gives the old one back.
  /// \param target The new view to scroll, taken over by the scroll view.
  /// nullptr for none.
  /// \return The old target, now owned by the caller; nullptr if there was none
  /// or \a target is the current target.
  [[nodiscard]] std::unique_ptr<View> set_target(std::unique_ptr<View> target);
  /// The target, or nullptr.
  /// \return The target, a child owned by the scroll view, valid until
  /// set_target() replaces it or it is taken out as a child; nullptr if there
  /// is none.
  [[nodiscard]] View* target();
  /// As above, for a view that is only read (ADR-162).
  /// \return The target, a child owned by the scroll view, valid until
  /// set_target() replaces it or it is taken out as a child; nullptr if there
  /// is none.
  [[nodiscard]] const View* target() const;

  /// As View's; a target that left through remove_child() or remove_self()
  /// is noticed here and is the target no longer.
  /// \param descendants Whether the descendants' layouts are invalidated too.
  void invalidate_layout(bool descendants = false) override;

  // Accessibility

  /// Role scroll_view.
  /// \param info Receives the description; nothing happens for nullptr.
  void get_accessible_info(accessibility::AccessibleInfo* info) const override;

 protected:
  /// Nothing to drop.
  /// \param descendants Whether the descendants' layouts are invalidated too;
  /// ignored.
  void layout_invalidated(bool descendants) override;
  /// The target in the room left by the bars, the bars along its sides.
  void do_layout() override;

 private:
  void init(std::unique_ptr<View> target, bool horizontal, bool vertical);
  void release_target();
  void update_overlay();
  [[nodiscard]] gfx::Rect target_frame(bool overlay) const;

  View* target_ = nullptr;
  widgets::ScrollBar* horizontal_scroll_bar_ = nullptr;
  widgets::ScrollBar* vertical_scroll_bar_ = nullptr;
  BorderStyle border_;
  look::BorderFlags borders_ = look::all_borders;
  bool highlighted_ = false;
  // the bars lie over the target (18.15)
  bool overlay_ = false;
};

}  // namespace ngui::widgets
