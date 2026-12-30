# SPDX-FileCopyrightText: 2026 The NewGUI Authors
#
# SPDX-License-Identifier: MIT

# Taken over from the cmake-canonical template
# (https://github.com/dirkjink/cmake-canonical, .github/scripts/): docs/spec/
# below is the template's specification; CONVENTION.md says where NewGUI
# deviates (ADR-144). Only the copyright line and this note differ from
# the template's file.
#
# The one discovery of the repository's layout: which directories are
# workspaces and which are packages, found by their marker files, not by a
# list kept by hand (docs/spec/layout.md, "Terms"). Included
# by discover-layout.cmake (JSON for workflows and Python scripts) and by
# check-layout.cmake (the layout rules); not used by any package.
#
# - Files: `git ls-files --cached --others --exclude-standard` in the root,
#   so what is committed or would be, never ignored build output. The root
#   must therefore be inside a git work tree. Walking the directories
#   instead would also find build/, site/ and vcpkg_installed/. Paths are
#   listed unquoted (core.quotePath=false), so a non-ASCII name is a path
#   like any other; a path git still has to quote (a control character, a
#   '"' or a '\') or one with a ';' (CMake's list separator) stops the
#   discovery with an error.
# - Links: a gitlink (a submodule) and a symbolic link to a directory are
#   no directories of this repository: git lists them as one entry and none
#   of the files behind them. They are not in the file list but in
#   LAYOUT_GITLINKS and LAYOUT_DIR_LINKS, for the checks to judge.
# - Workspaces: the root, and every directory directly below workspaces/.
# - Packages: a directory directly below a workspace that is not special
#   (below) and whose CMakeLists.txt calls project().
# - Special at every workspace level: docs, third_party, external, build,
#   workspaces, vcpkg-ports (overlay ports, rule DEP-24), LICENSES (the
#   license texts, rule LIC-3) and
#   every directory whose name starts with "." (tool settings such as
#   .github).
# - Excluded trees (LAYOUT_EXCLUDED_TREES): .github/layout-fixtures/, the
#   layout checker's fixtures, whose trees break the rules on purpose. Only
#   the template has them; without them the exclusion has no effect. Their
#   files are dropped from the file list, so no check and no tool that uses
#   the discovery ever sees them, independent of the "." rule above.
# - Order: the order of the add_subdirectory() calls in the workspace's
#   CMakeLists.txt, each nested workspace expanded where the root adds it.
#   That is the producer-before-consumer order a build of single packages
#   needs. Packages a workspace does not add follow, sorted by path.
# - Kind: "library" if the name starts with "lib", else "program".
#
# The results are global properties, read with layout_get():
#   LAYOUT_ROOT, LAYOUT_FILES, LAYOUT_GITLINKS, LAYOUT_DIR_LINKS,
#   LAYOUT_NESTED (paths workspaces/<name>),
#   LAYOUT_LOOSE (files directly in workspaces/), LAYOUT_PACKAGES (paths,
#   in order), and per workspace and package (id: layout_id(<path>)):
#   LAYOUT_WS_<id>_ADDED, _PACKAGES, _OTHER (directories that are neither
#   special nor packages); LAYOUT_PKG_<id>_NAME, _WORKSPACE, _KIND, _TESTS.

include_guard(GLOBAL)

set(LAYOUT_SPECIAL_DIRS docs third_party external build workspaces vcpkg-ports LICENSES)
# Paths relative to the root, without a trailing slash.
set(LAYOUT_EXCLUDED_TREES .github/layout-fixtures)

function(layout_get out name)
  get_property(value GLOBAL PROPERTY "${name}")
  set(${out} "${value}" PARENT_SCOPE)
endfunction()

# The id of a workspace or package path for property names: "." -> "_".
function(layout_id out path)
  string(MAKE_C_IDENTIFIER "${path}" id)
  set(${out} "${id}" PARENT_SCOPE)
endfunction()

# The CMake code of <file> without line comments: everything from "#" to the
# end of the line is dropped. A "#" inside a quoted argument is dropped as
# well, and only the first line of a bracket comment #[[ ... ]] is.
function(layout_read_cmake file out)
  file(READ "${file}" text)
  string(REGEX REPLACE "#[^\n]*" "" text "${text}")
  set(${out} "${text}" PARENT_SCOPE)
endfunction()

