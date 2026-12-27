// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

// What the looks ported from Haiku draw alike.

#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/glyph_run.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/text/font.hpp>
#include <libngui/text/text_system.hpp>

#include <cstdint>
#include <string>
#include <string_view>

namespace ngui::look::details {

// The palette's color for \a role, with 8 bits per component.
[[nodiscard]] gfx::Color role_color(const DrawContext& context, ColorRole role);

// How many hash marks of \a count a slider's look draws along \a rect: at
// least the two at its ends, as Haiku, and at most one for each pixel. Every
// mark is two lines, so a number from a computation must not decide how long
// the window's thread draws (ADR-138); Haiku drew them all.
[[nodiscard]] std::int32_t hash_marks_along(const gfx::Rect& rect,
                                            std::int32_t count,
                                            layout::Orientation orientation);

// A slider's bar with the part left of (below) \a slider_scale in
// \a left_fill_color and the rest in \a right_fill_color: the bar of \a look in
// one color, twice, clipped.
void draw_slider_bar_in_two(const ControlLook& look, DrawContext& context,
                            const gfx::Rect& rect, const gfx::Color& base,
                            const gfx::Color& left_fill_color,
                            const gfx::Color& right_fill_color,
                            float slider_scale, ControlStateFlags flags,
                            layout::Orientation orientation);

// The colors of a splitter's dots.
struct SplitterDots {
  gfx::Color background;
  gfx::Color shadow;
  gfx::Color light;
};
// The dots of the looks Be and Haiku on \a background.
[[nodiscard]] SplitterDots sunken_dots(const gfx::Color& background);
// The background of a splitter: \a base, darker while clicked or activated.
[[nodiscard]] gfx::Color splitter_background(const gfx::Color& base,
                                             ControlStateFlags flags);
// A splitter: its frame (draw_raised_border() of \a look), the background and
// a line of dots in the middle.
void draw_dotted_splitter(const ControlLook& look, DrawContext& context,
                          gfx::Rect& rect, const gfx::Color& background,
                          const SplitterDots& dots,
                          layout::Orientation orientation,
                          ControlStateFlags flags, BorderFlags borders);

// How far the frame of a control reaches in, on every side.
[[nodiscard]] float frame_inset_for(FrameType frame_type,
                                    ControlStateFlags flags);
// How far the bevel of a background reaches in; the indicator of a button with
// a pop-up menu takes \a indicator_width.
[[nodiscard]] Insets background_insets_for(BackgroundType background_type,
                                           float indicator_width);

// The width of a scroll bar (Haiku's BControlLook::GetScrollBarWidth()):
// ComposeSpacing(B_USE_CORNER_SPACING), at least 14.
[[nodiscard]] float scroll_bar_width_for(float item_spacing);

// Haiku's BLayoutUtils::AlignOnRect(): where a box of \a size begins that lies
// in \a rect by \a alignment; one that is larger sticks out.
[[nodiscard]] gfx::Point aligned_on(const gfx::Rect& rect, gfx::Size size,
                                    const layout::Alignment& alignment);
// The same as BLayoutUtils::AlignInFrame(): a larger box begins at the left or
// the top.
[[nodiscard]] gfx::Point aligned_in(const gfx::Rect& rect, gfx::Size size,
                                    const layout::Alignment& alignment);

// The size of \a icon, an image of Canvas::images(); empty for one that is not
// known.
[[nodiscard]] gfx::Size icon_size(const gfx::Canvas& canvas,
                                  gfx::ImageHandle icon);
// The whole \a icon with its left top corner at \a where.
void draw_icon(gfx::Canvas& canvas, gfx::ImageHandle icon, gfx::Point where);

// The font of a label: the view's (DrawContext::font), otherwise the plain one.
class LabelFont {
 public:
  explicit LabelFont(const DrawContext& context);

  [[nodiscard]] text::FontHeight height() const;
  [[nodiscard]] float string_width(std::string_view label) const;
  [[nodiscard]] float size() const;
  // \a label shortened to \a width.
  [[nodiscard]] std::string truncate(std::string_view label, float width,
                                     text::TruncationMode mode) const;
  [[nodiscard]] float false_bold_width() const;
  void draw(gfx::Canvas& canvas, std::string_view label, gfx::Point where,
            const gfx::Color& color, float false_bold_width) const;

 private:
  const text::TextSystem* text_;
  const text::Font* font_;
};

// Draws the halo of \a label (ControlState::label_halo): on a dark \a base an
// outline and a shadow, otherwise a glow. Returns the label's color.
gfx::Color draw_label_halo(DrawContext& context, const LabelFont& font,
                           std::string_view label, gfx::Point where,
                           const gfx::Color& base);

// The color of a label: \a text_color, or that of its role.
[[nodiscard]] gfx::Color label_color(const DrawContext& context,
                                     ControlStateFlags flags,
                                     const gfx::Color* text_color);

// Where a label and the icon before it go.
struct LabelLayout {
  std::string shown;  // shortened to the width that is left
  float width;        // of the shown text
  gfx::Point text;    // where its baseline begins
  gfx::Point icon;    // the icon's left top corner
};
[[nodiscard]] LabelLayout lay_out_label(
    const gfx::Canvas& canvas, const LabelFont& font, std::string_view label,
    gfx::ImageHandle icon, const gfx::Rect& rect,
    const layout::Alignment& alignment, float spacing,
    text::TruncationMode mode);

}  // namespace ngui::look::details
