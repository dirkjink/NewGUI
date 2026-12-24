/*
 * Copyright 2005-2009, Haiku Inc. All Rights Reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/ChannelSlider.cpp (commit
 * b1d497bb69), without archiving, the knob bitmaps and the backing
 * bitmap. NewGUI: the channels' area computed once (channel_area()), the
 * grooves from half a thumb to half a thumb, the mouse mapped along the
 * groove and clamped; half-open rectangles and pixel counts.
 *
 * Authors (Haiku):
 *      Stefano Ceccherini (burton666@libero.it)
 *      Stephan Aßmus <superstippi@gmx.de>
 */

#include <libngui/widgets/channel_slider.hpp>

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/handler.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/private/current_event.hpp>
#include <libngui/private/scripting_support.hpp>
#include <libngui/private/view_private.hpp>
#include <libngui/property_info.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/channel_control.hpp>
#include <libngui/widgets/control.hpp>
#include <libngui/widgets/private/view_text.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <valarray>
#include <vector>

namespace ngui::widgets {

namespace {

// Ported from Haiku's sPropertyInfo.
const std::vector<PropertyInfoEntry> slider_properties = {
    {.name = "Orientation",
     .commands = {msg_get_property, msg_set_property},
     .specifiers = {direct_specifier},
     .usage = "Horizontal (0) or vertical (1).",
     .extra_data = 0,
     .types = {TypeCode::int32}},
};

constexpr float padding = 3.0;

// The width of a channel's lane (Haiku: 11 pixels a channel).
constexpr float lane_width = 11.0;

// The size of Haiku's knob bitmaps, standing and lying.
constexpr gfx::Size vertical_thumb{12, 15};
constexpr gfx::Size horizontal_thumb{15, 12};

constexpr std::size_t max_channels = 32;

// NewGUI: the channels the constructors make, at most max_channels (Haiku
// took any count).
std::int32_t slider_channels(std::int32_t channels) {
  return std::clamp(channels, std::int32_t{0},
                    static_cast<std::int32_t>(max_channels));
}

// For each of \a count channels whether it changed: only \a channel did.
// As many flags as there are channels, since a subclass may have more than
// max_channels (max_channel_count()).
std::valarray<bool> only_changed(std::int32_t count, std::int32_t channel) {
  if (channel < 0 || channel >= count) {
    // no such channel: none changed
    std::valarray<bool> none(false,
                             static_cast<std::size_t>(std::max(count, 0)));
    return none;
  }
  std::valarray<bool> changed(false, static_cast<std::size_t>(count));
  changed[static_cast<std::size_t>(channel)] = true;
  return changed;
}

// \a changed as invoke_channel() takes it; nothing for no flags, whose
// first element must not be asked for.
std::span<const bool> as_mask(const std::valarray<bool>& changed) {
  if (changed.size() == 0) {
    return {};
  }
  return {std::begin(changed), changed.size()};
}

}  // namespace

ChannelSlider::ChannelSlider(gfx::Rect frame, std::string_view name,
                             std::string_view label,
                             std::unique_ptr<Message> message,
                             std::int32_t channels, ResizingMode resizing_mode,
                             ViewFlags flags)
    : ChannelControl(frame, name, label, std::move(message),
                     slider_channels(channels), resizing_mode, flags) {
  init_data();
}

ChannelSlider::ChannelSlider(gfx::Rect frame, std::string_view name,
                             std::string_view label,
                             std::unique_ptr<Message> message,
                             layout::Orientation orientation,
                             std::int32_t channels, ResizingMode resizing_mode,
                             ViewFlags flags)
    : ChannelControl(frame, name, label, std::move(message),
                     slider_channels(channels), resizing_mode, flags) {
  init_data();
  set_orientation(orientation);
}

ChannelSlider::ChannelSlider(std::string_view name, std::string_view label,
                             std::unique_ptr<Message> message,
                             layout::Orientation orientation,
                             std::int32_t channels, ViewFlags flags)
    : ChannelControl(name, label, std::move(message), slider_channels(channels),
                     flags) {
  init_data();
  set_orientation(orientation);
}

void ChannelSlider::attached_to_window() {
  adopt_parent_colors();
  ChannelControl::attached_to_window();
}

void ChannelSlider::message_received(Message* message) {
  if ((message->what == msg_get_property ||
       message->what == msg_set_property) &&
      message->has_specifiers()) {
    const auto specifier = message->get_current_specifier();
    if (specifier.has_value() && specifier->property == "Orientation") {
      Message reply(msg_reply);
      std::expected<void, Error> result;
      if (message->what == msg_get_property) {
        result =
            reply.add_int32("result", static_cast<std::int32_t>(orientation()));
      } else if (const auto orientation = message->find_int32("data");
                 orientation.has_value() &&
                 (*orientation == 0 || *orientation == 1)) {
        set_orientation(static_cast<layout::Orientation>(*orientation));
      } else {
        result =
            failure(ErrorCode::bad_type, "the data is no orientation (0 or 1)");
      }
      ngui::details::send_scripting_reply(*message, std::move(reply), result);
      return;
    }
  }
  ChannelControl::message_received(message);
}

void ChannelSlider::draw(look::DrawContext& context) {
  update_font_dimens();

  // the channels (Haiku: _DrawThumbs(), into a backing bitmap)
  for (std::int32_t channel = 0; channel < count_channels(); channel++) {
    const bool pressed =
        is_tracking() && (channel == drag_channel_ || all_channels_);
    draw_channel(context, channel, thumb_frame_for(channel), pressed);
  }

  const gfx::Paint paint{.color =
                             context.palette.get(look::ColorRole::panel_text)};
  const auto draw = [&context, &paint](std::string_view text,
                                       gfx::Point where) {
    details::ViewText::shape(context.font, context.text, text)
        .draw(context.canvas, where, paint);
  };

  // NewGUI: Haiku's inclusive right and bottom edges, one less
  const gfx::Rect bounds(this->bounds());
  const float right = bounds.x1 - 1;
  const float bottom = bounds.y1 - 1;
  if (!label().empty()) {
    const float label_width = string_width(label());
    draw(label(), {(right - label_width) / 2.0F, base_line_});
  }

  if (!min_limit_label().empty()) {
    if (is_vertical_) {
      const float x = (right - string_width(min_limit_label())) / 2.0F;
      draw(min_limit_label(), {x, bottom - padding});
    } else {
      draw(min_limit_label(), {padding, bottom - padding});
    }
  }

  if (!max_limit_label().empty()) {
    if (is_vertical_) {
      const float x = (right - string_width(max_limit_label())) / 2.0F;
      draw(max_limit_label(), {x, 2 * line_feed_});
    } else {
      draw(max_limit_label(),
           {right - padding - string_width(max_limit_label()),
            bottom - padding});
    }
  }
}

void ChannelSlider::mouse_down(gfx::Point where) {
  if (!is_enabled()) {
    // Past ChannelControl, as in Haiku.
    // NOLINTNEXTLINE(bugprone-parent-virtual-call)
    Control::mouse_down(where);
    return;
  }

  drag_channel_ = -1;

  // Search the channel on which the mouse was over
  const gfx::Rect area = channel_area();
  const gfx::Size thumb = thumb_size();
  const std::int32_t num_channels = count_channels();
  for (std::int32_t channel = 0; channel < num_channels; channel++) {
    const float lane = static_cast<float>(channel) * lane_width;
    const gfx::Rect frame = is_vertical_
                                ? gfx::Rect{area.x0 + lane, area.y0,
                                            area.x0 + lane + thumb.w, area.y1}
                                : gfx::Rect{area.x0, area.y0 + lane, area.x1,
                                            area.y0 + lane + thumb.h};
    // Click was on a slider.
    if (frame.contains(where)) {
      drag_channel_ = channel;
      (void)set_current_channel(channel);
      break;
    }
  }

  // Click wasn't on a slider. Bail out.
  if (drag_channel_ == -1) {
    return;
  }

  const MouseButtons buttons = ngui::details::current_mouse_buttons(*this);
  all_channels_ = !buttons.has(MouseButton::secondary);
  changing_ = true;

  // NewGUI: always asynchronous (Haiku polled the mouse without
  // B_ASYNCHRONOUS_CONTROLS)
  set_tracking(true);
  // its invoke() may destroy the slider (ADR-150)
  const ngui::details::ViewWatch watch(this);
  mouse_moved_common(where);
  if (watch.destroyed()) {
    return;
  }
  set_mouse_event_mask(EventMask::pointer);
}

void ChannelSlider::mouse_up(gfx::Point where) {
  // NewGUI: the drag ends also for sliders that were disabled meanwhile,
  // with the message for the values it changed until then (Haiku ignored
  // the release, and the drag went on when they were enabled again)
  if (is_tracking()) {
    // its invoke() may destroy the slider (ADR-150)
    const ngui::details::ViewWatch watch(this);
    finish_change();
    if (watch.destroyed()) {
      return;
    }
    set_tracking(false);
    all_channels_ = false;
    drag_channel_ = -1;
    hide_tool_tip();
  } else {
    ChannelControl::mouse_up(where);
  }
}

void ChannelSlider::mouse_moved(gfx::Point where, MouseTransit transit,
                                const Message* drag_message) {
  if (is_enabled() && is_tracking()) {
    mouse_moved_common(where);
  } else {
    ChannelControl::mouse_moved(where, transit, drag_message);
  }
}

void ChannelSlider::cancel_press() {
  changing_ = false;
  all_channels_ = false;
  drag_channel_ = -1;
  hide_tool_tip();
}

void ChannelSlider::key_down(std::string_view bytes) {
  // NewGUI: Haiku's BChannelSlider took no keys; as Slider here (API
  // consistency analysis 2026-12-16T15-02-14, finding 82). The arrows along the
  // grooves step the current channel's value, those across them choose the
  // channel.
  const std::int32_t channel = current_channel();
  if (!is_enabled() || bytes.empty() || channel < 0 ||
      channel >= count_channels()) {
    // NOLINTNEXTLINE(bugprone-parent-virtual-call): past Control, below
    View::key_down(bytes);
    return;
  }
  const char less = is_vertical_ ? keys::down_arrow : keys::left_arrow;
  const char more = is_vertical_ ? keys::up_arrow : keys::right_arrow;
  const char previous = is_vertical_ ? keys::left_arrow : keys::up_arrow;
  const char next = is_vertical_ ? keys::right_arrow : keys::down_arrow;

  const auto at = static_cast<std::size_t>(channel);
  const std::int32_t minimum = min_limit_list()[at];
  const std::int32_t maximum = max_limit_list()[at];
  // in 64 bits, the step must not overflow at the limits
  std::int64_t value = value_for(channel).value_or(0);
  const char key = bytes[0];
  if (key == less) {
    value -= 1;
  } else if (key == more) {
    value += 1;
  } else if (key == keys::home) {
    value = minimum;
  } else if (key == keys::end) {
    value = maximum;
  } else if (key == previous || key == next) {
    if (set_current_channel(channel + (key == next ? 1 : -1)).has_value()) {
      invalidate();
    }
    return;
  } else {
    // past Control::key_down(), whose Space and Enter would set the current
    // channel to 0 or 1
    // NOLINTNEXTLINE(bugprone-parent-virtual-call): past Control, see above
    View::key_down(bytes);
    return;
  }
  value = std::clamp<std::int64_t>(value, minimum, maximum);
  if (value == value_for(channel)) {
    return;
  }

  (void)set_value_for(channel, static_cast<std::int32_t>(value));
  invalidate();
  // as a drag of that channel alone, which ends at once
  const std::valarray<bool> changed = only_changed(count_channels(), channel);
  (void)invoke_channel(nullptr, 0, count_channels(), as_mask(changed));
}

void ChannelSlider::frame_resized(float width, float height) {
  ChannelControl::frame_resized(width, height);
  invalidate();
}

void ChannelSlider::make_focus(bool focus_state) {
  ChannelControl::make_focus(focus_state);
}

void ChannelSlider::get_preferred_size(float* width, float* height) {
  update_font_dimens();

  float w = 0;
  float h = 0;
  if (is_vertical_) {
    w = lane_width * static_cast<float>(count_channels());
    w = std::max(w, std::ceil(string_width(label())));
    w = std::max(w, std::ceil(string_width(min_limit_label())));
    w = std::max(w, std::ceil(string_width(max_limit_label())));
    w += padding * 2.0F;

    h = (line_feed_ * 3.0F) + (padding * 2.0F) + 147.0F;
  } else {
    w = std::max(64.0F, std::ceil(string_width(label())));
    w = std::max(w, std::ceil(string_width(min_limit_label())) +
                        std::ceil(string_width(max_limit_label())) + 10.0F);
    w += padding * 2.0F;

    h = lane_width * static_cast<float>(count_channels()) +
        (line_feed_ * 2.0F) + (padding * 2.0F);
  }

  // NewGUI: pixel counts
  if (width != nullptr) {
    *width = w + 1;
  }
  if (height != nullptr) {
    *height = h + 1;
  }
}

Handler* ChannelSlider::resolve_specifier(Message* message, std::int32_t index,
                                          const Message& specifier,
                                          std::uint32_t form,
                                          std::string_view property) {
  if (PropertyInfo(slider_properties).find_match(*message, 0, form, property) >=
      0) {
    return this;
  }
  return ChannelControl::resolve_specifier(message, index, specifier, form,
                                           property);
}

std::expected<void, Error> ChannelSlider::get_supported_suites(Message* data) {
  if (data == nullptr) {
    return failure(ErrorCode::invalid_argument, "no message for the suites");
  }
  if (auto added = data->add_string("suites", "suite/vnd.Be-channel-slider");
      !added) {
    return added;
  }
  if (auto added = data->add_message(
          "messages", PropertyInfo(slider_properties).to_message());
      !added) {
    return added;
  }
  return ChannelControl::get_supported_suites(data);
}

layout::Orientation ChannelSlider::orientation() const {
  return is_vertical_ ? layout::Orientation::vertical
                      : layout::Orientation::horizontal;
}

void ChannelSlider::set_orientation(layout::Orientation orientation) {
  const bool is_vertical = orientation == layout::Orientation::vertical;
  if (is_vertical != is_vertical_) {
    is_vertical_ = is_vertical;
    invalidate();
    invalidate_layout();
  }
}

std::int32_t ChannelSlider::max_channel_count() const {
  return static_cast<std::int32_t>(max_channels);
}

bool ChannelSlider::supports_individual_ranges() const { return false; }

void ChannelSlider::draw_channel(look::DrawContext& context,
                                 std::int32_t channel, gfx::Rect area,
                                 bool pressed) {
  // NewGUI: the groove from the thumb's middle at its start
  const float h_center = area.width() / 2;
  const float v_center = area.height() / 2;

  const gfx::Point left_top{area.x0 + h_center, area.y0 + v_center};
  gfx::Point bottom_right = left_top;
  if (is_vertical_) {
    bottom_right.y += thumb_range_for(channel);
  } else {
    bottom_right.x += thumb_range_for(channel);
  }

  draw_groove(context, channel, left_top, bottom_right);

  gfx::Point thumb_location = left_top;
  if (is_vertical_) {
    thumb_location.y += thumb_delta_for(channel);
  } else {
    thumb_location.x += thumb_delta_for(channel);
  }

  draw_thumb(context, channel, thumb_location, pressed);
}

void ChannelSlider::draw_groove(look::DrawContext& context,
                                std::int32_t /* channel*/, gfx::Point left_top,
                                gfx::Point bottom_right) {
  // NewGUI: Haiku's inclusive right and bottom edges, plus one
  const gfx::Rect rect{std::floor(left_top.x - 2.5F),
                       std::floor(left_top.y - 2.5F),
                       std::floor(bottom_right.x + 2.5F) + 1,
                       std::floor(bottom_right.y + 2.5F) + 1};

  const gfx::Color base =
      context.palette.get(look::ColorRole::panel_background);
  const look::ControlLook& look = this->look();
  const gfx::Color bar_color = look.slider_bar_color(context.palette, base);
  look::ControlStateFlags flags;
  if (!is_enabled()) {
    flags |= look::ControlState::disabled;
  }
  look.draw_slider_bar(context, rect, base, bar_color, flags, orientation());
}

void ChannelSlider::draw_thumb(look::DrawContext& context,
                               std::int32_t /* channel*/, gfx::Point where,
                               bool /* pressed*/) {
  // Haiku: the knob bitmap's frame around where, inset by 1
  const gfx::Size thumb = thumb_size();
  const float left = std::floor(where.x - ((thumb.w - 1) / 2.0F));
  const float top = std::floor(where.y - ((thumb.h - 1) / 2.0F));
  gfx::Rect rect{left + 1, top + 1, left + thumb.w, top + thumb.h};

  const gfx::Color base =
      context.palette.get(look::ColorRole::control_background);
  look::ControlStateFlags flags;
  if (!is_enabled()) {
    flags |= look::ControlState::disabled;
  }
  look().draw_slider_thumb(context, rect, base, flags, orientation());
}

gfx::Rect ChannelSlider::thumb_frame_for(std::int32_t channel) const {
  const gfx::Rect area = channel_area();
  const gfx::Size thumb = thumb_size();
  const float lane = static_cast<float>(channel) * lane_width;
  if (is_vertical_) {
    return {area.x0 + lane, area.y0, area.x0 + lane + thumb.w,
            area.y0 + thumb.h};
  }
  return {area.x0, area.y0 + lane, area.x0 + thumb.w, area.y0 + lane + thumb.h};
}

float ChannelSlider::thumb_delta_for(std::int32_t channel) const {
  float delta = 0.0;
  if (channel >= 0 && channel < count_channels()) {
    const auto at = static_cast<std::size_t>(channel);
    const float range = thumb_range_for(channel);
    // NewGUI: the differences without int32 overflow (Haiku overflowed for
    // wide limits)
    const auto limit_range = static_cast<float>(
        static_cast<double>(max_limit_list()[at]) - min_limit_list()[at]);
    if (limit_range > 0) {
      delta = static_cast<float>(static_cast<double>(value_list()[at]) -
                                 min_limit_list()[at]) *
              range / limit_range;
    }
    if (is_vertical_) {
      delta = range - delta;
    }
  }

  return delta;
}

float ChannelSlider::thumb_range_for(std::int32_t /* channel*/) const {
  const gfx::Rect bounds = this->bounds();
  const gfx::Size thumb = thumb_size();
  float range = 0.0F;
  if (is_vertical_) {
    range = bounds.height() - thumb.h - (label_line_height() * 3.0F) -
            (padding * 2.0F);
  } else {
    range = bounds.width() - thumb.w - (padding * 2.0F);
  }

  return std::max(range, 0.0F);
}

void ChannelSlider::update_tool_tip(std::int32_t current_value) {
  set_tool_tip(std::to_string(current_value));
}

void ChannelSlider::get_accessible_info(
    accessibility::AccessibleInfo* info) const {
  ChannelControl::get_accessible_info(info);
  if (info == nullptr) {
    return;
  }
  info->role = accessibility::AccessibleRole::group;
  info->actions.clear(accessibility::AccessibleAction::click);
  info->numeric_value.reset();
  info->value.clear();
}

void ChannelSlider::get_accessible_items(
    std::vector<accessibility::AccessibleItem>* items) const {
  if (items == nullptr) {
    return;
  }
  // an item covers the whole lane of its channel, not only the thumb
  const gfx::Rect area = channel_area();
  const gfx::Size thumb = thumb_size();
  const std::span<const std::int32_t> values = value_list();
  for (std::int32_t channel = 0; channel < count_channels(); channel++) {
    const auto at = static_cast<std::size_t>(channel);
    const float lane = static_cast<float>(channel) * lane_width;
    accessibility::AccessibleItem item;
    item.frame = is_vertical_ ? gfx::Rect{area.x0 + lane, area.y0,
                                          area.x0 + lane + thumb.w, area.y1}
                              : gfx::Rect{area.x0, area.y0 + lane, area.x1,
                                          area.y0 + lane + thumb.h};
    item.info.role = accessibility::AccessibleRole::slider;
    item.info.name = "Channel " + std::to_string(channel + 1);
    item.info.value = std::to_string(values[at]);
    item.info.numeric_value = values[at];
    item.info.minimum = min_limit_list()[at];
    item.info.maximum = max_limit_list()[at];
    item.info.step = 1;
    if (is_enabled()) {
      item.info.actions = accessibility::AccessibleAction::increment |
                          accessibility::AccessibleAction::decrement |
                          accessibility::AccessibleAction::set_value;
    }
    items->push_back(std::move(item));
  }
}

std::expected<void, Error> ChannelSlider::perform_accessible_item_action(
    std::int32_t index, accessibility::AccessibleAction action,
    const Message& data) {
  if (index < 0 || index >= count_channels()) {
    return failure(ErrorCode::not_found, "no such channel");
  }
  if (action != accessibility::AccessibleAction::increment &&
      action != accessibility::AccessibleAction::decrement &&
      action != accessibility::AccessibleAction::set_value) {
    return ChannelControl::perform_accessible_item_action(index, action, data);
  }
  if (!is_enabled()) {
    return failure(ErrorCode::not_supported, "the sliders are disabled");
  }

  const auto at = static_cast<std::size_t>(index);
  // NewGUI: in 64 bits, the step must not overflow at the limits
  std::int64_t value = value_for(index).value_or(0);
  if (action == accessibility::AccessibleAction::set_value) {
    const auto number = data.find_double("number");
    if (!number.has_value()) {
      return failure(ErrorCode::invalid_argument,
                     "SetValue needs a \"number\"");
    }
    value = std::lround(std::clamp(*number, -2147483648.0, 2147483647.0));
  } else {
    value += action == accessibility::AccessibleAction::increment ? 1 : -1;
  }
  value = std::clamp<std::int64_t>(value, min_limit_list()[at],
                                   max_limit_list()[at]);

  (void)set_value_for(index, static_cast<std::int32_t>(value));
  invalidate();

  // as a drag of that channel alone
  const std::valarray<bool> changed = only_changed(count_channels(), index);
  // as Slider: the change stands also without a message to send
  (void)invoke_channel(nullptr, 0, count_channels(), as_mask(changed));
  return {};
}

void ChannelSlider::init_data() {
  update_font_dimens();

  const gfx::Rect bounds = this->bounds();
  is_vertical_ = bounds.height() > 0 && bounds.width() / bounds.height() < 1;
  drag_channel_ = -1;
  all_channels_ = false;
  changing_ = false;
}

void ChannelSlider::finish_change(bool update) {
  if (changing_) {
    const std::int32_t num_channels = count_channels();
    // without flags: all channels changed
    std::valarray<bool> changed;
    if (!all_channels_ && drag_channel_ >= 0) {
      changed = only_changed(num_channels, drag_channel_);
    }
    const std::span<const bool> mask = as_mask(changed);

    // an override of invoke() may destroy the slider (ADR-150)
    const ngui::details::ViewWatch watch(this);
    (void)invoke_channel(update ? modification_message() : nullptr, 0,
                         num_channels, mask);
    if (watch.destroyed()) {
      return;
    }
  }

  if (!update) {
    set_tracking(false);
    changing_ = false;
    invalidate();
  }
}

void ChannelSlider::update_font_dimens() {
  const text::FontHeight height =
      details::ViewText::height(own_font(), text::TextSystem::get_default());
  base_line_ = height.ascent + height.leading;
  line_feed_ = base_line_ + height.descent;
}

float ChannelSlider::label_line_height() const {
  const text::FontHeight height =
      details::ViewText::height(own_font(), text::TextSystem::get_default());
  return height.ascent + height.leading + height.descent;
}

// NewGUI: where the channels are (Haiku: the backing bitmap's frame,
// drawHere): centered, above the minimum label.
gfx::Rect ChannelSlider::channel_area() const {
  const gfx::Rect bounds = this->bounds();
  const gfx::Size thumb = thumb_size();
  const float line_feed = label_line_height();
  const float lanes =
      static_cast<float>(std::max(count_channels() - 1, 0)) * lane_width;

  float width = 0.0F;
  float area_height = 0.0F;
  if (is_vertical_) {
    const float range = std::max(
        bounds.height() - thumb.h - (line_feed * 3.0F) - (padding * 2.0F),
        0.0F);
    width = lanes + thumb.w;
    area_height = thumb.h + range;
  } else {
    const float range =
        std::max(bounds.width() - thumb.w - (padding * 2.0F), 0.0F);
    width = thumb.w + range;
    area_height = lanes + thumb.h;
  }

  const float x = std::floor((bounds.width() - width) / 2.0F);
  const float y = bounds.height() - area_height - padding - line_feed;
  return {x, y, x + width, y + area_height};
}

gfx::Size ChannelSlider::thumb_size() const {
  return is_vertical_ ? vertical_thumb : horizontal_thumb;
}

// NewGUI: the value where the mouse is along \a channel's groove, within
// its limits (Haiku's _MouseMovedCommon() arithmetic, which was off for
// horizontal sliders).
std::int32_t ChannelSlider::value_at(std::int32_t channel,
                                     gfx::Point where) const {
  const auto at = static_cast<std::size_t>(channel);
  const gfx::Rect frame = thumb_frame_for(channel);
  const float range = thumb_range_for(channel);
  const std::int32_t minimum = min_limit_list()[at];
  const std::int32_t maximum = max_limit_list()[at];
  if (range <= 0) {
    return minimum;
  }

  float position = 0.0F;
  if (is_vertical_) {
    position = frame.y0 + frame.height() / 2 + range - where.y;
  } else {
    position = where.x - (frame.x0 + frame.width() / 2);
  }

  // NewGUI: the difference of the limits without int32 overflow, the value
  // within the limits (Haiku overflowed for wide limits)
  const float fraction = std::clamp(position / range, 0.0F, 1.0F);
  const double value =
      static_cast<double>(minimum) +
      std::round(fraction *
                 static_cast<float>(static_cast<double>(maximum) - minimum));
  return static_cast<std::int32_t>(std::clamp(
      value, static_cast<double>(minimum), static_cast<double>(maximum)));
}

void ChannelSlider::mouse_moved_common(gfx::Point where) {
  // NewGUI: set_channel_count() may have removed the channel being dragged
  if (drag_channel_ < 0 || drag_channel_ >= count_channels()) {
    return;
  }

  const std::int32_t value = value_at(drag_channel_, where);
  if (all_channels_) {
    (void)set_all_value(value);
  } else {
    (void)set_value_for(drag_channel_, value);
  }

  if (modification_message() != nullptr) {
    const ngui::details::ViewWatch watch(this);
    finish_change(true);
    if (watch.destroyed()) {
      return;
    }
  }

  // draw some kind of current value tool tip
  update_tool_tip(value_for(drag_channel_).value_or(0));
  show_tool_tip(tool_tip());

  invalidate();
}

}  // namespace ngui::widgets
