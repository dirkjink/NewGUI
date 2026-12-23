# Copyright 2026, The NewGUI Authors. All rights reserved.
# Distributed under the terms of the MIT License.
# SPDX-License-Identifier: MIT

# API reference of libngui with Doxygen: the target libngui_api_docs writes
# HTML to <build>/api/html. Input are the public headers, the generated ones
# in the build directory included (version.hpp), and the main page in
# docs/libngui.dox. Every Doxygen warning fails the target, an undocumented
# element of the public API included, so the reference stays complete
# (the template's rule CODE-36). Included by the package's CMakeLists.txt with
# LIBNGUI_BUILD_API_DOCS.

find_package(Doxygen 1.9.8 REQUIRED)

set(DOXYGEN_PROJECT_NAME "NewGUI")
set(DOXYGEN_PROJECT_NUMBER "${PROJECT_VERSION}")
set(DOXYGEN_PROJECT_BRIEF "${PROJECT_DESCRIPTION}")
set(DOXYGEN_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/api")
set(DOXYGEN_GENERATE_LATEX NO)
# Include paths as a consumer writes them: <libngui/widgets/button.hpp>.
set(DOXYGEN_FULL_PATH_NAMES YES)
set(DOXYGEN_STRIP_FROM_PATH "${PROJECT_SOURCE_DIR}" "${PROJECT_BINARY_DIR}")
set(DOXYGEN_STRIP_FROM_INC_PATH ${DOXYGEN_STRIP_FROM_PATH})
set(DOXYGEN_RECURSIVE YES)
set(DOXYGEN_FILE_PATTERNS "*.hpp" "*.dox")
# Not part of the supported API: the internal headers (never installed) and
# the public-facing implementation details (installed, but not supported).
set(DOXYGEN_EXCLUDE_PATTERNS "*/private/*")
set(DOXYGEN_EXCLUDE_SYMBOLS "ngui::details" "details")
set(DOXYGEN_EXTRACT_ALL NO)
set(DOXYGEN_WARN_IF_UNDOCUMENTED YES)
# A documented function without \param for each parameter, or without
# \return for its value, is incomplete as well (CODE-36).
set(DOXYGEN_WARN_NO_PARAMDOC YES)
set(DOXYGEN_WARN_AS_ERROR FAIL_ON_WARNINGS)
set(DOXYGEN_QUIET YES)
# The sources have no tabs since they are formatted (the template's rule
# CODE-12); 4 is Doxygen's width for any that come back.
set(DOXYGEN_TAB_SIZE 4)
# The export macros are noise in a signature: expanded to nothing.
set(DOXYGEN_ENABLE_PREPROCESSING YES)
set(DOXYGEN_MACRO_EXPANSION YES)
set(DOXYGEN_EXPAND_ONLY_PREDEF YES)
set(DOXYGEN_PREDEFINED LIBNGUI_EXPORT= LIBNGUI_SKIA_EXPORT= LIBNGUI_BLEND2D_EXPORT= LIBNGUI_TEXT_EXPORT=
    LIBNGUI_SVG_EXPORT= LIBNGUI_REMOTE_EXPORT= LIBNGUI_TESTKIT_EXPORT=)
# Reproducible output: no generation date in the page footers, and no
# graphs, which would depend on whether Graphviz happens to be installed.
set(DOXYGEN_TIMESTAMP NO)
set(DOXYGEN_HAVE_DOT NO)

# The source directory is searched for *.hpp only: the sources and unit
# tests sit next to the headers (P1204R0). Of the generated headers only
# version.hpp is documented; export.hpp and the export_*.hpp of the other
# libraries are written by CMake (GenerateExportHeader) and hold no API of
# their own.
doxygen_add_docs(libngui_api_docs
    "${PROJECT_SOURCE_DIR}/docs/libngui.dox"
    "${PROJECT_SOURCE_DIR}/libngui"
    "${PROJECT_BINARY_DIR}/libngui/version.hpp"
    COMMENT "Generating the libngui API reference with Doxygen")
