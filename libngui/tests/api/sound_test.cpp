// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#include "support/control_window.hpp"
#include "support/running_window.hpp"
#include "support/scoped_default.hpp"
#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/clock.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/sound/sound.hpp>
#include <libngui/test/sound_recorder.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/button.hpp>
#include <libngui/widgets/menu.hpp>
#include <libngui/widgets/menu_bar.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::test;
using namespace std::chrono_literals;
using sound::Cue;

using Cues = std::vector<Cue>;

constexpr std::uint32_t msg_delete = four_char_code("DELE");
constexpr std::uint32_t msg_save = four_char_code("SAVE");
constexpr std::uint32_t msg_plain = four_char_code("PLAI");

// The cues of the messages above, taken back at the end.
class AssignedCues {
 public:
  AssignedCues() {
    sound::assign(msg_delete, Cue::removed);
    sound::assign(msg_save, Cue::done);
  }
  ~AssignedCues() {
    sound::unassign(msg_delete);
    sound::unassign(msg_save);
  }
  AssignedCues(const AssignedCues&) = delete;
  AssignedCues& operator=(const AssignedCues&) = delete;
  AssignedCues(AssignedCues&&) = delete;
  AssignedCues& operator=(AssignedCues&&) = delete;
};

// A button that sends msg_save before its own message.
class SavingButton : public widgets::Button {
 public:
  using widgets::Button::Button;

  std::expected<void, Error> invoke(const Message* message) override {
    const Message save(msg_save);
    (void)widgets::Button::invoke(&save);
    return widgets::Button::invoke(message);
  }
};

template <typename Kind = widgets::Button>
void add_button(Window& window, const char* name, float top,
                std::uint32_t command) {
  window.add_child(std::make_unique<Kind>(gfx::Rect{0, top, 100, top + 30},
                                          name, name,
                                          std::make_unique<Message>(command)));
}

// Space goes down in the focused view; \a repeat as while it is held.
Message space(bool repeat) {
  Message message(msg_key_down);
  (void)message.add_string("bytes", " ");
  (void)message.add_int32("be:key_repeat", repeat ? 1 : 0);
  return message;
}

TEST(SoundTest, AMessageOfTheUserPlaysItsCue) {
  // What is tested: Two buttons whose messages have the cues removed and
  //   done, and one whose message has none, each clicked; the first one also
  //   by the space bar, by its repeat, by assistive technology and by a call
  //   of invoke() from the program.
  // Success criteria: The clicks play removed and done, the space bar and the
  //   assistive technology removed again; the third button, the repeat and
  //   the program's call play nothing.
  // Why it matters: The sound tells what the action was, and only who acts
  //   hears it: a program that presses a hundred buttons in a loop, or a key
  //   held down, must not make noise (ADR-163).
  //
  // Given
  if (!sound::is_available()) {
    GTEST_SKIP() << "built without sound";
  }
  TestClock clock;
  const AssignedCues assigned;
  ControlWindow window("Sounds", {100, 100, 400, 300}, [](Window& built) {
    add_button(built, "delete", 0, msg_delete);
    add_button(built, "save", 40, msg_save);
    add_button(built, "plain", 80, msg_plain);
  });
  const SoundRecorder heard;

  // When
  window.click({50, 15});
  window.click({50, 55});
  window.click({50, 95});
  const Cues clicked = heard.cues();
  clock.manual_clock.advance(1s);
  window.with<widgets::Button>("delete", [](widgets::Button& button) {
    button.make_focus(true);
    return true;
  });
  window.send(space(false));
  const Cues typed = heard.cues();
  clock.manual_clock.advance(1s);
  window.send(space(true));
  window.with<widgets::Button>("delete", [](widgets::Button& button) {
    return button.invoke().has_value();
  });
  const Cues repeated = heard.cues();
  std::uint64_t node = 0;
  for (const accessibility::AccessibleNode& candidate :
       window.window().accessible_tree().nodes) {
    if (candidate.info.name == "delete") {
      node = candidate.id;
    }
  }
  EXPECT_TRUE(
      window.drive()
          .perform_accessible_action(window.window(), node,
                                     accessibility::AccessibleAction::click)
          .has_value());

  // Then
  EXPECT_EQ(clicked, (Cues{Cue::removed, Cue::done}));
  EXPECT_EQ(typed, (Cues{Cue::removed, Cue::done, Cue::removed}));
  EXPECT_EQ(repeated, typed);
  EXPECT_EQ(heard.cues(),
            (Cues{Cue::removed, Cue::done, Cue::removed, Cue::removed}));
}

