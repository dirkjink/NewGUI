/*
 * Copyright 2015 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/DecimalSpinner.cpp (commit
 * b1d497bb69), without archiving. NewGUI: the listed scripting properties
 * are answered; the number format is the user's (NumberFormat), parsed
 * with NumberFormat::parse().
 *
 * Authors (Haiku):
 *      John Scipione, jscipione@gmail.com
 */

#include <libngui/widgets/decimal_spinner.hpp>

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/message.hpp>
#include <libngui/private/scripting_support.hpp>
#include <libngui/property_info.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/abstract_spinner.hpp>
#include <libngui/widgets/range.hpp>
#include <libngui/widgets/text_view.hpp>

#include <cassert>
#include <cmath>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ngui::widgets {

namespace {

// Ported from Haiku's sProperties.
const std::vector<PropertyInfoEntry> decimal_properties = {
    {.name = "MaxValue",
     .commands = {msg_get_property, msg_set_property},
     .specifiers = {direct_specifier},
     .usage = "The maximum value of the spinner.",
     .extra_data = 0,
     .types = {TypeCode::float64}},
    {.name = "MinValue",
     .commands = {msg_get_property, msg_set_property},
     .specifiers = {direct_specifier},
     .usage = "The minimum value of the spinner.",
     .extra_data = 0,
     .types = {TypeCode::float64}},
    {.name = "Precision",
     .commands = {msg_get_property, msg_set_property},
     .specifiers = {direct_specifier},
     .usage = "The number of decimal places of precision.",
     .extra_data = 0,
     .types = {TypeCode::int32}},
    {.name = "Step",
     .commands = {msg_get_property, msg_set_property},
     .specifiers = {direct_specifier},
     .usage = "The step size of the spinner.",
     .extra_data = 0,
     .types = {TypeCode::float64}},
    {.name = "Value",
     .commands = {msg_get_property, msg_set_property},
     .specifiers = {direct_specifier},
     .usage = "The value of the spinner.",
     .extra_data = 0,
     .types = {TypeCode::float64}},
};

double round_to(double value, std::uint32_t n) {
  return std::floor((value * std::pow(10.0, n)) + 0.5) / std::pow(10.0, n);
}

}  // namespace

DecimalSpinner::DecimalSpinner(gfx::Rect frame, std::string_view name,
                               std::string_view label,
                               std::unique_ptr<Message> message,
                               ResizingMode resizing_mode, ViewFlags flags)
    : AbstractSpinner(frame, name, label, std::move(message), resizing_mode,
                      flags) {
  init_object();
}

DecimalSpinner::DecimalSpinner(std::string_view name, std::string_view label,
                               std::unique_ptr<Message> message,
                               ViewFlags flags)
    : AbstractSpinner(name, label, std::move(message), flags) {
  init_object();
}

std::expected<void, Error> DecimalSpinner::get_supported_suites(
    Message* message) {
  if (message == nullptr) {
    return failure(ErrorCode::invalid_argument, "no message for the suites");
  }
  if (auto added =
          message->add_string("suites", "suite/vnd.Haiku-decimal-spinner");
      !added) {
    return added;
  }
  if (auto added = message->add_message(
          "messages", PropertyInfo(decimal_properties).to_message());
      !added) {
    return added;
  }
  return AbstractSpinner::get_supported_suites(message);
}

Handler* DecimalSpinner::resolve_specifier(Message* message, std::int32_t index,
                                           const Message& specifier,
                                           std::uint32_t form,
                                           std::string_view property) {
  if (PropertyInfo(decimal_properties)
          .find_match(*message, 0, form, property) >= 0) {
    return this;
  }
  return AbstractSpinner::resolve_specifier(message, index, specifier, form,
                                            property);
}

void DecimalSpinner::message_received(Message* message) {
  if ((message->what == msg_get_property ||
       message->what == msg_set_property) &&
      message->has_specifiers()) {
    const auto specifier = message->get_current_specifier();
    const std::string_view property =
        specifier.has_value() ? std::string_view(specifier->property)
                              : std::string_view();
    const bool get = message->what == msg_get_property;
    Message reply(msg_reply);
    std::optional<std::expected<void, Error>> result;
    if (property == "Precision") {
      result = script_precision(*message, get, reply);
    } else if (property == "MaxValue" || property == "MinValue" ||
               property == "Step" || property == "Value") {
      result = script_number(*message, property, get, reply);
    }
    if (result.has_value()) {
      ngui::details::send_scripting_reply(*message, std::move(reply), *result);
      return;
    }
  }
  AbstractSpinner::message_received(message);
}

// Scripting: gets or sets "Precision".
std::expected<void, Error> DecimalSpinner::script_precision(
    const Message& message, bool get, Message& reply) {
  if (get) {
    return reply.add_int32("result", static_cast<std::int32_t>(precision_));
  }
  if (const auto precision = message.find_int32("data");
      precision.has_value() && *precision >= 0) {
    set_precision(static_cast<std::uint32_t>(*precision));
    return {};
  }
  return failure(ErrorCode::bad_type, "the data is no int32 of at least 0");
}

