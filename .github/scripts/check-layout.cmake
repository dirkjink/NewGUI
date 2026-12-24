# Copyright 2026, The NewGUI Authors. All rights reserved.
# Distributed under the terms of the MIT License.
# SPDX-License-Identifier: MIT

# Taken over from the cmake-canonical template
# (https://github.com/dirkjink/cmake-canonical, .github/scripts/): docs/spec/
# below is the template's specification; CONVENTION.md says where NewGUI
# deviates (ADR-144). Only the copyright line, this note and the link in the
# final message differ from the template's file.
#
# Checks the layout rules of the specification (docs/spec/layout.md,
# presets.md, dependencies.md, CODE-38 of code.md, and PLAT-4 and PLAT-5 of
# platform.md) on the layout
# layout.cmake finds. Every finding is printed with the ID of the rule it
# violates,
#   layout: [<rule ID>] <path>: <what is wrong>
# and any finding fails the script. A project without workspaces/ that
# follows the rules passes unchanged. docs/spec/enforcement.md, "Layout
# checker", lists the rules checked here:
#
# LAY-1   every directory at workspace level is special or a package; a
#         symbolic link to a directory there is neither
# LAY-3   a package root holds only CMakeLists.txt, .clang-format,
#         .clang-tidy, README* and LICENSE* files and the directories
#         cmake/, data/, docs/, fuzz/, tests/, tools/ and the source
#         directory named like the package
# LAY-6   in the CMake files of workspaces (their CMakeLists.txt and the
#         *.cmake files beside it) and packages no CMAKE_SOURCE_DIR,
#         CMAKE_BINARY_DIR (but on a line that ends with
#         "# LAY-6: build tree root") or .. path, no include() from outside the
#         directory; in sources no #include "../..."; no symbolic link in a
#         package to a directory outside it
# LAY-7   nothing but directories in workspaces/, no symbolic links
# LAY-8   workspace markers: CMakeLists.txt that calls project(),
#         CMakePresets.json; with a root manifest, vcpkg.json and
#         vcpkg-configuration.json in every nested workspace
# LAY-9   a workspace's CMakeLists.txt, and a *.cmake file beside it,
#         defines no target
# LAY-10  every package and nested workspace added exactly once by its
#         workspace
# LAY-11  the root adds its nested workspaces before its own packages
# LAY-12  no workspaces/ inside a nested workspace
# LAY-13  a package of a nested workspace finds only packages of the same
#         workspace (find_package, find_dependency)
# PRE-2   CMakePresets.json and CMakePresets.policy.json only in a workspace
#         root
# PRE-3   with workspaces/, the policy file in the root and in every nested
#         workspace, byte for byte the same, and included by the
#         workspace's CMakePresets.json
# DEP-1   no vcpkg.json or vcpkg-configuration.json inside a package
# DEP-2   the root manifest requests every port, feature and override a
#         nested manifest requests, the default features and every
#         platform included; no nested manifest without a root one
# DEP-3   identical registry pin
# DEP-4   a nested manifest named after its directory ("_" -> "-")
# DEP-13  a gitlink (submodule) only as third_party/<name> or
#         external/<name> of a workspace
# TEST-8  the preset "fuzz" of every workspace whose build holds a package
#         with a fuzz target (*.fuzz.cpp, *.fuzz.c) sets the package's <PKG>_FUZZING
# CODE-38 every package has a .clang-format that names its own include
#         prefix ('^<<name>/'), so clang-format sorts its headers into
#         their group
# PLAT-4  the macros a compiler or platform predefines for the build target
#         (_WIN32, __linux__, __clang__, __GNUC__, ...) are tested in the
#         #if, #elif, #ifdef and #ifndef lines of a package only in its
#         <name>/details/platform_config.hpp or
#         <name>/private/platform_config.hpp (.h in C), and a package has at
#         most one of them
# PLAT-5  outside that header, no #ifdef, #ifndef or defined() of the
#         package's flags <PKG>_FLAG_*
#
# The checks of LAY-6, LAY-13, PLAT-4 and PLAT-5 are heuristics on the
# text (layout_read_cmake() drops comments line by line; paths built from
# variables are not followed; LAY-13 sees only the names of find_package()
# and find_dependency() calls; PLAT-4 and PLAT-5 see the preprocessor
# lines only, with their continuation lines, and drop a // comment at
# their end).
#
# Usage: cmake [-D LAYOUT_ROOT=<dir>] -P .github/scripts/check-layout.cmake

cmake_minimum_required(VERSION 3.28...4.4)
include(${CMAKE_CURRENT_LIST_DIR}/layout.cmake)

if(NOT DEFINED LAYOUT_ROOT)
  set(LAYOUT_ROOT "${CMAKE_CURRENT_SOURCE_DIR}")
endif()
layout_discover("${LAYOUT_ROOT}")
layout_get(root LAYOUT_ROOT)
layout_get(files LAYOUT_FILES)
layout_get(nested LAYOUT_NESTED)
layout_get(packages LAYOUT_PACKAGES)
layout_get(gitlinks LAYOUT_GITLINKS)
layout_get(dir_links LAYOUT_DIR_LINKS)

set(findings "")
macro(finding rule path text)
  list(APPEND findings "[${rule}] ${path}: ${text}")
endmacro()

