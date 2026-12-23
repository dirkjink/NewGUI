/*
 * Copyright 2015 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/Spinner.cpp (commit b1d497bb69),
 * without archiving. NewGUI: the listed scripting properties are answered.
 *
 * Authors (Haiku):
 *      John Scipione, jscipione@gmail.com
 */

#include <libngui/widgets/spinner.hpp>

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/message.hpp>
#include <libngui/private/scripting_support.hpp>
#include <libngui/private/view_private.hpp>
#include <libngui/property_info.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/abstract_spinner.hpp>
#include <libngui/widgets/control.hpp>
#include <libngui/widgets/range.hpp>
#include <libngui/widgets/text_view.hpp>

#include <algorithm>
#include <cassert>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace ngui::widgets {

namespace {

// Ported from Haiku's sProperties.
const std::vector<PropertyInfoEntry> spinner_properties = {
    {.name = "MaxValue",
     .commands = {msg_get_property, msg_set_property},
     .specifiers = {direct_specifier},
     .usage = "The maximum value of the spinner.",
     .extra_data = 0,
     .types = {TypeCode::int32}},
    {.name = "MinValue",
     .commands = {msg_get_property, msg_set_property},
     .specifiers = {direct_specifier},
     .usage = "The minimum value of the spinner.",
     .extra_data = 0,
     .types = {TypeCode::int32}},
    {.name = "Value",
     .commands = {msg_get_property, msg_set_property},
     .specifiers = {direct_specifier},
     .usage = "The value of the spinner.",
     .extra_data = 0,
     .types = {TypeCode::int32}},
};

}  // namespace

Spinner::Spinner(gfx::Rect frame, std::string_view name, std::string_view label,
                 std::unique_ptr<Message> message, ResizingMode resizing_mode,
                 ViewFlags flags)
    : AbstractSpinner(frame, name, label, std::move(message), resizing_mode,
                      flags) {
  init_object();
}

Spinner::Spinner(std::string_view name, std::string_view label,
                 std::unique_ptr<Message> message, ViewFlags flags)
    : AbstractSpinner(name, label, std::move(message), flags) {
  init_object();
}

void Spinner::increment() {
  // NewGUI: not past the largest int32
  if (value() < max_value_) {
    set_value_by_user(value() + 1);
  }
}

void Spinner::decrement() {
  // NewGUI: not past the smallest int32
  if (value() > min_value_) {
    set_value_by_user(value() - 1);
  }
}

std::expected<void, Error> Spinner::get_supported_suites(Message* message) {
  if (message == nullptr) {
    return failure(ErrorCode::invalid_argument, "no message for the suites");
  }
  if (auto added =
          message->add_string("suites", "suite/vnd.Haiku-intenger-spinner");
      !added) {
    return added;
  }
  if (auto added = message->add_message(
          "messages", PropertyInfo(spinner_properties).to_message());
      !added) {
    return added;
  }
  return AbstractSpinner::get_supported_suites(message);
}

Handler* Spinner::resolve_specifier(Message* message, std::int32_t index,
                                    const Message& specifier,
                                    std::uint32_t form,
                                    std::string_view property) {
  if (property != "Value" &&
      PropertyInfo(spinner_properties)
              .find_match(*message, 0, form, property) >= 0) {
    return this;
  }
  return AbstractSpinner::resolve_specifier(message, index, specifier, form,
                                            property);
}

void Spinner::message_received(Message* message) {
  if ((message->what == msg_get_property ||
       message->what == msg_set_property) &&
      message->has_specifiers()) {
    const auto specifier = message->get_current_specifier();
    if (specifier.has_value() && (specifier->property == "MinValue" ||
                                  specifier->property == "MaxValue")) {
      const bool minimum = specifier->property == "MinValue";
      Message reply(msg_reply);
      std::expected<void, Error> result;
      if (message->what == msg_get_property) {
        result = reply.add_int32("result", minimum ? min_value_ : max_value_);
      } else if (const auto value = message->find_int32("data")) {
        minimum ? set_min_value(*value) : set_max_value(*value);
      } else {
        result = failure(ErrorCode::bad_type, "the data is no int32");
      }
      ngui::details::send_scripting_reply(*message, std::move(reply), result);
      return;
    }
  }
  AbstractSpinner::message_received(message);
}

void Spinner::attached_to_window() {
  set_value(value());

  AbstractSpinner::attached_to_window();
}

void Spinner::set_enabled(bool enable) {
  if (is_enabled() == enable) {
    return;
  }

  set_increment_enabled(enable && value() < max_value_);
  set_decrement_enabled(enable && value() > min_value_);

  AbstractSpinner::set_enabled(enable);
}