// Scripting: gets or sets "MaxValue", "MinValue", "Step" or "Value"
// (\a property).
std::expected<void, Error> DecimalSpinner::script_number(
    const Message& message, std::string_view property, bool get,
    Message& reply) {
  if (get) {
    double value = value_;
    if (property == "MaxValue") {
      value = max_value_;
    } else if (property == "MinValue") {
      value = min_value_;
    } else if (property == "Step") {
      value = step_;
    }
    return reply.add_double("result", value);
  }
  if (const auto value = message.find_double("data")) {
    if (property == "MaxValue") {
      set_max_value(*value);
    } else if (property == "MinValue") {
      set_min_value(*value);
    } else if (property == "Step") {
      set_step(*value);
    } else {
      set_value(*value);
    }
    return {};
  }
  return failure(ErrorCode::bad_type, "the data is no double");
}

void DecimalSpinner::attached_to_window() {
  set_value(value_);

  AbstractSpinner::attached_to_window();
}

void DecimalSpinner::decrement() { set_value_by_user(value() - step()); }

void DecimalSpinner::increment() { set_value_by_user(value() + step()); }

void DecimalSpinner::set_enabled(bool enable) {
  if (is_enabled() == enable) {
    return;
  }

  set_increment_enabled(enable && value() < max_value_);
  set_decrement_enabled(enable && value() > min_value_);

  AbstractSpinner::set_enabled(enable);
}

std::uint32_t DecimalSpinner::precision() const { return precision_; }

void DecimalSpinner::set_precision(std::uint32_t precision) {
  if (precision == precision_) {
    return;
  }

  precision_ = precision;
  // NewGUI: the precision is an argument of NumberFormat::format()
}

double DecimalSpinner::min_value() const { return min_value_; }

void DecimalSpinner::set_min_value(double min) {
  min_value_ = min;
  set_value(value());
}

double DecimalSpinner::max_value() const { return max_value_; }

void DecimalSpinner::set_max_value(double max) {
  max_value_ = max;
  set_value(value());
}

Range<double> DecimalSpinner::range() const {
  return {.min = min_value_, .max = max_value_};
}

void DecimalSpinner::set_range(double min, double max) {
  // NewGUI: a reversed pair or NaN is a programming error and changes
  // nothing (ADR-141); Haiku took it, and the value ended above the maximum
  const bool ordered = min <= max;  // false for NaN as well
  assert(ordered && "set_range() with the minimum above the maximum or NaN");
  if (!ordered) {
    return;
  }
  // both limits before the value is clipped once: value_changed() may end
  // the spinner
  min_value_ = min;
  max_value_ = max;
  set_value(value());
}

double DecimalSpinner::step() const { return step_; }

void DecimalSpinner::set_step(double step) { step_ = step; }

double DecimalSpinner::value() const { return value_; }

void DecimalSpinner::set_value(std::int32_t value) {
  set_value(static_cast<double>(value));
}

void DecimalSpinner::set_value(double value) { update_value(value, false); }

void DecimalSpinner::set_value_by_user(double value) {
  // NewGUI: only a step or text of the user invokes, a call does not
  // (ADR-140, API consistency finding 51; Haiku's SetValue() invoked)
  update_value(value, true);
}

void DecimalSpinner::update_value(double value, bool by_user) {
  // clip to range
  if (value < min_value_) {
    value = min_value_;
  } else if (value > max_value_) {
    value = max_value_;
  }

  // update the text view
  text_view()->set_text(
      number_format_.format(value, static_cast<int>(precision_)));

  // update the up and down arrows
  set_increment_enabled(is_enabled() && value < max_value_);
  set_decrement_enabled(is_enabled() && value > min_value_);

  if (value == value_) {
    return;
  }

  value_ = value;
  invalidate();
  if (by_user) {
    (void)invoke();
  }

  // The hook last, and nothing of the spinner after it: it may remove the
  // spinner from its parent and destroy it.
  value_changed();
}

void DecimalSpinner::set_value_from_text() {
  const auto parsed_value = number_format_.parse(text_view()->text());
  if (parsed_value.has_value()) {
    set_value_by_user(round_to(*parsed_value, precision()));
  } else {
    // NewGUI: the text of the value again (Haiku kept what was typed)
    update_value(value_, false);
  }
}

void DecimalSpinner::get_accessible_info(
    accessibility::AccessibleInfo* info) const {
  AbstractSpinner::get_accessible_info(info);
  if (info == nullptr) {
    return;
  }
  info->numeric_value = value_;
  info->minimum = min_value_;
  info->maximum = max_value_;
  info->step = step_;
}

void DecimalSpinner::init_object() {
  min_value_ = 0.0;
  max_value_ = 100.0;
  precision_ = 2;
  step_ = 1.0;
  value_ = 0.0;

  text_view()->set_alignment(layout::HorizontalAlignment::right);

  for (std::uint32_t c = 0; c <= 42; c++) {
    text_view()->disallow_char(c);
  }

  text_view()->disallow_char('/');
  for (std::uint32_t c = 58; c <= 127; c++) {
    text_view()->disallow_char(c);
  }
}

}  // namespace ngui::widgets
