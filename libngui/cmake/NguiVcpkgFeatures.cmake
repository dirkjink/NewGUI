# Copyright 2026, The NewGUI Authors. All rights reserved.
# Distributed under the terms of the MIT License.
# SPDX-License-Identifier: MIT

# The CMake options are the only switch of an optional part (API consistency
# analysis 2026-12-16T15-02-14, finding 75): the vcpkg manifest features
# follow from them, so that vcpkg builds what is used and nothing that is not.
#
# ngui_vcpkg_features_from_options() runs before the first project(), where
# the vcpkg toolchain reads VCPKG_MANIFEST_FEATURES. The options are not
# declared yet there; it reads what -D or a preset set and takes their
# defaults otherwise. Features asked for directly stay (a consumer of an
# installed libngui still names the ones that installation needs).
#
# ngui_vcpkg_features_check() runs after the options are declared and warns
# about a feature asked for directly whose option is off: vcpkg would build
# it for nothing.

# The pairs: option, then feature.
set(ngui_vcpkg_feature_options
    LIBNGUI_WITH_SKIA skia
    LIBNGUI_WITH_BLEND2D blend2d
    LIBNGUI_WITH_TEXT text
    LIBNGUI_WITH_SVG svg
    LIBNGUI_WITH_SDL3 sdl3
    LIBNGUI_WITH_ACCESSKIT accessibility
    NEWGUI_BUILD_BENCHMARKS bench)

# Whether the tests or the test kit need GoogleTest and libpng (feature
# tests): BUILD_TESTING (CTest's, default ON) with LIBNGUI_BUILD_TESTS
# (default ON at the top level), the test kit, or the fuzz targets.
function(ngui_vcpkg_tests_wanted out)
    set(wanted OFF)
    if((NOT DEFINED BUILD_TESTING OR BUILD_TESTING)
            AND (NOT DEFINED LIBNGUI_BUILD_TESTS OR LIBNGUI_BUILD_TESTS))
        set(wanted ON)
    endif()
    if(LIBNGUI_BUILD_TESTKIT OR LIBNGUI_FUZZING)
        set(wanted ON)
    endif()
    set(${out} ${wanted} PARENT_SCOPE)
endfunction()

macro(ngui_vcpkg_features_from_options)
    set(ngui_features ${VCPKG_MANIFEST_FEATURES})
    set(ngui_pairs ${ngui_vcpkg_feature_options})
    while(ngui_pairs)
        list(POP_FRONT ngui_pairs ngui_option ngui_feature)
        if(${ngui_option})
            list(APPEND ngui_features ${ngui_feature})
        endif()
    endwhile()
    ngui_vcpkg_tests_wanted(ngui_tests_wanted)
    if(ngui_tests_wanted)
        list(APPEND ngui_features tests)
    endif()
    list(REMOVE_DUPLICATES ngui_features)
    set(VCPKG_MANIFEST_FEATURES "${ngui_features}")
    message(STATUS "vcpkg features from the options: ${ngui_features}")
    unset(ngui_features)
    unset(ngui_pairs)
    unset(ngui_option)
    unset(ngui_feature)
    unset(ngui_tests_wanted)
endmacro()

function(ngui_vcpkg_features_check)
    set(pairs ${ngui_vcpkg_feature_options})
    while(pairs)
        list(POP_FRONT pairs option feature)
        if(feature IN_LIST VCPKG_MANIFEST_FEATURES AND DEFINED ${option}
                AND NOT ${option})
            message(WARNING "vcpkg feature ${feature} is asked for, but ${option} "
                "is OFF: vcpkg builds it, NewGUI does not use it. Set ${option}=ON, "
                "or leave the feature out (the options choose the features).")
        endif()
    endwhile()
endfunction()