std::int32_t Spinner::min_value() const { return min_value_; }

void Spinner::set_min_value(std::int32_t min) {
  min_value_ = min;
  // NewGUI: the pair stays ordered, the other limit moves along; so two
  // single calls give a range in either order (Haiku kept a minimum above
  // the maximum)
  max_value_ = std::max(max_value_, min);
  set_value(value());
}

std::int32_t Spinner::max_value() const { return max_value_; }

void Spinner::set_max_value(std::int32_t max) {
  max_value_ = max;
  // NewGUI: the pair stays ordered, as for set_min_value()
  min_value_ = std::min(min_value_, max);
  set_value(value());
}

Range<std::int32_t> Spinner::range() const {
  return {.min = min_value_, .max = max_value_};
}

void Spinner::set_range(std::int32_t min, std::int32_t max) {
  // NewGUI: a reversed pair is a programming error and changes nothing
  // (ADR-141); Haiku took it, and the value ended above the maximum
  assert(min <= max && "set_range() with the minimum above the maximum");
  if (min > max) {
    return;
  }
  // both limits before the value is clipped once: value_changed() may end
  // the spinner
  min_value_ = min;
  max_value_ = max;
  set_value(value());
}

void Spinner::set_value(std::int32_t value) { update_value(value, false); }

void Spinner::set_value_by_user(std::int32_t value) {
  // NewGUI: only a step or text of the user invokes, a call does not
  // (ADR-140; Haiku's SetValue() invoked)
  update_value(value, true);
}

void Spinner::update_value(std::int32_t value, bool by_user) {
  // clip to range
  if (value < min_value_) {
    value = min_value_;
  } else if (value > max_value_) {
    value = max_value_;
  }

  // update the text view
  text_view()->set_text(std::to_string(value));

  // update the up and down arrows
  set_increment_enabled(is_enabled() && value < max_value_);
  set_decrement_enabled(is_enabled() && value > min_value_);

  if (value == this->value()) {
    return;
  }

  Control::set_value(value);
  invalidate();
  if (by_user) {
    // an override may destroy the spinner (ADR-150)
    const ngui::details::ViewWatch watch(this);
    (void)invoke();
    if (watch.destroyed()) {
      return;
    }
  }

  // The hook last, and nothing of the spinner after it: it may remove the
  // spinner from its parent and destroy it.
  value_changed();
}

void Spinner::set_value_from_text() {
  // NewGUI: read as atol() reads (white space, a sign, digits; else 0),
  // but in 64 bits and saturated, since atol() is undefined for a number
  // it cannot represent; then within int32
  std::string_view text = text_view()->text();
  const std::size_t start = text.find_first_not_of(" \t\n\v\f\r");
  text.remove_prefix(start != std::string_view::npos ? start : text.size());
  if (text.size() > 1 && text[0] == '+' && text[1] != '-') {
    text.remove_prefix(1);
  }
  std::int64_t value = 0;
  const std::from_chars_result result =
      std::from_chars(text.data(), text.data() + text.size(), value);
  // NewGUI: text that is no number keeps the value and shows it again, as
  // in DecimalSpinner (atol() made it 0)
  if (result.ec == std::errc::invalid_argument) {
    update_value(this->value(), false);
    return;
  }
  if (result.ec == std::errc::result_out_of_range) {
    value = text.starts_with('-') ? std::numeric_limits<std::int64_t>::min()
                                  : std::numeric_limits<std::int64_t>::max();
  }
  set_value_by_user(static_cast<std::int32_t>(
      std::clamp<std::int64_t>(value, std::numeric_limits<std::int32_t>::min(),
                               std::numeric_limits<std::int32_t>::max())));
}

void Spinner::get_accessible_info(accessibility::AccessibleInfo* info) const {
  AbstractSpinner::get_accessible_info(info);
  if (info == nullptr) {
    return;
  }
  info->numeric_value = value();
  info->minimum = min_value_;
  info->maximum = max_value_;
  info->step = 1;
}

void Spinner::init_object() {
  min_value_ = std::numeric_limits<std::int32_t>::min();
  max_value_ = std::numeric_limits<std::int32_t>::max();

  text_view()->set_alignment(layout::HorizontalAlignment::right);

  for (std::uint32_t c = 0; c <= 42; c++) {
    text_view()->disallow_char(c);
  }

  text_view()->disallow_char(',');

  for (std::uint32_t c = 46; c <= 47; c++) {
    text_view()->disallow_char(c);
  }

  for (std::uint32_t c = 58; c <= 127; c++) {
    text_view()->disallow_char(c);
  }
}

}  // namespace ngui::widgets
