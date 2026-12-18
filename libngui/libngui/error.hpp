/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief ErrorCode and Error, the error value of the toolkit's std::expected
/// results.

#include <cstdint>
#include <expected>
#include <string>
#include <utility>

#include <libngui/export.hpp>

namespace ngui {

/// The kind of an error. Replaces Haiku's status_t codes; the list names the
/// Haiku code each one takes over when code is ported (CONVENTION.md, section
/// N2.2).
enum class ErrorCode : std::uint8_t {
  invalid_argument,  ///< An argument is out of its domain (B_BAD_VALUE).
  out_of_range,      ///< An index or position is out of range (B_BAD_INDEX).
  not_supported,     ///< The operation is not supported here (B_NOT_SUPPORTED).
  /// Something looked up does not exist (B_NAME_NOT_FOUND, B_ENTRY_NOT_FOUND).
  not_found,
  out_of_memory,  ///< An allocation failed (B_NO_MEMORY).
  bad_data,       ///< Input data is malformed (B_BAD_DATA).
  io_error,       ///< Reading or writing failed (B_IO_ERROR).
  /// A wait ended before it succeeded (B_TIMED_OUT, B_WOULD_BLOCK).
  timed_out,
  bad_type,  ///< A value has another type than asked for (B_BAD_TYPE).
  /// A scripting message has no specifier where one is needed, or one its
  /// target does not understand (B_BAD_SCRIPT_SYNTAX, specification 20.7).
  bad_script_syntax,
  /// Something to register is registered already (NewGUI; Haiku used
  /// B_NAME_IN_USE or B_BAD_VALUE).
  already_exists,
  /// The state changed since it was read, e.g. a clipboard written meanwhile
  /// (NewGUI; Haiku used B_BAD_VALUE).
  conflict
};

/// The error type of the API: every function that can fail at run time
/// returns `std::expected<T, ngui::Error>`, no exception crosses the API
/// boundary (CONVENTION.md, section N2.2). A programming error asserts and is
/// ignored instead (ADR-138). failure() builds the error value.
struct Error {
  ErrorCode code;       ///< What went wrong.
  std::string message;  ///< Details for a human, may be empty.

  /// Same code and same message.
  /// \param other The error to compare with.
  /// \return true if code and message are both equal, false otherwise.
  bool operator==(const Error& other) const = default;
};

/// The name of \a code in CamelCase, e.g. "InvalidArgument" for
/// ErrorCode::invalid_argument.
/// \param code The code to name.
/// \return The name, a static string that is never freed; "Unknown" for a value
/// outside the enum.
LIBNGUI_EXPORT
const char* error_code_name(ErrorCode code);

/// The error value for a `std::expected<T, ngui::Error>`:
/// `return ngui::failure(ngui::ErrorCode::invalid_argument, "negative width");`
/// \param code What went wrong.
/// \param message Details for a human; may be empty.
/// \return An std::unexpected holding Error{code, message}, which converts to
/// any `std::expected<T, ngui::Error>`.
[[nodiscard]] inline std::unexpected<Error> failure(ErrorCode code,
                                                    std::string message = {}) {
  return std::unexpected<Error>(
      Error{.code = code, .message = std::move(message)});
}

}  // namespace ngui
