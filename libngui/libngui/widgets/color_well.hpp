// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

/// \file
/// \brief ColorWell: shows a color and opens a picker for it.

#include <libngui/export.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/widgets/control.hpp>

#include <cstdint>
#include <expected>
#include <memory>
#include <string_view>

namespace ngui::widgets {

class ColorControl;

/// A color well (NewGUI; Haiku has none, macOS's NSColorWell): it shows a
/// color, and a click, Enter or space opens a picker below it, a popup with
/// Haiku's BColorControl. Each color chosen there becomes the well's and sends
/// its modification message; closing the picker invokes its message if the
/// color changed (ADR-140). A click outside the picker, on the well again,
/// Escape, the window's deactivation or disabling the well closes it. Its value
/// is the color as ColorControl's (red, green and blue in the upper three
/// bytes). The look draws it (ControlLook::draw_color_well(),
/// specification 18.19) at the look's size (ControlLook::color_well_size()) in
/// one of three styles.
class LIBNGUI_EXPORT ColorWell : public Control {
 public:
  /// A well at \a frame.
  /// \param frame Its frame, in the future parent's coordinates.
  /// \param name Its name, as find_view() and scripting look it up.
  /// \param message The message it sends when the user chooses a color; the
  /// well owns it. nullptr for none.
  /// \param style How the look draws it.
  /// \param resizing_mode How it follows its parent's size (resizing_mode()).
  /// \param flags What it asks of its window (flags()).
  ColorWell(gfx::Rect frame, std::string_view name,
            std::unique_ptr<Message> message,
            look::ColorWellStyle style = look::ColorWellStyle::standard,
            ResizingMode resizing_mode = follow_left_top,
            ViewFlags flags = ViewFlag::will_draw | ViewFlag::navigable);
  /// A well for a layout.
  /// \param name Its name, as find_view() and scripting look it up.
  /// \param message The message it sends when the user chooses a color; the
  /// well owns it. nullptr for none.
  /// \param style How the look draws it.
  /// \param flags What it asks of its window (flags()); will_draw and navigable
  /// are always added.
  ColorWell(std::string_view name, std::unique_ptr<Message> message,
            look::ColorWellStyle style = look::ColorWellStyle::standard,
            ViewFlags flags = ViewFlag::will_draw | ViewFlag::navigable);
  /// Destroys the well; its picker closes.
  ~ColorWell() override;
  ColorWell(const ColorWell&) = delete;
  ColorWell& operator=(const ColorWell&) = delete;
  ColorWell(ColorWell&&) = delete;
  ColorWell& operator=(ColorWell&&) = delete;

  /// Shows \a color (opaque), also in an open picker; invokes nothing.
  /// \param color The color to show; its alpha is ignored.
  void set_color(const gfx::Color& color);
  /// The color shown, opaque.
  /// \return The color shown, with alpha 255; black (the value control_off)
  /// until one is set.
  [[nodiscard]] gfx::Color color() const;
  /// The color as ColorControl's value.
  /// \param value Red, green and blue in the upper three bytes; the lowest byte
  /// is ignored. Drawn anew and passed to an open picker if it changes; invokes
  /// nothing.
  void set_value(std::int32_t value) override;
  /// Draws it in \a style and measures it anew.
  /// \param style The new style; nothing happens if it is the current one.
  void set_style(look::ColorWellStyle style);
  /// The style it is drawn in.
  /// \return The style given to the constructor or set_style().
  [[nodiscard]] look::ColorWellStyle style() const;

  /// The message sent for each color chosen while the picker is open.
  /// \param message The modification message, taken over; nullptr for none.
  virtual void set_modification_message(std::unique_ptr<Message> message);
  /// The modification message, or nullptr.
  /// \return The message, owned by the well; nullptr if none is set.
  [[nodiscard]] Message* modification_message();
  /// As above, for a control that is only read (ADR-162).
  /// \return The message, owned by the well; nullptr if none is set.
  [[nodiscard]] const Message* modification_message() const;

  /// Opens the picker below the well, if it is enabled and in a window; from
  /// the window's thread.
  void open_picker();
  /// Closes the picker, if it is open.
  void close_picker();
  /// Whether the picker is open.
  /// \return true while the picker is open, false otherwise.
  [[nodiscard]] bool is_picker_open() const;
  /// The open picker's color control, or nullptr.
  /// \return The picker's color control, owned by the picker and valid while it
  /// is open; nullptr if the picker is closed.
  [[nodiscard]] ColorControl* picker();
  /// As above, for a control that is only read (ADR-162).
  /// \return The picker's color control, owned by the picker and valid while it
  /// is open; nullptr if the picker is closed.
  [[nodiscard]] const ColorControl* picker() const;

