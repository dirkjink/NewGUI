/*
 * Copyright 2001-2015, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief CheckBox: a box that is checked, not checked or partially checked.

#include <memory>
#include <optional>
#include <string_view>

#include <libngui/export.hpp>
#include <libngui/widgets/control.hpp>

namespace ngui::widgets {

/// A box that is checked or not, or partially (Haiku's BCheckBox). A click,
/// Enter or space moves to the next state: off to on, on to off, partially on
/// to on (or to off, see set_partial_state_to_off()).
///
/// Differences to Haiku: the mouse is always followed asynchronously; no icons
/// (W7); sizes are pixel counts, one more than Haiku's.
class LIBNGUI_EXPORT CheckBox : public Control {
 public:
  /// A check box at \a frame, at least as high as the font needs.
  CheckBox(gfx::Rect frame, std::string_view name, std::string_view label,
           std::unique_ptr<Message> message,
           ResizingMode resizing_mode = follow_left_top,
           ViewFlags flags = ViewFlag::will_draw | ViewFlag::navigable);
  /// A check box for a layout.
  CheckBox(std::string_view name, std::string_view label,
           std::unique_ptr<Message> message,
           ViewFlags flags = ViewFlag::will_draw | ViewFlag::navigable);
  /// A check box for a layout, without a name.
  CheckBox(std::string_view label, std::unique_ptr<Message> message = nullptr);

  /// The box and the label by the look.
  void draw(look::DrawContext& context) override;

  /// Enter and space move to the next state.
  void key_down(std::string_view bytes) override;
  /// NewGUI: when the look changes, a check box made with a frame takes the
  /// height its constructor gives it with the new look's font (specification
  /// 18.7).
  void message_received(Message* message) override;
  /// Outlines the box and follows the mouse.
  void mouse_down(gfx::Point where) override;
  /// Moves to the next state if released inside.
  void mouse_up(gfx::Point where) override;
  /// Outlined while the mouse is inside.
  void mouse_moved(gfx::Point where, MouseTransit transit,
                   const Message* drag_message) override;

  /// The box, the label spacing and the label.
  void get_preferred_size(float* width, float* height) override;
  /// The preferred size unless set explicitly.
  gfx::Size min_size() override;
  /// The preferred size unless set explicitly.
  gfx::Size max_size() override;
  /// The box, the label spacing and the label.
  gfx::Size preferred_size() override;
  /// Left, vertically centered.
  layout::Alignment layout_alignment() override;

  /// control_off, control_on or control_partially_on; other values are on.
  void set_value(std::int32_t value) override;

  /// Whether partially on goes to off (not on).
  [[nodiscard]] bool is_partial_state_to_off() const;
  /// Sets where partially on goes.
  void set_partial_state_to_off(bool partial_to_off);

  // Accessibility

  /// As Control's, with disabled ones made too (as in Haiku).
  std::expected<void, Error> set_icon(const gfx::Bitmap* bitmap,
                                      IconFlags flags = {}) override;

  /// Role check_box, checked when on, mixed when partly on.
  void get_accessible_info(accessibility::AccessibleInfo* info) const override;

 protected:
  /// Drops the cached preferred size.
  void layout_invalidated(bool descendants = false) override;

 private:
  [[nodiscard]] gfx::Rect check_box_frame(
      const text::FontHeight& font_height) const;
  [[nodiscard]] gfx::Rect check_box_frame() const;
  gfx::Size validate_preferred_size();
  [[nodiscard]] std::int32_t next_state() const;

  gfx::Size preferred_size_ = layout::unset_size;
  // the height the frame constructor was given
  std::optional<float> frame_height_;
  bool outlined_ = false;
  bool partial_to_off_ = false;
};

}  // namespace ngui::widgets