# The CMake files of workspace <ws> itself: its CMakeLists.txt and every
# *.cmake or *.cmake.in directly in its directory.
function(workspace_cmake_files ws out)
  if(ws STREQUAL ".")
    set(prefix "")
  else()
    set(prefix "${ws}/")
  endif()
  set(result "")
  foreach(file IN LISTS files)
    if(prefix STREQUAL "")
      set(rest "${file}")
    else()
      string(FIND "${file}" "${prefix}" position)
      if(NOT position EQUAL 0)
        continue()
      endif()
      string(LENGTH "${prefix}" length)
      string(SUBSTRING "${file}" ${length} -1 rest)
    endif()
    if(rest MATCHES "/")
      continue()
    endif()
    if(rest STREQUAL "CMakeLists.txt" OR rest MATCHES "\\.cmake(\\.in)?$")
      list(APPEND result "${file}")
    endif()
  endforeach()
  set(${out} "${result}" PARENT_SCOPE)
endfunction()

set(all_names_lower "")
foreach(path IN LISTS packages)
  layout_id(id "${path}")
  layout_get(name LAYOUT_PKG_${id}_NAME)
  string(TOLOWER "${name}" name)
  list(APPEND all_names_lower "${name}")
endforeach()

if(EXISTS "${root}/vcpkg.json")
  set(uses_vcpkg TRUE)
else()
  set(uses_vcpkg FALSE)
endif()

# --- LAY-7 to LAY-10, DEP-4: workspace markers and wiring -----------------------------
layout_get(loose LAYOUT_LOOSE)
foreach(file IN LISTS loose)
  finding(LAY-7 "${file}" "workspaces/ holds nested workspaces only, no files")
endforeach()

foreach(ws IN ITEMS . ${nested})
  if(ws STREQUAL ".")
    set(prefix "")
    set(markers CMakeLists.txt CMakePresets.json)
  else()
    set(prefix "${ws}/")
    set(markers CMakeLists.txt CMakePresets.json)
    if(uses_vcpkg)
      list(APPEND markers vcpkg.json vcpkg-configuration.json)
    endif()
  endif()
  foreach(marker IN LISTS markers)
    if(NOT EXISTS "${root}/${prefix}${marker}")
      finding(LAY-8 "${prefix}${marker}" "missing, a workspace has CMakeLists.txt and CMakePresets.json, and with vcpkg a vcpkg.json and vcpkg-configuration.json")
    endif()
  endforeach()

  set(cmake_lists "${root}/${prefix}CMakeLists.txt")
  if(EXISTS "${cmake_lists}")
    layout_calls_project("${cmake_lists}" calls_project)
    if(NOT calls_project)
      finding(LAY-8 "${prefix}CMakeLists.txt" "a workspace calls project()")
    endif()
  endif()
  # The workspace's CMake files: its CMakeLists.txt and every *.cmake
  # directly beside it, which it may include().
  workspace_cmake_files("${ws}" ws_cmake_files)
  layout_nocase(add_library add_library)
  layout_nocase(add_executable add_executable)
  layout_nocase(add_custom_target add_custom_target)
  foreach(file IN LISTS ws_cmake_files)
    layout_read_cmake("${root}/${file}" text)
    if(text MATCHES "(^|[^A-Za-z0-9_])(${add_library}|${add_executable}|${add_custom_target})[ \t\r\n]*\\(")
      finding(LAY-9 "${file}" "defines a target (${CMAKE_MATCH_2}), a workspace only adds packages")
    endif()
  endforeach()

  # Every package, and at the root every nested workspace, added once.
  layout_id(id "${ws}")
  layout_get(added LAYOUT_WS_${id}_ADDED)
  layout_get(ws_packages LAYOUT_WS_${id}_PACKAGES)
  set(expected ${ws_packages})
  if(ws STREQUAL ".")
    list(APPEND expected ${nested})
  endif()
  foreach(dir IN LISTS expected)
    set(count 0)
    foreach(entry IN LISTS added)
      if(entry STREQUAL dir)
        math(EXPR count "${count} + 1")
      endif()
    endforeach()
    if(count EQUAL 0)
      finding(LAY-10 "${prefix}${dir}" "not added by ${prefix}CMakeLists.txt (add_subdirectory)")
    elseif(count GREATER 1)
      finding(LAY-10 "${prefix}${dir}" "added ${count} times by ${prefix}CMakeLists.txt")
    endif()
  endforeach()

  if(NOT ws STREQUAL "." AND EXISTS "${root}/${prefix}vcpkg.json")
    file(READ "${root}/${prefix}vcpkg.json" manifest)
    get_filename_component(ws_name "${ws}" NAME)
    string(REPLACE "_" "-" expected_name "${ws_name}")
    string(JSON manifest_name ERROR_VARIABLE error GET "${manifest}" name)
    if(error OR NOT manifest_name STREQUAL expected_name)
      finding(DEP-4 "${prefix}vcpkg.json" "\"name\" must be \"${expected_name}\", the name of the workspace (vcpkg: lowercase letters, digits, '-')")
    endif()
  endif()
endforeach()

# --- PRE-2, PRE-3: presets only in workspaces, one policy file ------------------------
set(workspace_prefixes "")
foreach(ws IN LISTS nested)
  list(APPEND workspace_prefixes "${ws}/")
endforeach()
foreach(file IN LISTS files)
  if(file MATCHES "(^|/)(CMakePresets\\.json|CMakePresets\\.policy\\.json)$")
    if(file MATCHES "^(\\.|third_party/|external/|build/)" OR file MATCHES "/\\.")
      continue()
    endif()
    string(REGEX REPLACE "[^/]+$" "" dir "${file}")
    if(NOT dir STREQUAL "" AND NOT dir IN_LIST workspace_prefixes)
      finding(PRE-2 "${file}" "presets belong to a workspace root, packages build with the presets of their workspace")
    endif()
  endif()