  /// The well by the look; ControlState::activated while the picker is open,
  /// ControlState::clicked while pressed.
  /// \param context The canvas, look and environment to draw with, valid for
  /// this call only.
  void draw(look::DrawContext& context) override;
  /// Enter and space open or close the picker, Escape closes it.
  /// \param bytes The text the key types, possibly empty; other keys go to
  /// View::key_down().
  void key_down(std::string_view bytes) override;
  /// On the well: marks it pressed and opens or closes the picker. Elsewhere
  /// while the picker is open (the well hears every press then): outside the
  /// picker it closes it.
  /// \param where The mouse position, in its coordinates.
  void mouse_down(gfx::Point where) override;
  /// Ends the press.
  /// \param where The mouse position, in its coordinates; not used.
  void mouse_up(gfx::Point where) override;
  /// Takes the picker's color and invokes the message; otherwise as Control's.
  /// \param message The message to handle; owned by the looper, not nullptr.
  void message_received(Message* message) override;
  /// Disabled, it closes the picker.
  /// \param enabled true to enable it, false to disable it and close the
  /// picker.
  void set_enabled(bool enabled) override;
  /// Inactive, it closes the picker.
  /// \param active true if the window became active, false if inactive (which
  /// closes the picker).
  void window_activated(bool active) override;
  /// Measures it anew with the window's look.
  void attached_to_window() override;
  /// Closes the picker. An override that does not call it leaves the picker
  /// open until the window closes it.
  void detached_from_window() override;
  /// The look's size of the style.
  /// \param width Receives the preferred width, in logical pixels; may be
  /// nullptr.
  /// \param height Receives the preferred height, in logical pixels; may be
  /// nullptr.
  void get_preferred_size(float* width, float* height) override;
  /// The preferred size unless set explicitly.
  /// \return The explicit minimum where set, else the preferred size, in
  /// logical pixels.
  gfx::Size min_size() override;
  /// The preferred size unless set explicitly.
  /// \return The explicit maximum where set, else the preferred size, in
  /// logical pixels.
  gfx::Size max_size() override;
  /// The look's size of the style.
  /// \return The explicit preferred size where set, else the look's size of the
  /// style, in logical pixels.
  gfx::Size preferred_size() override;
  /// Left, vertically centered.
  /// \return The explicit alignment where set, else left and vertically
  /// centered.
  layout::Alignment layout_alignment() override;

  // Accessibility
  /// Role color_well, the value "#rrggbb"; expanded while the picker is open.
  /// \param info Filled in; nothing happens if it is nullptr.
  void get_accessible_info(accessibility::AccessibleInfo* info) const override;
  /// AccessibleAction::click opens or closes the picker;
  /// AccessibleAction::set_value ("#rrggbb" in "value") takes the color and
  /// invokes the message.
  /// \param action The action to do; others than click and set_value go to
  /// Control::perform_accessible_action().
  /// \param data The action's data: for set_value a string field "value" as
  /// "#rrggbb"; unused for click.
  /// \return Nothing on success; ErrorCode::not_supported for click or
  /// set_value while the well is disabled, ErrorCode::invalid_argument for a
  /// set_value without a "value" of the form "#rrggbb", otherwise the result of
  /// Control::perform_accessible_action().
  [[nodiscard]] std::expected<void, Error> perform_accessible_action(
      accessibility::AccessibleAction action, const Message& data) override;

 protected:
  /// Drops the cached preferred size.
  /// \param descendants Whether the descendants' layouts are invalidated too.
  void layout_invalidated(bool descendants) override;

 private:
  void cancel_press() override;
  class PickerView;
  friend class PickerView;

  [[nodiscard]] gfx::Rect well_frame() const;
  gfx::Size validate_preferred_size();
  void picker_gone();

  gfx::Size preferred_size_ = layout::unset_size;
  look::ColorWellStyle style_;
  PickerView* picker_ = nullptr;
  bool pressed_ = false;
  // the value when the picker opened, to invoke when it closes
  std::int32_t value_at_open_ = 0;
  bool chosen_in_picker_ = false;
  std::unique_ptr<Message> modification_message_;
};

}  // namespace ngui::widgets
