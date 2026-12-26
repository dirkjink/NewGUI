// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

// The cues the library plays by itself (ADR-163): TextView at its limits and
// Alert by its type; and the cue of a window's shortcut.

#include "support/control_window.hpp"
#include "support/running_window.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/clipboard.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/sound/sound.hpp>
#include <libngui/test/sound_recorder.hpp>
#include <libngui/widgets/alert.hpp>
#include <libngui/widgets/text_view.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::test;
using namespace std::chrono_literals;
using sound::Cue;

using Cues = std::vector<Cue>;

constexpr std::uint32_t msg_find = four_char_code("FIND");

// A window with the focused text view "text", and the cues heard there. The
// clock stands still but for heard_by().
class SoundingText {
 public:
  explicit SoundingText(std::string_view text)
      : window_("Text", {100, 100, 400, 300}, [text](Window& built) {
          auto view = std::make_unique<widgets::TextView>(
              gfx::Rect{0, 0, 300, 200}, "text", gfx::Rect{0, 0, 300, 200});
          view->set_text(text);
          view->make_focus(true);
          view->select(0, 0);
          built.add_shortcut('F', Modifier::command,
                             std::make_unique<Message>(msg_find));
          built.add_child(std::move(view))->make_focus(true);
        }) {}

  ControlWindow& window() { return window_; }

  void set_up(const std::function<void(widgets::TextView&)>& work) {
    window_.with<widgets::TextView>("text", [&work](widgets::TextView& view) {
      work(view);
      return true;
    });
  }

  std::string text() {
    return window_.with<widgets::TextView>("text", [](widgets::TextView& view) {
      return std::string(view.text());
    });
  }

  // What \a input makes sound, long after what came before.
  Cues heard_by(const std::function<void()>& input) {
    clock_.manual_clock.advance(1s);
    const std::size_t before = heard_.cues().size();
    input();
    Cues cues = heard_.cues();
    cues.erase(cues.begin(),
               cues.begin() + static_cast<std::ptrdiff_t>(before));
    return cues;
  }

 private:
  TestClock clock_;
  ControlWindow window_;
  SoundRecorder heard_;
};

void put_on_clipboard(std::string_view text) {
  widgets::TextView source({0, 0, 200, 50}, "source", {0, 0, 200, 50});
  source.set_text(text);
  source.select_all();
  source.copy(&Clipboard::system());
}

TEST(SoundCueTest, TypingWithoutEffectPlaysLimit) {
  // What is tested: Keys in a text view with "ab": a letter that fits (at
  //   most 3 bytes), one that does not, a disallowed one, Backspace and Delete
  //   at the ends of the text and inside, and the repeat of a Backspace at the
  //   start.
  // Success criteria: limit for each key that changes nothing, silence for
  //   those that change the text and for the repeat.
  // Why it matters: A key that does nothing looks like a program that hangs;
  //   the cue says that the key arrived (ADR-163). Held down it must not
  //   rattle.
  //
  // Given
  if (!sound::is_available()) {
    GTEST_SKIP() << "built without sound";
  }
  SoundingText text("ab");
  text.set_up([](widgets::TextView& view) {
    view.set_max_bytes(3);
    view.disallow_char('x');
  });
  const auto key = [&text](char which) {
    return text.heard_by([&] { text.window().key(which); });
  };

  // When
  const Cues backspace_at_start = key(keys::backspace);
  const Cues repeated = text.heard_by([&text] {
    Message message(msg_key_down);
    (void)message.add_string("bytes", std::string(1, keys::backspace));
    (void)message.add_int32("be:key_repeat", 1);
    text.window().send(message);
  });
  const Cues disallowed = key('x');
  const Cues fits = key('c');
  const Cues too_long = key('d');
  const std::string full = text.text();
  const Cues deleted = key(keys::del);
  const Cues erased = key(keys::backspace);
  (void)key(keys::del);
  const Cues delete_at_end = key(keys::del);

  // Then
  EXPECT_EQ(backspace_at_start, Cues{Cue::limit});
  EXPECT_TRUE(repeated.empty());
  EXPECT_EQ(disallowed, Cues{Cue::limit});
  EXPECT_TRUE(fits.empty());
  EXPECT_EQ(too_long, Cues{Cue::limit});
  EXPECT_EQ(full, "cab");
  EXPECT_TRUE(deleted.empty());
  EXPECT_TRUE(erased.empty());
  EXPECT_EQ(delete_at_end, Cues{Cue::limit});
  EXPECT_EQ(text.text(), "");
}