endforeach()
if(nested)
  set(policy "CMakePresets.policy.json")
  if(NOT EXISTS "${root}/${policy}")
    finding(PRE-3 "${policy}" "missing, with workspaces/, every workspace includes the same policy file")
  else()
    file(SHA256 "${root}/${policy}" root_policy)
    foreach(ws IN LISTS nested)
      if(NOT EXISTS "${root}/${ws}/${policy}")
        finding(PRE-3 "${ws}/${policy}" "missing, every workspace includes the root's policy file")
      else()
        file(SHA256 "${root}/${ws}/${policy}" ws_policy)
        if(NOT ws_policy STREQUAL root_policy)
          finding(PRE-3 "${ws}/${policy}" "differs from the root's, the policy file is a byte-identical copy")
        endif()
      endif()
    endforeach()
  endif()
  # Every workspace's CMakePresets.json includes the policy file; without
  # the include, its presets would silently lose the policy's.
  foreach(ws IN ITEMS . ${nested})
    if(ws STREQUAL ".")
      set(presets_file "CMakePresets.json")
    else()
      set(presets_file "${ws}/CMakePresets.json")
    endif()
    if(NOT EXISTS "${root}/${presets_file}")
      continue()  # LAY-8
    endif()
    file(READ "${root}/${presets_file}" presets)
    set(included FALSE)
    string(JSON include_count ERROR_VARIABLE error LENGTH "${presets}" include)
    if(NOT error AND include_count GREATER 0)
      math(EXPR last "${include_count} - 1")
      foreach(i RANGE ${last})
        string(JSON entry GET "${presets}" include ${i})
        if(entry STREQUAL policy OR entry STREQUAL "./${policy}")
          set(included TRUE)
        endif()
      endforeach()
    endif()
    if(NOT included)
      finding(PRE-3 "${presets_file}" "does not include ${policy}, every workspace's presets build on the policy")
    endif()
  endforeach()
endif()

# --- LAY-12: one level of nesting -----------------------------------------------------
foreach(ws IN LISTS nested)
  foreach(file IN LISTS files)
    string(FIND "${file}" "${ws}/workspaces/" position)
    if(position EQUAL 0)
      finding(LAY-12 "${ws}/workspaces" "a nested workspace contains no workspaces/")
      break()
    endif()
  endforeach()
endforeach()

# --- LAY-1, DEP-1: packages and nothing else ------------------------------------------
foreach(ws IN ITEMS . ${nested})
  if(ws STREQUAL ".")
    set(prefix "")
  else()
    set(prefix "${ws}/")
  endif()
  layout_id(id "${ws}")
  layout_get(other LAYOUT_WS_${id}_OTHER)
  foreach(dir IN LISTS other)
    finding(LAY-1 "${prefix}${dir}" "neither a special directory nor a package (a CMakeLists.txt that calls project())")
  endforeach()
endforeach()
foreach(path IN LISTS packages)
  foreach(file IN LISTS files)
    string(FIND "${file}" "${path}/" position)
    if(position EQUAL 0 AND file MATCHES "/(vcpkg|vcpkg-configuration)\\.json$")
      finding(DEP-1 "${file}" "a package has no manifest, it uses its workspace's")
    endif()
  endforeach()
endforeach()

# --- LAY-3: the package root holds metadata and the named directories -----------------
# Sources live in the directory named like the package; a src/ or
# include/, or any other entry, is reported once per entry. Files that
# other rules forbid (a manifest, DEP-1; presets, PRE-2) are left to them.
foreach(path IN LISTS packages)
  get_filename_component(source_dir "${path}" NAME)
  string(LENGTH "${path}/" prefix_length)
  set(reported "")
  foreach(file IN LISTS files)
    string(FIND "${file}" "${path}/" position)
    if(NOT position EQUAL 0)
      continue()
    endif()
    string(SUBSTRING "${file}" ${prefix_length} -1 rest)
    string(FIND "${rest}" "/" slash)
    if(slash EQUAL -1)
      set(entry "${rest}")
      if(entry MATCHES "^(CMakeLists\\.txt|\\.clang-format|\\.clang-tidy|(README|LICENSE)([.-].*)?|vcpkg\\.json|vcpkg-configuration\\.json|CMakePresets\\.json|CMakePresets\\.policy\\.json)$")
        continue()
      endif()
    else()
      string(SUBSTRING "${rest}" 0 ${slash} entry)
      if(entry MATCHES "^(cmake|data|docs|fuzz|tests|tools)$" OR entry STREQUAL source_dir)
        continue()
      endif()
      string(APPEND entry "/")
    endif()
    if(NOT entry IN_LIST reported)
      list(APPEND reported "${entry}")
      finding(LAY-3 "${path}/${entry}" "a package root holds only CMakeLists.txt, .clang-format, .clang-tidy, README and LICENSE files, cmake/, data/, docs/, fuzz/, tests/, tools/ and the sources in ${source_dir}/")
    endif()
  endforeach()
endforeach()

