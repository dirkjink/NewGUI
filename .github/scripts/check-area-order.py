#!/usr/bin/env python3
# Copyright 2026, The NewGUI Authors. All rights reserved.
# Distributed under the terms of the MIT License.
# SPDX-License-Identifier: MIT
"""Check that the areas of the library use each other in one direction (ADR-152).

1. The areas have a fixed order (AREAS). A file under libngui/libngui/
   includes headers of its own area and of areas before it.
2. An include against that order is an exception: EXCEPTIONS names the file
   and the header under the reason why it stays or how it goes. An exception
   no file needs any more is an error, so the list only shrinks.
3. Only the files in COMPAT_USERS include the compatibility layer, which is
   being dissolved (ADR-153). A file that no longer does is taken off.

Unit tests (*.test.*, *.fuzz.*) are not checked. Reads the tracked sources
only (git ls-files), no build needed. The Build workflow runs it on every
pull request.

Usage: python3 .github/scripts/check-area-order.py
"""

import os
import re
import subprocess
import sys

ROOT = "libngui/libngui/"
SOURCE_SUFFIXES = (".cpp", ".hpp", ".mm", ".in")
INCLUDE = re.compile(r'^\s*#\s*(?:include|import)\s*[<"]libngui/([^>"]+)[>"]', re.MULTILINE)

# From bottom to top. What stands for an area: a directory ("gfx/"), or the
# name of a file directly in libngui/ or in private/ without its suffix; a
# trailing * stands for any rest. The longest match counts.
AREAS = (
    ("foundation", ("byte_view", "clock", "environment", "error", "export*",
                    "flags", "frame_trace", "function_symbol", "interface_defs",
                    "library_symbols", "mime_table", "process_info", "read_file",
                    "standard_cursor", "utf8_path", "utf8_text", "version", "wide_text")),
    ("gfx", ("gfx/", "mime_type")),
    ("messaging", ("app_defs", "autolock", "handler", "invoker", "locker", "looper", "looper_port",
                   "message", "message_*", "messenger", "platform_event", "property_info",
                   "scripting_support")),
    ("locale", ("locale/",)),
    ("text", ("text/",)),
    ("svg", ("svg/",)),
    ("look", ("look/", "compat/")),
    ("accessibility", ("accessibility/",)),
    ("platform", ("platform/", "drag_data")),
    ("toolkit", ("application", "application_*", "clipboard", "current_event", "cursor",
                 "cursor_state", "layout/", "notification", "screen_frame",
                 "view", "view_*", "widget_window_access", "window", "window_*")),
    ("widgets", ("widgets/",)),
    ("print", ("print/", "gfx/export_*", "gfx/pdf_*", "gfx/skia/pdf_*", "gfx/svg_export*")),
    ("remote", ("remote/",)),
    ("test", ("test/",)),
)

