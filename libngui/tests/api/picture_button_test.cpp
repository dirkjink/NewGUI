/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "support/control_window.hpp"
#include "support/fixed_text_system.hpp"
#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/dump.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/glyph_run.hpp>
#include <libngui/gfx/image_registry.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/gfx/picture.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/button.hpp>
#include <libngui/widgets/control.hpp>
#include <libngui/widgets/picture_button.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::test;
using namespace std::chrono_literals;

constexpr std::uint32_t msg_pressed = four_char_code("PRSD");
constexpr std::uint32_t msg_ask = four_char_code("ASK ");
constexpr std::uint32_t msg_focus = four_char_code("FOCS");
constexpr std::uint32_t msg_disable = four_char_code("DISA");
constexpr std::uint32_t msg_enable = four_char_code("ENAB");

// A picture of \a width × \a height: a rectangle filled with \a color.
gfx::Picture filled(float width, float height, gfx::Color color) {
  gfx::Canvas canvas({0, 0, width, height});
  canvas.fill_rect({0, 0, width, height}, gfx::Paint{.color = color});
  return gfx::Picture(canvas.finish());
}

// Whether \a list draws \a picture's recording, nested anywhere in it.
bool draws(const gfx::DisplayListRef& list, const gfx::Picture& picture) {
  if (list == nullptr) {
    return false;
  }
  return std::ranges::any_of(
      list->children(), [&picture](const gfx::DisplayListRef& child) {
        return child == picture.display_list() || draws(child, picture);
      });
}

TEST(PictureTest, PicturesComeFromRecordingsAndBitmaps) {
  // What is tested: An empty picture; a recording of 20 × 10 drawn into
  // a canvas at (5, 3); a picture of a bitmap of 8 × 6 pixels whose
  // bitmap is then destroyed, and a copy of it.
  // Success criteria: The empty picture is not valid, has empty bounds
  // and draws nothing. The recording keeps its bounds and is drawn as a
  // nested list at (5, 3). The bitmap's picture has the bitmap's size and
  // draws its image, which lives on after the bitmap is gone, as long as
  // a copy of the picture exists; the copy shares the recording.
  // Why it matters: PictureButton shows BPictures; in NewGUI they are
  // DisplayLists, made from drawings or from bitmaps (Haiku's pictures
  // were recorded from views).
  //
  // Given
  const gfx::Picture empty;
  const gfx::Picture recorded = filled(20, 10, {1, 0, 0, 1});
  std::optional<gfx::Picture> from_bitmap;
  gfx::ImageHandle image = 0;
  {
    const gfx::Bitmap bitmap({0, 0, 8, 6}, gfx::ColorSpace::rgba32);
    ASSERT_TRUE(bitmap.init_check().has_value());
    image = bitmap.image();
    from_bitmap.emplace(bitmap);
  }

  // When
  gfx::Canvas canvas({0, 0, 50, 50});
  empty.draw(canvas);
  recorded.draw(canvas, {5, 3});
  const gfx::DisplayListRef drawn = canvas.finish();
  const bool live_with_picture =
      gfx::ImageRegistry::get_default().pixel_size(image).has_value();
  std::optional<gfx::Picture> copy = from_bitmap;
  from_bitmap.reset();
  const bool live_with_copy =
      gfx::ImageRegistry::get_default().pixel_size(image).has_value();
  const gfx::DisplayListRef copied = copy->display_list();
  const gfx::Rect copy_bounds = copy->bounds();
  copy.reset();
  const bool live_after =
      gfx::ImageRegistry::get_default().pixel_size(image).has_value();

  // Then
  EXPECT_FALSE(empty.is_valid());
  EXPECT_EQ(empty.display_list(), nullptr);
  EXPECT_EQ(empty.bounds(), (gfx::Rect{}));
  EXPECT_TRUE(recorded.is_valid());
  EXPECT_EQ(recorded.bounds(), (gfx::Rect{0, 0, 20, 10}));
  ASSERT_EQ(drawn->op_count(), 1U);
  const gfx::Op op = *drawn->ops().begin();
  EXPECT_EQ(op.code(), gfx::OpCode::draw_list);
  ASSERT_EQ(drawn->children().size(), 1U);
  EXPECT_EQ(drawn->children()[0], recorded.display_list());
  EXPECT_NE(image, 0U);
  EXPECT_TRUE(live_with_picture);
  EXPECT_TRUE(live_with_copy);
  EXPECT_EQ(copy_bounds, (gfx::Rect{0, 0, 8, 6}));
  ASSERT_NE(copied, nullptr);
  ASSERT_EQ(copied->images().size(), 1U);
  EXPECT_EQ(copied->images()[0], image);
  // the list still holds the image while it exists
  EXPECT_TRUE(live_after);
}

