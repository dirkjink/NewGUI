// SPDX-FileCopyrightText: 2001-2015 Haiku, Inc. All rights reserved.
// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

/// \file
/// \brief ColorControl: picks a color from a palette or from color ramps.

#include <libngui/export.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/widgets/control.hpp>

#include <array>
#include <cstdint>
#include <expected>
#include <memory>
#include <string_view>

namespace ngui::widgets {

class TextField;

/// How many columns of cells a ColorControl has; the 256 cells fill the rows
/// (Haiku's color_control_layout).
enum class ColorControlLayout : std::uint8_t {
  cells4x64 = 4,    ///< B_CELLS_4x64
  cells8x32 = 8,    ///< B_CELLS_8x32
  cells16x16 = 16,  ///< B_CELLS_16x16
  cells32x8 = 32,   ///< B_CELLS_32x8
  cells64x4 = 64    ///< B_CELLS_64x4
};

/// The 256 colors of Haiku's system palette (B_CMAP8, system_palette), as 8-bit
/// components.
struct LIBNGUI_EXPORT SystemPalette {
  /// The color of \a index.
  /// \param index The palette index, 0 to 255.
  /// \return The palette color, opaque.
  [[nodiscard]] static gfx::Color color_for_index(std::uint8_t index);
  /// The index of the palette color nearest to \a color, as Haiku's
  /// BScreen::IndexForColor(): the color reduced to 5 bits a component, then
  /// the closest by Haiku's perceptual distance.
  /// \param color The color to look up; its alpha is ignored.
  /// \return The index of the nearest palette color.
  [[nodiscard]] static std::uint8_t index_for_color(const gfx::Color& color);
};

/// A control that chooses a color (Haiku's BColorControl): four ramps (gray,
/// red, green, blue) as wide as the cells of its layout, a selector on each of
/// the last three, and text fields for the three components on the right. A
/// click or drag on a ramp sets that component (on the gray ramp all three);
/// with the focus, the up and down arrows choose a ramp and the left and right
/// arrows step it (by 5 once a key repeats more than four times). A message
/// dropped on it with a color field (TypeCode::color) sets the color.
///
/// Its value is the color packed as Haiku's: red in the highest byte, then
/// green and blue, the lowest byte 0.
///
/// NewGUI addition: set_palette_mode() shows the 256 colors of Haiku's system
/// palette as a grid of cells instead (Haiku showed it only on an 8-bit screen,
/// which NewGUI never has); a click or drag chooses a cell, and a value is
/// shown as the nearest palette color.
///
/// Differences to Haiku: no offscreen bitmap (useOffscreen is gone; the
/// DisplayList is the cache); the text fields are owned children; Space and
/// Enter do not toggle the value as Control::key_down() would (Haiku passed
/// them on); sizes are pixel counts, one more than Haiku's. No archiving. A
/// press or drag sends the modification message while it changes the value
/// and invokes once at its end (ADR-140; Haiku invoked on every press and
/// move); keys, typed numbers and a dropped color invoke at once.
class LIBNGUI_EXPORT ColorControl : public Control {
 public:
  /// A control with its left top at \a left_top, its cells \a cell_size pixels
  /// at the plain font's 12 points (at least 6 and at most 1024; NaN gives 6),
  /// sized to its preferred size.
  /// \param left_top Its left top corner, in the future parent's coordinates.
  /// \param layout How many columns of cells it has.
  /// \param cell_size The size of a cell in logical pixels at 12 points; scaled
  /// to the plain font's size.
  /// \param name Its name, as find_view() and scripting look it up.
  /// \param message The message sent when the color changes, taken over;
  /// nullptr for none.
  /// \param resizing_mode How it follows its parent's size (NewGUI: as the
  /// other controls take one).
  /// \param flags What it asks of its window.
  ColorControl(gfx::Point left_top, ColorControlLayout layout, float cell_size,
               std::string_view name,
               std::unique_ptr<Message> message = nullptr,
               ResizingMode resizing_mode = follow_left_top,
               ViewFlags flags = ViewFlag::will_draw | ViewFlag::navigable);
  /// A control for a layout, its cells \a cell_size pixels at the plain
  /// font's 12 points (at least 6); its preferred size is also its minimum
  /// (NewGUI: Haiku has no layout constructor).
  /// \param name Its name, as find_view() and scripting look it up.
  /// \param layout How many columns of cells it has.
  /// \param cell_size The size of a cell in logical pixels at 12 points; scaled
  /// to the plain font's size.
  /// \param message The message sent when the color changes, taken over;
  /// nullptr for none.
  /// \param flags What it asks of its window.
  ColorControl(std::string_view name, ColorControlLayout layout,
               float cell_size, std::unique_ptr<Message> message = nullptr,
               ViewFlags flags = ViewFlag::will_draw | ViewFlag::navigable);