TEST(SoundTest, AMenuItemPlaysTheCueOfItsMessage) {
  // What is tested: A menu item with the message whose cue is removed, chosen
  //   with its shortcut.
  // Success criteria: removed is played once.
  // Why it matters: The same command has to sound the same from a button and
  //   from a menu; that is why the cue belongs to the message (ADR-163).
  //
  // Given
  if (!sound::is_available()) {
    GTEST_SKIP() << "built without sound";
  }
  const AssignedCues assigned;
  ControlWindow window("Sounds", {100, 100, 400, 300}, [](Window& built) {
    auto item = std::make_unique<widgets::MenuItem>(
        "Delete", std::make_unique<Message>(msg_delete));
    item->set_shortcut('D', {});
    auto menu = std::make_unique<widgets::Menu>("Edit");
    menu->add_item(std::move(item));
    auto bar =
        std::make_unique<widgets::MenuBar>(gfx::Rect{0, 0, 300, 20}, "bar");
    bar->add_item(std::move(menu));
    built.add_child(std::move(bar));
  });
  const SoundRecorder heard;

  // When
  window.key('d', Modifier::command);

  // Then
  EXPECT_EQ(heard.cues(), Cues{Cue::removed});
}

TEST(SoundTest, OneEventPlaysOneCue) {
  // What is tested: A click on a button that sends the message with the cue
  //   done and then the one with the cue removed; a second click.
  // Success criteria: Each click plays done, the first of the two.
  // Why it matters: One action of the user is one sound, also when a control
  //   tells about it with several messages.
  //
  // Given
  if (!sound::is_available()) {
    GTEST_SKIP() << "built without sound";
  }
  TestClock clock;
  const AssignedCues assigned;
  ControlWindow window("Sounds", {100, 100, 400, 300}, [](Window& built) {
    add_button<SavingButton>(built, "delete", 0, msg_delete);
  });
  const SoundRecorder heard;

  // When
  window.click({50, 15});
  clock.manual_clock.advance(1s);
  window.click({50, 15});

  // Then
  EXPECT_EQ(heard.cues(), (Cues{Cue::done, Cue::done}));
}

TEST(SoundTest, TheSameCueKeepsADistance) {
  // What is tested: play() of one cue twice at once, after 49 ms and after
  //   50 ms, of another cue meanwhile, and after the clock was set back.
  // Success criteria: The cue is played at first, after 50 ms and by the
  //   clock set back; the other cue at once.
  // Why it matters: A burst of the same sound is a rattle, not a message.
  //
  // Given
  if (!sound::is_available()) {
    GTEST_SKIP() << "built without sound";
  }
  TestClock clock;
  const SoundRecorder heard;

  // When
  sound::play(Cue::limit);
  sound::play(Cue::limit);
  sound::play(Cue::error);
  clock.manual_clock.advance(49ms);
  sound::play(Cue::limit);
  const Cues before = heard.cues();
  clock.manual_clock.advance(1ms);
  sound::play(Cue::limit);
  const Cues after = heard.cues();
  ManualClock earlier;
  {
    const ScopedDefault<Clock> scoped(&earlier);
    sound::play(Cue::limit);
  }

  // Then
  EXPECT_EQ(before, (Cues{Cue::limit, Cue::error}));
  EXPECT_EQ(after, (Cues{Cue::limit, Cue::error, Cue::limit}));
  EXPECT_EQ(heard.cues(),
            (Cues{Cue::limit, Cue::error, Cue::limit, Cue::limit}));
}

