# Copyright 2026, The NewGUI Authors. All rights reserved.
# Distributed under the terms of the MIT License.
# SPDX-License-Identifier: MIT

# The test MessagingOnly.LinksNoToolkit: PROGRAM, which uses messaging only and
# links the static libngui, contains Looper and nothing of the toolkit
# (ADR-152). One include or call from messaging into the toolkit would bring
# all of it into every program.
#   cmake -DNM=<nm> -DPROGRAM=<file> -P check_symbols.cmake
execute_process(COMMAND "${NM}" "${PROGRAM}"
    OUTPUT_VARIABLE symbols
    COMMAND_ERROR_IS_FATAL ANY)

# Mangled names (Itanium ABI): ngui::Looper::..., so that a program without
# symbols does not pass.
if(NOT symbols MATCHES "N4ngui6Looper")
    message(FATAL_ERROR "${PROGRAM} has no symbol of ngui::Looper: is it stripped?")
endif()
foreach(class IN ITEMS 4View 6Window 11Application 4look11ControlLook 6remote7details)
    string(REGEX MATCH "[^\n]* [TtWwVvDdBb] [^\n]*N4ngui${class}[^\n]*" found "${symbols}")
    if(found)
        message(FATAL_ERROR "a program with messaging only links the toolkit: ${found}")
    endif()
endforeach()
