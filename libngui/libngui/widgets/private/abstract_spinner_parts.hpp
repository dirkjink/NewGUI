/*
 * Copyright 2004 DarkWyrm <darkwyrm@earthlink.net>
 * Copyright 2013 FeemanLou
 * Copyright 2014-2015 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/AbstractSpinner.cpp (commit
 * b1d497bb69), the part of AbstractSpinner that handles its buttons and its
 * text field: the declarations of AbstractSpinner::Button and
 * AbstractSpinner::Field (Haiku's SpinnerButton and SpinnerTextView), whose
 * members abstract_spinner_parts.cpp defines.
 *
 * The rest of the class is in abstract_spinner.cpp, whose header lists the
 * changes to the original; each is marked with "NewGUI:" in the code.
 *
 * Authors (Haiku):
 *      DarkWyrm, darkwyrm@earthlink.net
 *      FeemanLou
 *      John Scipione, jscipione@gmail.com
 */

#pragma once

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/message.hpp>
#include <libngui/message_runner.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/abstract_spinner.hpp>
#include <libngui/widgets/text_view.hpp>

#include <cstdint>
#include <memory>
#include <string_view>

namespace ngui::widgets {

namespace details {

enum class SpinnerDirection : std::uint8_t { increment, decrement };

}  // namespace details

// Haiku's SpinnerButton.
class AbstractSpinner::Button : public View {
 public:
  Button(gfx::Rect frame, std::string_view name,
         details::SpinnerDirection direction);
  void attached_to_window() override;
  void detached_from_window() override;
  void draw(look::DrawContext& context) override;
  void adopt_system_colors();
  void mouse_down(gfx::Point where) override;
  void mouse_moved(gfx::Point where, MouseTransit transit,
                   const Message* message) override;
  void mouse_up(gfx::Point where) override;
  void window_activated(bool active) override;
  void message_received(Message* message) override;
  [[nodiscard]] bool is_enabled() const;
  void set_enabled(bool enable);
  void get_accessible_info(accessibility::AccessibleInfo* info) const override;

 private:
  // Draws the stepper button of a look that has one (18.14).
  void draw_stepper(look::DrawContext& context, gfx::Rect& rect,
                    const look::ControlLook& stepper_look);

  // Draws the + or - of the plus_minus style in \a rect.
  void draw_plus_minus(look::DrawContext& context, gfx::Rect rect) const;

  details::SpinnerDirection spinner_direction_;
  AbstractSpinner* parent_ = nullptr;
  bool is_enabled_ = true;
  void end_press();

  bool is_mouse_down_ = false;
  bool is_mouse_over_ = false;
  std::unique_ptr<MessageRunner> repeater_;
};

// Haiku's SpinnerTextView.
class AbstractSpinner::Field : public TextView {
 public:
  Field(gfx::Rect rect, gfx::Rect text_rect);
  void attached_to_window() override;
  void detached_from_window() override;
  void key_down(std::string_view bytes) override;
  void make_focus(bool focus = true) override;
  void get_accessible_info(accessibility::AccessibleInfo* info) const override;

 private:
  AbstractSpinner* parent_ = nullptr;
};

}  // namespace ngui::widgets