# --- LAY-1, LAY-6, LAY-7, DEP-13: links to directories -------------------------------
# A symbolic link to a directory is listed by git as one entry, without the
# files behind it: at workspace level it would pass for a package's
# directory, in workspaces/ for a nested workspace, in a package it may
# reach anywhere.
foreach(link IN LISTS dir_links)
  get_filename_component(parent "${link}" DIRECTORY)
  get_filename_component(name "${link}" NAME)
  if(parent STREQUAL "workspaces")
    finding(LAY-7 "${link}" "a symbolic link, a nested workspace is a directory of this repository")
    continue()
  endif()
  if(parent STREQUAL "" OR "${parent}" IN_LIST nested)
    layout_is_special("${name}" special)
    if(NOT special)
      finding(LAY-1 "${link}" "a symbolic link to a directory, neither a special directory nor a package")
    endif()
    continue()
  endif()
  foreach(path IN LISTS packages)
    string(FIND "${link}" "${path}/" position)
    if(position EQUAL 0)
      file(REAL_PATH "${root}/${path}" package_dir)
      file(REAL_PATH "${root}/${link}" target)
      string(FIND "${target}/" "${package_dir}/" inside)
      if(NOT inside EQUAL 0)
        finding(LAY-6 "${link}" "a symbolic link to ${target}, outside the package ${path}")
      endif()
    endif()
  endforeach()
endforeach()
# A submodule only where DEP-13 puts dependencies.
foreach(link IN LISTS gitlinks)
  set(allowed FALSE)
  foreach(ws IN ITEMS . ${nested})
    if(ws STREQUAL ".")
      set(prefix "")
    else()
      set(prefix "${ws}/")
    endif()
    foreach(dir IN ITEMS third_party external)
      string(LENGTH "${prefix}${dir}/" length)
      string(FIND "${link}" "${prefix}${dir}/" position)
      if(position EQUAL 0)
        string(SUBSTRING "${link}" ${length} -1 rest)
        if(NOT rest MATCHES "/" AND NOT rest STREQUAL "")
          set(allowed TRUE)
        endif()
      endif()
    endforeach()
  endforeach()
  if(NOT allowed)
    finding(DEP-13 "${link}" "a submodule (gitlink) belongs in third_party/<name> or external/<name> of a workspace")
  endif()
endforeach()

# --- DEP-2, DEP-3: the root manifest covers every nested one --------------------------
# The requests of a manifest as "port", "port:feature" and, unless
# "default-features" is false, "port:default" (the port's default features,
# which a request with "default-features": false does not install), from
# "dependencies" and, unless TOP_LEVEL_ONLY is given, from the dependencies
# of every feature. A request with a "platform" expression gets it
# appended, "port@<expression>": it installs the port on those platforms
# only.
function(manifest_requests json out)
  set(requests "")
  string(JSON feature_count ERROR_VARIABLE error LENGTH "${json}" features)
  set(paths "dependencies")
  if(NOT error AND feature_count GREATER 0 AND NOT "${ARGV2}" STREQUAL "TOP_LEVEL_ONLY")
    math(EXPR last "${feature_count} - 1")
    foreach(i RANGE ${last})
      string(JSON feature MEMBER "${json}" features ${i})
      list(APPEND paths "features/${feature}/dependencies")
    endforeach()
  endif()
  foreach(path IN LISTS paths)
    string(REPLACE "/" ";" keys "${path}")
    string(JSON count ERROR_VARIABLE error LENGTH "${json}" ${keys})
    if(error OR count EQUAL 0)
      continue()
    endif()
    math(EXPR last "${count} - 1")
    foreach(i RANGE ${last})
      string(JSON type TYPE "${json}" ${keys} ${i})
      if(type STREQUAL "STRING")
        string(JSON port GET "${json}" ${keys} ${i})
        list(APPEND requests "${port}" "${port}:default")
        continue()
      endif()
      string(JSON port GET "${json}" ${keys} ${i} name)
      string(JSON platform ERROR_VARIABLE platform_error GET "${json}" ${keys} ${i} platform)
      if(platform_error OR platform STREQUAL "")
        set(platform "")
      else()
        set(platform "@${platform}")
      endif()
      list(APPEND requests "${port}${platform}")
      string(JSON default_features ERROR_VARIABLE default_error GET "${json}" ${keys} ${i} default-features)
      if(default_error OR NOT default_features STREQUAL "OFF")
        list(APPEND requests "${port}:default${platform}")
      endif()
      string(JSON feature_count ERROR_VARIABLE feature_error LENGTH "${json}" ${keys} ${i} features)
      if(feature_error OR feature_count EQUAL 0)
        continue()
      endif()
      math(EXPR last_feature "${feature_count} - 1")
      foreach(j RANGE ${last_feature})
        string(JSON feature_type TYPE "${json}" ${keys} ${i} features ${j})
        if(feature_type STREQUAL "STRING")
          string(JSON feature GET "${json}" ${keys} ${i} features ${j})
        else()
          string(JSON feature GET "${json}" ${keys} ${i} features ${j} name)
        endif()
        list(APPEND requests "${port}:${feature}${platform}")
      endforeach()
    endforeach()
  endforeach()
  list(REMOVE_DUPLICATES requests)
  set(${out} "${requests}" PARENT_SCOPE)
endfunction()

# Whether <request> of a nested manifest is among the <list> of the root's
# requests: the same request, or for one with a platform expression the
# request without it (the root installs it on every platform).
function(request_covered request list out)
  set(covered FALSE)
  if(request IN_LIST list)
    set(covered TRUE)
  elseif(request MATCHES "^([^@]+)@" AND CMAKE_MATCH_1 IN_LIST list)
    set(covered TRUE)
  endif()
  set(${out} ${covered} PARENT_SCOPE)
endfunction()