TEST(PictureButtonTest, ItShowsThePictureOfItsState) {
  // What is tested: A one-state button with an off picture of 30 × 20
  // and an on picture of 24 × 26, recorded off, on, disabled without
  // disabled pictures, then with them, off and on; its preferred size;
  // the pictures set anew.
  // Success criteria: Each recording draws the picture of the state:
  // enabled off and on, nothing while disabled without disabled
  // pictures, the disabled ones once set. The preferred size is 30 × 26
  // (the larger of the enabled pictures). The getters give the pictures
  // set, nullptr for unset ones.
  // Why it matters: Haiku's BPictureButton shows one of four pictures by
  // value and enabled state.
  //
  // Given
  const gfx::extension::Caps caps;
  const FixedTextSystem text;
  const DrawEnvironment environment{.caps = caps,
                                    .palette = look::Palette::light(),
                                    .text = text,
                                    .scale = 1};
  const gfx::Picture off = filled(30, 20, {0.5F, 0.5F, 0.5F, 1});
  const gfx::Picture on = filled(24, 26, {0, 0.6F, 0, 1});
  const gfx::Picture disabled_off = filled(30, 20, {0.8F, 0.8F, 0.8F, 1});
  const gfx::Picture disabled_on = filled(24, 26, {0.6F, 0.8F, 0.6F, 1});
  widgets::PictureButton button({0, 0, 30, 26}, "picture", off, on, nullptr);
  const auto shows = [&](const gfx::Picture& picture) {
    button.invalidate();
    return draws(button.record_tree(environment), picture);
  };

  // When
  const bool shows_off = shows(off);
  button.set_value(widgets::control_on);
  const bool shows_on = shows(on) && !shows(off);
  button.set_enabled(false);
  // outside a window set_enabled() does not invalidate (as in Haiku)
  button.invalidate();
  const gfx::DisplayListRef bare = button.record_tree(environment);
  const bool bare_draws_none = !draws(bare, on) && !draws(bare, off);
  const gfx::Picture* unset_disabled = button.disabled_on();
  button.set_disabled_on(disabled_on);
  button.set_disabled_off(disabled_off);
  const bool shows_disabled_on = shows(disabled_on);
  button.set_value(widgets::control_off);
  const bool shows_disabled_off = shows(disabled_off);
  float width = 0;
  float height = 0;
  button.get_preferred_size(&width, &height);

  // Then
  EXPECT_TRUE(shows_off);
  EXPECT_TRUE(shows_on);
  EXPECT_TRUE(bare_draws_none);
  EXPECT_EQ(unset_disabled, nullptr);
  EXPECT_TRUE(shows_disabled_on);
  EXPECT_TRUE(shows_disabled_off);
  EXPECT_EQ(width, 30);
  EXPECT_EQ(height, 26);
  ASSERT_NE(button.enabled_off(), nullptr);
  EXPECT_EQ(button.enabled_off()->display_list(), off.display_list());
  EXPECT_EQ(button.enabled_on()->display_list(), on.display_list());
  EXPECT_EQ(button.disabled_on()->display_list(), disabled_on.display_list());
  EXPECT_EQ(button.disabled_off()->display_list(), disabled_off.display_list());
}