# A regular expression that matches <word> in any case: CMake's command
# names are case-insensitive, ADD_SUBDIRECTORY( is add_subdirectory(.
# Letters only change; <word> holds no other character with a meaning in a
# regular expression.
function(layout_nocase word out)
  set(re "")
  string(LENGTH "${word}" length)
  math(EXPR last "${length} - 1")
  foreach(i RANGE ${last})
    string(SUBSTRING "${word}" ${i} 1 char)
    string(TOUPPER "${char}" upper)
    string(TOLOWER "${char}" lower)
    if(upper STREQUAL lower)
      string(APPEND re "${char}")
    else()
      string(APPEND re "[${upper}${lower}]")
    endif()
  endforeach()
  set(${out} "${re}" PARENT_SCOPE)
endfunction()

# The directories <cmake_lists> adds, in order, as written: without a
# leading ./, ${CMAKE_CURRENT_SOURCE_DIR}/, ${CMAKE_CURRENT_LIST_DIR}/ or
# ${PROJECT_SOURCE_DIR}/ (all four the workspace's own directory) and a
# trailing /. Only add_subdirectory itself counts, not a command whose name
# ends in it (my_add_subdirectory): the text gets a leading newline and the
# call a character before it that cannot be part of a name. A newline, not
# a ^: before CMake 4.1 (policy CMP0186), ^ matches again where each search
# of string(REGEX MATCHALL) continues.
function(layout_added_dirs cmake_lists out)
  set(added "")
  if(EXISTS "${cmake_lists}")
    layout_read_cmake("${cmake_lists}" text)
    layout_nocase(add_subdirectory command)
    string(REGEX MATCHALL "[^A-Za-z0-9_]${command}[ \t\r\n]*\\([ \t\r\n]*\"?[^ \t\r\n\")]+" calls "\n${text}")
    foreach(call IN LISTS calls)
      # MATCH, not REPLACE with ^: before CMake 4.1 (policy CMP0186), a
      # REPLACE matches ^ again where it continues.
      string(REGEX MATCH "${command}[ \t\r\n]*\\([ \t\r\n]*\"?(.*)" unused "${call}")
      set(dir "${CMAKE_MATCH_1}")
      if(dir MATCHES "^(\\./|\\$\\{(CMAKE_CURRENT_SOURCE_DIR|CMAKE_CURRENT_LIST_DIR|PROJECT_SOURCE_DIR)\\}/)(.*)")
        set(dir "${CMAKE_MATCH_3}")
      endif()
      string(REGEX REPLACE "/+$" "" dir "${dir}")
      list(APPEND added "${dir}")
    endforeach()
  endif()
  set(${out} "${added}" PARENT_SCOPE)
endfunction()

# git ls-files in <root> with <args>, one path per list element, unquoted.
function(_layout_git_list root out)
  execute_process(
    COMMAND "${LAYOUT_GIT}" -c core.quotePath=false ls-files ${ARGN}
    WORKING_DIRECTORY "${root}"
    OUTPUT_VARIABLE text ERROR_VARIABLE error RESULT_VARIABLE result)
  if(NOT result EQUAL 0)
    message(FATAL_ERROR "layout: ${root} is not inside a git work tree: ${error}")
  endif()
  if(text MATCHES "(^|\n)([^\n]*;[^\n]*)")
    message(FATAL_ERROR "layout: ${CMAKE_MATCH_2}: a path with a ';', CMake's list separator, is not supported; rename it")
  endif()
  string(REGEX REPLACE "\n$" "" text "${text}")
  string(REPLACE "\n" ";" listed "${text}")
  foreach(file IN LISTS listed)
    if(file MATCHES "^\"" OR file MATCHES "\t\"")
      message(FATAL_ERROR "layout: ${file}: a path with a control character, '\"' or '\\' is not supported; rename it")
    endif()
  endforeach()
  set(${out} "${listed}" PARENT_SCOPE)
endfunction()