# The JSON of member <key> of <json>, or "" if it has none.
function(json_member json key out)
  string(JSON value ERROR_VARIABLE error GET "${json}" ${key})
  if(error)
    set(value "")
  endif()
  set(${out} "${value}" PARENT_SCOPE)
endfunction()

if(uses_vcpkg)
  file(READ "${root}/vcpkg.json" root_manifest)
  # A request of a nested workspace's "dependencies" must be one of the
  # root's "dependencies": a port the root requests only in one of its
  # features is not installed by a build of the root without that feature.
  # A request of a nested feature may come from a root feature as well.
  manifest_requests("${root_manifest}" root_requests)
  manifest_requests("${root_manifest}" root_top_requests TOP_LEVEL_ONLY)
  set(root_configuration "{}")
  if(EXISTS "${root}/vcpkg-configuration.json")
    file(READ "${root}/vcpkg-configuration.json" root_configuration)
  endif()
endif()
foreach(ws IN LISTS nested)
  if(NOT EXISTS "${root}/${ws}/vcpkg.json")
    continue()
  endif()
  if(NOT uses_vcpkg)
    finding(DEP-2 "${ws}/vcpkg.json" "the root has no manifest, so a build of the repository would not install what this one requests")
    continue()
  endif()
  file(READ "${root}/${ws}/vcpkg.json" manifest)
  manifest_requests("${manifest}" requests)
  manifest_requests("${manifest}" top_requests TOP_LEVEL_ONLY)
  foreach(request IN LISTS requests)
    request_covered("${request}" "${root_requests}" in_root)
    request_covered("${request}" "${root_top_requests}" in_root_top)
    # For the message: the request without its platform, and the platform.
    set(where "")
    set(bare "${request}")
    if(request MATCHES "^([^@]+)@(.*)$")
      set(bare "${CMAKE_MATCH_1}")
      set(where " (platform ${CMAKE_MATCH_2})")
    endif()
    if(request IN_LIST top_requests AND in_root AND NOT in_root_top)
      finding(DEP-2 "${ws}/vcpkg.json" "requests \"${bare}\"${where} in its dependencies, which the root manifest requests only in a feature")
    elseif(NOT in_root)
      if(bare MATCHES "^([^:]+):default$")
        finding(DEP-2 "${ws}/vcpkg.json" "requests the default features of \"${CMAKE_MATCH_1}\"${where}, which the root manifest turns off (\"default-features\": false)")
      elseif(bare MATCHES "^([^:]+):(.+)$")
        finding(DEP-2 "${ws}/vcpkg.json" "requests feature \"${CMAKE_MATCH_2}\" of \"${CMAKE_MATCH_1}\"${where}, which the root manifest does not, or only on other platforms")
      else()
        finding(DEP-2 "${ws}/vcpkg.json" "requests port \"${bare}\"${where}, which the root manifest does not, or only on other platforms")
      endif()
    endif()
  endforeach()

  # Overrides: only the top-level manifest's count, so the root must pin
  # the same versions.
  string(JSON override_count ERROR_VARIABLE error LENGTH "${manifest}" overrides)
  if(NOT error AND override_count GREATER 0)
    string(JSON root_override_count ERROR_VARIABLE root_error LENGTH "${root_manifest}" overrides)
    if(root_error)
      set(root_override_count 0)
    endif()
    math(EXPR last "${override_count} - 1")
    foreach(i RANGE ${last})
      string(JSON override GET "${manifest}" overrides ${i})
      string(JSON name GET "${manifest}" overrides ${i} name)
      set(matched FALSE)
      if(root_override_count GREATER 0)
        math(EXPR root_last "${root_override_count} - 1")
        foreach(j RANGE ${root_last})
          string(JSON root_override GET "${root_manifest}" overrides ${j})
          string(JSON equal EQUAL "${override}" "${root_override}")
          if(equal)
            set(matched TRUE)
          endif()
        endforeach()
      endif()
      if(NOT matched)
        finding(DEP-2 "${ws}/vcpkg.json" "override of \"${name}\" is not in the root manifest, only the top-level manifest's overrides take effect")
      endif()
    endforeach()
  endif()

  # Registry pin
  set(configuration "{}")
  if(EXISTS "${root}/${ws}/vcpkg-configuration.json")
    file(READ "${root}/${ws}/vcpkg-configuration.json" configuration)
  endif()
  foreach(key IN ITEMS default-registry registries)
    json_member("${configuration}" ${key} value)
    json_member("${root_configuration}" ${key} root_value)
    if(value STREQUAL "" AND root_value STREQUAL "")
      continue()
    endif()
    set(equal FALSE)
    if(NOT value STREQUAL "" AND NOT root_value STREQUAL "")
      string(JSON equal EQUAL "${value}" "${root_value}")
    endif()
    if(NOT equal)
      finding(DEP-3 "${ws}/vcpkg-configuration.json" "\"${key}\" differs from the root's, every workspace pins the same registry")
    endif()
  endforeach()
endforeach()

# --- LAY-6: paths stay inside the directory -------------------------------------------
set(cmake_files "")
set(source_files "")
foreach(ws IN ITEMS . ${nested})
  workspace_cmake_files("${ws}" ws_cmake_files)
  list(APPEND cmake_files ${ws_cmake_files})
endforeach()
foreach(path IN LISTS packages)
  foreach(file IN LISTS files)
    string(FIND "${file}" "${path}/" position)
    if(NOT position EQUAL 0)
      continue()
    endif()
    if(file MATCHES "(^|/)CMakeLists\\.txt$" OR file MATCHES "\\.cmake(\\.in)?$")
      list(APPEND cmake_files "${file}")
    elseif(file MATCHES "\\.(c|cc|cpp|cxx|cppm|h|hh|hpp|hxx|ipp|inl)(\\.in)?$")
      list(APPEND source_files "${file}")
    endif()
  endforeach()
