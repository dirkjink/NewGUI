/*
 * Copyright 2010-2017, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/notification.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <span>
#include <string_view>
#include <utility>

#include <libngui/application.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/gfx/icon_utils.hpp>
#include <libngui/platform/extension/platform.hpp>

#include <libngui/private/application_private.hpp>

namespace ngui {

namespace {

// "application/x-vnd.example-mail" gives "example-mail".
std::string NameOf(const std::string& signature) {
  std::string_view name = signature;
  if (const auto slash = name.rfind('/'); slash != std::string_view::npos) {
    name.remove_prefix(slash + 1);
  }
  if (name.starts_with("x-vnd.")) {
    name.remove_prefix(6);
  }
  return std::string(name);
}

platform::extension::NotificationSpec::Kind KindOf(BNotificationType type) {
  switch (type) {
    case BNotificationType::Important:
      return platform::extension::NotificationSpec::Kind::important;
    case BNotificationType::Error:
      return platform::extension::NotificationSpec::Kind::error;
    case BNotificationType::Progress:
      return platform::extension::NotificationSpec::Kind::progress;
    case BNotificationType::Information:
      break;
  }
  return platform::extension::NotificationSpec::Kind::information;
}

// Haiku's notification icon of \a type (data/icons/haiku/svg/Notify_*, by
// Humdinger's grading: Notice "your normal info", Achtung "slightly more
// interesting than a notice", Danger the last level of escalation).
std::string_view IconNameOf(BNotificationType type) {
  switch (type) {
    case BNotificationType::Important:
      return "Notify_Achtung";
    case BNotificationType::Error:
      return "Notify_Danger";
    case BNotificationType::Information:
    case BNotificationType::Progress:
      break;
  }
  return "Notify_Notice";
}

// The side of the icon Send() draws when the notification has none: the
// systems scale it down, so it stays sharp on screens of a higher density.
constexpr float kDefaultIconSize = 64;

// \a icon into \a spec as RGBA bytes, not premultiplied.
void PutIcon(platform::extension::NotificationSpec& spec,
             const gfx::Bitmap& icon) {
  // B_RGBA32 lies as B, G, R, A in memory
  gfx::Bitmap rgba(icon.bounds(), gfx::ColorSpace::rgba32);
  if (!rgba.is_valid() || !rgba.import_bits(icon).has_value()) {
    return;
  }
  const gfx::Rect bounds = rgba.bounds();
  spec.icon_width = static_cast<std::int32_t>(bounds.x1 - bounds.x0);
  spec.icon_height = static_cast<std::int32_t>(bounds.y1 - bounds.y0);
  const auto row = static_cast<std::size_t>(rgba.bytes_per_row());
  const auto width = static_cast<std::size_t>(spec.icon_width);
  spec.icon.resize(width * static_cast<std::size_t>(spec.icon_height) * 4);
  const std::span<const std::uint8_t> bits = std::as_const(rgba).bits();
  for (std::size_t y = 0; y < static_cast<std::size_t>(spec.icon_height); y++) {
    for (std::size_t x = 0; x < width; x++) {
      const std::uint8_t* from = bits.data() + y * row + x * 4;
      std::uint8_t* to = spec.icon.data() + (y * width + x) * 4;
      to[0] = from[2];
      to[1] = from[1];
      to[2] = from[0];
      to[3] = from[3];
    }
  }
}

}  // namespace

BNotification::BNotification(BNotificationType type)
    : fType(type),
      fSourceSignature(detail::AppSignature()),
      fSourceName(NameOf(fSourceSignature)) {}

BNotification::BNotification(const BNotification& other)
    : fType(other.fType),
      fSourceSignature(other.fSourceSignature),
      fSourceName(other.fSourceName),
      fGroup(other.fGroup),
      fTitle(other.fTitle),
      fContent(other.fContent),
      fID(other.fID),
      fProgress(other.fProgress),
      fOnClick(other.fOnClick),
      fIcon(other.fIcon != nullptr ? std::make_unique<gfx::Bitmap>(*other.fIcon)
                                   : nullptr) {}

BNotification& BNotification::operator=(const BNotification& other) {
  if (this != &other) {
    BNotification copy(other);
    *this = std::move(copy);
  }
  return *this;
}

BNotification::BNotification(BNotification&& other) noexcept = default;

BNotification& BNotification::operator=(BNotification&& other) noexcept =
    default;

BNotification::~BNotification() = default;

const std::string& BNotification::SourceSignature() const {
  return fSourceSignature;
}

const std::string& BNotification::SourceName() const { return fSourceName; }

BNotificationType BNotification::Type() const { return fType; }

const std::string& BNotification::Group() const { return fGroup; }

void BNotification::SetGroup(std::string_view group) { fGroup = group; }

const std::string& BNotification::Title() const { return fTitle; }

void BNotification::SetTitle(std::string_view title) { fTitle = title; }

const std::string& BNotification::Content() const { return fContent; }

void BNotification::SetContent(std::string_view content) { fContent = content; }

const std::string& BNotification::MessageID() const { return fID; }

void BNotification::SetMessageID(std::string_view id) { fID = id; }

float BNotification::Progress() const { return fProgress; }

void BNotification::SetProgress(float progress) {
  // Haiku clamps the same way; NaN counts as nothing done
  fProgress = std::isnan(progress) ? 0.0f : std::clamp(progress, 0.0f, 1.0f);
}

const BMessage* BNotification::OnClickMessage() const {
  return fOnClick.has_value() ? &*fOnClick : nullptr;
}

void BNotification::SetOnClickMessage(const BMessage& message) {
  fOnClick = message;
}

void BNotification::ClearOnClickMessage() { fOnClick.reset(); }

const gfx::Bitmap* BNotification::Icon() const { return fIcon.get(); }

std::expected<void, Error> BNotification::SetIcon(const gfx::Bitmap* icon) {
  if (icon == nullptr) {
    fIcon.reset();
    return {};
  }
  if (!icon->is_valid()) {
    return Failure(ErrorCode::InvalidArgument, "invalid icon");
  }
  fIcon = std::make_unique<gfx::Bitmap>(*icon);
  return {};
}

std::expected<void, Error> BNotification::Send(Clock::Time timeout) const {
  const detail::PlatformUse use;
  platform::extension::Platform* platform = use.Get();
  if (platform == nullptr) {
    return Failure(ErrorCode::NotSupported, "no running application");
  }
  platform::extension::NotificationSpec spec;
  spec.kind = KindOf(fType);
  spec.application = fSourceName;
  spec.group = fGroup;
  spec.title = fTitle;
  spec.content = fContent;
  spec.id = fID;
  spec.progress = fProgress;
  spec.timeout =
      timeout < Clock::Time::zero()
          ? std::chrono::milliseconds(-1)
          : std::chrono::duration_cast<std::chrono::milliseconds>(timeout);
  spec.target = AppMessenger();
  spec.on_click = fOnClick;
  if (fIcon != nullptr) {
    PutIcon(spec, *fIcon);
  } else {
    // Haiku's notification icon of the type; without a vector icon
    // renderer none
    gfx::Bitmap icon({0, 0, kDefaultIconSize, kDefaultIconSize},
                     gfx::ColorSpace::rgba32);
    if (gfx::IconUtils::get_system_icon(IconNameOf(fType), &icon).has_value()) {
      PutIcon(spec, icon);
    }
  }
  return platform->show_notification(spec);
}

}  // namespace ngui
