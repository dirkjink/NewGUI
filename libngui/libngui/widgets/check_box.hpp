/*
 * Copyright 2001-2015, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <memory>
#include <optional>
#include <string_view>

#include <libngui/export.hpp>
#include <libngui/widgets/control.hpp>

namespace ngui::widgets {

/*! A box that is checked or not, or partially (Haiku's BCheckBox). A click,
    Enter or space moves to the next state: off to on, on to off, partially
    on to on (or to off, see set_partial_state_to_off()).

    Differences to Haiku: the mouse is always followed asynchronously; no
    icons (W7); sizes are pixel counts, one more than Haiku's.
*/
class LIBNGUI_EXPORT CheckBox : public Control {
 public:
  CheckBox(gfx::Rect frame, std::string_view name, std::string_view label,
           std::unique_ptr<Message> message,
           ResizingMode resizing_mode = follow_left_top,
           ViewFlags flags = ViewFlag::will_draw | ViewFlag::navigable);
  /*!< A check box at \a frame, at least as high as the
       font needs. */
  CheckBox(std::string_view name, std::string_view label,
           std::unique_ptr<Message> message,
           ViewFlags flags = ViewFlag::will_draw | ViewFlag::navigable);
  /*!< A check box for a layout. */
  CheckBox(std::string_view label, std::unique_ptr<Message> message = nullptr);
  /*!< A check box for a layout, without a name. */
  ~CheckBox() override;
  /*!< Destroys the check box. */

  void draw(look::DrawContext& context) override;
  /*!< The box and the label by the look. */

  void key_down(std::string_view bytes) override;
  /*!< Enter and space move to the next state. */
  void message_received(Message* message) override;
  /*!< NewGUI: when the look changes, a check box made with
       a frame takes the height its constructor gives it
       with the new look's font (specification 18.7). */
  void mouse_down(gfx::Point where) override;
  /*!< Outlines the box and follows the mouse. */
  void mouse_up(gfx::Point where) override;
  /*!< Moves to the next state if released inside. */
  void mouse_moved(gfx::Point where, MouseTransit transit,
                   const Message* drag_message) override;
  /*!< Outlined while the mouse is inside. */

  void get_preferred_size(float* width, float* height) override;
  /*!< The box, the label spacing and the label. */
  gfx::Size min_size() override;
  /*!< The preferred size unless set explicitly. */
  gfx::Size max_size() override;
  /*!< The preferred size unless set explicitly. */
  gfx::Size preferred_size() override;
  /*!< The box, the label spacing and the label. */
  layout::Alignment layout_alignment() override;
  /*!< Left, vertically centered. */

  void set_value(std::int32_t value) override;
  /*!< control_off, control_on or control_partially_on;
       other values are on. */

  bool is_partial_state_to_off() const;
  /*!< Whether partially on goes to off (not on). */
  void set_partial_state_to_off(bool partial_to_off);
  /*!< Sets where partially on goes. */

  // Accessibility

  std::expected<void, Error> set_icon(const gfx::Bitmap* bitmap,
                                      IconFlags flags = {}) override;
  /*!< As Control's, with disabled ones made
       too (as in Haiku). */

  void get_accessible_info(accessibility::AccessibleInfo* info) const override;
  /*!< Role check_box, checked when on, mixed when partly on. */

 protected:
  void layout_invalidated(bool descendants = false) override;
  /*!< Drops the cached preferred size. */

 private:
  gfx::Rect check_box_frame(const text::FontHeight& font_height) const;
  gfx::Rect check_box_frame() const;
  gfx::Size validate_preferred_size();
  std::int32_t next_state() const;

  gfx::Size preferred_size_ = layout::unset_size;
  // the height the frame constructor was given
  std::optional<float> frame_height_;
  bool outlined_ = false;
  bool partial_to_off_ = false;
};

}  // namespace ngui::widgets