// A window with a picture button "pictures" of 40 × 30 at (10, 10) sending
// msg_pressed to the window; the window keeps the values of the messages and
// answers msg_ask with the button's value.
class PictureWindow : public Window {
 public:
  explicit PictureWindow(widgets::PictureButtonBehavior behavior)
      : Window({0, 0, 200, 100}, "pictures") {
    button_ = dynamic_cast<widgets::PictureButton*>(
        add_child(std::make_unique<widgets::PictureButton>(
            gfx::Rect{10, 10, 50, 40}, "pictures",
            filled(40, 30, {0.5F, 0.5F, 0.5F, 1}),
            filled(40, 30, {0, 0.6F, 0, 1}),
            std::make_unique<Message>(msg_pressed), behavior)));
  }

  void message_received(Message* message) override {
    switch (message->what) {
      case msg_pressed: {
        const std::scoped_lock guard(lock_);
        sent_.push_back(message->get_int32("be:value", -1));
        return;
      }
      case msg_focus:
        button_->make_focus(true);
        return;
      case msg_disable:
        button_->set_enabled(false);
        return;
      case msg_enable:
        button_->set_enabled(true);
        return;
      case msg_ask: {
        Message reply(msg_ask);
        (void)reply.add_int32("value", button_->value());
        (void)message->send_reply(reply);
        return;
      }
      default:
        break;
    }
    Window::message_received(message);
  }

  std::vector<std::int32_t> sent() {
    const std::scoped_lock guard(lock_);
    return sent_;
  }

 private:
  widgets::PictureButton* button_ = nullptr;
  std::mutex lock_;
  std::vector<std::int32_t> sent_;
};

// A running PictureWindow and the events the tests send it.
class RunningPictures {
 public:
  explicit RunningPictures(widgets::PictureButtonBehavior behavior) {
    auto owned = std::make_unique<PictureWindow>(behavior);
    pictures_ = owned.get();
    window_ = *Looper::run(std::move(owned));
  }

  ~RunningPictures() {
    (void)window_.send_message(msg_quit_requested);
    EXPECT_TRUE(window_.wait_for_looper_quit(5s).has_value());
  }
  RunningPictures(const RunningPictures&) = delete;
  RunningPictures& operator=(const RunningPictures&) = delete;
  RunningPictures(RunningPictures&&) = delete;
  RunningPictures& operator=(RunningPictures&&) = delete;

  void mouse(std::uint32_t what, gfx::Point where, std::int32_t buttons) {
    Message message(what);
    (void)message.add_point("where", where);
    (void)message.add_int32("buttons", buttons);
    EXPECT_TRUE(window_.send_message(message).has_value());
  }

  void key(std::string_view bytes) {
    Message message(msg_key_down);
    (void)message.add_string("bytes", bytes);
    EXPECT_TRUE(window_.send_message(message).has_value());
  }

  void send(std::uint32_t what) {
    EXPECT_TRUE(window_.send_message(Message(what)).has_value());
  }

  // The button's value once everything before was handled.
  std::int32_t value() {
    Message reply;
    EXPECT_TRUE(window_.send_message(Message(msg_ask), &reply).has_value());
    return reply.get_int32("value", -1);
  }

  std::vector<std::int32_t> sent() {
    (void)value();
    return pictures_->sent();
  }

 private:
  PictureWindow* pictures_ = nullptr;
  Messenger window_;
};

// Inside and outside the button of a PictureWindow.
constexpr gfx::Point inside_point = {30, 25};
constexpr gfx::Point outside_point = {120, 25};