  using Control::set_layout;
  /// The packed color; shown in the ramps (or the nearest palette cell) and the
  /// text fields.
  /// \param value The color packed as Haiku's: `0xRRGGBB00`; the low byte is
  /// cleared, as ColorWell does (NewGUI: Haiku stored it).
  void set_value(std::int32_t value) override;
  /// \a color, its components rounded to 8 bits (NewGUI: Haiku's SetValue(),
  /// named as ColorWell's).
  /// \param color The new color; its alpha is ignored.
  void set_color(const gfx::Color& color);
  /// The value as a color, opaque (NewGUI: value_as_color() before).
  /// \return The color of the value, with alpha 1.
  [[nodiscard]] gfx::Color color() const;

  /// Also the text fields; disabled, the ramps are dimmed.
  /// \param enabled true to enable it, false to disable it.
  void set_enabled(bool enabled) override;
  /// Targets the text fields at the control.
  void attached_to_window() override;
  /// A dropped color; a text field's Enter (the three numbers, each at most
  /// 255, invoke).
  /// \param message The message to handle; owned by the looper, not nullptr.
  void message_received(Message* message) override;
  /// The frame, the ramps or the cells, the selectors.
  /// \param context The canvas, look and environment to draw with, valid for
  /// this call only.
  void draw(look::DrawContext& context) override;
  /// Sets the component under it (or the cell) and sends the modification
  /// message if that changed the value; tracks the mouse.
  /// \param where The mouse position, in the control's coordinates.
  void mouse_down(gfx::Point where) override;
  /// While tracking: the same for the clicked ramp or the cell under it.
  /// \param where The mouse position, in the control's coordinates.
  /// \param transit Whether the mouse entered, moved inside, left or moved
  /// outside the control.
  /// \param drag_message The dragged message; nullptr if nothing is dragged.
  void mouse_moved(gfx::Point where, MouseTransit transit,
                   const Message* drag_message) override;
  /// Ends the tracking; invokes if the press and drag changed the value.
  /// \param where The mouse position, in the control's coordinates.
  void mouse_up(gfx::Point where) override;
  /// The message sent while a press or drag changes the value (NewGUI).
  /// \param message The modification message, taken over; nullptr for none.
  virtual void set_modification_message(std::unique_ptr<Message> message);
  /// The modification message, or nullptr.
  /// \return The message, owned by the control; nullptr if none is set.
  [[nodiscard]] Message* modification_message();
  /// As above, for a control that is only read (ADR-162).
  /// \return The message, owned by the control; nullptr if none is set.
  [[nodiscard]] const Message* modification_message() const;
  /// Chooses and steps a ramp (not in palette mode, and only while enabled).
  /// \param bytes The typed text, UTF-8; arrow keys as their key codes.
  void key_down(std::string_view bytes) override;

  /// Cells of \a size at 12 points; resizes to the preferred size.
  /// \param size The size of a cell in logical pixels at 12 points; scaled to
  /// the plain font's size and kept between 6 and 1024. NaN keeps the size.
  virtual void set_cell_size(float size);
  /// The size of a cell.
  /// \return The size of a cell in logical pixels, as scaled to the plain font,
  /// at least 6 and at most 1024.
  [[nodiscard]] float cell_size() const;
  /// Columns and rows of cells; resizes.
  /// \param layout How many columns of cells it has; a value that is no
  /// enumerator is a programming error, asserted and ignored (ADR-138). The
  /// constructors take cells32x8 for such a value.
  virtual void set_layout(ColorControlLayout layout);
  /// Columns and rows of cells.
  /// \return How many columns of cells it has.
  [[nodiscard]] ColorControlLayout layout() const;
  using Control::layout;