endforeach()

# A word starts at the start of the text or after a character that cannot
# be part of a name. For the repeated searches of string(REGEX MATCHALL),
# the text gets a leading newline instead of a ^: before CMake 4.1 (policy
# CMP0186), ^ matches again where each search continues.
set(word_start "(^|[^A-Za-z0-9_])")
set(not_name "[^A-Za-z0-9_]")
# Command names in any case (layout_nocase); variable names are
# case-sensitive and stay as they are.
layout_nocase(include include_command)
layout_nocase(find_ find_command)
foreach(file IN LISTS cmake_files)
  # CMAKE_BINARY_DIR on a line that ends with "# LAY-6: build tree root"
  # names the root of the build tree on purpose: it is taken out of that
  # line, one use per pass, before the comments go (layout_read_cmake()).
  file(READ "${root}/${file}" text)
  set(previous "")
  while(NOT text STREQUAL previous)
    set(previous "${text}")
    string(REGEX REPLACE "CMAKE_BINARY_DIR([^\n#]*#[ \t]*LAY-6: build tree root[ \t]*(\n|$))" "BUILD_TREE_ROOT\\1" text "${text}")
  endwhile()
  string(REGEX REPLACE "#[^\n]*" "" text "${text}")
  if(text MATCHES "${word_start}(CMAKE_SOURCE_DIR|CMAKE_BINARY_DIR)([^A-Za-z0-9_]|$)")
    finding(LAY-6 "${file}" "uses ${CMAKE_MATCH_2}, which is the enclosing root's directory in a workspace build, use PROJECT_SOURCE_DIR, PROJECT_BINARY_DIR or the CMAKE_CURRENT_ variants; where the build tree's root is meant, end the line with # LAY-6: build tree root")
  endif()
  # ".." as a path segment: "../x", "${CMAKE_CURRENT_SOURCE_DIR}/..",
  # add_subdirectory(.. parent); not the "..." of a version range.
  if(text MATCHES "(^|[^A-Za-z0-9_.])\\.\\.([/ \t\r\n\")]|$)")
    finding(LAY-6 "${file}" "uses a .. path, a workspace or package reaches nothing outside its directory")
  endif()
  string(REGEX MATCHALL "${not_name}${include_command}[ \t\r\n]*\\([ \t\r\n]*\"?[^ \t\r\n\")]+" includes "\n${text}")
  foreach(include IN LISTS includes)
    string(REGEX MATCH "${include_command}[ \t\r\n]*\\([ \t\r\n]*\"?(.*)" unused "${include}")
    set(argument "${CMAKE_MATCH_1}")
    # An absolute path, the environment, or a variable other than the
    # three that name this directory may point anywhere.
    if(argument MATCHES "^/" OR argument MATCHES "^\\$ENV\\{" OR (argument MATCHES "^\\$\\{" AND NOT argument MATCHES "^\\$\\{(CMAKE_CURRENT_LIST_DIR|CMAKE_CURRENT_SOURCE_DIR|PROJECT_SOURCE_DIR)\\}"))
      finding(LAY-6 "${file}" "include(${argument}) may read a file outside the directory")
    endif()
  endforeach()
endforeach()
foreach(file IN LISTS source_files)
  file(READ "${root}/${file}" text)
  if(text MATCHES "(^|\n)[ \t]*#[ \t]*include[ \t]*\"\\.\\./")
    finding(LAY-6 "${file}" "#include \"../...\", include with the package prefix: #include <package/...>")
  endif()
endforeach()

# --- PLAT-4, PLAT-5: one header knows the build target ------------------------------
# The macros that compilers, platforms and their C and C++ libraries
# predefine to name the build target. Standard feature tests (__has_include,
# __has_cpp_attribute, __cplusplus, __cpp_*, __cpp_lib_*) name a feature,
# not a target, and are no such macros.
set(target_macros
  _WIN32 _WIN64 __CYGWIN__ __MINGW32__ __MINGW64__
  __linux__ __linux __gnu_linux__ __ANDROID__ __unix__ __unix
  __APPLE__ __MACH__ __FreeBSD__ __NetBSD__ __OpenBSD__ __DragonFly__ __EMSCRIPTEN__
  __clang__ __clang_major__ __clang_minor__ __clang_patchlevel__
  __GNUC__ __GNUC_MINOR__ __GNUC_PATCHLEVEL__
  _MSC_VER _MSC_FULL_VER __INTEL_COMPILER __INTEL_LLVM_COMPILER __NVCC__
  __x86_64__ __amd64__ _M_X64 _M_AMD64 __i386__ _M_IX86
  __aarch64__ _M_ARM64 __arm__ _M_ARM __riscv __powerpc64__ __s390x__
  __GLIBC__ __GLIBCXX__ _LIBCPP_VERSION _MSVC_STL_VERSION)
