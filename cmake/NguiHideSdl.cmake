# Copyright 2026, The NewGUI Authors. All rights reserved.
# Distributed under the terms of the MIT License.
# SPDX-License-Identifier: MIT

# Merges the SDL platform with the static SDL it uses into one object and
# makes SDL's symbols local to it (script mode, ADR-072):
#   cmake -DCXX=<compiler> -DNM=<nm> [-DOBJCOPY=<objcopy>] [-DAPPLE=ON]
#         [-DARCHS=<arch;...>] -DPLATFORM=<libngui_sdl3_exposed.a>
#         -DSDL=<libSDL3.a> -DOUTPUT=<object> -P NguiHideSdl.cmake
# The object holds all of the platform and the parts of SDL it needs. An
# application linked with it finds NewGUI's functions, but no SDL function:
# calling SDL itself does not link. Fails if an SDL symbol stays global or
# undefined.

foreach(variable IN ITEMS CXX NM PLATFORM SDL OUTPUT)
    if(NOT ${variable})
        message(FATAL_ERROR "NguiHideSdl.cmake: ${variable} is not set")
    endif()
endforeach()

function(run)
    execute_process(COMMAND ${ARGN} RESULT_VARIABLE result OUTPUT_VARIABLE output
        ERROR_VARIABLE output)
    if(NOT result EQUAL 0)
        list(JOIN ARGN " " command)
        message(FATAL_ERROR "NguiHideSdl.cmake: ${command}\n${output}")
    endif()
endfunction()

# The global symbols nm lists: "name type value [size]" (POSIX format).
function(global_symbols file mode result)
    execute_process(COMMAND "${NM}" -g -P ${mode} "${file}" OUTPUT_VARIABLE listing
        RESULT_VARIABLE status)
    if(NOT status EQUAL 0)
        message(FATAL_ERROR "NguiHideSdl.cmake: ${NM} failed on ${file}")
    endif()
    # Square brackets ("archive[member.o]:") would keep CMake from splitting
    # the lines into a list.
    string(REGEX REPLACE "[][]" "|" listing "${listing}")
    string(REGEX MATCHALL "[^\n]+" lines "${listing}")
    set(names)
    foreach(line IN LISTS lines)
        # The lines that name an archive's members ("archive|member.o|:")
        # have no type letter.
        if(line MATCHES "^([^ ]+) [A-Za-z]( |$)")
            list(APPEND names "${CMAKE_MATCH_1}")
        endif()
    endforeach()
    list(REMOVE_DUPLICATES names)
    set(${result} "${names}" PARENT_SCOPE)
endfunction()

set(symbolFile "${OUTPUT}.sdl-symbols")
set(merged "${OUTPUT}.merged.o")

global_symbols("${SDL}" "--defined-only" sdlSymbols)
if(NOT sdlSymbols)
    message(FATAL_ERROR "NguiHideSdl.cmake: ${NM} lists no symbols in ${SDL}")
endif()
list(JOIN sdlSymbols "\n" content)
file(WRITE "${symbolFile}" "${content}\n")

if(APPLE)
    set(archFlags)
    foreach(arch IN LISTS ARCHS)
        list(APPEND archFlags -arch "${arch}")
    endforeach()
    # ld -r pulls what the platform needs from SDL; the listed symbols
    # become private externs, which -r turns into local ones. -d makes C's
    # tentative definitions (common symbols, such as _mach_base_info) real
    # ones first; ld -r would leave them common, and global.
    run("${CXX}" ${archFlags} -r -nostdlib -o "${OUTPUT}"
        "-Wl,-force_load,${PLATFORM}" "${SDL}" -Wl,-d
        "-Wl,-unexported_symbols_list,${symbolFile}")
else()
    if(NOT OBJCOPY)
        message(FATAL_ERROR "NguiHideSdl.cmake: OBJCOPY is not set")
    endif()
    run("${CXX}" -r -nostdlib -o "${merged}"
        -Wl,--whole-archive "${PLATFORM}" -Wl,--no-whole-archive "${SDL}")
    run("${OBJCOPY}" "--localize-symbols=${symbolFile}" "${merged}" "${OUTPUT}")
    file(REMOVE "${merged}")
endif()

# Nothing of SDL is left global, and nothing of SDL is missing.
global_symbols("${OUTPUT}" "--defined-only" defined)
global_symbols("${OUTPUT}" "-u" undefined)
foreach(kind IN ITEMS defined undefined)
    set(leaked)
    foreach(name IN LISTS ${kind})
        list(FIND sdlSymbols "${name}" index)
        if(NOT index EQUAL -1)
            list(APPEND leaked "${name}")
        endif()
    endforeach()
    if(leaked)
        list(LENGTH leaked count)
        list(SUBLIST leaked 0 5 some)
        # nm's lines for them, with their type (C: common, a tentative
        # definition), and the SDL members that define them.
        execute_process(COMMAND "${NM}" -P "${OUTPUT}" OUTPUT_VARIABLE outputListing)
        execute_process(COMMAND "${NM}" -A -P "${SDL}" OUTPUT_VARIABLE sdlListing)
        set(details)
        foreach(name IN LISTS some)
            string(REGEX MATCHALL "[^\n]*${name} [^\n]*" lines "${outputListing}\n${sdlListing}")
            list(APPEND details ${lines})
        endforeach()
        list(JOIN details "\n  " details)
        message(FATAL_ERROR "NguiHideSdl.cmake: ${count} symbols of SDL stay ${kind} in "
            "${OUTPUT}, e.g. ${some}:\n  ${details}")
    endif()
endforeach()