  /// NewGUI: the system palette's cells (true) or the ramps (false, the
  /// default); resizes.
  /// \param palette true for the palette's cells, false for the ramps.
  void set_palette_mode(bool palette);
  /// Whether it shows the palette.
  /// \return true if it shows the palette's cells, false for the ramps.
  [[nodiscard]] bool is_palette_mode() const;

  /// The frame of the cells and the text fields beside it.
  /// \param width Receives the preferred width, in logical pixels; may be
  /// nullptr.
  /// \param height Receives the preferred height, in logical pixels; may be
  /// nullptr.
  void get_preferred_size(float* width, float* height) override;
  /// Places the text fields and resizes.
  void resize_to_preferred() override;
  /// Focuses the red ramp (not in palette mode).
  /// \param focused true to take the focus, false to give it up.
  void make_focus(bool focused = true) override;

  // Accessibility
  /// Role color_well, the value "#rrggbb"; focus and set_value.
  /// \param info Filled in; nothing happens if it is nullptr.
  void get_accessible_info(accessibility::AccessibleInfo* info) const override;
  /// AccessibleAction::set_value: "value" as "#rrggbb", which invokes;
  /// AccessibleAction::focus.
  /// \param action The action to do; others than set_value and focus go to
  /// Control::perform_accessible_action().
  /// \param data For set_value, a string field "value" as `#rrggbb`.
  /// \return Nothing on success; ErrorCode::not_supported for set_value while
  /// disabled, ErrorCode::invalid_argument for a missing or malformed
  /// "value", otherwise the result of Control::perform_accessible_action().
  [[nodiscard]] std::expected<void, Error> perform_accessible_action(
      accessibility::AccessibleAction action, const Message& data) override;

 private:
  void cancel_press() override;
  void init_data(ColorControlLayout layout, float size);
  void layout_view();
  void draw_color_area(look::DrawContext& context);
  void draw_selectors(look::DrawContext& context);
  void draw_color_ramp(look::DrawContext& context, gfx::Rect rect,
                       const std::array<std::uint8_t, 3>& base_color,
                       const std::array<std::uint8_t, 3>& comp_color);
  [[nodiscard]] static gfx::Point selector_position(const gfx::Rect& ramp_rect,
                                                    std::uint8_t shade);
  [[nodiscard]] gfx::Rect palette_frame() const;
  [[nodiscard]] gfx::Rect palette_selector_frame(
      std::uint8_t color_index) const;
  [[nodiscard]] gfx::Rect ramp_frame(std::uint8_t ramp_index) const;
  void apply_cell_size(float size);
  float text_rect_offset();
  [[nodiscard]] std::uint8_t shade_at(gfx::Point where) const;
  void choose_palette_cell(gfx::Point where);
  // the modification message if the value is no longer \a before
  void notify_modification(std::int32_t before);

  // empty until layout_view(); the constructor's
  // text_rect_offset() reads it before (Haiku's BRect is
  // (0, 0, -1, -1) then)
  gfx::Rect palette_frame_ = {0, 0, 0, 0};
  std::int16_t selected_palette_color_index_ = -1;
  float cell_size_ = 0;
  ColorControlLayout layout_ = ColorControlLayout::cells32x8;
  // of the cells, from layout_
  std::int32_t rows_ = 0;
  std::int32_t columns_ = 0;
  bool palette_mode_ = false;
  TextField* red_text_ = nullptr;
  TextField* green_text_ = nullptr;
  TextField* blue_text_ = nullptr;
  std::int16_t focused_ramp_ = -1;
  std::int16_t clicked_ramp_ = -1;
  std::int32_t value_at_press_ = 0;
  std::unique_ptr<Message> modification_message_;
};

}  // namespace ngui::widgets