TEST(PictureButtonTest, AOneStateButtonIsOnWhilePressed) {
  // What is tested: A one-state picture button in a running window: a
  // click; a press moved out, back in, out again and released outside;
  // with the focus, space and Enter; disabled, a click and space.
  // Success criteria: The press turns it on, the release off and sends
  // the message (value 0). Moved out it is off, back in on; released
  // outside it is off and sends nothing. Space and Enter each send the
  // message with the button off again. Disabled, nothing changes and
  // nothing is sent.
  // Why it matters: Haiku's B_ONE_STATE_BUTTON is a push button made of
  // pictures.
  //
  // Given
  RunningPictures pictures(widgets::PictureButtonBehavior::one_state);

  // When
  pictures.mouse(msg_mouse_down, inside_point, 1);
  const std::int32_t pressed = pictures.value();
  pictures.mouse(msg_mouse_up, inside_point, 0);
  const std::int32_t released = pictures.value();
  pictures.mouse(msg_mouse_down, inside_point, 1);
  pictures.mouse(msg_mouse_moved, outside_point, 1);
  const std::int32_t out = pictures.value();
  pictures.mouse(msg_mouse_moved, inside_point, 1);
  const std::int32_t back = pictures.value();
  pictures.mouse(msg_mouse_moved, outside_point, 1);
  pictures.mouse(msg_mouse_up, outside_point, 0);
  const std::int32_t outside = pictures.value();
  const std::vector<std::int32_t> by_mouse = pictures.sent();
  pictures.send(msg_focus);
  pictures.key(" ");
  pictures.key("\n");
  const std::int32_t after_keys = pictures.value();
  const std::vector<std::int32_t> by_keys = pictures.sent();
  pictures.send(msg_disable);
  pictures.mouse(msg_mouse_down, inside_point, 1);
  const std::int32_t disabled_press = pictures.value();
  pictures.mouse(msg_mouse_up, inside_point, 0);
  pictures.key(" ");
  const std::vector<std::int32_t> disabled = pictures.sent();

  // Then
  EXPECT_EQ(pressed, widgets::control_on);
  EXPECT_EQ(released, widgets::control_off);
  EXPECT_EQ(out, widgets::control_off);
  EXPECT_EQ(back, widgets::control_on);
  EXPECT_EQ(outside, widgets::control_off);
  EXPECT_EQ(by_mouse, (std::vector<std::int32_t>{0}));
  EXPECT_EQ(after_keys, widgets::control_off);
  EXPECT_EQ(by_keys, (std::vector<std::int32_t>{0, 0, 0}));
  EXPECT_EQ(disabled_press, widgets::control_off);
  EXPECT_EQ(disabled, by_keys);
}

