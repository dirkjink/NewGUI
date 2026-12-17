/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/error.hpp>

namespace ngui {

const char* error_code_name(ErrorCode code) {
  switch (code) {
    case ErrorCode::invalid_argument:
      return "InvalidArgument";
    case ErrorCode::out_of_range:
      return "OutOfRange";
    case ErrorCode::not_supported:
      return "NotSupported";
    case ErrorCode::not_found:
      return "NotFound";
    case ErrorCode::out_of_memory:
      return "OutOfMemory";
    case ErrorCode::bad_data:
      return "BadData";
    case ErrorCode::io_error:
      return "IoError";
    case ErrorCode::timed_out:
      return "TimedOut";
    case ErrorCode::bad_type:
      return "BadType";
    case ErrorCode::bad_script_syntax:
      return "BadScriptSyntax";
    case ErrorCode::already_exists:
      return "AlreadyExists";
    case ErrorCode::conflict:
      return "Conflict";
  }
  return "Unknown";
}

}  // namespace ngui
