# Copyright 2026, The NewGUI Authors. All rights reserved.
# Distributed under the terms of the MIT License.
# SPDX-License-Identifier: MIT

# Compiles one source, syntax only, and passes only if the compiler rejects it
# with the expected diagnostic. CTest's WILL_FAIL would pass on any failure: a
# mistyped path would count as the expected error. For GCC and Clang.
# From the template cmake-canonical (libhello-expect-compile-error.cmake).
#
#   cmake -DCOMPILER=<c++ compiler> -DINCLUDE_DIR=<dir> "-DOPTIONS=<option> ..."
#         -DSOURCE=<file> "-DEXPECTED=<regular expression>"
#         -P NguiExpectCompileError.cmake
separate_arguments(options UNIX_COMMAND "${OPTIONS}")
execute_process(
    COMMAND "${COMPILER}" -std=c++23 -fsyntax-only "-I${INCLUDE_DIR}" ${options} "${SOURCE}"
    RESULT_VARIABLE result
    OUTPUT_VARIABLE output
    ERROR_VARIABLE output)
if(result STREQUAL "0")
    message(FATAL_ERROR "${SOURCE} compiled, but must not")
endif()
if(NOT output MATCHES "${EXPECTED}")
    message(FATAL_ERROR "${SOURCE} did not compile, but without a diagnostic that matches '${EXPECTED}':\n${output}")
endif()
message(STATUS "${SOURCE} did not compile, as expected")
