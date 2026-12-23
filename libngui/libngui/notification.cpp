/*
 * Copyright 2010-2017, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/app/Notification.cpp (commit b1d497bb69)
 */

#include <libngui/notification.hpp>

#include <libngui/application.hpp>
#include <libngui/clock.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/gfx/icon_utils.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/message.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/private/application_private.hpp>
#include <libngui/private/foundation/utf8_text.hpp>

#include <algorithm>
#include <cassert>
#include <chrono>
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

namespace ngui {

namespace {

// "application/x-vnd.example-mail" gives "example-mail".
std::string name_of(const std::string& signature) {
  std::string_view name = signature;
  if (const auto slash = name.rfind('/'); slash != std::string_view::npos) {
    name.remove_prefix(slash + 1);
  }
  if (name.starts_with("x-vnd.")) {
    name.remove_prefix(6);
  }
  return std::string(name);
}

platform::extension::NotificationSpec::Kind kind_of(NotificationType type) {
  switch (type) {
    case NotificationType::important:
      return platform::extension::NotificationSpec::Kind::important;
    case NotificationType::error:
      return platform::extension::NotificationSpec::Kind::error;
    case NotificationType::progress:
      return platform::extension::NotificationSpec::Kind::progress;
    case NotificationType::information:
      break;
  }
  return platform::extension::NotificationSpec::Kind::information;
}

// Haiku's notification icon of \a type (data/icons/haiku/svg/Notify_*, by
// Humdinger's grading: Notice "your normal info", Achtung "slightly more
// interesting than a notice", Danger the last level of escalation).
std::string_view icon_name_of(NotificationType type) {
  switch (type) {
    case NotificationType::important:
      return "Notify_Achtung";
    case NotificationType::error:
      return "Notify_Danger";
    case NotificationType::information:
    case NotificationType::progress:
      break;
  }
  return "Notify_Notice";
}

// The side of the icon send() draws when the notification has none: the
// systems scale it down, so it stays sharp on screens of a higher density.
constexpr float default_icon_size = 64;

// The most pixels of an icon: 4096 × 4096. As RGBA bytes that is the
// longest array a D-Bus message holds (64 MiB), which is how the icon
// reaches the desktop on Linux.
constexpr std::int64_t max_icon_pixels = std::int64_t{4096} * 4096;

// \a icon into \a spec as RGBA bytes, not premultiplied.
void put_icon(platform::extension::NotificationSpec& spec,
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
  for (std::size_t y = 0; std::cmp_less(y, spec.icon_height); y++) {
    for (std::size_t x = 0; x < width; x++) {
      const std::span<const std::uint8_t> from =
          bits.subspan((y * row) + (x * 4), 4);
      const std::span<std::uint8_t> to =
          std::span(spec.icon).subspan((y * width + x) * 4, 4);
      to[0] = from[2];
      to[1] = from[1];
      to[2] = from[0];
      to[3] = from[3];
    }
  }
}

}  // namespace

Notification::Notification(NotificationType type)
    : type_(type),
      source_signature_(details::app_signature()),
      source_name_(name_of(source_signature_)) {}

Notification::Notification(const Notification& other)
    : type_(other.type_),
      source_signature_(other.source_signature_),
      source_name_(other.source_name_),
      group_(other.group_),
      title_(other.title_),
      content_(other.content_),
      id_(other.id_),
      progress_(other.progress_),
      on_click_(other.on_click_),
      icon_(other.icon_ != nullptr ? std::make_unique<gfx::Bitmap>(*other.icon_)
                                   : nullptr) {}

Notification& Notification::operator=(const Notification& other) {
  if (this != &other) {
    Notification copy(other);
    *this = std::move(copy);
  }
  return *this;
}

Notification::Notification(Notification&& other) noexcept = default;

Notification& Notification::operator=(Notification&& other) noexcept = default;

Notification::~Notification() = default;

const std::string& Notification::source_signature() const {
  return source_signature_;
}

const std::string& Notification::source_name() const { return source_name_; }

NotificationType Notification::type() const { return type_; }

const std::string& Notification::group() const { return group_; }

void Notification::set_group(std::string_view group) { group_ = group; }

const std::string& Notification::title() const { return title_; }

void Notification::set_title(std::string_view title) { title_ = title; }

const std::string& Notification::content() const { return content_; }

void Notification::set_content(std::string_view content) { content_ = content; }

const std::string& Notification::message_id() const { return id_; }

void Notification::set_message_id(std::string_view id) { id_ = id; }

float Notification::progress() const { return progress_; }

void Notification::set_progress(float progress) {
  // Haiku clamps the same way; NaN counts as nothing done
  progress_ = std::isnan(progress) ? 0.0F : std::clamp(progress, 0.0F, 1.0F);
}

const Message* Notification::on_click_message() const {
  return on_click_.has_value() ? &*on_click_ : nullptr;
}

void Notification::set_on_click_message(const Message* message) {
  if (message != nullptr) {
    on_click_ = *message;
  } else {
    on_click_.reset();
  }
}

const gfx::Bitmap* Notification::icon() const { return icon_.get(); }

std::expected<void, Error> Notification::set_icon(const gfx::Bitmap* icon) {
  if (icon == nullptr) {
    icon_.reset();
    return {};
  }
  if (!icon->is_valid()) {
    return failure(ErrorCode::invalid_argument, "invalid icon");
  }
  const std::int64_t pixels =
      std::int64_t{icon->pixel_width()} * std::int64_t{icon->pixel_height()};
  if (pixels > max_icon_pixels) {
    return failure(ErrorCode::invalid_argument,
                   "an icon of more than 4096 x 4096 pixels");
  }
  icon_ = std::make_unique<gfx::Bitmap>(*icon);
  return {};
}

std::expected<void, Error> Notification::send(
    std::optional<Clock::Time> timeout) const {
  const details::PlatformUse use;
  platform::extension::Platform* platform = use.get();
  if (platform == nullptr) {
    return failure(ErrorCode::not_supported, "no running application");
  }
  platform::extension::NotificationSpec spec;
  spec.kind = kind_of(type_);
  // The systems take UTF-8 only (libdbus ends the process over other
  // bytes): what is none goes on as U+FFFD.
  spec.application = details::well_formed_utf8(source_name_);
  spec.group = details::well_formed_utf8(group_);
  spec.title = details::well_formed_utf8(title_);
  spec.content = details::well_formed_utf8(content_);
  spec.id = details::well_formed_utf8(id_);
  spec.progress = progress_;
  assert((!timeout.has_value() || *timeout >= Clock::Time::zero()) &&
         "Notification::send(): a negative timeout");
  // the platform's: negative for as long as the system likes
  spec.timeout = timeout.has_value()
                     ? std::chrono::duration_cast<std::chrono::milliseconds>(
                           std::max(*timeout, Clock::Time::zero()))
                     : std::chrono::milliseconds(-1);
  spec.target = app_messenger();
  spec.on_click = on_click_;
  if (icon_ != nullptr) {
    put_icon(spec, *icon_);
  } else {
    // Haiku's notification icon of the type; without a vector icon
    // renderer none
    gfx::Bitmap icon({0, 0, default_icon_size, default_icon_size},
                     gfx::ColorSpace::rgba32);
    if (gfx::IconUtils::get_system_icon(icon_name_of(type_), icon)
            .has_value()) {
      put_icon(spec, icon);
    }
  }
  return platform->show_notification(spec);
}

}  // namespace ngui