# (file, headers), both below libngui/libngui/, under the reason why the
# includes stay or how they go.
EXCEPTIONS = (
    # Stays: remote control and recording start from Application's functions and
    # environment variables, for every program (ADR-083, ADR-084).
    ("application.cpp", (
        "remote/private/recorder.hpp",
        "remote/private/remote_server.hpp",
        "remote/recording.hpp",
        "remote/remote_control.hpp",
    )),
    # Stays: the default button, the key menu bar, the scroll bars and the tool
    # tips are part of Haiku's window and view API (ADR-074).
    ("private/widget_window_access.hpp", ("widgets/private/tool_tip_popup.hpp",)),
    ("view.cpp", (
        "widgets/private/tool_tip_popup.hpp",
        "widgets/scroll_bar.hpp",
        "widgets/tool_tip.hpp",
    )),
    ("view_geometry.cpp", ("widgets/range.hpp", "widgets/scroll_bar.hpp")),
    ("window.cpp", (
        "widgets/button.hpp",
        "widgets/menu_bar.hpp",
        "widgets/private/tool_tip_popup.hpp",
    )),
    ("window_geometry.cpp", ("widgets/private/tool_tip_popup.hpp",)),
    ("window_keyboard.cpp", (
        "widgets/button.hpp",
        "widgets/menu_bar.hpp",
        "widgets/private/tool_tip_popup.hpp",
    )),
    ("window_mouse.cpp", ("widgets/private/tool_tip_popup.hpp", "widgets/tool_tip.hpp")),
    ("window_popup.cpp", ("widgets/private/tool_tip_popup.hpp",)),
    # Goes: the message loop calls the recorder; a hook replaces the call.
    ("looper.cpp", ("remote/private/recorder.hpp",)),
    ("window.cpp", ("remote/private/recorder.hpp",)),
    # Goes: Window drives the open menus and asks views for their type; hooks and
    # virtual functions of View replace that.
    ("window.cpp", ("widgets/menu_item.hpp", "widgets/private/menu_tracker.hpp")),
    ("window_accessibility.cpp", ("widgets/menu.hpp",)),
    ("window_keyboard.cpp", (
        "widgets/menu_item.hpp",
        "widgets/private/menu_tracker.hpp",
        "widgets/separator_item.hpp",
    )),
    ("window_mouse.cpp", ("widgets/private/menu_tracker.hpp",)),
    ("window_popup.cpp", (
        "widgets/menu.hpp",
        "widgets/private/menu_private.hpp",
        "widgets/private/menu_tracker.hpp",
    )),
    ("window_registry.cpp", ("widgets/text_view.hpp",)),
    # Goes: the layout builder offers menus and text fields; it moves to the
    # widgets, or those functions do.
    ("layout/layout_builder.hpp", (
        "widgets/menu.hpp",
        "widgets/menu_field.hpp",
        "widgets/menu_item.hpp",
        "widgets/text_field.hpp",
    )),
    # Goes: a changed look or palette is posted to the windows; the frames' look
    # and flags are declared in window.hpp; ControlLook::flags() reads a Control.
    ("look/control_look.cpp", ("view.hpp", "widgets/control.hpp")),
    ("look/decorator.cpp", ("window.hpp",)),
    ("look/look_registry.cpp", ("private/application_private.hpp", "private/window_list.hpp")),
    ("look/palette.cpp", ("private/window_list.hpp",)),
    ("look/window_decorator.cpp", ("window.hpp",)),
    ("look/window_decorator.hpp", ("window.hpp",)),
    # Goes: the text system asks the current look for its fonts.
    ("text/font_text_system.cpp", ("look/control_look.hpp", "look/look_registry.hpp")),
    # Goes: the platform sends its events through app_messenger() and reads
    # settings of Application; it gets both when it starts.
    ("platform/headless_platform.cpp", ("application.hpp",)),
    ("platform/sdl3/cocoa_menu_bar.mm", ("application.hpp",)),
    ("platform/sdl3/sdl_events.cpp", ("application.hpp",)),
    ("platform/sdl3/sdl_gpu.cpp", ("application.hpp",)),
    ("platform/sdl3/sdl_platform.cpp", ("application.hpp",)),
    ("platform/sdl3/sdl_platform_services.cpp", ("application.hpp",)),
    # Goes: the constant size_unlimited of the layout.
    ("compat/private/size.hpp", ("layout/layout_utils.hpp",)),
    ("platform/sdl3/sdl_window.cpp", ("layout/layout_utils.hpp",)),
    # Goes: reads a color from the environment; whoever uses the color can parse
    # it.
    ("environment.cpp", ("gfx/color.hpp",)),
    ("private/environment.hpp", ("gfx/color.hpp",)),
)