list(JOIN target_macros "|" target_macro_alternatives)
# Apple targets: the TARGET_OS_* of <TargetConditionals.h>, which newer Clang
# predefines as well, and the deployment target macros __ENVIRONMENT_*__.
set(target_macro_re "${word_start}(${target_macro_alternatives}|TARGET_OS_[A-Z0-9_]+|__ENVIRONMENT_[A-Z0-9_]+__)([^A-Za-z0-9_]|$)")
foreach(path IN LISTS packages)
  layout_id(id "${path}")
  layout_get(name LAYOUT_PKG_${id}_NAME)
  string(TOUPPER "${name}" upper_name)
  set(flag_prefix "${upper_name}_FLAG_")
  string(LENGTH "${path}/" path_length)
  set(headers "")
  set(package_sources "")
  foreach(file IN LISTS source_files)
    string(FIND "${file}" "${path}/" position)
    if(NOT position EQUAL 0)
      continue()
    endif()
    string(SUBSTRING "${file}" ${path_length} -1 rest)
    if(rest STREQUAL "${name}/details/platform_config.hpp" OR rest STREQUAL "${name}/private/platform_config.hpp"
       OR rest STREQUAL "${name}/details/platform_config.h" OR rest STREQUAL "${name}/private/platform_config.h")
      list(APPEND headers "${file}")
    else()
      list(APPEND package_sources "${file}")
    endif()
  endforeach()
  list(LENGTH headers header_count)
  if(header_count GREATER 1)
    list(JOIN headers ", " header_list)
    finding(PLAT-4 "${path}" "has more than one platform configuration header (${header_list}), one tests the build target")
  endif()
  foreach(file IN LISTS package_sources)
    file(READ "${root}/${file}" text)
    # A directive continued on the next line is one line.
    string(REGEX REPLACE "\\\\[ \t]*\r?\n" " " text "${text}")
    string(REGEX MATCHALL "\n[ \t]*#[ \t]*(el)?if(n?def)?[ \t(!][^\n]*" directives "\n${text}")
    set(raw_macro "")
    set(flag_test "")
    foreach(directive IN LISTS directives)
      string(REGEX REPLACE "//.*" "" directive "${directive}")
      if(raw_macro STREQUAL "" AND directive MATCHES "${target_macro_re}")
        set(raw_macro "${CMAKE_MATCH_2}")
      endif()
      # One MATCHES per if(): if() evaluates both sides of an OR, and the
      # one that fails clears CMAKE_MATCH_<n> of the one that matched.
      if(flag_test STREQUAL "" AND directive MATCHES "#[ \t]*(el)?ifn?def[ \t]+(${flag_prefix}[A-Za-z0-9_]*)")
        set(flag_test "${CMAKE_MATCH_2}")
      endif()
      if(flag_test STREQUAL "" AND directive MATCHES "${word_start}defined[ \t]*\\(?[ \t]*(${flag_prefix}[A-Za-z0-9_]*)")
        set(flag_test "${CMAKE_MATCH_2}")
      endif()
    endforeach()
    if(NOT raw_macro STREQUAL "")
      finding(PLAT-4 "${file}" "tests ${raw_macro}, which only ${path}/${name}/private/platform_config.hpp (details/ if a public header needs it) tests, read its flag with ${upper_name}_IS(<flag>)")
    endif()
    if(NOT flag_test STREQUAL "")
      finding(PLAT-5 "${file}" "tests ${flag_test} with #ifdef, #ifndef or defined(), which is always true, read it with #if ${upper_name}_IS(<flag>)")
    endif()
  endforeach()
endforeach()

# --- LAY-11, LAY-13: dependency direction ---------------------------------------------
foreach(path IN LISTS packages)
  layout_id(id "${path}")
  layout_get(ws LAYOUT_PKG_${id}_WORKSPACE)
  if(ws STREQUAL ".")
    continue()
  endif()
  foreach(file IN LISTS cmake_files)
    string(FIND "${file}" "${path}/" position)
    if(NOT position EQUAL 0)
      continue()
    endif()
    layout_read_cmake("${root}/${file}" text)
    layout_nocase(package package_word)
    layout_nocase(dependency dependency_word)
    string(REGEX MATCHALL "${not_name}${find_command}(${package_word}|${dependency_word})[ \t\r\n]*\\([ \t\r\n]*[A-Za-z0-9_.+-]+" calls "\n${text}")
    foreach(call IN LISTS calls)
      string(REGEX MATCH "\\([ \t\r\n]*(.*)" unused "${call}")
      # Compared in lower case: find_package(LibHello CONFIG) also looks
      # for libhello-config.cmake and finds the package libhello.
      string(TOLOWER "${CMAKE_MATCH_1}" name)
      if(NOT name IN_LIST all_names_lower)
        continue()
      endif()
      foreach(other IN LISTS packages)
        layout_id(other_id "${other}")
        layout_get(other_name LAYOUT_PKG_${other_id}_NAME)
        string(TOLOWER "${other_name}" other_name)
        layout_get(other_ws LAYOUT_PKG_${other_id}_WORKSPACE)
        if(other_name STREQUAL name AND NOT other_ws STREQUAL ws)
          finding(LAY-13 "${file}" "finds ${name} (${other}) outside its workspace ${ws}, a nested workspace depends only on itself and its manifest's ports")
        endif()
      endforeach()
    endforeach()
  endforeach()
endforeach()
layout_get(root_added LAYOUT_WS___ADDED)
layout_get(root_packages LAYOUT_WS___PACKAGES)
set(seen_package "")
foreach(dir IN LISTS root_added)
  if(dir IN_LIST root_packages AND seen_package STREQUAL "")
    set(seen_package "${dir}")
  elseif(dir IN_LIST nested AND NOT seen_package STREQUAL "")
    finding(LAY-11 "CMakeLists.txt" "adds ${dir} after the package ${seen_package}, nested workspaces come first, they may be producers of the root's packages")
  endif()
endforeach()

