/*
 * Copyright 2001-2015, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <array>
#include <cstdint>
#include <expected>
#include <memory>
#include <string_view>

#include <libngui/export.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/widgets/control.hpp>

namespace ngui::widgets {

class TextField;

/*! How many columns of cells a ColorControl has; the 256 cells fill the
    rows (Haiku's color_control_layout). */
enum class ColorControlLayout : std::uint8_t {
  cells4x64 = 4,   /*!< B_CELLS_4x64 */
  cells8x32 = 8,   /*!< B_CELLS_8x32 */
  cells16x16 = 16, /*!< B_CELLS_16x16 */
  cells32x8 = 32,  /*!< B_CELLS_32x8 */
  cells64x4 = 64   /*!< B_CELLS_64x4 */
};

/*! The 256 colors of Haiku's system palette (B_CMAP8, system_palette),
    as 8-bit components. */
struct LIBNGUI_EXPORT SystemPalette {
  /*! The color of \a index. */
  static gfx::Color color_for_index(std::uint8_t index);
  /*! The index of the palette color nearest to \a color, as Haiku's
      BScreen::IndexForColor(): the color reduced to 5 bits a component,
      then the closest by Haiku's perceptual distance. */
  static std::uint8_t index_for_color(const gfx::Color& color);
};

/*! A control that chooses a color (Haiku's BColorControl): four ramps
    (gray, red, green, blue) as wide as the cells of its layout, a
    selector on each of the last three, and text fields for the three
    components on the right. A click or drag on a ramp sets that
    component (on the gray ramp all three); with the focus, the up and down
    arrows choose a ramp and the left and right arrows step it (by 5 once a
    key repeats more than four times). A message dropped on it with a color
    field (TypeCode::color) sets the color.

    Its value is the color packed as Haiku's: red in the highest byte, then
    green and blue, the lowest byte 0.

    NewGUI addition: set_palette_mode() shows the 256 colors of Haiku's
    system palette as a grid of cells instead (Haiku showed it only on an
    8-bit screen, which NewGUI never has); a click or drag chooses a cell,
    and a value is shown as the nearest palette color.

    Differences to Haiku: no offscreen bitmap (useOffscreen is gone; the
    DisplayList is the cache); the text fields are owned children; Space
    and Enter do not toggle the value as Control::key_down() would (Haiku
    passed them on); sizes are pixel counts, one more than Haiku's. No
    archiving.
*/
class LIBNGUI_EXPORT ColorControl : public Control {
 public:
  ColorControl(gfx::Point left_top, ColorControlLayout layout, float cell_size,
               std::string_view name,
               std::unique_ptr<Message> message = nullptr);
  /*!< A control with its left top at \a left_top, its
       cells \a cell_size pixels at the plain font's 12
       points (at least 6), sized to its preferred size. */
  ~ColorControl() override;

  using Control::set_layout;
  void set_value(std::int32_t value) override;
  /*!< The packed color; shown in the ramps (or the
       nearest palette cell) and the text fields. */
  void set_value(const gfx::Color& color);
  /*!< \a color, its components rounded to 8 bits. */
  gfx::Color value_as_color() const;
  /*!< The value as a color, opaque. */

  void set_enabled(bool enabled) override;
  /*!< Also the text fields; disabled, the ramps are dimmed. */
  void attached_to_window() override;
  /*!< Targets the text fields at the control. */
  void message_received(Message* message) override;
  /*!< A dropped color; a text field's Enter (the three
       numbers, each at most 255, invoke). */
  void draw(look::DrawContext& context) override;
  /*!< The frame, the ramps or the cells, the selectors. */
  void mouse_down(gfx::Point where) override;
  /*!< Sets the component under it (or the cell) and
       invokes; tracks the mouse. */
  void mouse_moved(gfx::Point where, MouseTransit transit,
                   const Message* drag_message) override;
  /*!< While tracking: the same for the clicked ramp. */
  void mouse_up(gfx::Point where) override;
  /*!< Ends the tracking. */
  void key_down(std::string_view bytes) override;
  /*!< Chooses and steps a ramp (not in palette mode). */

  virtual void set_cell_size(float size);
  /*!< Cells of \a size at 12 points; resizes to the
       preferred size. */
  float cell_size() const;
  /*!< The size of a cell. */
  virtual void set_layout(ColorControlLayout layout);
  /*!< Columns and rows of cells; resizes. */
  ColorControlLayout layout() const;
  /*!< Columns and rows of cells. */
  using Control::layout;

  void set_palette_mode(bool palette);
  /*!< NewGUI: the system palette's cells (true) or the
       ramps (false, the default); resizes. */
  bool is_palette_mode() const;
  /*!< Whether it shows the palette. */

  void get_preferred_size(float* width, float* height) override;
  /*!< The frame of the cells and the text fields beside
       it. */
  void resize_to_preferred() override;
  /*!< Places the text fields and resizes. */
  void make_focus(bool focused = true) override;
  /*!< Focuses the red ramp (not in palette mode). */

  // Accessibility
  void get_accessible_info(accessibility::AccessibleInfo* info) const override;
  /*!< Role color_well, the value "#rrggbb"; focus and
       set_value. */
  std::expected<void, Error> perform_accessible_action(
      accessibility::AccessibleAction action, const Message& data) override;
  /*!< SetValue: "value" as "#rrggbb", which invokes;
       Focus. */

 private:
  void init_data(ColorControlLayout layout, float size);
  void layout_view();
  void draw_color_area(look::DrawContext& context);
  void draw_selectors(look::DrawContext& context);
  void draw_color_ramp(look::DrawContext& context, gfx::Rect rect,
                       const std::array<std::uint8_t, 3>& base_color,
                       const std::array<std::uint8_t, 3>& comp_color);
  gfx::Point selector_position(const gfx::Rect& ramp_rect,
                               std::uint8_t shade) const;
  gfx::Rect palette_frame() const;
  gfx::Rect palette_selector_frame(std::uint8_t color_index) const;
  gfx::Rect ramp_frame(std::uint8_t ramp_index) const;
  void apply_cell_size(float size);
  float text_rect_offset();
  std::uint8_t shade_at(gfx::Point where) const;
  void choose_palette_cell(gfx::Point where);

  gfx::Rect palette_frame_ = {0, 0, 0, 0};
  // empty until layout_view(); the constructor's
  // text_rect_offset() reads it before (Haiku's BRect is
  // (0, 0, -1, -1) then)
  std::int16_t selected_palette_color_index_ = -1;
  float cell_size_ = 0;
  std::int32_t rows_ = 0;
  std::int32_t columns_ = 0;
  bool palette_mode_ = false;
  TextField* red_text_ = nullptr;
  TextField* green_text_ = nullptr;
  TextField* blue_text_ = nullptr;
  std::int16_t focused_ramp_ = -1;
  std::int16_t clicked_ramp_ = -1;
};

}  // namespace ngui::widgets