COMPAT_USERS = frozenset((
    "look/be/be_control_look.cpp",
    "look/be/be_control_look_button.cpp",
    "look/be/be_control_look_menu.cpp",
    "look/be/be_control_look_scroll_bar.cpp",
    "look/be/be_control_look_slider.cpp",
    "look/be/be_control_look_tab.cpp",
    "look/be/be_decorator.cpp",
    "look/be/private/be_control_look.hpp",
    "look/decorator.cpp",
    "look/flat/flat_control_look.cpp",
    "look/flat/flat_control_look_button.cpp",
    "look/flat/flat_control_look_menu.cpp",
    "look/flat/flat_control_look_scroll_bar.cpp",
    "look/flat/flat_control_look_slider.cpp",
    "look/flat/flat_control_look_tab.cpp",
    "look/flat/flat_decorator.cpp",
    "look/flat/private/flat_control_look.hpp",
    "look/haiku/haiku_control_look.cpp",
    "look/haiku/haiku_control_look_button.cpp",
    "look/haiku/haiku_control_look_menu.cpp",
    "look/haiku/haiku_control_look_scroll_bar.cpp",
    "look/haiku/haiku_control_look_shapes.cpp",
    "look/haiku/haiku_control_look_slider.cpp",
    "look/haiku/haiku_control_look_tab.cpp",
    "look/haiku/haiku_decorator.cpp",
    "look/haiku/private/haiku_control_look.hpp",
    "look/private/decorator.hpp",
    "look/private/drawing_engine.hpp",
    "look/private/ported_look.hpp",
    "private/screen_frame.hpp",
    "widgets/abstract_spinner.cpp",
    "widgets/alert.cpp",
    "widgets/group_box.cpp",
    "widgets/list_view.cpp",
    "widgets/menu_frame.cpp",
    "widgets/menu_item.cpp",
    "widgets/menu_tracker.cpp",
    "widgets/private/menu_tracker.hpp",
    "widgets/scroll_bar.cpp",
    "widgets/scroll_view.cpp",
    "widgets/slider.cpp",
    "widgets/status_bar.cpp",
    "widgets/tab_view.cpp",
    "widgets/text_field.cpp",
    "widgets/text_view_run_array.cpp",
    "widgets/tool_tip.cpp",
))


def tracked_files():
    out = subprocess.run(["git", "ls-files", "-z", ROOT], check=True,
                         capture_output=True).stdout.decode()
    return [path[len(ROOT):] for path in out.split("\0") if path]


def area_of(path):
    """The index of the area of path in AREAS, or None if it has none."""
    name = path.removeprefix("private/")
    if "/" not in name:
        name = name.split(".")[0]
    best = None
    for index, (_, patterns) in enumerate(AREAS):
        for pattern in patterns:
            if pattern.endswith(("/", "*")):
                matches = name.startswith(pattern.rstrip("*"))
            else:
                matches = name == pattern
            if matches and (best is None or len(pattern) > best[0]):
                best = (len(pattern), index)
    return None if best is None else best[1]


def main():
    errors = []
    allowed = {(file, header) for file, headers in EXCEPTIONS for header in headers}
    needed = set()
    compat_users = set()
    for path in tracked_files():
        if not path.endswith(SOURCE_SUFFIXES) or re.search(r"\.(?:test|fuzz)\.\w+$", path):
            continue
        own = area_of(path)
        if own is None:
            errors.append(f"{ROOT}{path}:1: no area for this file; add it to AREAS")
            continue
        with open(ROOT + path, encoding="utf-8") as file:
            text = file.read()
        for match in INCLUDE.finditer(text):
            header = match.group(1)
            where = f"{ROOT}{path}:{text.count(chr(10), 0, match.start(1)) + 1}"
            if header.startswith("compat/") and not path.startswith("compat/"):
                compat_users.add(path)
                if path not in COMPAT_USERS:
                    errors.append(f"{where}: new use of the compatibility layer, which is "
                                  "being dissolved (ADR-153)")
            other = area_of(header)
            if other is None:
                errors.append(f"{where}: no area for {header}; add it to AREAS")
            elif other > own:
                needed.add((path, header))
                if (path, header) not in allowed:
                    errors.append(f"{where}: {AREAS[own][0]} includes {header} of "
                                  f"{AREAS[other][0]}, which comes after it")
    errors += [f"{ROOT}{file}:1: does not include {header} any more; take the exception off "
               "the list" for file, header in sorted(allowed - needed)]
    errors += [f"{ROOT}{file}:1: does not use the compatibility layer any more; take it off "
               "COMPAT_USERS" for file in sorted(COMPAT_USERS - compat_users)]
    for error in errors:
        print(f"::error::{error}" if "GITHUB_ACTIONS" in os.environ else error)
    if errors:
        print(f"{len(errors)} violation(s) of the order of the areas; see ADR-152.",
              file=sys.stderr)
        return 1
    print(f"The areas keep their order, with {len(needed)} exceptions; "
          f"{len(compat_users)} files use the compatibility layer.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