# --- TEST-8: the fuzz preset knows every fuzz target ----------------------------------
# The configure preset <name> of a workspace's presets (CMakePresets.json
# and the files it includes), with the cache variables of the presets it
# inherits: the value of <variable>, or "" if none sets it.
function(preset_cache_variable presets_dir preset variable out)
  set(value "")
  set(documents "")
  file(READ "${presets_dir}/CMakePresets.json" main)
  list(APPEND documents "CMakePresets.json")
  string(JSON include_count ERROR_VARIABLE error LENGTH "${main}" include)
  if(NOT error AND include_count GREATER 0)
    math(EXPR last "${include_count} - 1")
    foreach(i RANGE ${last})
      string(JSON included GET "${main}" include ${i})
      if(EXISTS "${presets_dir}/${included}")
        list(APPEND documents "${included}")
      endif()
    endforeach()
  endif()
  set(pending "${preset}")
  set(visited "")
  while(pending AND value STREQUAL "")
    list(POP_FRONT pending current)
    if(current IN_LIST visited)
      continue()
    endif()
    list(APPEND visited "${current}")
    foreach(document IN LISTS documents)
      file(READ "${presets_dir}/${document}" json)
      string(JSON count ERROR_VARIABLE error LENGTH "${json}" configurePresets)
      if(error OR count EQUAL 0)
        continue()
      endif()
      math(EXPR last "${count} - 1")
      foreach(i RANGE ${last})
        string(JSON name GET "${json}" configurePresets ${i} name)
        if(NOT name STREQUAL current)
          continue()
        endif()
        string(JSON found ERROR_VARIABLE missing GET "${json}" configurePresets ${i} cacheVariables ${variable})
        if(NOT missing AND value STREQUAL "")
          set(value "${found}")
        endif()
        string(JSON inherits_type ERROR_VARIABLE no_inherits TYPE "${json}" configurePresets ${i} inherits)
        if(no_inherits)
          continue()
        elseif(inherits_type STREQUAL "STRING")
          string(JSON parent GET "${json}" configurePresets ${i} inherits)
          list(APPEND pending "${parent}")
        else()
          string(JSON parents LENGTH "${json}" configurePresets ${i} inherits)
          if(parents GREATER 0)
            math(EXPR last_parent "${parents} - 1")
            foreach(j RANGE ${last_parent})
              string(JSON parent GET "${json}" configurePresets ${i} inherits ${j})
              list(APPEND pending "${parent}")
            endforeach()
          endif()
        endif()
      endforeach()
    endforeach()
  endwhile()
  set(${out} "${value}" PARENT_SCOPE)
endfunction()

foreach(ws IN ITEMS . ${nested})
  if(ws STREQUAL ".")
    set(prefix "")
    set(ws_dir "${root}")
  else()
    set(prefix "${ws}/")
    set(ws_dir "${root}/${ws}")
  endif()
  if(NOT EXISTS "${ws_dir}/CMakePresets.json")
    continue()  # LAY-8
  endif()
  foreach(path IN LISTS packages)
    layout_id(id "${path}")
    layout_get(package_ws LAYOUT_PKG_${id}_WORKSPACE)
    # The root builds every package; a nested workspace its own.
    if(NOT ws STREQUAL "." AND NOT package_ws STREQUAL ws)
      continue()
    endif()
    set(fuzz_target "")
    foreach(file IN LISTS files)
      string(FIND "${file}" "${path}/" position)
      if(position EQUAL 0 AND file MATCHES "\\.fuzz\\.(c|cpp)$")
        set(fuzz_target "${file}")
        break()
      endif()
    endforeach()
    if(fuzz_target STREQUAL "")
      continue()
    endif()
    layout_get(name LAYOUT_PKG_${id}_NAME)
    string(TOUPPER "${name}_FUZZING" option)
    preset_cache_variable("${ws_dir}" fuzz "${option}" value)
    string(TOUPPER "${value}" value)
    if(NOT value MATCHES "^(ON|TRUE|YES|1)$")
      finding(TEST-8 "${prefix}CMakePresets.json" "the preset fuzz does not set ${option} to ON, so the fuzz target ${fuzz_target} is never fuzzed")
    endif()
  endforeach()
endforeach()

# --- CODE-38: every package tells clang-format its own headers ------------------------
# The include order is sorted by clang-format; only the package's own
# .clang-format knows which headers are the package's (its prefix as
# priority 1). Without it, they would silently share the group of the
# other packages.
foreach(path IN LISTS packages)
  layout_id(id "${path}")
  layout_get(name LAYOUT_PKG_${id}_NAME)
  set(config "${root}/${path}/.clang-format")
  set(content "")
  if(EXISTS "${config}")
    file(READ "${config}" content)
  endif()
  string(FIND "${content}" "'^<${name}/'" position)
  if(position EQUAL -1)
    finding(CODE-38 "${path}/.clang-format" "missing, or without the category '^<${name}/' for the package's own headers")
  endif()
endforeach()

# --- Result ---------------------------------------------------------------------------
list(LENGTH findings count)
if(count GREATER 0)
  foreach(text IN LISTS findings)
    message("layout: ${text}")
  endforeach()
  message(FATAL_ERROR "layout: ${count} finding(s); the rules: https://dirkjink.github.io/cmake-canonical/spec/ (layout, presets, dependencies, code, platform)")
endif()
list(LENGTH nested nested_count)
list(LENGTH packages package_count)
message("layout: ok (${nested_count} nested workspace(s), ${package_count} package(s))")
