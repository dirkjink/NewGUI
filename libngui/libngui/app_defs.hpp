/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <cstdint>

#include <libngui/message.hpp>

namespace ngui {

// The system commands of BMessage::what (Haiku's AppDefs.h), with the codes
// of Haiku. Constants with k prefix (CONVENTION.md, section N3) rather than an
// enum class, since `what` also holds the commands of applications.

/*! Asks a looper to quit; it does if QuitRequested() agrees
    (B_QUIT_REQUESTED). */
inline constexpr std::uint32_t kQuitRequested = FourCharCode("_QRQ");

/*! The answer a waiting sender gets when its message is destroyed without a
    reply (B_NO_REPLY). */
inline constexpr std::uint32_t kNoReply = FourCharCode("_NRP");

/*! A plain reply, e.g. to kQuitRequested with the bool "result" (B_REPLY). */
inline constexpr std::uint32_t kReply = FourCharCode("RPLY");

/*! The reply to a message the target did not understand, e.g. a scripting
    message for a property it has not (B_MESSAGE_NOT_UNDERSTOOD); the
    int32 "error" and the string "message" say why. */
inline constexpr std::uint32_t kMessageNotUnderstood = FourCharCode("MNOT");

/*! Scripting (specification 20.7): sets the property the specifiers name to
    the "data" field (B_SET_PROPERTY). */
inline constexpr std::uint32_t kSetProperty = FourCharCode("PSET");

/*! Scripting: asks for the property the specifiers name; the reply has it in
    "result" (B_GET_PROPERTY). */
inline constexpr std::uint32_t kGetProperty = FourCharCode("PGET");

/*! Scripting: creates an item of the property, e.g. a list item
    (B_CREATE_PROPERTY). */
inline constexpr std::uint32_t kCreateProperty = FourCharCode("PCRT");

/*! Scripting: deletes the item the specifiers name (B_DELETE_PROPERTY). */
inline constexpr std::uint32_t kDeleteProperty = FourCharCode("PDEL");

/*! Scripting: asks how many items the property has; the reply has the int32
    "result" (B_COUNT_PROPERTIES). */
inline constexpr std::uint32_t kCountProperties = FourCharCode("PCNT");

/*! Scripting: does what the property stands for, e.g. clicks a button
    (B_EXECUTE_PROPERTY). */
inline constexpr std::uint32_t kExecuteProperty = FourCharCode("PEXE");

/*! Scripting: asks a handler which suites and properties it understands; the
    reply has the strings "suites" and the messages "messages"
    (B_GET_SUPPORTED_SUITES). */
inline constexpr std::uint32_t kGetSupportedSuites = FourCharCode("SUIT");

/*! The command line, as strings "argv" and the int32 "argc"; to
    BApplication::ArgvReceived() (B_ARGV_RECEIVED). */
inline constexpr std::uint32_t kArgvReceived = FourCharCode("_ARG");

/*! The application is about to process messages; to
    BApplication::ReadyToRun() (B_READY_TO_RUN). */
inline constexpr std::uint32_t kReadyToRun = FourCharCode("_RTR");

/*! The regular pulse of the application; to BApplication::Pulse()
    (B_PULSE). */
inline constexpr std::uint32_t kPulse = FourCharCode("_PUL");

/*! The user asks for the about box; to BApplication::AboutRequested()
    (B_ABOUT_REQUESTED). */
inline constexpr std::uint32_t kAboutRequested = FourCharCode("_ABR");

// The events of the platform (module P1), sent to the target of a
// PlatformWindow. Every one has the int64 "when", the time of the Clock in
// microseconds. Positions are logical pixels in the content area.

/*! A mouse button went down (B_MOUSE_DOWN): "where" (Point), "buttons"
    (int32, the buttons now down: 1 primary, 2 secondary, 4 tertiary),
    "clicks" (int32, 2 for a double click), "modifiers" (int32). */
inline constexpr std::uint32_t kMouseDown = FourCharCode("_MDN");

/*! A mouse button went up (B_MOUSE_UP): "where", "buttons", "modifiers". */
inline constexpr std::uint32_t kMouseUp = FourCharCode("_MUP");

/*! The mouse moved (B_MOUSE_MOVED): "where", "buttons", "modifiers", and
    the bool "be:exited" when it left the window. */
inline constexpr std::uint32_t kMouseMoved = FourCharCode("_MMV");

/*! The mouse rested (B_MOUSE_IDLE): no movement for the tooltip show delay
    (BToolTipManager::ShowDelay()) since it last moved. BWindow sends it to
    the view under the mouse, with "where" in the view's coordinates; the
    view shows its tooltip. Once per rest, as Haiku's app_server. */
inline constexpr std::uint32_t kMouseIdle = FourCharCode("_MSI");

/*! The wheel turned (B_MOUSE_WHEEL_CHANGED): the floats "be:wheel_delta_x"
    and "be:wheel_delta_y", positive to the right and downwards. */
inline constexpr std::uint32_t kMouseWheelChanged = FourCharCode("_MWC");

/*! A key went down (B_KEY_DOWN): "key" (int32, the key code), "bytes"
    (string, the UTF-8 text it types, may be empty), "modifiers" (int32),
    "be:key_repeat" (int32, how often it repeated). The key code is the key's
    USB HID usage ID (keys::kMenuKeyCode ...), 0 if unknown; the modifier
    bits are BModifier's. */
inline constexpr std::uint32_t kKeyDown = FourCharCode("_KYD");

/*! A key went up (B_KEY_UP): "key", "bytes", "modifiers". */
inline constexpr std::uint32_t kKeyUp = FourCharCode("_KYU");

/*! The content area changed its size (B_WINDOW_RESIZED): the floats
    "width" and "height", logical pixels, and the float "be:scale" (device
    pixels per logical pixel). */
inline constexpr std::uint32_t kWindowResized = FourCharCode("_WRS");

/*! The window moved (B_WINDOW_MOVED): "where", the content area's left top
    corner on the desktop. */
inline constexpr std::uint32_t kWindowMoved = FourCharCode("_WMV");

/*! The window became active or inactive (B_WINDOW_ACTIVATED): the bool
    "active". */
inline constexpr std::uint32_t kWindowActivated = FourCharCode("_ACT");

/*! The window was minimized or brought back (B_MINIMIZE): the bool
    "minimize"; from the window system, to BWindow::Minimize(). */
inline constexpr std::uint32_t kMinimize = FourCharCode("_WMN");

/*! The screen of a window changed (B_SCREEN_CHANGED): the window moved to
    another one, or its size or scale changed. The rect "frame" (the
    screen on the desktop, logical pixels) and the float "scale"; from the
    window system, to BWindow::ScreenChanged(). */
inline constexpr std::uint32_t kScreenChanged = FourCharCode("_SCH");

/*! The application became active or inactive (B_APP_ACTIVATED, the same
    code as kWindowActivated): the bool "active". The window system sends
    it to the application when the input focus enters its windows or leaves
    them all, not when it moves between them. */
inline constexpr std::uint32_t kAppActivated = kWindowActivated;

/*! The current look changed (LOOK_CHANGED, specification 18.5): sent by
    LookRegistry::set_current() to every window; a window without a look of
    its own lays out and draws anew with the new look (L11). */
inline constexpr std::uint32_t kLookChanged = FourCharCode("_LKC");

/*! The application's colors changed (B_COLORS_UPDATED): sent by
    Palette::set_current() to every window, which passes it to its views
    (BView::MessageReceived()) and draws anew. */
inline constexpr std::uint32_t kColorsUpdated = FourCharCode("_CLU");

/*! NewGUI: the way of blending changed (BApplication::SetBlending()): sent
    to every window, which draws everything anew (specification 24.1). */
inline constexpr std::uint32_t kBlendingChanged = FourCharCode("_BLC");

/*! Files chosen to open (B_REFS_RECEIVED), e.g. in a BFilePanel: their
    paths as UTF-8 strings in "paths" (NewGUI; Haiku: entry_refs in
    "refs"). */
inline constexpr std::uint32_t kRefsReceived = FourCharCode("_RRC");

/*! A file chosen to save to (B_SAVE_REQUESTED), from a BFilePanel: the
    folder in "directory" and the file name in "name" (strings). */
inline constexpr std::uint32_t kSaveRequested = FourCharCode("SAVE");

/*! A panel closed (B_CANCEL): from a BFilePanel, with "old_what" (int32)
    and "source" (pointer to the panel). */
inline constexpr std::uint32_t kCancel = FourCharCode("_CNC");

/*! Data dropped on a view (B_SIMPLE_DATA): files from another application,
    their paths as UTF-8 strings in "paths" (NewGUI; Haiku: entry_refs in
    "refs"). BMessage::WasDropped() and DropPoint() tell where. */
inline constexpr std::uint32_t kSimpleData = FourCharCode("DATA");

/*! Data by MIME type (B_MIME_DATA): text dropped on a view comes as
    "text/plain" (BTypeCode::Mime) with the UTF-8 text. */
inline constexpr std::uint32_t kMimeData = FourCharCode("MIME");

/*! A drag from another application entered the window (platform event,
    module P2). */
inline constexpr std::uint32_t kDropBegin = FourCharCode("_DRB");

/*! The drag is at "where" in the window (platform event). */
inline constexpr std::uint32_t kDropPosition = FourCharCode("_DRP");

/*! A file of the drop: "path" (UTF-8) and "where" (platform event). */
inline constexpr std::uint32_t kDropFile = FourCharCode("_DRF");

/*! Text of the drop: "text" (UTF-8) and "where" (platform event). */
inline constexpr std::uint32_t kDropText = FourCharCode("_DRT");

/*! The drop is complete, or the drag left: "where" if it was dropped
    (platform event). */
inline constexpr std::uint32_t kDropComplete = FourCharCode("_DRC");

/*! B_UPDATE_STATUS_BAR: BStatusBar::Update() with "delta" (float), "text"
    and "trailing_text" (strings). */
inline constexpr std::uint32_t kUpdateStatusBar = FourCharCode("_UPS");

/*! B_RESET_STATUS_BAR: BStatusBar::Reset() with "label" and
    "trailing_label" (strings). */
inline constexpr std::uint32_t kResetStatusBar = FourCharCode("_RES");

/*! B_CUT: cut the selection to the clipboard (Command+X goes to the focus
    view). */
inline constexpr std::uint32_t kCut = FourCharCode("CCUT");

/*! B_COPY: copy the selection (Command+C). */
inline constexpr std::uint32_t kCopy = FourCharCode("COPY");

/*! B_PASTE: paste the clipboard (Command+V). */
inline constexpr std::uint32_t kPaste = FourCharCode("PSTE");

/*! B_SELECT_ALL: select everything (Command+A). */
inline constexpr std::uint32_t kSelectAll = FourCharCode("SALL");

/*! B_UNDO: undo (or redo) the last change, e.g. of a text view. */
inline constexpr std::uint32_t kUndo = FourCharCode("UNDO");

/*! B_INPUT_METHOD_EVENT: an input method composes text; to the focus view.
    "be:opcode" (int32) is one of kInputMethodStarted ...; with
    kInputMethodChanged "be:string" (the text composed so far),
    "be:confirmed" (bool, whether it is final), "be:selection" (two int32,
    byte offsets of the part the input method works on) and optionally pairs
    of "be:clause_start" and "be:clause_end". */
inline constexpr std::uint32_t kInputMethodEvent = FourCharCode("IMEV");

/*! B_INPUT_METHOD_STARTED: composition begins. */
inline constexpr std::int32_t kInputMethodStarted = 0;
/*! B_INPUT_METHOD_STOPPED: composition ends; the final text, if any, came
    confirmed or as key events. */
inline constexpr std::int32_t kInputMethodStopped = 1;
/*! B_INPUT_METHOD_CHANGED: the composed text changed. */
inline constexpr std::int32_t kInputMethodChanged = 2;
/*! B_INPUT_METHOD_LOCATION_REQUEST: the input method asks where the text is. */
inline constexpr std::int32_t kInputMethodLocationRequest = 3;

}  // namespace ngui
