// SPDX-FileCopyrightText: 2004 DarkWyrm <darkwyrm@earthlink.net>
// SPDX-FileCopyrightText: 2013 FeemanLou
// SPDX-FileCopyrightText: 2014-2015 Haiku, Inc. All rights reserved.
// SPDX-FileCopyrightText: 2026 The NewGUI Authors
// SPDX-FileContributor: John Scipione <jscipione@gmail.com>
//
// SPDX-License-Identifier: MIT

// Ported from Haiku: src/kits/interface/AbstractSpinner.cpp (commit
// b1d497bb69), the part of AbstractSpinner that handles its buttons and its
// text field: the declarations of AbstractSpinner::Button and
// AbstractSpinner::Field (Haiku's SpinnerButton and SpinnerTextView), whose
// members abstract_spinner_parts.cpp defines.
//
// The rest of the class is in abstract_spinner.cpp, whose header lists the
// changes to the original; each is marked with "NewGUI:" in the code.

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
  // Whether the button lies inside the field's frame (18.14), which then shows
  // through it.
  void set_inside(bool inside);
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

  // Draws the background of a button inside the field's frame (18.14); \a rect
  // becomes the area for the sign.
  void draw_inner_background(look::DrawContext& context, gfx::Rect& rect,
                             look::ControlStateFlags flags,
                             look::BorderFlags borders);

  // Draws the + or - of the plus_minus style in \a rect.
  void draw_plus_minus(look::DrawContext& context, gfx::Rect rect) const;

  details::SpinnerDirection spinner_direction_;
  AbstractSpinner* parent_ = nullptr;
  bool is_enabled_ = true;
  bool is_inside_ = false;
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