TEST(SoundCueTest, CuttingAndPastingWithoutEffectPlaysLimit) {
  // What is tested: Command+X without a selection and with one; Command+V of a
  //   text that does not fit and of one that does; both in a view that cannot
  //   be edited; msg_paste sent by the program; Command+V that does not fit
  //   while msg_paste has the cue notice.
  // Success criteria: limit for each shortcut without an effect, silence for
  //   those with one and for the program's message; notice alone in the last
  //   case.
  // Why it matters: The shortcuts reach the view as messages of their own, so
  //   the user's hand behind them must travel along; and a sound the program
  //   assigned goes before the library's (ADR-163).
  //
  // Given
  if (!sound::is_available()) {
    GTEST_SKIP() << "built without sound";
  }
  SoundingText text("ab");
  put_on_clipboard("12345");
  text.set_up([](widgets::TextView& view) { view.set_max_bytes(4); });
  const auto shortcut = [&text](char which) {
    return text.heard_by([&] { text.window().key(which, Modifier::command); });
  };

  // When
  const Cues nothing_to_cut = shortcut('x');
  const Cues too_long = shortcut('v');
  const Cues of_program = text.heard_by([&text] {
    text.set_up([](widgets::TextView& view) {
      Message paste(msg_paste);
      view.message_received(&paste);
    });
  });
  sound::assign(msg_paste, Cue::notice);
  const Cues with_own_cue = shortcut('v');
  sound::unassign(msg_paste);
  text.set_up([](widgets::TextView& view) { view.select(0, 1); });
  const Cues cut = shortcut('x');
  const Cues pasted = shortcut('v');
  const std::string after = text.text();
  text.set_up([](widgets::TextView& view) { view.make_editable(false); });
  const Cues cut_fixed = shortcut('x');
  const Cues paste_fixed = shortcut('v');

  // Then
  EXPECT_EQ(nothing_to_cut, Cues{Cue::limit});
  EXPECT_EQ(too_long, Cues{Cue::limit});
  EXPECT_TRUE(of_program.empty());
  EXPECT_EQ(with_own_cue, Cues{Cue::notice});
  EXPECT_TRUE(cut.empty());
  EXPECT_TRUE(pasted.empty());
  EXPECT_EQ(after, "ab");
  EXPECT_EQ(cut_fixed, Cues{Cue::limit});
  EXPECT_EQ(paste_fixed, Cues{Cue::limit});
}

TEST(SoundCueTest, AShortcutOfTheWindowPlaysTheCueOfItsMessage) {
  // What is tested: Command+F, added with Window::add_shortcut(), whose
  //   message has the cue done.
  // Success criteria: done is played once.
  // Why it matters: Such a shortcut has no menu item and no Invoker behind
  //   it, and must sound as a button with the same message (ADR-163).
  //
  // Given
  if (!sound::is_available()) {
    GTEST_SKIP() << "built without sound";
  }
  SoundingText text("ab");
  sound::assign(msg_find, Cue::done);

  // When
  const Cues heard =
      text.heard_by([&text] { text.window().key('f', Modifier::command); });
  sound::unassign(msg_find);

  // Then
  EXPECT_EQ(heard, Cues{Cue::done});
}

TEST(SoundCueTest, AnAlertPlaysTheCueOfItsType) {
  // What is tested: Alerts of each type shown by the program, and one without
  //   a button, which cannot be shown.
  // Success criteria: notice for info and idea, warning for warning, error
  //   for stop; nothing for empty and for the one not shown.
  // Why it matters: An alert may open while the user looks elsewhere; it
  //   sounds although no input of the user is behind it (ADR-163).
  //
  // Given
  if (!sound::is_available()) {
    GTEST_SKIP() << "built without sound";
  }
  SoundingText text("");
  const auto show = [&text](widgets::AlertType type) {
    return text.heard_by([type] {
      const Messenger alert = *widgets::Alert::go(
          std::make_unique<widgets::Alert>("Title", "Text", "OK", "", "",
                                           ButtonWidth::as_usual, type),
          [](std::int32_t) {});
      (void)alert.send_message(msg_quit_requested);
      EXPECT_TRUE(alert.wait_for_looper_quit(5s).has_value());
    });
  };

  // When
  const Cues info = show(widgets::AlertType::info);
  const Cues idea = show(widgets::AlertType::idea);
  const Cues warning = show(widgets::AlertType::warning);
  const Cues stop = show(widgets::AlertType::stop);
  const Cues empty = show(widgets::AlertType::empty);
  bool failed = false;
  const Cues not_shown = text.heard_by([&failed] {
    failed = !widgets::Alert::go(std::make_unique<widgets::Alert>(),
                                 [](std::int32_t) {})
                  .has_value();
  });

  // Then
  EXPECT_EQ(info, Cues{Cue::notice});
  EXPECT_EQ(idea, Cues{Cue::notice});
  EXPECT_EQ(warning, Cues{Cue::warning});
  EXPECT_EQ(stop, Cues{Cue::error});
  EXPECT_TRUE(empty.empty());
  EXPECT_TRUE(failed);
  EXPECT_TRUE(not_shown.empty());
}

}  // namespace