function(_layout_git_files root out)
  find_program(LAYOUT_GIT git)
  if(NOT LAYOUT_GIT)
    message(FATAL_ERROR "layout: git is needed to list the files")
  endif()
  # Tracked entries with their mode, to tell gitlinks (160000) apart; then
  # the untracked files, where an embedded repository shows as "<dir>/".
  _layout_git_list("${root}" staged --cached --stage)
  _layout_git_list("${root}" untracked --others --exclude-standard)
  set(listed "")
  set(gitlinks "")
  foreach(entry IN LISTS staged)
    # <mode> <object> <stage>\t<path>
    if(entry MATCHES "^([0-7]+) [0-9a-f]+ [0-3]\t(.*)$")
      set(path "${CMAKE_MATCH_2}")
      if(CMAKE_MATCH_1 STREQUAL "160000")
        list(APPEND gitlinks "${path}")
      elseif(NOT path IN_LIST listed)
        list(APPEND listed "${path}")
      endif()
    endif()
  endforeach()
  foreach(path IN LISTS untracked)
    if(path MATCHES "^(.*)/$")
      list(APPEND gitlinks "${CMAKE_MATCH_1}")
    else()
      list(APPEND listed "${path}")
    endif()
  endforeach()
  # --cached also lists files deleted from the work tree but not yet from
  # the index.
  set(files "")
  set(dir_links "")
  foreach(file IN LISTS listed gitlinks)
    set(excluded FALSE)
    foreach(tree IN LISTS LAYOUT_EXCLUDED_TREES)
      string(FIND "${file}" "${tree}/" at)
      if(at EQUAL 0)
        set(excluded TRUE)
      endif()
    endforeach()
    if(excluded OR file IN_LIST gitlinks)
      continue()
    endif()
    if(IS_SYMLINK "${root}/${file}" AND IS_DIRECTORY "${root}/${file}")
      list(APPEND dir_links "${file}")
    elseif(EXISTS "${root}/${file}" AND NOT IS_DIRECTORY "${root}/${file}")
      list(APPEND files "${file}")
    endif()
  endforeach()
  set(kept_gitlinks "")
  foreach(file IN LISTS gitlinks)
    set(excluded FALSE)
    foreach(tree IN LISTS LAYOUT_EXCLUDED_TREES)
      string(FIND "${file}" "${tree}/" at)
      if(at EQUAL 0)
        set(excluded TRUE)
      endif()
    endforeach()
    if(NOT excluded)
      list(APPEND kept_gitlinks "${file}")
    endif()
  endforeach()
  set(${out} "${files}" PARENT_SCOPE)
  set(${out}_GITLINKS "${kept_gitlinks}" PARENT_SCOPE)
  set(${out}_DIR_LINKS "${dir_links}" PARENT_SCOPE)
endfunction()

# Whether <name> is a special directory: never a package, never checked as
# one.
function(layout_is_special name out)
  if(name MATCHES "^\\." OR name IN_LIST LAYOUT_SPECIAL_DIRS)
    set(${out} TRUE PARENT_SCOPE)
  else()
    set(${out} FALSE PARENT_SCOPE)
  endif()
endfunction()

# Whether the CMakeLists.txt <file> calls project().
function(layout_calls_project file out)
  set(found FALSE)
  if(EXISTS "${file}")
    layout_read_cmake("${file}" text)
    if(text MATCHES "(^|[^A-Za-z0-9_])[Pp][Rr][Oo][Jj][Ee][Cc][Tt][ \t\r\n]*\\(")
      set(found TRUE)
    endif()
  endif()
  set(${out} ${found} PARENT_SCOPE)
endfunction()

# One workspace: its packages, the other directories at its level, and the
# directories its CMakeLists.txt adds.
function(_layout_workspace root files ws)
  if(ws STREQUAL ".")
    set(prefix "")
  else()
    set(prefix "${ws}/")
  endif()
  string(LENGTH "${prefix}" prefix_length)
  set(dirs "")
  foreach(file IN LISTS files)
    if(prefix_length GREATER 0)
      string(FIND "${file}" "${prefix}" position)
      if(NOT position EQUAL 0)
        continue()
      endif()
      string(SUBSTRING "${file}" ${prefix_length} -1 file)
    endif()
    if(file MATCHES "^([^/]+)/")
      list(APPEND dirs "${CMAKE_MATCH_1}")
    endif()
  endforeach()
  list(REMOVE_DUPLICATES dirs)
  list(SORT dirs)

  set(packages "")
  set(other "")
  foreach(dir IN LISTS dirs)
    layout_is_special("${dir}" special)
    if(special)
      continue()
    endif()
    layout_calls_project("${root}/${prefix}${dir}/CMakeLists.txt" is_package)
    if(is_package)
      list(APPEND packages "${dir}")
    else()
      list(APPEND other "${dir}")
    endif()
  endforeach()
  layout_added_dirs("${root}/${prefix}CMakeLists.txt" added)

  layout_id(id "${ws}")
  set_property(GLOBAL PROPERTY LAYOUT_WS_${id}_PACKAGES "${packages}")
  set_property(GLOBAL PROPERTY LAYOUT_WS_${id}_OTHER "${other}")
  set_property(GLOBAL PROPERTY LAYOUT_WS_${id}_ADDED "${added}")