TEST(SoundTest, SwitchedOffNothingSounds) {
  // What is tested: set_enabled(false), then play() and a click on a button
  //   whose message has a cue; set_enabled(true) and the same again.
  // Success criteria: Switching off ends what is played, once, and nothing is
  //   played; switched on, the cue is still assigned and the player still
  //   there, and both are heard.
  // Why it matters: This is the switch of the user, who expects silence at
  //   once and everything as before afterwards.
  //
  // Given
  if (!sound::is_available()) {
    GTEST_SKIP() << "built without sound";
  }
  const AssignedCues assigned;
  ControlWindow window("Sounds", {100, 100, 400, 300}, [](Window& built) {
    add_button(built, "delete", 0, msg_delete);
  });
  const SoundRecorder heard;
  const bool enabled_at_first = sound::is_enabled();

  // When
  sound::set_enabled(false);
  sound::play(Cue::notice);
  window.click({50, 15});
  const Cues off = heard.cues();
  const bool enabled_when_off = sound::is_enabled();
  const std::optional<Cue> kept = sound::assigned(msg_delete);
  sound::set_enabled(true);
  sound::play(Cue::notice);
  window.click({50, 15});

  // Then
  EXPECT_TRUE(enabled_at_first);
  EXPECT_FALSE(enabled_when_off);
  EXPECT_TRUE(off.empty());
  EXPECT_EQ(heard.stops(), 1);
  EXPECT_EQ(kept, Cue::removed);
  EXPECT_EQ(heard.cues(), (Cues{Cue::notice, Cue::removed}));
}

TEST(SoundTest, ACueCanBeReplacedAndTakenBack) {
  // What is tested: assign() twice for one message, assigned(), unassign(),
  //   and unassign() of a message without a cue.
  // Success criteria: The later cue counts; afterwards there is none.
  // Why it matters: A program may change its mind, for example with a setting
  //   for a single action.
  //
  // Given
  if (!sound::is_available()) {
    GTEST_SKIP() << "built without sound";
  }

  // When
  sound::assign(msg_plain, Cue::notice);
  sound::assign(msg_plain, Cue::warning);
  const std::optional<Cue> replaced = sound::assigned(msg_plain);
  sound::unassign(msg_plain);
  sound::unassign(msg_plain);

  // Then
  EXPECT_EQ(replaced, Cue::warning);
  EXPECT_FALSE(sound::assigned(msg_plain).has_value());
}

TEST(SoundTest, ThePlayerBeforeComesBack) {
  // What is tested: play() without a player, with one, with a second one
  //   installed over it, and after that one has gone.
  // Success criteria: Without a player nothing happens; the second player
  //   hears its cue alone, and the first one the cue afterwards.
  // Why it matters: Nothing sounds until a program installs a player, and a
  //   player may go while others play.
  //
  // Given
  if (!sound::is_available()) {
    GTEST_SKIP() << "built without sound";
  }
  const sound::Player* const none = sound::Player::get_default();
  sound::play(Cue::notice);
  const SoundRecorder first;
  Cues second_heard;

  // When
  {
    const SoundRecorder second;
    sound::play(Cue::warning);
    second_heard = second.cues();
  }
  sound::play(Cue::error);

  // Then
  EXPECT_EQ(none, nullptr);
  EXPECT_EQ(second_heard, Cues{Cue::warning});
  EXPECT_EQ(first.cues(), Cues{Cue::error});
  EXPECT_EQ(sound::Player::get_default(), &first);
}

TEST(SoundTest, ALibraryWithoutSoundDoesNothing) {
  // What is tested: Every function of ngui::sound in a library built with
  //   LIBNGUI_WITH_SOUND=OFF.
  // Success criteria: Nothing is assigned, enabled, installed or played.
  // Why it matters: A program links against both kinds of the library without
  //   an #if (ADR-163).
  //
  // Given
  if (sound::is_available()) {
    GTEST_SKIP() << "built with sound";
  }
  const SoundRecorder heard;

  // When
  sound::assign(msg_delete, Cue::removed);
  sound::set_enabled(true);
  sound::play(Cue::notice);

  // Then
  EXPECT_FALSE(sound::assigned(msg_delete).has_value());
  EXPECT_FALSE(sound::is_enabled());
  EXPECT_EQ(sound::Player::get_default(), nullptr);
  EXPECT_TRUE(heard.cues().empty());
  EXPECT_EQ(heard.stops(), 0);
  sound::unassign(msg_delete);
}

}  // namespace
