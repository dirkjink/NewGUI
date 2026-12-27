// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

// What the tests of AbstractSpinner share: looks that record how they
// draw a spinner's buttons, and what they recorded.

#include "look/stub_look.hpp"
#include "support/fixed_text_system.hpp"
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/rrect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>

#include <cstdint>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

namespace ngui::test::abstract_spinner {

// What the looks below were asked to draw.
struct SpinSeen {
  std::vector<gfx::Color> frame_bases;  // draw_button_frame's base
  std::vector<gfx::Color> backgrounds;  // draw_button_background's base
  std::vector<look::ControlStateFlags> button_flags;
  std::vector<look::ArrowDirection> arrows;
  std::vector<look::ControlStateFlags> arrow_flags;
  std::vector<std::pair<look::ArrowDirection, look::ControlStateFlags>>
      steppers;
  std::vector<look::ControlStateFlags> fields;
  std::vector<gfx::Point> labels;
};
inline SpinSeen& seen() {
  static SpinSeen value;
  return value;
}

// The stub look (label spacing 5), recording a spinner's drawing into seen;
// text fields 2 in from every side.
class SpinnerRecordingLook : public StubLook {
 public:
  using StubLook::draw_label;

  look::LookInfo info() const override {
    return {.id = "spinner recording",
            .display_name = "Spinner recording",
            .version = 1,
            .required = look::ConformanceLevel::c1,
            .extended_caps = {}};
  }

  look::Insets text_control_insets(
      const text::TextSystem& /*text*/) const override {
    return {.left = 2, .top = 2, .right = 2, .bottom = 2};
  }

  void do_draw_button_frame(look::DrawContext& /*unused*/, gfx::Rect& rect,
                            const std::optional<gfx::Radii>& /*unused*/,
                            const gfx::Color& base,
                            const gfx::Color& /*unused*/,
                            look::ControlStateFlags flags,
                            look::BorderFlags /*unused*/) const override {
    seen().frame_bases.push_back(base);
    seen().button_flags.push_back(flags);
    rect.inset_by(1, 1);
  }

  void do_draw_button_background(
      look::DrawContext& /*unused*/, gfx::Rect& /*unused*/,
      const std::optional<gfx::Radii>& /*unused*/, const gfx::Color& base,
      look::ControlStateFlags /*unused*/, look::BorderFlags /*unused*/,
      layout::Orientation /*unused*/) const override {
    seen().backgrounds.push_back(base);
  }

  void draw_arrow_shape(look::DrawContext& /*unused*/, gfx::Rect& /*unused*/,
                        const gfx::Color& /*unused*/,
                        look::ArrowDirection direction,
                        look::ControlStateFlags flags,
                        float /*unused*/) const override {
    seen().arrows.push_back(direction);
    seen().arrow_flags.push_back(flags);
  }

  void draw_text_control_border(look::DrawContext& /*unused*/,
                                gfx::Rect& /*unused*/,
                                const gfx::Color& /*unused*/,
                                look::ControlStateFlags flags,
                                look::BorderFlags /*unused*/) const override {
    seen().fields.push_back(flags);
  }

  void draw_label(look::DrawContext& /*unused*/, std::string_view /*unused*/,
                  const gfx::Color& /*unused*/,
                  look::ControlStateFlags /*unused*/, const gfx::Point& where,
                  const gfx::Color* /*unused*/) const override {
    seen().labels.push_back(where);
  }

  void draw_stepper_button(look::DrawContext& /*unused*/, gfx::Rect& /*unused*/,
                           const gfx::Color& /*unused*/,
                           look::ControlStateFlags flags,
                           look::ArrowDirection direction) const override {
    seen().steppers.emplace_back(direction, flags);
  }
};

// The recording look with a stepper, text fields 30 high and no margin
// around their text.
class StepperRecordingLook : public SpinnerRecordingLook {
 public:
  look::LookInfo info() const override {
    return {.id = "spinner stepper",
            .display_name = "Spinner stepper",
            .version = 1,
            .required = look::ConformanceLevel::c1,
            .extended_caps = {}};
  }

  bool has_stepper() const override { return true; }

  look::Insets text_control_insets(
      const text::TextSystem& /*text*/) const override {
    return {.left = 0, .top = 0, .right = 0, .bottom = 0};
  }

  std::optional<float> control_height(
      look::ControlKind kind, const text::TextSystem& /*text*/) const override {
    if (kind == look::ControlKind::text_control) {
      return 30.0F;
    }
    return std::nullopt;
  }
};

inline void register_looks() {
  static const bool registered =
      look::LookRegistry::get_default().add(
          "spinner recording",
          [] { return std::make_shared<const SpinnerRecordingLook>(); }) &&
      look::LookRegistry::get_default().add("spinner stepper", [] {
        return std::make_shared<const StepperRecordingLook>();
      });
  (void)registered;
}

// \a view and its descendants invalidated.
inline void invalidate_all(View& view) {
  view.invalidate();
  for (std::int32_t i = 0; i < view.count_children(); i++) {
    invalidate_all(*view.child_at(i));
  }
}

// \a view recorded anew with the fixed text system in \a palette.
inline gfx::DisplayListRef record(
    View& view, const look::Palette& palette = look::Palette::current()) {
  invalidate_all(view);
  const FixedTextSystem text;
  const gfx::extension::Caps caps;
  return view.record_tree(
      {.caps = caps, .palette = palette, .text = text, .scale = 1});
}

}  // namespace ngui::test::abstract_spinner
