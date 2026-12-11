/*
 * Copyright 2005-2009, Haiku Inc. All Rights Reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/ChannelSlider.cpp (commit
 * b1d497bb69), without archiving, the knob bitmaps and the backing
 * bitmap. NewGUI: the channels' area computed once (_ChannelArea()), the
 * grooves from half a thumb to half a thumb, the mouse mapped along the
 * groove and clamped; half-open rectangles and pixel counts.
 *
 * Authors (Haiku):
 *      Stefano Ceccherini (burton666@libero.it)
 *      Stephan Aßmus <superstippi@gmx.de>
 */

#include <libngui/widgets/channel_slider.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <span>
#include <string>
#include <utility>

#include <libngui/gfx/paint.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/property_info.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/window.hpp>

#include <libngui/private/scripting_support.hpp>
#include <libngui/private/view_text.hpp>

namespace ngui {

namespace {

// Ported from Haiku's sPropertyInfo.
const std::vector<BPropertyInfoEntry> kSliderProperties = {
    {"Orientation",
     {kGetProperty, kSetProperty},
     {kDirectSpecifier},
     "Horizontal (0) or vertical (1).",
     0,
     {BTypeCode::Int32}},
};

constexpr float kPadding = 3.0;

// The width of a channel's lane (Haiku: 11 pixels a channel).
constexpr float kLane = 11.0;

// The size of Haiku's knob bitmaps, standing and lying.
constexpr gfx::Size kVerticalThumb{12, 15};
constexpr gfx::Size kHorizontalThumb{15, 12};

constexpr std::size_t kMaxChannels = 32;

}  // namespace

BChannelSlider::BChannelSlider(gfx::Rect area, std::string_view name,
                               std::string_view label,
                               std::unique_ptr<BMessage> model, int32 channels,
                               BResizingMode resizeMode, BViewFlags flags)
    : BChannelControl(area, name, label, std::move(model), channels, resizeMode,
                      flags) {
  _InitData();
}

BChannelSlider::BChannelSlider(gfx::Rect area, std::string_view name,
                               std::string_view label,
                               std::unique_ptr<BMessage> model,
                               BOrientation orientation, int32 channels,
                               BResizingMode resizeMode, BViewFlags flags)
    : BChannelControl(area, name, label, std::move(model), channels, resizeMode,
                      flags) {
  _InitData();
  SetOrientation(orientation);
}

BChannelSlider::BChannelSlider(std::string_view name, std::string_view label,
                               std::unique_ptr<BMessage> model,
                               BOrientation orientation, int32 channels,
                               BViewFlags flags)
    : BChannelControl(name, label, std::move(model), channels, flags) {
  _InitData();
  SetOrientation(orientation);
}

BChannelSlider::~BChannelSlider() = default;

void BChannelSlider::AttachedToWindow() {
  AdoptParentColors();
  BChannelControl::AttachedToWindow();
}

void BChannelSlider::MessageReceived(BMessage* message) {
  if ((message->what == kGetProperty || message->what == kSetProperty) &&
      message->HasSpecifiers()) {
    const auto specifier = message->GetCurrentSpecifier();
    if (specifier.has_value() && specifier->property == "Orientation") {
      BMessage reply(kReply);
      std::expected<void, Error> result;
      if (message->what == kGetProperty) {
        result = reply.AddInt32("result", static_cast<int32>(Orientation()));
      } else if (const auto orientation = message->FindInt32("data");
                 orientation.has_value() &&
                 (*orientation == 0 || *orientation == 1)) {
        SetOrientation(static_cast<BOrientation>(*orientation));
      } else {
        result =
            Failure(ErrorCode::BadType, "the data is no orientation (0 or 1)");
      }
      detail::SendScriptingReply(*message, std::move(reply), result);
      return;
    }
  }
  BChannelControl::MessageReceived(message);
}

void BChannelSlider::Draw(look::DrawContext& context) {
  _UpdateFontDimens();

  // the channels (Haiku: _DrawThumbs(), into a backing bitmap)
  for (int32 channel = 0; channel < CountChannels(); channel++) {
    const bool pressed =
        IsTracking() && (channel == fDragChannel || fAllChannels);
    DrawChannel(context, channel, ThumbFrameFor(channel), pressed);
  }

  const gfx::Paint paint{.color =
                             context.palette.get(look::ColorRole::panel_text)};
  const auto draw = [&context, &paint](std::string_view text,
                                       gfx::Point where) {
    detail::ViewText::Shape(context.font, context.text, text)
        .draw(context.canvas, where, paint);
  };

  // NewGUI: Haiku's inclusive right and bottom edges, one less
  const gfx::Rect bounds(Bounds());
  const float right = bounds.x1 - 1;
  const float bottom = bounds.y1 - 1;
  if (!Label().empty()) {
    const float labelWidth = StringWidth(Label());
    draw(Label(), {(right - labelWidth) / 2.0f, fBaseLine});
  }

  if (!MinLimitLabel().empty()) {
    if (fIsVertical) {
      const float x = (right - StringWidth(MinLimitLabel())) / 2.0f;
      draw(MinLimitLabel(), {x, bottom - kPadding});
    } else {
      draw(MinLimitLabel(), {kPadding, bottom - kPadding});
    }
  }

  if (!MaxLimitLabel().empty()) {
    if (fIsVertical) {
      const float x = (right - StringWidth(MaxLimitLabel())) / 2.0f;
      draw(MaxLimitLabel(), {x, 2 * fLineFeed});
    } else {
      draw(MaxLimitLabel(), {right - kPadding - StringWidth(MaxLimitLabel()),
                             bottom - kPadding});
    }
  }
}

void BChannelSlider::MouseDown(gfx::Point where) {
  if (!IsEnabled()) {
    // Past BChannelControl, as in Haiku.
    // NOLINTNEXTLINE(bugprone-parent-virtual-call)
    BControl::MouseDown(where);
    return;
  }

  fDragChannel = -1;

  // Search the channel on which the mouse was over
  const gfx::Rect area = _ChannelArea();
  const gfx::Size thumb = _ThumbSize();
  const int32 numChannels = CountChannels();
  for (int32 channel = 0; channel < numChannels; channel++) {
    const float lane = static_cast<float>(channel) * kLane;
    const gfx::Rect frame = fIsVertical
                                ? gfx::Rect{area.x0 + lane, area.y0,
                                            area.x0 + lane + thumb.w, area.y1}
                                : gfx::Rect{area.x0, area.y0 + lane, area.x1,
                                            area.y0 + lane + thumb.h};
    // Click was on a slider.
    if (frame.contains(where)) {
      fDragChannel = channel;
      (void)SetCurrentChannel(channel);
      break;
    }
  }

  // Click wasn't on a slider. Bail out.
  if (fDragChannel == -1) {
    return;
  }

  int32 buttons = 0;
  if (Window() != nullptr && Window()->CurrentMessage() != nullptr) {
    buttons = Window()->CurrentMessage()->GetInt32("buttons", 0);
  }
  fAllChannels = (buttons & 2) == 0;
  fChanging = true;

  // NewGUI: always asynchronous (Haiku polled the mouse without
  // B_ASYNCHRONOUS_CONTROLS)
  SetTracking(true);
  _MouseMovedCommon(where);
  SetMouseEventMask(BEventMask::Pointer);
}

void BChannelSlider::MouseUp(gfx::Point where) {
  if (IsEnabled() && IsTracking()) {
    _FinishChange();
    SetTracking(false);
    fAllChannels = false;
    fDragChannel = -1;
    HideToolTip();
  } else {
    BChannelControl::MouseUp(where);
  }
}

void BChannelSlider::MouseMoved(gfx::Point where, BMouseTransit transit,
                                const BMessage* dragMessage) {
  if (IsEnabled() && IsTracking()) {
    _MouseMovedCommon(where);
  } else {
    BChannelControl::MouseMoved(where, transit, dragMessage);
  }
}

void BChannelSlider::KeyDown(std::string_view bytes) {
  // NewGUI: past BControl::KeyDown(), whose Space and Enter would set the
  // current channel to 0 or 1
  // NOLINTNEXTLINE(bugprone-parent-virtual-call): past BControl, see above
  BView::KeyDown(bytes);
}

void BChannelSlider::FrameResized(float width, float height) {
  BChannelControl::FrameResized(width, height);
  Invalidate();
}

void BChannelSlider::MakeFocus(bool focusState) {
  BChannelControl::MakeFocus(focusState);
}

void BChannelSlider::GetPreferredSize(float* width, float* height) {
  _UpdateFontDimens();

  float w = 0;
  float h = 0;
  if (fIsVertical) {
    w = kLane * static_cast<float>(CountChannels());
    w = std::max(w, std::ceil(StringWidth(Label())));
    w = std::max(w, std::ceil(StringWidth(MinLimitLabel())));
    w = std::max(w, std::ceil(StringWidth(MaxLimitLabel())));
    w += kPadding * 2.0f;

    h = (fLineFeed * 3.0f) + (kPadding * 2.0f) + 147.0f;
  } else {
    w = std::max(64.0f, std::ceil(StringWidth(Label())));
    w = std::max(w, std::ceil(StringWidth(MinLimitLabel())) +
                        std::ceil(StringWidth(MaxLimitLabel())) + 10.0f);
    w += kPadding * 2.0f;

    h = kLane * static_cast<float>(CountChannels()) + (fLineFeed * 2.0f) +
        (kPadding * 2.0f);
  }

  // NewGUI: pixel counts
  if (width != nullptr) {
    *width = w + 1;
  }
  if (height != nullptr) {
    *height = h + 1;
  }
}

BHandler* BChannelSlider::ResolveSpecifier(BMessage* message,
                                           std::int32_t index,
                                           const BMessage& specifier,
                                           std::uint32_t form,
                                           std::string_view property) {
  if (BPropertyInfo(kSliderProperties).FindMatch(*message, 0, form, property) >=
      0) {
    return this;
  }
  return BChannelControl::ResolveSpecifier(message, index, specifier, form,
                                           property);
}

std::expected<void, Error> BChannelSlider::GetSupportedSuites(BMessage* data) {
  if (data == nullptr) {
    return Failure(ErrorCode::InvalidArgument, "no message for the suites");
  }
  if (auto added = data->AddString("suites", "suite/vnd.Be-channel-slider");
      !added) {
    return added;
  }
  if (auto added = data->AddMessage(
          "messages", BPropertyInfo(kSliderProperties).ToMessage());
      !added) {
    return added;
  }
  return BChannelControl::GetSupportedSuites(data);
}

BOrientation BChannelSlider::Orientation() const {
  return fIsVertical ? BOrientation::Vertical : BOrientation::Horizontal;
}

void BChannelSlider::SetOrientation(BOrientation orientation) {
  const bool isVertical = orientation == BOrientation::Vertical;
  if (isVertical != fIsVertical) {
    fIsVertical = isVertical;
    InvalidateLayout();
    Invalidate();
  }
}

int32 BChannelSlider::MaxChannelCount() const {
  return static_cast<int32>(kMaxChannels);
}

bool BChannelSlider::SupportsIndividualLimits() const { return false; }

void BChannelSlider::DrawChannel(look::DrawContext& context, int32 channel,
                                 gfx::Rect area, bool pressed) {
  // NewGUI: the groove from the thumb's middle at its start
  const float hCenter = area.width() / 2;
  const float vCenter = area.height() / 2;

  const gfx::Point leftTop{area.x0 + hCenter, area.y0 + vCenter};
  gfx::Point bottomRight = leftTop;
  if (fIsVertical) {
    bottomRight.y += ThumbRangeFor(channel);
  } else {
    bottomRight.x += ThumbRangeFor(channel);
  }

  DrawGroove(context, channel, leftTop, bottomRight);

  gfx::Point thumbLocation = leftTop;
  if (fIsVertical) {
    thumbLocation.y += ThumbDeltaFor(channel);
  } else {
    thumbLocation.x += ThumbDeltaFor(channel);
  }

  DrawThumb(context, channel, thumbLocation, pressed);
}

void BChannelSlider::DrawGroove(look::DrawContext& context, int32 /* channel*/,
                                gfx::Point leftTop, gfx::Point bottomRight) {
  // NewGUI: Haiku's inclusive right and bottom edges, plus one
  const gfx::Rect rect{std::floor(leftTop.x - 2.5f),
                       std::floor(leftTop.y - 2.5f),
                       std::floor(bottomRight.x + 2.5f) + 1,
                       std::floor(bottomRight.y + 2.5f) + 1};

  const gfx::Color base =
      context.palette.get(look::ColorRole::panel_background);
  const look::ControlLook& look = Look();
  const gfx::Color barColor = look.slider_bar_color(context.palette, base);
  look::ControlStateFlags flags;
  if (!IsEnabled()) {
    flags |= look::ControlState::disabled;
  }
  look.draw_slider_bar(context, rect, base, barColor, flags, Orientation());
}

void BChannelSlider::DrawThumb(look::DrawContext& context, int32 /* channel*/,
                               gfx::Point where, bool /* pressed*/) {
  // Haiku: the knob bitmap's frame around where, inset by 1
  const gfx::Size thumb = _ThumbSize();
  const float left = std::floor(where.x - (thumb.w - 1) / 2.0f);
  const float top = std::floor(where.y - (thumb.h - 1) / 2.0f);
  gfx::Rect rect{left + 1, top + 1, left + thumb.w, top + thumb.h};

  const gfx::Color base =
      context.palette.get(look::ColorRole::control_background);
  look::ControlStateFlags flags;
  if (!IsEnabled()) {
    flags |= look::ControlState::disabled;
  }
  Look().draw_slider_thumb(context, rect, base, flags, Orientation());
}

gfx::Rect BChannelSlider::ThumbFrameFor(int32 channel) {
  const gfx::Rect area = _ChannelArea();
  const gfx::Size thumb = _ThumbSize();
  const float lane = static_cast<float>(channel) * kLane;
  if (fIsVertical) {
    return {area.x0 + lane, area.y0, area.x0 + lane + thumb.w,
            area.y0 + thumb.h};
  }
  return {area.x0, area.y0 + lane, area.x0 + thumb.w, area.y0 + lane + thumb.h};
}

float BChannelSlider::ThumbDeltaFor(int32 channel) {
  float delta = 0.0;
  if (channel >= 0 && channel < CountChannels()) {
    const auto at = static_cast<std::size_t>(channel);
    const float range = ThumbRangeFor(channel);
    // NewGUI: the differences without int32 overflow (Haiku overflowed for
    // wide limits)
    const auto limitRange = static_cast<float>(
        static_cast<double>(MaxLimitList()[at]) - MinLimitList()[at]);
    if (limitRange > 0) {
      delta = static_cast<float>(static_cast<double>(ValueList()[at]) -
                                 MinLimitList()[at]) *
              range / limitRange;
    }
    if (fIsVertical) {
      delta = range - delta;
    }
  }

  return delta;
}

float BChannelSlider::ThumbRangeFor(int32 /* channel*/) {
  _UpdateFontDimens();

  const gfx::Rect bounds = Bounds();
  const gfx::Size thumb = _ThumbSize();
  float range;
  if (fIsVertical) {
    range = bounds.height() - thumb.h - (fLineFeed * 3.0f) - (kPadding * 2.0f);
  } else {
    range = bounds.width() - thumb.w - (kPadding * 2.0f);
  }

  return std::max(range, 0.0f);
}

void BChannelSlider::UpdateToolTip(int32 currentValue) {
  SetToolTip(std::to_string(currentValue));
}

// #pragma mark - accessibility

void BChannelSlider::GetAccessibleInfo(
    accessibility::AccessibleInfo* info) const {
  BChannelControl::GetAccessibleInfo(info);
  if (info == nullptr) {
    return;
  }
  info->role = accessibility::AccessibleRole::group;
  info->actions.Clear(accessibility::AccessibleAction::click);
  info->numeric_value.reset();
  info->value.clear();
}

void BChannelSlider::GetAccessibleItems(
    std::vector<accessibility::AccessibleItem>* items) const {
  if (items == nullptr) {
    return;
  }
  // the thumb frames are computed by non-const hooks; NewGUI keeps the
  // lanes in _ChannelArea(), which only reads
  const gfx::Rect area = _ChannelArea();
  const gfx::Size thumb = _ThumbSize();
  const std::span<const int32> values = ValueList();
  for (int32 channel = 0; channel < CountChannels(); channel++) {
    const auto at = static_cast<std::size_t>(channel);
    const float lane = static_cast<float>(channel) * kLane;
    accessibility::AccessibleItem item;
    item.frame = fIsVertical ? gfx::Rect{area.x0 + lane, area.y0,
                                         area.x0 + lane + thumb.w, area.y1}
                             : gfx::Rect{area.x0, area.y0 + lane, area.x1,
                                         area.y0 + lane + thumb.h};
    item.info.role = accessibility::AccessibleRole::slider;
    item.info.name = "Channel " + std::to_string(channel + 1);
    item.info.value = std::to_string(values[at]);
    item.info.numeric_value = values[at];
    item.info.minimum = MinLimitList()[at];
    item.info.maximum = MaxLimitList()[at];
    item.info.step = 1;
    if (IsEnabled()) {
      item.info.actions = accessibility::AccessibleAction::increment |
                          accessibility::AccessibleAction::decrement |
                          accessibility::AccessibleAction::set_value;
    }
    items->push_back(std::move(item));
  }
}

std::expected<void, Error> BChannelSlider::PerformAccessibleItemAction(
    int32 index, accessibility::AccessibleAction action, const BMessage& data) {
  if (index < 0 || index >= CountChannels()) {
    return Failure(ErrorCode::NotFound, "no such channel");
  }
  if (action != accessibility::AccessibleAction::increment &&
      action != accessibility::AccessibleAction::decrement &&
      action != accessibility::AccessibleAction::set_value) {
    return BChannelControl::PerformAccessibleItemAction(index, action, data);
  }
  if (!IsEnabled()) {
    return Failure(ErrorCode::NotSupported, "the sliders are disabled");
  }

  const auto at = static_cast<std::size_t>(index);
  // NewGUI: in 64 bits, the step must not overflow at the limits
  int64 value = ValueFor(index);
  if (action == accessibility::AccessibleAction::set_value) {
    const auto number = data.FindDouble("number");
    if (!number.has_value()) {
      return Failure(ErrorCode::InvalidArgument, "SetValue needs a \"number\"");
    }
    value = std::lround(std::clamp(*number, -2147483648.0, 2147483647.0));
  } else {
    value += action == accessibility::AccessibleAction::increment ? 1 : -1;
  }
  value = std::clamp<int64>(value, MinLimitList()[at], MaxLimitList()[at]);

  (void)SetValueFor(index, static_cast<int32>(value));
  Invalidate();

  // as a drag of that channel alone
  std::array<bool, kMaxChannels> mask{};
  mask[at] = true;
  // as BSlider: the change stands also without a message to send
  (void)InvokeChannel(
      nullptr, 0, CountChannels(),
      std::span<const bool>(mask.data(),
                            static_cast<std::size_t>(CountChannels())));
  return {};
}

// #pragma mark - private

void BChannelSlider::_InitData() {
  _UpdateFontDimens();

  const gfx::Rect bounds = Bounds();
  fIsVertical = bounds.height() > 0 && bounds.width() / bounds.height() < 1;
  fDragChannel = -1;
  fAllChannels = false;
  fChanging = false;
}

void BChannelSlider::_FinishChange(bool update) {
  if (fChanging) {
    const int32 numChannels = CountChannels();
    std::array<bool, kMaxChannels> inMask{};
    std::span<const bool> mask;
    if (!fAllChannels && fDragChannel >= 0) {
      inMask[static_cast<std::size_t>(fDragChannel)] = true;
      mask = std::span<const bool>(inMask.data(),
                                   static_cast<std::size_t>(numChannels));
    }

    (void)InvokeChannel(update ? ModificationMessage() : nullptr, 0,
                        numChannels, mask);
  }

  if (!update) {
    SetTracking(false);
    fChanging = false;
    Invalidate();
  }
}

void BChannelSlider::_UpdateFontDimens() {
  const text::FontHeight height =
      detail::ViewText::Height(_OwnFont(), text::TextSystem::get_default());
  fBaseLine = height.ascent + height.leading;
  fLineFeed = fBaseLine + height.descent;
}

// NewGUI: where the channels are (Haiku: the backing bitmap's frame,
// drawHere): centered, above the minimum label.
gfx::Rect BChannelSlider::_ChannelArea() const {
  const gfx::Rect bounds = Bounds();
  const gfx::Size thumb = _ThumbSize();
  const text::FontHeight height =
      detail::ViewText::Height(_OwnFont(), text::TextSystem::get_default());
  const float lineFeed = height.ascent + height.leading + height.descent;
  const float lanes =
      static_cast<float>(std::max(CountChannels() - 1, 0)) * kLane;

  float width;
  float areaHeight;
  if (fIsVertical) {
    const float range = std::max(
        bounds.height() - thumb.h - (lineFeed * 3.0f) - (kPadding * 2.0f),
        0.0f);
    width = lanes + thumb.w;
    areaHeight = thumb.h + range;
  } else {
    const float range =
        std::max(bounds.width() - thumb.w - (kPadding * 2.0f), 0.0f);
    width = thumb.w + range;
    areaHeight = lanes + thumb.h;
  }

  const float x = std::floor((bounds.width() - width) / 2.0f);
  const float y = bounds.height() - areaHeight - kPadding - lineFeed;
  return {x, y, x + width, y + areaHeight};
}

gfx::Size BChannelSlider::_ThumbSize() const {
  return fIsVertical ? kVerticalThumb : kHorizontalThumb;
}

// NewGUI: the value where the mouse is along \a channel's groove, within
// its limits (Haiku's _MouseMovedCommon() arithmetic, which was off for
// horizontal sliders).
int32 BChannelSlider::_ValueAt(int32 channel, gfx::Point where) {
  const auto at = static_cast<std::size_t>(channel);
  const gfx::Rect frame = ThumbFrameFor(channel);
  const float range = ThumbRangeFor(channel);
  const int32 minimum = MinLimitList()[at];
  const int32 maximum = MaxLimitList()[at];
  if (range <= 0) {
    return minimum;
  }

  float position;
  if (fIsVertical) {
    position = frame.y0 + frame.height() / 2 + range - where.y;
  } else {
    position = where.x - (frame.x0 + frame.width() / 2);
  }

  // NewGUI: the difference of the limits without int32 overflow, the value
  // within the limits (Haiku overflowed for wide limits)
  const float fraction = std::clamp(position / range, 0.0f, 1.0f);
  const double value =
      static_cast<double>(minimum) +
      std::round(fraction *
                 static_cast<float>(static_cast<double>(maximum) - minimum));
  return static_cast<int32>(std::clamp(value, static_cast<double>(minimum),
                                       static_cast<double>(maximum)));
}

void BChannelSlider::_MouseMovedCommon(gfx::Point where) {
  // NewGUI: SetChannelCount() may have removed the channel being dragged
  if (fDragChannel < 0 || fDragChannel >= CountChannels()) {
    return;
  }

  const int32 value = _ValueAt(fDragChannel, where);
  if (fAllChannels) {
    (void)SetAllValue(value);
  } else {
    (void)SetValueFor(fDragChannel, value);
  }

  if (ModificationMessage() != nullptr) {
    _FinishChange(true);
  }

  // draw some kind of current value tool tip
  UpdateToolTip(ValueFor(fDragChannel));
  ShowToolTip(ToolTip());

  Invalidate();
}

}  // namespace ngui