endfunction()

# The packages of workspace <ws> as paths, in the order it adds them.
function(_layout_ordered ws out)
  layout_id(id "${ws}")
  layout_get(packages LAYOUT_WS_${id}_PACKAGES)
  layout_get(added LAYOUT_WS_${id}_ADDED)
  if(ws STREQUAL ".")
    set(prefix "")
  else()
    set(prefix "${ws}/")
  endif()
  set(ordered "")
  foreach(dir IN LISTS added)
    if(dir IN_LIST packages AND NOT "${prefix}${dir}" IN_LIST ordered)
      list(APPEND ordered "${prefix}${dir}")
    endif()
  endforeach()
  foreach(dir IN LISTS packages)
    if(NOT "${prefix}${dir}" IN_LIST ordered)
      list(APPEND ordered "${prefix}${dir}")
    endif()
  endforeach()
  set(${out} "${ordered}" PARENT_SCOPE)
endfunction()

function(layout_discover root)
  get_filename_component(root "${root}" ABSOLUTE)
  _layout_git_files("${root}" files)
  set(gitlinks "${files_GITLINKS}")
  set(dir_links "${files_DIR_LINKS}")

  set(nested "")
  set(loose "")
  foreach(file IN LISTS files)
    if(file MATCHES "^workspaces/([^/]+)/")
      list(APPEND nested "workspaces/${CMAKE_MATCH_1}")
    elseif(file MATCHES "^workspaces/[^/]+$")
      list(APPEND loose "${file}")
    endif()
  endforeach()
  list(REMOVE_DUPLICATES nested)
  list(SORT nested)

  foreach(ws IN ITEMS . ${nested})
    _layout_workspace("${root}" "${files}" "${ws}")
  endforeach()

  # Root order, nested workspaces expanded where the root adds them; those
  # it does not add come before its own packages (they may be producers,
  # never consumers, of the root's packages).
  layout_get(root_added LAYOUT_WS___ADDED)
  set(order "")
  foreach(dir IN LISTS root_added)
    if(dir IN_LIST nested AND NOT dir IN_LIST order)
      list(APPEND order "${dir}")
    endif()
  endforeach()
  foreach(ws IN LISTS nested)
    if(NOT ws IN_LIST order)
      list(APPEND order "${ws}")
    endif()
  endforeach()
  set(packages "")
  foreach(ws IN LISTS order)
    _layout_ordered("${ws}" ws_packages)
    list(APPEND packages ${ws_packages})
  endforeach()
  _layout_ordered("." root_packages)
  list(APPEND packages ${root_packages})

  foreach(path IN LISTS packages)
    layout_id(id "${path}")
    get_filename_component(name "${path}" NAME)
    get_filename_component(ws "${path}" DIRECTORY)
    if(ws STREQUAL "")
      set(ws ".")
    endif()
    if(name MATCHES "^lib")
      set(kind library)
    else()
      set(kind program)
    endif()
    if("${path}/tests/CMakeLists.txt" IN_LIST files)
      set(tests TRUE)
    else()
      set(tests FALSE)
    endif()
    set_property(GLOBAL PROPERTY LAYOUT_PKG_${id}_NAME "${name}")
    set_property(GLOBAL PROPERTY LAYOUT_PKG_${id}_WORKSPACE "${ws}")
    set_property(GLOBAL PROPERTY LAYOUT_PKG_${id}_KIND "${kind}")
    set_property(GLOBAL PROPERTY LAYOUT_PKG_${id}_TESTS "${tests}")
  endforeach()

  set_property(GLOBAL PROPERTY LAYOUT_ROOT "${root}")
  set_property(GLOBAL PROPERTY LAYOUT_FILES "${files}")
  set_property(GLOBAL PROPERTY LAYOUT_GITLINKS "${gitlinks}")
  set_property(GLOBAL PROPERTY LAYOUT_DIR_LINKS "${dir_links}")
  set_property(GLOBAL PROPERTY LAYOUT_NESTED "${order}")
  set_property(GLOBAL PROPERTY LAYOUT_LOOSE "${loose}")
  set_property(GLOBAL PROPERTY LAYOUT_PACKAGES "${packages}")
endfunction()
