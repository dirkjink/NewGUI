/*
 * Copyright 2008, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <expected>
#include <memory>
#include <string_view>
#include <vector>

#include <libngui/export.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/widgets/channel_control.hpp>

namespace ngui::widgets {

/*! Sliders for the channels of a ChannelControl side by side (Haiku's
     BChannelSlider), as in a mixer: the label on top, the limit labels at
     the ends, one groove and thumb per channel, all drawn through the look
     (its slider bar and thumb). Up to 32 channels share their limits. A
     drag with the primary button moves all channels to the same value, with
     the secondary button only the one under the mouse; while dragging, the
     value shows as a tooltip and the modification message (if any) is sent,
     at the end the message.

     Differences to Haiku: the mouse maps the position along the groove to
     the value (Haiku's horizontal mapping was off, a TODO there) and a value
     beyond the limits is clamped; the grooves begin at the thumb's half
     size (Haiku moved them by some odd pixels); no knob bitmaps and no
     ThumbFor() (Haiku drew through the look too and used them only for
     their size: 12 × 15 pixels, 15 × 12 lying; draw_thumb() and
     thumb_frame_for() are the hooks here); no backing bitmap; Space and Enter
   do not set the current channel to 0 or 1 (Control::key_down()). Sizes are
   pixel counts, one more than Haiku's. No archiving.
*/
class LIBNGUI_EXPORT ChannelSlider : public ChannelControl {
 public:
  ChannelSlider(gfx::Rect area, std::string_view name, std::string_view label,
                std::unique_ptr<Message> message, std::int32_t channels = 1,
                ResizingMode resizing_mode = follow_left_top,
                ViewFlags flags = ViewFlag::will_draw);
  /*!< Sliders at \a area, vertical if it is higher than
       wide. */
  ChannelSlider(gfx::Rect area, std::string_view name, std::string_view label,
                std::unique_ptr<Message> message,
                layout::Orientation orientation, std::int32_t channels = 1,
                ResizingMode resizing_mode = follow_left_top,
                ViewFlags flags = ViewFlag::will_draw);
  /*!< Sliders at \a area in \a orientation. */
  ChannelSlider(std::string_view name, std::string_view label,
                std::unique_ptr<Message> message,
                layout::Orientation orientation, std::int32_t channels = 1,
                ViewFlags flags = ViewFlag::will_draw);
  /*!< Sliders for a layout. */
  ~ChannelSlider() override;

  void attached_to_window() override;
  /*!< Takes its parent's colors. */
  void message_received(Message* message) override;
  /*!< Scripting of "Orientation"; otherwise as
       ChannelControl's. */
  void draw(look::DrawContext& context) override;
  /*!< Labels and channels. */
  void mouse_down(gfx::Point where) override;
  /*!< Starts dragging the channel under it. */
  void mouse_up(gfx::Point where) override;
  /*!< Ends the drag and invokes. */
  void mouse_moved(gfx::Point where, MouseTransit transit,
                   const Message* drag_message) override;
  /*!< Follows the drag. */
  void key_down(std::string_view bytes) override;
  /*!< As BView's (see the class). */
  void frame_resized(float width, float height) override;
  void make_focus(bool focus_state = true) override;
  void get_preferred_size(float* width, float* height) override;
  /*!< Room for the labels and 11 pixels a channel; a
       vertical one 147 high plus three lines of text. */
  Handler* resolve_specifier(Message* message, std::int32_t index,
                             const Message& specifier, std::uint32_t form,
                             std::string_view property) override;
  /*!< Itself for "Orientation". */
  std::expected<void, Error> get_supported_suites(Message* data) override;
  /*!< "suite/vnd.Be-channel-slider" and the channel
       control's. */

  virtual layout::Orientation orientation() const;
  /*!< Horizontal or vertical. */
  void set_orientation(layout::Orientation orientation);
  /*!< Lays the sliders out anew. */
  std::int32_t max_channel_count() const override;
  /*!< 32. */
  bool supports_individual_limits() const override;
  /*!< false. */

  virtual void draw_channel(look::DrawContext& context, std::int32_t channel,
                            gfx::Rect area, bool pressed);
  /*!< \a channel's groove and thumb in \a area (its
       thumb frame at the start of the groove). */
  virtual void draw_groove(look::DrawContext& context, std::int32_t channel,
                           gfx::Point left_top, gfx::Point right_bottom);
  /*!< The look's slider bar along the line. */
  virtual void draw_thumb(look::DrawContext& context, std::int32_t channel,
                          gfx::Point where, bool pressed);
  /*!< The look's slider thumb centered at \a where. */
  virtual gfx::Rect thumb_frame_for(std::int32_t channel);
  /*!< Where \a channel's thumb is at the start of its
       groove (left, or top), in the view. */
  virtual float thumb_delta_for(std::int32_t channel);
  /*!< How far \a channel's thumb is from there (a
       vertical one's maximum is at the top). */
  virtual float thumb_range_for(std::int32_t channel);
  /*!< How far a thumb can move. */
  virtual void update_tool_tip(std::int32_t current_value);
  /*!< Sets the tooltip to \a current_value. */

  // Accessibility
  void get_accessible_info(accessibility::AccessibleInfo* info) const override;
  /*!< Role group, its label as name. */
  void get_accessible_items(
      std::vector<accessibility::AccessibleItem>* items) const override;
  /*!< A Slider per channel ("Channel 1" …), its value,
       limits and step 1; Increment, Decrement and
       SetValue ("number") while enabled. */
  std::expected<void, Error> perform_accessible_item_action(
      std::int32_t index, accessibility::AccessibleAction action,
      const Message& data) override;
  /*!< Steps or sets that channel and invokes as a drag
       of it would. */

 private:
  void init_data();
  void finish_change(bool update = false);
  void update_font_dimens();
  gfx::Rect channel_area() const;
  gfx::Size thumb_size() const;
  std::int32_t value_at(std::int32_t channel, gfx::Point where);
  void mouse_moved_common(gfx::Point where);

  float base_line_ = 0;
  float line_feed_ = 0;
  bool is_vertical_ = false;
  std::int32_t drag_channel_ = -1;  // Haiku: fCurrentChannel
  bool all_channels_ = false;
  bool changing_ = false;
};

}  // namespace ngui::widgets
