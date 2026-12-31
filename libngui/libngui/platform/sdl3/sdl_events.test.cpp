// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#include <libngui/platform/sdl3/private/sdl_events.hpp>

#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/clock.hpp>
#include <libngui/details/platform_config.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/message.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/platform/sdl3/private/drop_payload.hpp>

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <string>
#include <vector>
namespace {

using namespace ngui;
using namespace ngui::platform;
using namespace ngui::platform::details;

constexpr SDL_WindowID window_id = 7;

// What SDL's Alt and GUI modifiers become: on PC keyboards (Alt, Windows or
// Super key) Command and Option, on Mac keyboards (Option, Cmd) Option and
// Command.
#if LIBNGUI_IS(OS_MACOS)
constexpr Modifier alt_modifier = Modifier::option;
constexpr Modifier gui_modifier = Modifier::command;
#else
constexpr Modifier alt_modifier = Modifier::command;
constexpr Modifier gui_modifier = Modifier::option;
#endif

TranslationContext make_context() {
  TranslationContext context;
  context.when = Clock::Time(1234);
  context.modifiers = Modifier::shift;
  context.scale = [](SDL_WindowID) { return 2.0F; };
  return context;
}

SDL_Event button_event(bool down, std::uint8_t button, float x, float y,
                       std::uint8_t clicks) {
  SDL_Event event{};
  event.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
  event.button.windowID = window_id;
  event.button.button = button;
  event.button.down = down;
  event.button.clicks = clicks;
  event.button.x = x;
  event.button.y = y;
  return event;
}

SDL_Event key_event(bool down, SDL_Scancode scancode, SDL_Keymod modifiers,
                    bool repeat = false, SDL_Keycode key = SDLK_UNKNOWN) {
  SDL_Event event{};
  event.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
  event.key.windowID = window_id;
  event.key.scancode = scancode;
  event.key.key = key;
  event.key.mod = modifiers;
  event.key.down = down;
  event.key.repeat = repeat;
  return event;
}

SDL_Event text_event(const char* text, SDL_WindowID window = window_id) {
  SDL_Event event{};
  event.type = SDL_EVENT_TEXT_INPUT;
  event.text.windowID = window;
  event.text.text = text;
  return event;
}

SDL_Event window_event(SDL_EventType type, std::int32_t data1 = 0,
                       std::int32_t data2 = 0) {
  SDL_Event event{};
  event.type = type;
  event.window.windowID = window_id;
  event.window.data1 = data1;
  event.window.data2 = data2;
  return event;
}

TEST(SdlEventsTest, MouseEventsBecomeHaikusMessages) {
  // What is tested: A left button press with a double click, its release,
  // a motion with the right button held, and a wheel turned towards the
  // user, normal and flipped.
  // Success criteria: msg_mouse_down with "where", "buttons" 1 (the buttons
  // down after it), "clicks" 2, "modifiers" and "when"; msg_mouse_up with
  // buttons 0; msg_mouse_moved with buttons 2; a wheel turned down gives a
  // positive "be:wheel_delta_y", the flipped one a negative.
  // Why it matters: Views see only these messages; their
  // fields must mean what they mean in Haiku.
  //
  // Given
  SDL_Event motion{};
  motion.type = SDL_EVENT_MOUSE_MOTION;
  motion.motion.windowID = window_id;
  motion.motion.x = 3;
  motion.motion.y = 4;
  motion.motion.state = SDL_BUTTON_RMASK;
  SDL_Event wheel{};
  wheel.type = SDL_EVENT_MOUSE_WHEEL;
  wheel.wheel.windowID = window_id;
  wheel.wheel.y = -1;
  SDL_Event flipped = wheel;
  flipped.wheel.direction = SDL_MOUSEWHEEL_FLIPPED;
  const std::vector<SDL_Event> events = {
      button_event(true, SDL_BUTTON_LEFT, 10.5F, 20, 2),
      button_event(false, SDL_BUTTON_LEFT, 10.5F, 20, 2), motion, wheel,
      flipped};

  // When
  const std::vector<TranslatedEvent> messages =
      translate(events, make_context());

  // Then
  ASSERT_EQ(messages.size(), 5U);
  const Message& down = messages[0].message;
  EXPECT_EQ(messages[0].window, window_id);
  EXPECT_EQ(down.what, msg_mouse_down);
  EXPECT_EQ(down.get_point("where", {}), (gfx::Point{10.5F, 20}));
  EXPECT_EQ(down.get_int32("buttons", -1), 1);
  EXPECT_EQ(down.get_int32("clicks", -1), 2);
  EXPECT_EQ(down.get_int32("modifiers", -1), 1);
  EXPECT_EQ(down.get_int64("when", -1), 1234);
  EXPECT_EQ(messages[1].message.what, msg_mouse_up);
  EXPECT_EQ(messages[1].message.get_int32("buttons", -1), 0);
  EXPECT_EQ(messages[2].message.what, msg_mouse_moved);
  EXPECT_EQ(messages[2].message.get_int32("buttons", -1), 2);
  EXPECT_EQ(messages[3].message.what, msg_mouse_wheel_changed);
  EXPECT_EQ(messages[3].message.get_float("be:wheel_delta_y", 0), 1);
  EXPECT_EQ(messages[4].message.get_float("be:wheel_delta_y", 0), -1);
}

TEST(SdlEventsTest, KeysCarryTheTextTheyType) {
  // What is tested: Shift+A followed by its text "A", a repeated key, a
  // key up, text on its own (an input method), and text of another window
  // after a key.
  // Success criteria: Shift+A is one msg_key_down with "key" 4 (the USB HID
  // usage of A), "bytes" "A" and Shift in "modifiers"; the repeat has
  // "be:key_repeat" 1; msg_key_up has no text; lone text is a msg_key_down with
  // key 0; text of another window is not attached to the key.
  // Why it matters: Haiku's B_KEY_DOWN carries the typed text, which text
  // views rely on; SDL delivers key and text separately.
  //
  // Given
  const std::vector<SDL_Event> events = {
      key_event(true, SDL_SCANCODE_A, SDL_KMOD_LSHIFT),
      text_event("A"),
      key_event(true, SDL_SCANCODE_B, SDL_KMOD_NONE, true),
      key_event(false, SDL_SCANCODE_A, SDL_KMOD_NONE),
      text_event("ä"),
      key_event(true, SDL_SCANCODE_C, SDL_KMOD_NONE),
      text_event("c", window_id + 1)};

  // When
  const std::vector<TranslatedEvent> messages =
      translate(events, make_context());

  // Then
  ASSERT_EQ(messages.size(), 6U);
  EXPECT_EQ(messages[0].message.what, msg_key_down);
  EXPECT_EQ(messages[0].message.get_int32("key", -1), 4);
  EXPECT_EQ(messages[0].message.get_string("bytes", "?"), "A");
  EXPECT_EQ(messages[0].message.get_int32("modifiers", -1), 1);
  EXPECT_EQ(messages[0].message.get_int32("be:key_repeat", -1), 0);
  EXPECT_EQ(messages[1].message.get_int32("be:key_repeat", -1), 1);
  EXPECT_EQ(messages[1].message.get_string("bytes", "?"), "");
  EXPECT_EQ(messages[2].message.what, msg_key_up);
  EXPECT_EQ(messages[2].message.get_string("bytes", "?"), "");
  EXPECT_EQ(messages[3].message.what, msg_key_down);
  EXPECT_EQ(messages[3].message.get_int32("key", -1), 0);
  EXPECT_EQ(messages[3].message.get_string("bytes", "?"), "ä");
  EXPECT_EQ(messages[4].message.get_string("bytes", "?"), "");
  EXPECT_EQ(messages[5].window, window_id + 1);
  EXPECT_EQ(messages[5].message.get_string("bytes", "?"), "c");
}

TEST(SdlEventsTest, KeysWithoutTextCarryHaikusBytes) {
  // What is tested: Return, Tab, Escape, the left arrow, F5, a key up of
  // Return, and a letter key without text.
  // Success criteria: The bytes are Haiku's: 0x0a, 0x09, 0x1b, 0x1c,
  // 0x10 (B_FUNCTION_KEY); the key up of Return carries 0x0a as well; a
  // letter without text has none.
  // Why it matters: SDL sends text only for keys that type some; buttons
  // react to B_ENTER and keyboard navigation to B_TAB, which must also
  // work with a real keyboard.
  //
  // Given
  const std::vector<SDL_Event> events = {
      key_event(true, SDL_SCANCODE_RETURN, SDL_KMOD_NONE),
      key_event(true, SDL_SCANCODE_TAB, SDL_KMOD_NONE),
      key_event(true, SDL_SCANCODE_ESCAPE, SDL_KMOD_NONE),
      key_event(true, SDL_SCANCODE_LEFT, SDL_KMOD_NONE),
      key_event(true, SDL_SCANCODE_F5, SDL_KMOD_NONE),
      key_event(false, SDL_SCANCODE_RETURN, SDL_KMOD_NONE),
      key_event(true, SDL_SCANCODE_Q, SDL_KMOD_NONE)};

  // When
  const std::vector<TranslatedEvent> messages =
      translate(events, make_context());

  // Then
  ASSERT_EQ(messages.size(), 7U);
  EXPECT_EQ(messages[0].message.get_string("bytes", "?"), "\n");
  EXPECT_EQ(messages[1].message.get_string("bytes", "?"), "\t");
  EXPECT_EQ(messages[2].message.get_string("bytes", "?"), "\x1b");
  EXPECT_EQ(messages[3].message.get_string("bytes", "?"), "\x1c");
  EXPECT_EQ(messages[4].message.get_string("bytes", "?"), "\x10");
  EXPECT_EQ(messages[5].message.what, msg_key_up);
  EXPECT_EQ(messages[5].message.get_string("bytes", "?"), "\n");
  EXPECT_EQ(messages[6].message.get_string("bytes", "?"), "");
}

TEST(SdlEventsTest, ShortcutKeysCarryTheirCharacter) {
  // What is tested: N with Alt, W with Ctrl and K with the Super key, for
  // which SDL types no text; N without a modifier and without text.
  // Success criteria: The keys with a modifier carry the character of
  // their key code ("n", "w", "k") and Command, Control or Option (on
  // macOS SDL's Alt is Option and its GUI key Command); the plain key
  // carries no bytes.
  // Why it matters: Shortcuts (Command+N) are found by the character, as
  // in Haiku, where the keymap gives it with Command held too.
  //
  // Given
  const std::vector<SDL_Event> events = {
      key_event(true, SDL_SCANCODE_N, SDL_KMOD_LALT, false, SDLK_N),
      key_event(true, SDL_SCANCODE_W, SDL_KMOD_LCTRL, false, SDLK_W),
      key_event(true, SDL_SCANCODE_K, SDL_KMOD_LGUI, false, SDLK_K),
      key_event(true, SDL_SCANCODE_N, SDL_KMOD_NONE, false, SDLK_N)};

  // When
  const std::vector<TranslatedEvent> messages =
      translate(events, make_context());

  // Then
  ASSERT_EQ(messages.size(), 4U);
  EXPECT_EQ(messages[0].message.get_string("bytes", "?"), "n");
  EXPECT_EQ(modifiers_of(messages[0].message), ModifierFlags(alt_modifier));
  EXPECT_EQ(messages[1].message.get_string("bytes", "?"), "w");
  EXPECT_EQ(modifiers_of(messages[1].message),
            ModifierFlags(Modifier::control));
  EXPECT_EQ(messages[2].message.get_string("bytes", "?"), "k");
  EXPECT_EQ(modifiers_of(messages[2].message), ModifierFlags(gui_modifier));
  EXPECT_EQ(messages[3].message.get_string("bytes", "?"), "");
}

#if !LIBNGUI_IS(OS_MACOS)
TEST(SdlEventsTest, TextTypedWithAltGrIsNoShortcut) {
  // What is tested: The key Q with the right Alt and the text "@" after it,
  // as SDL reports AltGr under Windows; E with Ctrl and Alt and the text of
  // the euro sign; Q with the right Alt and no text; each with Alt and with
  // Ctrl as the Command key.
  // Success criteria: The keys that typed carry their text and neither
  // Command nor Control; Shift stays. The key without text carries "q" and
  // the modifier of Alt, as a shortcut.
  // Why it matters: The window keeps every key with Command for its
  // shortcuts, so "@" could not be typed on a German keyboard under
  // Windows, and a recording showed the character of a hidden field.
  //
  // Given
  const std::vector<SDL_Event> events = {
      key_event(true, SDL_SCANCODE_Q, SDL_KMOD_RALT | SDL_KMOD_LSHIFT, false,
                SDLK_Q),
      text_event("@"),
      key_event(true, SDL_SCANCODE_E, SDL_KMOD_LCTRL | SDL_KMOD_LALT, false,
                SDLK_E),
      text_event("\u20ac"),
      key_event(true, SDL_SCANCODE_Q, SDL_KMOD_RALT, false, SDLK_Q)};
  const CommandKey before = Application::command_key();

  for (const CommandKey command : {CommandKey::alt, CommandKey::control}) {
    // When
    Application::set_command_key(command);
    const std::vector<TranslatedEvent> messages =
        translate(events, make_context());
    const ModifierFlags alt = modifiers_of(SDL_KMOD_RALT);
    Application::set_command_key(before);

    // Then
    ASSERT_EQ(messages.size(), 3U);
    EXPECT_EQ(messages[0].message.get_string("bytes", "?"), "@");
    EXPECT_EQ(modifiers_of(messages[0].message),
              ModifierFlags(Modifier::shift));
    EXPECT_EQ(messages[1].message.get_string("bytes", "?"), "\u20ac");
    EXPECT_EQ(modifiers_of(messages[1].message), ModifierFlags());
    EXPECT_EQ(messages[2].message.get_string("bytes", "?"), "q");
    EXPECT_EQ(modifiers_of(messages[2].message), alt);
  }
}
#endif

TEST(SdlEventsTest, CompositionBecomesInputMethodEvents) {
  // What is tested: SDL_EVENT_TEXT_EDITING with "にほん" (three
  // characters of three bytes each), its cursor at character 1 and two
  // characters selected; one without a selection; one with empty text.
  // Success criteria: Each becomes Haiku's B_INPUT_METHOD_EVENT: the
  // first two B_INPUT_METHOD_CHANGED with "be:string", not confirmed, the
  // selection in bytes (3, 9) and, without one, (3, 3); empty text
  // B_INPUT_METHOD_STOPPED.
  // Why it matters: Text views show what an input method composes inline,
  // as in Haiku; SDL counts characters, Haiku bytes.
  //
  // Given
  const auto editing = [](const char* text, std::int32_t start,
                          std::int32_t length) {
    SDL_Event event{};
    event.type = SDL_EVENT_TEXT_EDITING;
    event.edit.windowID = window_id;
    event.edit.text = text;
    event.edit.start = start;
    event.edit.length = length;
    return event;
  };
  const char* japanese = "\xE3\x81\xAB\xE3\x81\xBB\xE3\x82\x93";
  const std::vector<SDL_Event> events = {
      editing(japanese, 1, 2), editing(japanese, 1, 0), editing("", 0, 0)};

  // When
  const std::vector<TranslatedEvent> messages =
      translate(events, make_context());

  // Then
  ASSERT_EQ(messages.size(), 3U);
  const Message& changed = messages[0].message;
  EXPECT_EQ(changed.what, msg_input_method_event);
  EXPECT_EQ(changed.get_int32("be:opcode", -1), input_method_changed);
  EXPECT_EQ(changed.get_string("be:string", "?"), japanese);
  EXPECT_FALSE(changed.get_bool("be:confirmed", true));
  EXPECT_EQ(changed.get_int32("be:selection", -1), 3);
  EXPECT_EQ(*changed.find_int32("be:selection", 1), 9);
  EXPECT_EQ(*messages[1].message.find_int32("be:selection", 1), 3);
  EXPECT_EQ(messages[2].message.get_int32("be:opcode", -1),
            input_method_stopped);
}

TEST(SdlEventsTest, WindowEventsAndModifiers) {
  // What is tested: A resize to 640 × 480, a move, focus gained and lost,
  // the mouse leaving, the close button; and the mapping of SDL's
  // modifier keys.
  // Success criteria: msg_window_resized with the logical size and the scale;
  // msg_window_moved with "where"; msg_window_activated with "active"; a
  // msg_mouse_moved with "be:exited"; the close button asks to quit; Alt is
  // Command, Ctrl Control and the GUI key Option, on macOS the GUI key
  // (Cmd) Command and Alt (Option) Option.
  // Why it matters: The window relayouts, tracks activation and
  // asks quit_requested() from these messages.
  //
  // Given
  const std::vector<SDL_Event> events = {
      window_event(SDL_EVENT_WINDOW_RESIZED, 640, 480),
      window_event(SDL_EVENT_WINDOW_MOVED, 30, 40),
      window_event(SDL_EVENT_WINDOW_FOCUS_GAINED),
      window_event(SDL_EVENT_WINDOW_FOCUS_LOST),
      window_event(SDL_EVENT_WINDOW_MOUSE_LEAVE),
      window_event(SDL_EVENT_WINDOW_CLOSE_REQUESTED),
      window_event(SDL_EVENT_WINDOW_EXPOSED)};

  // When
  const std::vector<TranslatedEvent> messages =
      translate(events, make_context());

  // Then
  ASSERT_EQ(messages.size(), 6U);
  EXPECT_EQ(messages[0].message.what, msg_window_resized);
  EXPECT_EQ(messages[0].message.get_float("width", 0), 640);
  EXPECT_EQ(messages[0].message.get_float("height", 0), 480);
  EXPECT_EQ(messages[0].message.get_float("be:scale", 0), 2);
  EXPECT_EQ(messages[1].message.get_point("where", {}), (gfx::Point{30, 40}));
  EXPECT_TRUE(messages[2].message.get_bool("active", false));
  EXPECT_FALSE(messages[3].message.get_bool("active", true));
  EXPECT_TRUE(messages[4].message.get_bool("be:exited", false));
  EXPECT_EQ(messages[5].message.what, msg_quit_requested);
  EXPECT_TRUE(messages[5].message.get_bool(user_close_field, false));

  EXPECT_EQ(modifiers_of(SDL_KMOD_RALT), ModifierFlags(alt_modifier));
  EXPECT_EQ(modifiers_of(SDL_KMOD_LCTRL), ModifierFlags(Modifier::control));
  EXPECT_EQ(modifiers_of(SDL_KMOD_LGUI), ModifierFlags(gui_modifier));
  EXPECT_EQ(modifiers_of(SDL_KMOD_CAPS | SDL_KMOD_NUM | SDL_KMOD_SCROLL),
            Modifier::caps_lock | Modifier::num_lock | Modifier::scroll_lock);
  EXPECT_EQ(buttons_of(SDL_BUTTON_LMASK | SDL_BUTTON_MMASK),
            MouseButton::primary | MouseButton::tertiary);
}

TEST(SdlEventsTest, AChangeOfDensityAloneIsAResizeWithTheNewScale) {
  // What is tested: SDL's events of a window whose pixel density changed
  // and whose size did not (it moved to a screen of another scale): a
  // change of the pixel size followed by a change of the display scale,
  // translated with a context that says the window is 640 x 480 and does
  // not know its scale of 2; the same two events with a resize to 800 x
  // 600 between them; the two events of a window that knows its scale; and
  // the two events without the context's function.
  // Success criteria: The two events alone give one msg_window_resized for
  // the window, with the size 640 x 480 the window has and "be:scale" 2.
  // With the resize among them there is one message too: the resize's,
  // 800 x 600 with the scale. A window that knows its scale, and a context
  // that cannot tell, give no message.
  // Why it matters: SDL sends no resize when only the density changes, so
  // a window dragged to a screen of another scale kept its old scale: it
  // drew its frames for the wrong number of pixels, blurred or in a
  // corner, until the user resized it. The window relayouts and draws
  // anew from msg_window_resized with "be:scale"; one message per change
  // keeps it from doing so twice.
  //
  // Given
  TranslationContext context = make_context();
  std::vector<SDL_WindowID> asked;
  context.rescaled = [&asked](SDL_WindowID id) -> std::optional<gfx::Size> {
    asked.push_back(id);
    return gfx::Size{640, 480};
  };
  TranslationContext knowing = make_context();
  knowing.rescaled = [](SDL_WindowID) -> std::optional<gfx::Size> {
    return std::nullopt;
  };
  const std::vector<SDL_Event> density = {
      window_event(SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED, 1280, 960),
      window_event(SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED)};
  const std::vector<SDL_Event> with_resize = {
      window_event(SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED, 1600, 1200),
      window_event(SDL_EVENT_WINDOW_RESIZED, 800, 600),
      window_event(SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED)};

  // When
  const std::vector<TranslatedEvent> alone = translate(density, context);
  const std::vector<TranslatedEvent> resized = translate(with_resize, context);
  const std::vector<TranslatedEvent> known = translate(density, knowing);
  const std::vector<TranslatedEvent> untold =
      translate(density, make_context());

  // Then
  ASSERT_EQ(alone.size(), 1U);
  EXPECT_EQ(alone[0].window, window_id);
  EXPECT_EQ(alone[0].message.what, msg_window_resized);
  EXPECT_EQ(alone[0].message.get_float("width", 0), 640);
  EXPECT_EQ(alone[0].message.get_float("height", 0), 480);
  EXPECT_EQ(alone[0].message.get_float("be:scale", 0), 2);
  EXPECT_TRUE(alone[0].message.has_int64("when"));
  EXPECT_EQ(asked, (std::vector<SDL_WindowID>{window_id}));
  ASSERT_EQ(resized.size(), 1U);
  EXPECT_EQ(resized[0].message.what, msg_window_resized);
  EXPECT_EQ(resized[0].message.get_float("width", 0), 800);
  EXPECT_EQ(resized[0].message.get_float("height", 0), 600);
  EXPECT_EQ(resized[0].message.get_float("be:scale", 0), 2);
  EXPECT_TRUE(known.empty());
  EXPECT_TRUE(untold.empty());
}

TEST(SdlEventsTest, PositionsAndSizesAreInLogicalPixels) {
  // What is tested: A context whose window has 1.5 of SDL's units per logical
  // pixel: a press at (150, 75), a move to (300, 30), a drop position at (15,
  // 45), a drop with its data at (60, 90), the mouse leaving, a resize to 960
  // x 720; then a move of the window, and a resize, with a context that knows
  // the window's frame.
  // Success criteria: Positions and the size are divided by 1.5; the leaving
  // mouse stays at (-1, -1); with the frame known, its corner and its size
  // are told instead of SDL's numbers.
  // Why it matters: Under Windows and X11 SDL counts device pixels: with a
  // scaling of 150 % a click would reach the view beside or below the one
  // under the mouse (ADR-165).
  //
  // Given
  TranslationContext context = make_context();
  context.interface_scale = [](SDL_WindowID) { return 1.5F; };
  context.drop_data = SDL_EVENT_USER + 1;
  SDL_Event motion{};
  motion.type = SDL_EVENT_MOUSE_MOTION;
  motion.motion.windowID = window_id;
  motion.motion.x = 300;
  motion.motion.y = 30;
  SDL_Event drop{};
  drop.type = SDL_EVENT_DROP_POSITION;
  drop.drop.windowID = window_id;
  drop.drop.x = 15;
  drop.drop.y = 45;
  DropPayload payload{.items = {}, .where = {60, 90}};
  SDL_Event data{};
  data.type = context.drop_data;
  data.user.windowID = window_id;
  data.user.data1 = &payload;
  const std::vector<SDL_Event> events = {
      button_event(true, SDL_BUTTON_LEFT, 150, 75, 1),
      motion,
      drop,
      data,
      window_event(SDL_EVENT_WINDOW_MOUSE_LEAVE),
      window_event(SDL_EVENT_WINDOW_RESIZED, 960, 720)};
  TranslationContext placed = context;
  placed.frame = [](SDL_WindowID) -> std::optional<gfx::Rect> {
    return gfx::Rect{100, 50, 741, 531};
  };
  const std::vector<SDL_Event> geometry = {
      window_event(SDL_EVENT_WINDOW_MOVED, 150, 75),
      window_event(SDL_EVENT_WINDOW_RESIZED, 962, 722)};

  // When
  const std::vector<TranslatedEvent> messages = translate(events, context);
  const std::vector<TranslatedEvent> known = translate(geometry, placed);

  // Then
  ASSERT_EQ(messages.size(), 7U);
  const auto where = [&messages](std::size_t index) {
    return messages[index].message.get_point("where", {});
  };
  EXPECT_EQ(where(0), (gfx::Point{100, 50}));
  EXPECT_EQ(where(1), (gfx::Point{200, 20}));
  EXPECT_EQ(where(2), (gfx::Point{10, 30}));
  EXPECT_EQ(where(3), (gfx::Point{40, 60}));
  EXPECT_EQ(where(4), (gfx::Point{40, 60}));
  EXPECT_EQ(where(5), (gfx::Point{-1, -1}));
  EXPECT_EQ(messages[6].message.get_float("width", 0), 640);
  EXPECT_EQ(messages[6].message.get_float("height", 0), 480);
  ASSERT_EQ(known.size(), 2U);
  EXPECT_EQ(known[0].message.get_point("where", {}), (gfx::Point{100, 50}));
  EXPECT_EQ(known[1].message.get_float("width", 0), 641);
  EXPECT_EQ(known[1].message.get_float("height", 0), 481);
}

TEST(SdlEventsTest, AnEventsTextIsCopiedForLater) {
  // What is tested: own_event_string() of typed text, of composed text, of
  // a dropped file and of a drop's end without data, each pointing into a
  // buffer of the test; then the buffer overwritten, and the events
  // translated.
  // Success criteria: The messages carry the text as it was when the
  // events were taken ("first"), not what the buffer holds afterwards; the
  // event without data stays without.
  // Why it matters: SDL frees the text of its events the next time it
  // pumps events. The platform takes a batch of events, runs the work
  // queued for the main thread and translates only then; work that pumps
  // (a native dialog, a wait for a window) would leave the batch pointing
  // at freed memory.
  //
  // Given
  std::string buffer = "first";
  SDL_Event typed{};
  typed.type = SDL_EVENT_TEXT_INPUT;
  typed.text.windowID = window_id;
  typed.text.text = buffer.c_str();
  SDL_Event composed{};
  composed.type = SDL_EVENT_TEXT_EDITING;
  composed.edit.windowID = window_id;
  composed.edit.text = buffer.c_str();
  SDL_Event dropped{};
  dropped.type = SDL_EVENT_DROP_FILE;
  dropped.drop.windowID = window_id;
  dropped.drop.data = buffer.c_str();
  SDL_Event completed{};
  completed.type = SDL_EVENT_DROP_COMPLETE;
  completed.drop.windowID = window_id;
  std::vector<SDL_Event> events = {typed, composed, dropped, completed};
  std::deque<std::string> copies;

  // When
  for (SDL_Event& event : events) {
    own_event_string(event, copies);
  }
  buffer.assign("LATER");
  const std::vector<TranslatedEvent> messages =
      translate(events, make_context());

  // Then
  std::vector<std::string> texts;
  for (const TranslatedEvent& translated : messages) {
    for (const char* field : {"bytes", "be:string", "path"}) {
      if (const auto text = translated.message.find_string(field)) {
        texts.emplace_back(*text);
      }
    }
  }
  EXPECT_EQ(texts, (std::vector<std::string>{"first", "first", "first"}));
  EXPECT_EQ(events[3].drop.data, nullptr);
  EXPECT_EQ(copies.size(), 3U);
}

TEST(SdlEventsTest, MinimizingAndRestoringBecomeMinimize) {
  // What is tested: A window minimized, restored, minimized again and
  // brought back maximized.
  // Success criteria: Each becomes msg_minimize for the window, with
  // "minimize" true for minimized and false for restored and maximized, and
  // reported_field.
  // Why it matters: Window::minimize() is the hook of the user
  // minimizing a window (Haiku's B_MINIMIZE); a window brought back
  // maximized comes without a restore.
  //
  // Given
  const std::vector<SDL_Event> events = {
      window_event(SDL_EVENT_WINDOW_MINIMIZED),
      window_event(SDL_EVENT_WINDOW_RESTORED),
      window_event(SDL_EVENT_WINDOW_MINIMIZED),
      window_event(SDL_EVENT_WINDOW_MAXIMIZED)};

  // When
  const std::vector<TranslatedEvent> messages =
      translate(events, make_context());

  // Then
  ASSERT_EQ(messages.size(), 4U);
  for (const TranslatedEvent& translated : messages) {
    EXPECT_EQ(translated.message.what, msg_minimize);
    EXPECT_TRUE(translated.message.get_bool(reported_field, false));
  }
  EXPECT_TRUE(messages[0].message.get_bool("minimize", false));
  EXPECT_FALSE(messages[1].message.get_bool("minimize", true));
  EXPECT_TRUE(messages[2].message.get_bool("minimize", false));
  EXPECT_FALSE(messages[3].message.get_bool("minimize", true));
  EXPECT_EQ(messages[0].window, messages[3].window);
}

TEST(SdlEventsTest, QuitAsksTheApplication) {
  // What is tested: SDL_EVENT_QUIT, which SDL sends for SIGINT and
  // SIGTERM and when the session ends.
  // Success criteria: It becomes msg_quit_requested with "when" for the
  // application (application_event), not for a window.
  // Why it matters: A program ends cleanly when the system or the
  // terminal asks it to (Haiku: B_QUIT_REQUESTED to be_app); before, the
  // request was dropped.
  //
  // Given
  SDL_Event quit{};
  quit.type = SDL_EVENT_QUIT;
  const std::vector<SDL_Event> events = {quit};

  // When
  const std::vector<TranslatedEvent> messages =
      translate(events, make_context());

  // Then
  ASSERT_EQ(messages.size(), 1U);
  EXPECT_EQ(messages[0].window, application_event);
  EXPECT_EQ(messages[0].message.what, msg_quit_requested);
  EXPECT_TRUE(messages[0].message.has_int64("when"));
  EXPECT_FALSE(messages[0].message.has_bool(user_close_field));
}

TEST(SdlEventsTest, ASwitchOfTheSystemsColorsGoesToTheApplication) {
  // What is tested: SDL_EVENT_SYSTEM_THEME_CHANGED, which SDL sends when
  // the user switches the system between light and dark.
  // Success criteria: It becomes system_colors_changed with "when" for the
  // application (application_event).
  // Why it matters: The application follows the system's colors while it
  // runs; it reads the new choice from the platform.
  //
  // Given
  SDL_Event theme{};
  theme.type = SDL_EVENT_SYSTEM_THEME_CHANGED;
  const std::vector<SDL_Event> events = {theme};

  // When
  const std::vector<TranslatedEvent> messages =
      translate(events, make_context());

  // Then
  ASSERT_EQ(messages.size(), 1U);
  EXPECT_EQ(messages[0].window, application_event);
  EXPECT_EQ(messages[0].message.what, extension::system_colors_changed);
  EXPECT_TRUE(messages[0].message.has_int64("when"));
}

TEST(SdlEventsTest, DropsBecomePlatformEvents) {
  // What is tested: SDL's drop events for window 3: begin, a position,
  // two files, text and complete.
  // Success criteria: In order msg_drop_begin, msg_drop_position with "where",
  // msg_drop_file with "path" and "where" for each file, msg_drop_text with
  // "text", msg_drop_complete with "where", all for window 3 and with "when".
  // Why it matters: The window collects the files of a drop and hands
  // them to the view under the drop point.
  //
  // Given
  const auto drop = [](SDL_EventType type, float x, float y, const char* data) {
    SDL_Event event{};
    event.type = type;
    event.drop.windowID = 3;
    event.drop.x = x;
    event.drop.y = y;
    event.drop.data = data;
    return event;
  };
  const std::vector<SDL_Event> events = {
      drop(SDL_EVENT_DROP_BEGIN, 0, 0, nullptr),
      drop(SDL_EVENT_DROP_POSITION, 10, 20, nullptr),
      drop(SDL_EVENT_DROP_FILE, 11, 21, "/tmp/a b.txt"),
      drop(SDL_EVENT_DROP_FILE, 11, 21, "/tmp/ä.png"),
      drop(SDL_EVENT_DROP_TEXT, 12, 22, "Hello"),
      drop(SDL_EVENT_DROP_COMPLETE, 13, 23, nullptr)};

  // When
  const std::vector<TranslatedEvent> messages =
      translate(events, make_context());

  // Then
  ASSERT_EQ(messages.size(), 6U);
  const std::vector<std::uint32_t> expected = {
      msg_drop_begin, msg_drop_position, msg_drop_file,
      msg_drop_file,  msg_drop_text,     msg_drop_complete};
  for (std::size_t i = 0; i < messages.size(); i++) {
    EXPECT_EQ(messages[i].window, 3U);
    EXPECT_EQ(messages[i].message.what, expected[i]);
    EXPECT_TRUE(messages[i].message.has_int64("when"));
  }
  EXPECT_EQ(messages[1].message.get_point("where", {}), (gfx::Point{10, 20}));
  EXPECT_EQ(messages[2].message.get_string("path", ""), "/tmp/a b.txt");
  EXPECT_EQ(messages[3].message.get_string("path", ""), "/tmp/ä.png");
  EXPECT_EQ(messages[4].message.get_string("text", ""), "Hello");
  EXPECT_EQ(messages[5].message.get_point("where", {}), (gfx::Point{13, 23}));
  EXPECT_FALSE(messages[5].message.has_string("path"));
}

TEST(SdlEventsTest, CtrlCanBeTheCommandKey) {
  // What is tested: C with Ctrl and with Alt, and the mapping of the
  // modifier keys, with CommandKey::control.
  // Success criteria: Off macOS Ctrl is Command and Alt is Control, so
  // Ctrl+C carries "c" with Command; the Super key stays Option. On macOS
  // the mapping is the same as without the setting (Cmd is Command).
  // Why it matters: Under Windows and Linux Ctrl+C copies; with the
  // setting NewGUI's shortcuts (Command+C) follow that habit.
  //
  // Given
  Application::set_command_key(CommandKey::control);
  const std::vector<SDL_Event> events = {
      key_event(true, SDL_SCANCODE_C, SDL_KMOD_LCTRL, false, SDLK_C),
      key_event(true, SDL_SCANCODE_C, SDL_KMOD_LALT, false, SDLK_C)};

  // When
  const std::vector<TranslatedEvent> messages =
      translate(events, make_context());
  const ModifierFlags ctrl = modifiers_of(SDL_KMOD_RCTRL);
  const ModifierFlags alt = modifiers_of(SDL_KMOD_LALT);
  const ModifierFlags super = modifiers_of(SDL_KMOD_LGUI);
  Application::set_command_key(CommandKey::alt);

  // Then
#if LIBNGUI_IS(OS_MACOS)
  const Modifier from_ctrl = Modifier::control;
  const Modifier from_alt = alt_modifier;
#else
  const Modifier from_ctrl = Modifier::command;
  const Modifier from_alt = Modifier::control;
#endif
  ASSERT_EQ(messages.size(), 2U);
  EXPECT_EQ(messages[0].message.get_string("bytes", "?"), "c");
  EXPECT_EQ(modifiers_of(messages[0].message), ModifierFlags(from_ctrl));
  EXPECT_EQ(messages[1].message.get_string("bytes", "?"), "c");
  EXPECT_EQ(modifiers_of(messages[1].message), ModifierFlags(from_alt));
  EXPECT_EQ(ctrl, ModifierFlags(from_ctrl));
  EXPECT_EQ(alt, ModifierFlags(from_alt));
  EXPECT_EQ(super, ModifierFlags(gui_modifier));
}

TEST(SdlEventsTest, EveryKeyWithoutTextCarriesItsHaikuByte) {
  // What is tested: translate() of the keys that type no text and are not
  // in KeysWithoutTextCarryHaikusBytes: Enter of the keypad, Backspace,
  // the right, up and down arrows, Insert, Delete, Home, End, Page Up,
  // Page Down, F1, F12 and F13.
  // Success criteria: Each carries its byte of Haiku's (B_ENTER,
  // B_BACKSPACE, B_RIGHT_ARROW, ..., B_FUNCTION_KEY for F1 and F12); F13,
  // beyond Haiku's function keys, carries none.
  // Why it matters: Text views move the cursor and delete with these
  // bytes, list views page with them; a key mapped wrong does nothing or
  // the wrong thing.
  //
  // Given
  struct Expected {
    SDL_Scancode scancode;
    std::string bytes;
  };
  const std::vector<Expected> keys = {
      {.scancode = SDL_SCANCODE_KP_ENTER, .bytes = std::string(1, keys::enter)},
      {.scancode = SDL_SCANCODE_BACKSPACE,
       .bytes = std::string(1, keys::backspace)},
      {.scancode = SDL_SCANCODE_RIGHT,
       .bytes = std::string(1, keys::right_arrow)},
      {.scancode = SDL_SCANCODE_UP, .bytes = std::string(1, keys::up_arrow)},
      {.scancode = SDL_SCANCODE_DOWN,
       .bytes = std::string(1, keys::down_arrow)},
      {.scancode = SDL_SCANCODE_INSERT, .bytes = std::string(1, keys::insert)},
      {.scancode = SDL_SCANCODE_DELETE, .bytes = std::string(1, keys::del)},
      {.scancode = SDL_SCANCODE_HOME, .bytes = std::string(1, keys::home)},
      {.scancode = SDL_SCANCODE_END, .bytes = std::string(1, keys::end)},
      {.scancode = SDL_SCANCODE_PAGEUP, .bytes = std::string(1, keys::page_up)},
      {.scancode = SDL_SCANCODE_PAGEDOWN,
       .bytes = std::string(1, keys::page_down)},
      {.scancode = SDL_SCANCODE_F1,
       .bytes = std::string(1, keys::function_key)},
      {.scancode = SDL_SCANCODE_F12,
       .bytes = std::string(1, keys::function_key)},
      {.scancode = SDL_SCANCODE_F13, .bytes = std::string()}};
  std::vector<SDL_Event> events;
  events.reserve(keys.size());
  for (const Expected& key : keys) {
    events.push_back(key_event(true, key.scancode, SDL_KMOD_NONE));
  }

  // When
  const std::vector<TranslatedEvent> messages =
      translate(events, make_context());

  // Then
  ASSERT_EQ(messages.size(), keys.size());
  for (std::size_t i = 0; i < keys.size(); i++) {
    EXPECT_EQ(messages[i].message.get_string("bytes", "?"), keys[i].bytes)
        << "scancode " << keys[i].scancode;
  }
}

TEST(SdlEventsTest, OnlyPrintableKeysWithAModifierCarryTheirCharacter) {
  // What is tested: translate() of keys held with Ctrl whose key code is
  // not a printable ASCII character: one below the space (0x1f) and one
  // above the tilde (0x7f, SDL's Delete key code on a letter's scancode);
  // and a key down followed by a text input event without text.
  // Success criteria: None of the keys carries bytes; the text input
  // event without text is not taken as the key's text but stays a key
  // down of its own (key 0) with empty bytes.
  // Why it matters: A shortcut is found by its character; a control
  // character or a key outside ASCII must not become one, and a key must
  // not swallow an event that brings no text.
  //
  // Given
  const std::vector<SDL_Event> events = {
      key_event(true, SDL_SCANCODE_A, SDL_KMOD_LCTRL, false, 0x1f),
      key_event(true, SDL_SCANCODE_A, SDL_KMOD_LCTRL, false, 0x7f),
      key_event(true, SDL_SCANCODE_A, SDL_KMOD_NONE), text_event(nullptr)};

  // When
  const std::vector<TranslatedEvent> messages =
      translate(events, make_context());

  // Then
  ASSERT_EQ(messages.size(), 4U);
  EXPECT_EQ(messages[0].message.get_string("bytes", "?"), "");
  EXPECT_EQ(messages[1].message.get_string("bytes", "?"), "");
  EXPECT_EQ(messages[2].message.get_string("bytes", "?"), "");
  EXPECT_EQ(messages[2].message.get_int32("key", -1), SDL_SCANCODE_A);
  EXPECT_EQ(messages[3].message.what, msg_key_down);
  EXPECT_EQ(messages[3].message.get_int32("key", -1), 0);
  EXPECT_EQ(messages[3].message.get_string("bytes", "?"), "");
}

TEST(SdlEventsTest, TheRightAndMiddleButtonsHaveTheirBits) {
  // What is tested: translate() of presses and releases of the right and
  // middle buttons and of a fourth button, while the left button is
  // held (context.buttons MouseButton::primary).
  // Success criteria: "buttons" after the right press is 3, after the
  // middle press 5; after the right release 1; the X1 button adds no bit
  // and its release removes none. A release has no "clicks".
  // Why it matters: Views tell a context menu click (right button) and a
  // paste click (middle button) by these bits, as in Haiku.
  //
  // Given
  TranslationContext context = make_context();
  context.buttons = MouseButton::primary;
  const std::vector<SDL_Event> events = {
      button_event(true, SDL_BUTTON_RIGHT, 1, 2, 1),
      button_event(true, SDL_BUTTON_MIDDLE, 1, 2, 1),
      button_event(false, SDL_BUTTON_RIGHT, 1, 2, 1),
      button_event(true, SDL_BUTTON_X1, 1, 2, 1),
      button_event(false, SDL_BUTTON_X1, 1, 2, 1)};

  // When
  const std::vector<TranslatedEvent> messages = translate(events, context);

  // Then
  ASSERT_EQ(messages.size(), 5U);
  EXPECT_EQ(messages[0].message.get_int32("buttons", -1), 3);
  EXPECT_EQ(messages[1].message.get_int32("buttons", -1), 5);
  EXPECT_EQ(messages[2].message.get_int32("buttons", -1), 1);
  EXPECT_FALSE(messages[2].message.has_int32("clicks"));
  EXPECT_EQ(messages[3].message.get_int32("buttons", -1), 1);
  EXPECT_EQ(messages[4].message.get_int32("buttons", -1), 1);
}

TEST(SdlEventsTest, EventsWithoutTheirTextOrScaleStillTranslate) {
  // What is tested: translate() of a text editing event and a text input
  // event whose text is null, a drop position and a drop completion
  // carrying data, a resize with a context that has no scale function,
  // and an event of the payload type without a payload.
  // Success criteria: The editing event stops the composition; the text
  // input is a key down with empty "bytes"; the drop position and
  // completion carry neither "path" nor "text"; the resize has
  // "be:scale" 1; the empty payload event gives no message.
  // Why it matters: SDL may hand out events without their strings; the
  // translation must not crash on them nor invent data.
  //
  // Given
  TranslationContext context = make_context();
  context.scale = nullptr;
  context.drop_data = SDL_EVENT_USER + 1;
  SDL_Event editing{};
  editing.type = SDL_EVENT_TEXT_EDITING;
  editing.edit.windowID = window_id;
  editing.edit.text = nullptr;
  SDL_Event drop_position{};
  drop_position.type = SDL_EVENT_DROP_POSITION;
  drop_position.drop.windowID = window_id;
  drop_position.drop.data = "ignored";
  SDL_Event drop_complete = drop_position;
  drop_complete.type = SDL_EVENT_DROP_COMPLETE;
  SDL_Event no_payload{};
  no_payload.type = context.drop_data;
  no_payload.user.windowID = window_id;
  no_payload.user.data1 = nullptr;
  const std::vector<SDL_Event> events = {
      editing,       text_event(nullptr),
      drop_position, drop_complete,
      no_payload,    window_event(SDL_EVENT_WINDOW_RESIZED, 300, 200)};

  // When
  const std::vector<TranslatedEvent> messages = translate(events, context);

  // Then
  ASSERT_EQ(messages.size(), 5U);
  EXPECT_EQ(messages[0].message.get_int32("be:opcode", -1),
            input_method_stopped);
  EXPECT_EQ(messages[1].message.what, msg_key_down);
  EXPECT_EQ(messages[1].message.get_string("bytes", "?"), "");
  EXPECT_EQ(messages[2].message.what, msg_drop_position);
  EXPECT_FALSE(messages[2].message.has_string("path"));
  EXPECT_FALSE(messages[2].message.has_string("text"));
  EXPECT_EQ(messages[3].message.what, msg_drop_complete);
  EXPECT_FALSE(messages[3].message.has_string("text"));
  EXPECT_EQ(messages[4].message.what, msg_window_resized);
  EXPECT_EQ(messages[4].message.get_float("be:scale", 0), 1);
}

TEST(SdlEventsTest, ADropPayloadBecomesItsDataAndTheCompletion) {
  // What is tested: translate() of an event of the payload type
  // (context.drop_data) carrying a DropPayload with two items, as the
  // drag & drop with other programs queues it.
  // Success criteria: Two messages for the window: extension::drop_data
  // with "where" and each item's data under its MIME type, then
  // msg_drop_complete with the same "where".
  // Why it matters: A drop from another program reaches the window with
  // all its data at once; a view under the drop point takes it.
  //
  // Given
  TranslationContext context = make_context();
  context.drop_data = SDL_EVENT_USER + 2;
  DropPayload payload{};
  payload.where = {12, 34};
  payload.items.push_back(
      {.type = "text/plain", .data = {std::byte{'h'}, std::byte{'i'}}});
  payload.items.push_back({.type = "text/uri-list", .data = {std::byte{'f'}}});
  SDL_Event event{};
  event.type = context.drop_data;
  event.user.windowID = window_id;
  event.user.data1 = &payload;
  const std::vector<SDL_Event> events = {event};

  // When
  const std::vector<TranslatedEvent> messages = translate(events, context);

  // Then
  ASSERT_EQ(messages.size(), 2U);
  EXPECT_EQ(messages[0].window, window_id);
  EXPECT_EQ(messages[0].message.what, extension::drop_data);
  EXPECT_EQ(messages[0].message.get_point("where", {}), (gfx::Point{12, 34}));
  const auto text = messages[0].message.find_data("text/plain", TypeCode::mime);
  ASSERT_TRUE(text.has_value());
  EXPECT_EQ(text->size(), 2U);
  EXPECT_TRUE(messages[0].message.has_data("text/uri-list", TypeCode::mime));
  EXPECT_EQ(messages[1].message.what, msg_drop_complete);
  EXPECT_EQ(messages[1].message.get_point("where", {}), (gfx::Point{12, 34}));
}

}  // namespace
