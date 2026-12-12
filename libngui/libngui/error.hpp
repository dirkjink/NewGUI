/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <cstdint>
#include <expected>
#include <string>
#include <utility>

#include <libngui/export.hpp>

namespace ngui {

/*! The kind of an error. Replaces Haiku's status_t codes; the list names the
     Haiku code each one takes over when code is ported (CONVENTION.md, section
    N2.2).
*/
enum class ErrorCode : std::uint8_t {
  invalid_argument, /*!< An argument is out of its domain (B_BAD_VALUE). */
  out_of_range,     /*!< An index or position is out of range (B_BAD_INDEX). */
  not_supported, /*!< The operation is not supported here (B_NOT_SUPPORTED). */
  not_found,     /*!< Something looked up does not exist (B_NAME_NOT_FOUND,
                     B_ENTRY_NOT_FOUND). */
  out_of_memory, /*!< An allocation failed (B_NO_MEMORY). */
  bad_data,      /*!< Input data is malformed (B_BAD_DATA). */
  io_error,      /*!< Reading or writing failed (B_IO_ERROR). */
  timed_out,     /*!< A wait ended before it succeeded (B_TIMED_OUT,
                     B_WOULD_BLOCK). */
  bad_type,      /*!< A value has another type than asked for (B_BAD_TYPE). */
  bad_script_syntax /*!< A scripting message has no specifier where one is
                       needed, or one its target does not understand
                       (B_BAD_SCRIPT_SYNTAX, specification 20.7). */
};

/*! The error type of the API: every fallible function returns
    `std::expected<T, ngui::Error>`, no exception crosses the API boundary
    (CONVENTION.md, section N2.2). failure() builds the error value.
*/
struct Error {
  ErrorCode code;      /*!< What went wrong. */
  std::string message; /*!< Details for a human, may be empty. */

  bool operator==(const Error& other) const = default;
  /*!< Same code and same message. */
};

/*! The name of \a code as written in the source, e.g. "invalid_argument". */
LIBNGUI_EXPORT
const char* error_code_name(ErrorCode code);

/*! The error value for a `std::expected<T, ngui::Error>`:
    `return ngui::Failure(ngui::ErrorCode::invalid_argument, "negative width");`
*/
[[nodiscard]] inline std::unexpected<Error> failure(ErrorCode code,
                                                    std::string message = {}) {
  return std::unexpected<Error>(Error{code, std::move(message)});
}

}  // namespace ngui