TEST(PictureButtonTest, ATwoStateButtonToggles) {
  // What is tested: A two-state picture button in a running window: two
  // clicks; a press on the button while on, moved out, back in, out
  // again and released outside; with the focus, space; its accessible
  // information off and on; that of a Button toggle button that is on.
  // Success criteria: The clicks turn it on and off, each sending its new
  // value. During the press from on, it is off over the button and on
  // outside; released outside it stays on and sends nothing. Space turns
  // it off and sends 0. Accessible: toggle_button, checked only while on,
  // with the click action; the toggle button too.
  // Why it matters: Haiku's B_TWO_STATE_BUTTON is a switch made of
  // pictures; NewGUI keeps a press that ends outside from changing it.
  //
  // Given
  RunningPictures pictures(widgets::PictureButtonBehavior::two_state);

  // When
  pictures.mouse(msg_mouse_down, inside_point, 1);
  pictures.mouse(msg_mouse_up, inside_point, 0);
  const std::int32_t first = pictures.value();
  pictures.mouse(msg_mouse_down, inside_point, 1);
  pictures.mouse(msg_mouse_up, inside_point, 0);
  const std::int32_t second = pictures.value();
  pictures.mouse(msg_mouse_down, inside_point, 1);
  pictures.mouse(msg_mouse_up, inside_point, 0);
  pictures.mouse(msg_mouse_down, inside_point, 1);
  const std::int32_t pressed = pictures.value();
  pictures.mouse(msg_mouse_moved, outside_point, 1);
  const std::int32_t out = pictures.value();
  pictures.mouse(msg_mouse_moved, inside_point, 1);
  const std::int32_t back = pictures.value();
  pictures.mouse(msg_mouse_moved, outside_point, 1);
  pictures.mouse(msg_mouse_up, outside_point, 0);
  const std::int32_t outside = pictures.value();
  pictures.send(msg_focus);
  pictures.key(" ");
  const std::int32_t by_key = pictures.value();
  const std::vector<std::int32_t> sent = pictures.sent();
  widgets::PictureButton button({0, 0, 10, 10}, "toggle", gfx::Picture(),
                                gfx::Picture(), nullptr,
                                widgets::PictureButtonBehavior::two_state);
  accessibility::AccessibleInfo off_info;
  button.get_accessible_info(&off_info);
  button.set_value(widgets::control_on);
  accessibility::AccessibleInfo on_info;
  button.get_accessible_info(&on_info);
  button.set_behavior(widgets::PictureButtonBehavior::one_state);
  accessibility::AccessibleInfo push_info;
  button.get_accessible_info(&push_info);
  widgets::Button toggle({0, 0, 60, 24}, "toggle", "Mute", nullptr);
  toggle.set_behavior(widgets::Button::Behavior::toggle);
  toggle.set_value(widgets::control_on);
  accessibility::AccessibleInfo toggle_info;
  toggle.get_accessible_info(&toggle_info);

  // Then
  EXPECT_EQ(first, widgets::control_on);
  EXPECT_EQ(second, widgets::control_off);
  EXPECT_EQ(pressed, widgets::control_off);
  EXPECT_EQ(out, widgets::control_on);
  EXPECT_EQ(back, widgets::control_off);
  EXPECT_EQ(outside, widgets::control_on);
  EXPECT_EQ(by_key, widgets::control_off);
  EXPECT_EQ(sent, (std::vector<std::int32_t>{1, 0, 1, 0}));
  EXPECT_EQ(off_info.role, accessibility::AccessibleRole::toggle_button);
  EXPECT_FALSE(off_info.states.has(accessibility::AccessibleState::checked));
  EXPECT_TRUE(off_info.actions.has(accessibility::AccessibleAction::click));
  EXPECT_TRUE(on_info.states.has(accessibility::AccessibleState::checked));
  EXPECT_EQ(push_info.role, accessibility::AccessibleRole::button);
  EXPECT_EQ(toggle_info.role, accessibility::AccessibleRole::toggle_button);
  EXPECT_TRUE(toggle_info.states.has(accessibility::AccessibleState::checked));
  EXPECT_EQ(accessibility::accessible_role_name(
                accessibility::AccessibleRole::toggle_button),
            "togglebutton");
}

TEST(PictureButtonTest, APressEndsWhenTheButtonIsDisabledMeanwhile) {
  // What is tested: A two-state picture button (off) in a running window:
  // pressed, disabled while pressed, released over it; enabled again, the
  // mouse moved over it without a button; then a click.
  // Success criteria: The press shows it on. The release while disabled
  // ends the press without a click: the button is off again and nothing
  // is sent. The move without a button changes nothing; the click
  // toggles it on and sends the message.
  // Why it matters: The release was ignored while the button was
  // disabled and the press went on: enabled again, the button's value
  // followed the mouse without a button pressed.
  //
  // Given
  RunningPictures pictures(widgets::PictureButtonBehavior::two_state);

  // When
  pictures.mouse(msg_mouse_down, inside_point, 1);
  const std::int32_t pressed = pictures.value();
  pictures.send(msg_disable);
  pictures.mouse(msg_mouse_up, inside_point, 0);
  const std::int32_t released = pictures.value();
  pictures.send(msg_enable);
  pictures.mouse(msg_mouse_moved, inside_point, 0);
  const std::int32_t hovered = pictures.value();
  const std::vector<std::int32_t> none = pictures.sent();
  pictures.mouse(msg_mouse_down, inside_point, 1);
  pictures.mouse(msg_mouse_up, inside_point, 0);
  const std::int32_t toggled = pictures.value();
  const std::vector<std::int32_t> clicked = pictures.sent();

  // Then
  EXPECT_EQ(pressed, widgets::control_on);
  EXPECT_EQ(released, widgets::control_off);
  EXPECT_EQ(hovered, widgets::control_off);
  EXPECT_TRUE(none.empty());
  EXPECT_EQ(toggled, widgets::control_on);
  EXPECT_EQ(clicked, (std::vector<std::int32_t>{1}));
}

