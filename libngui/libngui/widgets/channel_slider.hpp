/*
 * Copyright 2008, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief ChannelSlider: sliders for the channels of a ChannelControl.

#include <libngui/export.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/widgets/channel_control.hpp>

#include <cstdint>
#include <expected>
#include <memory>
#include <string_view>
#include <vector>

namespace ngui::widgets {

/// Sliders for the channels of a ChannelControl side by side (Haiku's
/// BChannelSlider), as in a mixer: the label on top, the limit labels at
/// the ends, one groove and thumb per channel, all drawn through the look
/// (its slider bar and thumb). Up to 32 channels share their limits. A
/// drag with the primary button moves all channels to the same value, with
/// the secondary button only the one under the mouse; while dragging, the
/// value shows as a tooltip and the modification message (if any) is sent,
/// at the end the message.
///
/// Differences to Haiku: the mouse maps the position along the groove to
/// the value (Haiku's horizontal mapping was off, noted as open there) and a
/// value beyond the limits is clamped; the grooves begin at the thumb's half
/// size (Haiku moved them by some odd pixels); no knob bitmaps and no
/// ThumbFor() (Haiku drew through the look too and used them only for
/// their size: 12 × 15 pixels, 15 × 12 lying; draw_thumb() and
/// thumb_frame_for() are the hooks here); no backing bitmap; Space and Enter
/// do not set the current channel to 0 or 1 (Control::key_down()); the
/// constructors clamp the channels to 32, set_channel_count() accepts 32. It
/// is navigable, and the keys work as on Slider (API consistency analysis
/// 2026-12-16T15-02-14, finding 82; Haiku took none): the arrows along the
/// grooves step the current channel's value by 1 and invoke, Home and End take
/// it to its limits, the arrows across the grooves choose the previous or next
/// channel. Sizes are pixel counts, one more than Haiku's. No archiving.
class LIBNGUI_EXPORT ChannelSlider : public ChannelControl {
 public:
  /// Sliders at \a frame, vertical if it is higher than wide.
  /// \param frame Its frame, in the future parent's coordinates.
  /// \param name Its name, as find_view() and scripting look it up.
  /// \param label The label; empty for none.
  /// \param message The message it sends when it is used; the control owns it.
  /// nullptr for none.
  /// \param channels The number of channels, each with limits 0 and 100 and
  /// value 0; from 0 to max_channel_count() (32), others are clamped.
  /// \param resizing_mode How it follows its parent's size (resizing_mode()).
  /// \param flags What it asks of its window (flags()).
  ChannelSlider(gfx::Rect frame, std::string_view name, std::string_view label,
                std::unique_ptr<Message> message, std::int32_t channels = 1,
                ResizingMode resizing_mode = follow_left_top,
                ViewFlags flags = ViewFlag::will_draw | ViewFlag::navigable);
  /// Sliders at \a frame in \a orientation.
  /// \param frame Its frame, in the future parent's coordinates.
  /// \param name Its name, as find_view() and scripting look it up.
  /// \param label The label; empty for none.
  /// \param message The message it sends when it is used; the control owns it.
  /// nullptr for none.
  /// \param orientation Horizontal or vertical sliders.
  /// \param channels The number of channels, each with limits 0 and 100 and
  /// value 0; from 0 to max_channel_count() (32), others are clamped.
  /// \param resizing_mode How it follows its parent's size (resizing_mode()).
  /// \param flags What it asks of its window (flags()).
  ChannelSlider(gfx::Rect frame, std::string_view name, std::string_view label,
                std::unique_ptr<Message> message,
                layout::Orientation orientation, std::int32_t channels = 1,
                ResizingMode resizing_mode = follow_left_top,
                ViewFlags flags = ViewFlag::will_draw | ViewFlag::navigable);
  /// Sliders for a layout.
  /// \param name Its name, as find_view() and scripting look it up.
  /// \param label The label; empty for none.
  /// \param message The message it sends when it is used; the control owns it.
  /// nullptr for none.
  /// \param orientation Horizontal or vertical sliders.
  /// \param channels The number of channels, each with limits 0 and 100 and
  /// value 0; from 0 to max_channel_count() (32), others are clamped.
  /// \param flags What it asks of its window (flags()).
  ChannelSlider(std::string_view name, std::string_view label,
                std::unique_ptr<Message> message,
                layout::Orientation orientation, std::int32_t channels = 1,
                ViewFlags flags = ViewFlag::will_draw | ViewFlag::navigable);

  /// Takes its parent's colors.
  void attached_to_window() override;
  /// Scripting of "Orientation"; otherwise as ChannelControl's.
  /// \param message The message to handle; not nullptr.
  void message_received(Message* message) override;
  /// Labels and channels.
  /// \param context The canvas, look and environment to draw with, valid for
  /// this call only.
  void draw(look::DrawContext& context) override;
  /// Starts dragging the channel under it.
  /// \param where The mouse position, in its coordinates.
  void mouse_down(gfx::Point where) override;
  /// Ends the drag and invokes, also when the sliders were disabled since the
  /// drag began.
  /// \param where The mouse position, in its coordinates.
  void mouse_up(gfx::Point where) override;
  /// Follows the drag.
  /// \param where The mouse position, in its coordinates.
  /// \param transit Whether the mouse entered, moved inside, left or moved
  /// outside the view.
  /// \param drag_message The dragged message, valid during the call; nullptr if
  /// nothing is dragged.
  void mouse_moved(gfx::Point where, MouseTransit transit,
                   const Message* drag_message) override;
  /// The arrows, Home and End as the class says; other keys as View's.
  /// \param bytes The typed text, UTF-8; possibly empty.
  void key_down(std::string_view bytes) override;
  void frame_resized(float width, float height) override;
  void make_focus(bool focus_state = true) override;
  /// Room for the labels and 11 pixels a channel; a vertical one 147 high plus
  /// three lines of text.
  /// \param width Receives the preferred width, in logical pixels; may be
  /// nullptr.
  /// \param height Receives the preferred height, in logical pixels; may be
  /// nullptr.
  void get_preferred_size(float* width, float* height) override;
  /// Itself for "Orientation".
  /// \param message The scripting message being resolved.
  /// \param index The index of the current specifier in \a message.
  /// \param specifier The current specifier itself.
  /// \param form Its form, e.g. direct_specifier.
  /// \param property The property it names.
  /// \return This slider for "Orientation"; otherwise what
  /// ChannelControl::resolve_specifier() returns (nullptr after an error was
  /// replied).
  Handler* resolve_specifier(Message* message, std::int32_t index,
                             const Message& specifier, std::uint32_t form,
                             std::string_view property) override;
  /// "suite/vnd.Be-channel-slider" and the channel control's.
  /// \param data The message to add the "suites" and "messages" fields to.
  /// \return Nothing on success; ErrorCode::invalid_argument if \a data is
  /// nullptr, or the error of adding a field.
  [[nodiscard]] std::expected<void, Error> get_supported_suites(
      Message* data) override;

  /// Horizontal or vertical.
  /// \return horizontal or vertical.
  [[nodiscard]] virtual layout::Orientation orientation() const;
  /// Lays the sliders out anew.
  /// \param orientation Horizontal or vertical; the same as now changes
  /// nothing.
  void set_orientation(layout::Orientation orientation);
  /// 32. A subclass may return another number: the sliders work with as
  /// many channels as set_channel_count() then takes.
  /// \return Always 32.
  [[nodiscard]] std::int32_t max_channel_count() const override;
  /// false.
  /// \return Always false: all channels share their limits.
  [[nodiscard]] bool supports_individual_ranges() const override;

  /// \a channel's groove and thumb in \a area (its thumb frame at the start of
  /// the groove).
  /// \param context The canvas, look and environment to draw with.
  /// \param channel The channel's index, from 0.
  /// \param area The channel's thumb frame at the start of its groove, in the
  /// view's coordinates.
  /// \param pressed Whether its thumb is being dragged.
  virtual void draw_channel(look::DrawContext& context, std::int32_t channel,
                            gfx::Rect area, bool pressed);
  /// The look's slider bar along the line.
  /// \param context The canvas, look and environment to draw with.
  /// \param channel The channel's index, from 0; unused by default.
  /// \param left_top The start of the groove's middle line, in the view's
  /// coordinates.
  /// \param bottom_right The end of the groove's middle line, in the view's
  /// coordinates.
  virtual void draw_groove(look::DrawContext& context, std::int32_t channel,
                           gfx::Point left_top, gfx::Point bottom_right);
  /// The look's slider thumb centered at \a where.
  /// \param context The canvas, look and environment to draw with.
  /// \param channel The channel's index, from 0; unused by default.
  /// \param where The thumb's center, in the view's coordinates.
  /// \param pressed Whether it is being dragged; unused by default.
  virtual void draw_thumb(look::DrawContext& context, std::int32_t channel,
                          gfx::Point where, bool pressed);
  /// Where \a channel's thumb is at the start of its groove (left, or top), in
  /// the view.
  /// \param channel The channel's index, from 0.
  /// \return The thumb's frame, in the view's coordinates.
  [[nodiscard]] virtual gfx::Rect thumb_frame_for(std::int32_t channel) const;
  /// How far \a channel's thumb is from there (a vertical one's maximum is at
  /// the top).
  /// \param channel The channel's index, from 0.
  /// \return The distance along the groove, in logical pixels; 0 for a channel
  /// that does not exist.
  [[nodiscard]] virtual float thumb_delta_for(std::int32_t channel) const;
  /// How far a thumb can move.
  /// \param channel The channel's index, from 0; unused by default, all share
  /// the range.
  /// \return The length of the groove, in logical pixels; at least 0.
  [[nodiscard]] virtual float thumb_range_for(std::int32_t channel) const;
  /// Sets the tooltip to \a current_value.
  /// \param current_value The value of the channel being dragged.
  virtual void update_tool_tip(std::int32_t current_value);

  // Accessibility
  /// Role group, its label as name.
  /// \param info Receives the description; nothing happens for nullptr.
  void get_accessible_info(accessibility::AccessibleInfo* info) const override;
  /// An AccessibleRole::slider per channel ("Channel 1" …), its value, limits
  /// and step 1; AccessibleAction::increment, AccessibleAction::decrement and
  /// AccessibleAction::set_value ("number") while enabled.
  /// \param items Receives one item per channel, in channel order; nothing
  /// happens for nullptr.
  void get_accessible_items(
      std::vector<accessibility::AccessibleItem>* items) const override;
  /// Steps or sets that channel and invokes as a drag of it would.
  /// \param index The channel's index, from 0.
  /// \param action The action asked for.
  /// \param data What the action needs: "number" (a double) for set_value.
  /// \return Nothing on success; ErrorCode::not_found for a channel that does
  /// not exist, ErrorCode::not_supported while disabled,
  /// ErrorCode::invalid_argument for set_value without "number"; other actions
  /// as ChannelControl's.
  [[nodiscard]] std::expected<void, Error> perform_accessible_item_action(
      std::int32_t index, accessibility::AccessibleAction action,
      const Message& data) override;

 private:
  void cancel_press() override;
  void init_data();
  void finish_change(bool update = false);
  void update_font_dimens();
  // The height of a line of the label, in logical pixels.
  [[nodiscard]] float label_line_height() const;
  [[nodiscard]] gfx::Rect channel_area() const;
  [[nodiscard]] gfx::Size thumb_size() const;
  [[nodiscard]] std::int32_t value_at(std::int32_t channel,
                                      gfx::Point where) const;
  void mouse_moved_common(gfx::Point where);

  float base_line_ = 0;
  float line_feed_ = 0;
  bool is_vertical_ = false;
  std::int32_t drag_channel_ = -1;  // Haiku: fCurrentChannel
  bool all_channels_ = false;
  bool changing_ = false;
};

}  // namespace ngui::widgets