TEST(PictureButtonTest, ALayoutedButtonTakesNewPicturesAndIgnoresStrayEvents) {
  // What is tested: A two-state picture button for a layout with an empty
  //   off and an on picture of 16 × 12: its preferred size, also into
  //   nothing; new enabled pictures of 30 × 20 and 10 × 40; the key "a";
  //   moves and a release without a press; disabled, a release; its
  //   behavior; its accessible info into nothing; in an active window with
  //   the focus, drawn.
  // Success criteria: The preferred size covers both enabled pictures,
  //   16 × 12, then 30 × 40, and resized to it the button draws the new
  //   off picture. Without a press moves and releases change nothing;
  //   other keys pass to Control.
  //   With the focus in an active window the button is outlined.
  // Why it matters: Haiku's BPictureButton may get its pictures after it
  //   is made; a stray event must not toggle it.
  //
  // Given
  const gfx::extension::Caps caps;
  const FixedTextSystem text;
  const DrawEnvironment environment{.caps = caps,
                                    .palette = look::Palette::light(),
                                    .text = text,
                                    .scale = 1};
  const gfx::Picture on = filled(16, 12, {0, 0.6F, 0, 1});
  const gfx::Picture new_off = filled(30, 20, {0.5F, 0.5F, 0.5F, 1});
  const gfx::Picture new_on = filled(10, 40, {0, 0.8F, 0, 1});
  widgets::PictureButton button("layouted", gfx::Picture(), on, nullptr,
                                widgets::PictureButtonBehavior::two_state);

  // When
  float width = 0;
  float height = 0;
  button.get_preferred_size(&width, &height);
  button.get_preferred_size(nullptr, nullptr);
  button.set_enabled_off(new_off);
  button.set_enabled_on(new_on);
  float new_width = 0;
  float new_height = 0;
  button.get_preferred_size(&new_width, &new_height);
  button.resize_to(new_width, new_height);
  const bool draws_new_off = draws(button.record_tree(environment), new_off);
  button.key_down("a");
  button.mouse_moved({5, 5}, MouseTransit::entered, nullptr);
  button.mouse_up({5, 5});
  button.set_enabled(false);
  button.mouse_up({5, 5});
  button.set_enabled(true);
  button.get_accessible_info(nullptr);
  ControlWindow window(
      "Pictures", {100, 100, 300, 200}, [&new_off, &new_on](Window& built) {
        (void)built.add_child(std::make_unique<widgets::PictureButton>(
            gfx::Rect{10, 10, 50, 40}, "focused", new_off, new_on, nullptr));
      });
  const std::string drawn = window.with<widgets::PictureButton>(
      "focused", [&environment](widgets::PictureButton& focused) {
        focused.make_focus(true);
        focused.invalidate();
        return gfx::dump_text(*focused.record_tree(environment));
      });

  // Then
  EXPECT_EQ(width, 16);
  EXPECT_EQ(height, 12);
  EXPECT_EQ(new_width, 30);
  EXPECT_EQ(new_height, 40);
  EXPECT_TRUE(draws_new_off);
  EXPECT_EQ(button.value(), widgets::control_off);
  EXPECT_EQ(button.behavior(), widgets::PictureButtonBehavior::two_state);
  EXPECT_NE(drawn.find("StrokeRect"), std::string::npos);
}

}  // namespace
