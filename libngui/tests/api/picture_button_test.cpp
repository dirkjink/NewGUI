/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/widgets/picture_button.hpp>

#include <chrono>
#include <memory>
#include <mutex>
#include <optional>
#include <string_view>
#include <vector>

#include <gtest/gtest.h>

#include <libngui/app_defs.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/image_registry.hpp>
#include <libngui/gfx/picture.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/widgets/button.hpp>
#include <libngui/window.hpp>

#include "support/fixed_text_system.hpp"

namespace {

using namespace ngui;
using namespace ngui::test;
using namespace std::chrono_literals;

constexpr std::uint32_t kPressed = four_char_code("PRSD");
constexpr std::uint32_t kAsk = four_char_code("ASK ");
constexpr std::uint32_t kFocus = four_char_code("FOCS");
constexpr std::uint32_t kDisable = four_char_code("DISA");

// A picture of \a width × \a height: a rectangle filled with \a color.
gfx::Picture Filled(float width, float height, gfx::Color color) {
  gfx::Canvas canvas({0, 0, width, height});
  canvas.fill_rect({0, 0, width, height}, gfx::Paint{.color = color});
  return gfx::Picture(canvas.finish());
}

// Whether \a list draws \a picture's recording, nested anywhere in it.
bool Draws(const gfx::DisplayListRef& list, const gfx::Picture& picture) {
  if (list == nullptr) {
    return false;
  }
  for (const gfx::DisplayListRef& child : list->children()) {
    if (child == picture.display_list() || Draws(child, picture)) {
      return true;
    }
  }
  return false;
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
  const gfx::Picture recorded = Filled(20, 10, {1, 0, 0, 1});
  std::optional<gfx::Picture> fromBitmap;
  gfx::ImageHandle image = 0;
  {
    gfx::Bitmap bitmap({0, 0, 8, 6}, gfx::ColorSpace::rgba32);
    ASSERT_TRUE(bitmap.init_check().has_value());
    image = bitmap.image();
    fromBitmap.emplace(bitmap);
  }

  // When
  gfx::Canvas canvas({0, 0, 50, 50});
  empty.draw(canvas);
  recorded.draw(canvas, {5, 3});
  const gfx::DisplayListRef drawn = canvas.finish();
  const bool liveWithPicture =
      gfx::ImageRegistry::get_default().pixel_size(image).has_value();
  std::optional<gfx::Picture> copy = fromBitmap;
  fromBitmap.reset();
  const bool liveWithCopy =
      gfx::ImageRegistry::get_default().pixel_size(image).has_value();
  const gfx::DisplayListRef copied = copy->display_list();
  const gfx::Rect copyBounds = copy->bounds();
  copy.reset();
  const bool liveAfter =
      gfx::ImageRegistry::get_default().pixel_size(image).has_value();

  // Then
  EXPECT_FALSE(empty.is_valid());
  EXPECT_EQ(empty.display_list(), nullptr);
  EXPECT_EQ(empty.bounds(), (gfx::Rect{}));
  EXPECT_TRUE(recorded.is_valid());
  EXPECT_EQ(recorded.bounds(), (gfx::Rect{0, 0, 20, 10}));
  ASSERT_EQ(drawn->op_count(), 1u);
  const gfx::Op op = *drawn->ops().begin();
  EXPECT_EQ(op.code(), gfx::OpCode::draw_list);
  ASSERT_EQ(drawn->children().size(), 1u);
  EXPECT_EQ(drawn->children()[0], recorded.display_list());
  EXPECT_NE(image, 0u);
  EXPECT_TRUE(liveWithPicture);
  EXPECT_TRUE(liveWithCopy);
  EXPECT_EQ(copyBounds, (gfx::Rect{0, 0, 8, 6}));
  ASSERT_NE(copied, nullptr);
  ASSERT_EQ(copied->images().size(), 1u);
  EXPECT_EQ(copied->images()[0], image);
  // the list still holds the image while it exists
  EXPECT_TRUE(liveAfter);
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
  const DrawEnvironment environment{caps, look::Palette::get_default(), text,
                                    1};
  const gfx::Picture off = Filled(30, 20, {0.5f, 0.5f, 0.5f, 1});
  const gfx::Picture on = Filled(24, 26, {0, 0.6f, 0, 1});
  const gfx::Picture disabledOff = Filled(30, 20, {0.8f, 0.8f, 0.8f, 1});
  const gfx::Picture disabledOn = Filled(24, 26, {0.6f, 0.8f, 0.6f, 1});
  widgets::PictureButton button({0, 0, 30, 26}, "picture", off, on, nullptr);
  const auto shows = [&](const gfx::Picture& picture) {
    button.invalidate();
    return Draws(button.record_tree(environment), picture);
  };

  // When
  const bool showsOff = shows(off);
  button.set_value(widgets::control_on);
  const bool showsOn = shows(on) && !shows(off);
  button.set_enabled(false);
  // outside a window set_enabled() does not invalidate (as in Haiku)
  button.invalidate();
  const gfx::DisplayListRef bare = button.record_tree(environment);
  const bool bareDrawsNone = !Draws(bare, on) && !Draws(bare, off);
  const gfx::Picture* unsetDisabled = button.disabled_on();
  button.set_disabled_on(disabledOn);
  button.set_disabled_off(disabledOff);
  const bool showsDisabledOn = shows(disabledOn);
  button.set_value(widgets::control_off);
  const bool showsDisabledOff = shows(disabledOff);
  float width = 0;
  float height = 0;
  button.get_preferred_size(&width, &height);

  // Then
  EXPECT_TRUE(showsOff);
  EXPECT_TRUE(showsOn);
  EXPECT_TRUE(bareDrawsNone);
  EXPECT_EQ(unsetDisabled, nullptr);
  EXPECT_TRUE(showsDisabledOn);
  EXPECT_TRUE(showsDisabledOff);
  EXPECT_EQ(width, 30);
  EXPECT_EQ(height, 26);
  ASSERT_NE(button.enabled_off(), nullptr);
  EXPECT_EQ(button.enabled_off()->display_list(), off.display_list());
  EXPECT_EQ(button.enabled_on()->display_list(), on.display_list());
  EXPECT_EQ(button.disabled_on()->display_list(), disabledOn.display_list());
  EXPECT_EQ(button.disabled_off()->display_list(), disabledOff.display_list());
}

// A window with a picture button "pictures" of 40 × 30 at (10, 10) sending
// kPressed to the window; the window keeps the values of the messages and
// answers kAsk with the button's value.
class PictureWindow : public Window {
 public:
  explicit PictureWindow(widgets::PictureButtonBehavior behavior)
      : Window({0, 0, 200, 100}, "pictures") {
    fButton = static_cast<widgets::PictureButton*>(
        add_child(std::make_unique<widgets::PictureButton>(
            gfx::Rect{10, 10, 50, 40}, "pictures",
            Filled(40, 30, {0.5f, 0.5f, 0.5f, 1}),
            Filled(40, 30, {0, 0.6f, 0, 1}),
            std::make_unique<Message>(kPressed), behavior)));
  }

  void message_received(Message* message) override {
    switch (message->what) {
      case kPressed: {
        std::scoped_lock guard(fLock);
        fSent.push_back(message->get_int32("be:value", -1));
        return;
      }
      case kFocus:
        fButton->make_focus(true);
        return;
      case kDisable:
        fButton->set_enabled(false);
        return;
      case kAsk: {
        Message reply(kAsk);
        (void)reply.add_int32("value", fButton->value());
        (void)message->send_reply(reply);
        return;
      }
      default:
        break;
    }
    Window::message_received(message);
  }

  std::vector<std::int32_t> Sent() {
    std::scoped_lock guard(fLock);
    return fSent;
  }

 private:
  widgets::PictureButton* fButton = nullptr;
  std::mutex fLock;
  std::vector<std::int32_t> fSent;
};

// A running PictureWindow and the events the tests send it.
class RunningPictures {
 public:
  explicit RunningPictures(widgets::PictureButtonBehavior behavior) {
    auto owned = std::make_unique<PictureWindow>(behavior);
    fPictures = owned.get();
    fWindow = *Looper::run(std::move(owned));
  }

  ~RunningPictures() {
    (void)fWindow.send_message(msg_quit_requested);
    (void)fWindow.wait_for_looper_quit(5s);
  }

  void Mouse(std::uint32_t what, gfx::Point where, std::int32_t buttons) {
    Message message(what);
    (void)message.add_point("where", where);
    (void)message.add_int32("buttons", buttons);
    EXPECT_TRUE(fWindow.send_message(message).has_value());
  }

  void Key(std::string_view bytes) {
    Message message(msg_key_down);
    (void)message.add_string("bytes", bytes);
    EXPECT_TRUE(fWindow.send_message(message).has_value());
  }

  void send(std::uint32_t what) {
    EXPECT_TRUE(fWindow.send_message(Message(what)).has_value());
  }

  // The button's value once everything before was handled.
  std::int32_t Value() {
    Message reply;
    EXPECT_TRUE(fWindow.send_message(Message(kAsk), &reply).has_value());
    return reply.get_int32("value", -1);
  }

  std::vector<std::int32_t> Sent() {
    (void)Value();
    return fPictures->Sent();
  }

 private:
  PictureWindow* fPictures = nullptr;
  Messenger fWindow;
};

// Inside and outside the button of a PictureWindow.
constexpr gfx::Point kInside = {30, 25};
constexpr gfx::Point kOutside = {120, 25};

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
  pictures.Mouse(msg_mouse_down, kInside, 1);
  const std::int32_t pressed = pictures.Value();
  pictures.Mouse(msg_mouse_up, kInside, 0);
  const std::int32_t released = pictures.Value();
  pictures.Mouse(msg_mouse_down, kInside, 1);
  pictures.Mouse(msg_mouse_moved, kOutside, 1);
  const std::int32_t out = pictures.Value();
  pictures.Mouse(msg_mouse_moved, kInside, 1);
  const std::int32_t back = pictures.Value();
  pictures.Mouse(msg_mouse_moved, kOutside, 1);
  pictures.Mouse(msg_mouse_up, kOutside, 0);
  const std::int32_t outside = pictures.Value();
  const std::vector<std::int32_t> byMouse = pictures.Sent();
  pictures.send(kFocus);
  pictures.Key(" ");
  pictures.Key("\n");
  const std::int32_t afterKeys = pictures.Value();
  const std::vector<std::int32_t> byKeys = pictures.Sent();
  pictures.send(kDisable);
  pictures.Mouse(msg_mouse_down, kInside, 1);
  const std::int32_t disabledPress = pictures.Value();
  pictures.Mouse(msg_mouse_up, kInside, 0);
  pictures.Key(" ");
  const std::vector<std::int32_t> disabled = pictures.Sent();

  // Then
  EXPECT_EQ(pressed, widgets::control_on);
  EXPECT_EQ(released, widgets::control_off);
  EXPECT_EQ(out, widgets::control_off);
  EXPECT_EQ(back, widgets::control_on);
  EXPECT_EQ(outside, widgets::control_off);
  EXPECT_EQ(byMouse, (std::vector<std::int32_t>{0}));
  EXPECT_EQ(afterKeys, widgets::control_off);
  EXPECT_EQ(byKeys, (std::vector<std::int32_t>{0, 0, 0}));
  EXPECT_EQ(disabledPress, widgets::control_off);
  EXPECT_EQ(disabled, byKeys);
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
  pictures.Mouse(msg_mouse_down, kInside, 1);
  pictures.Mouse(msg_mouse_up, kInside, 0);
  const std::int32_t first = pictures.Value();
  pictures.Mouse(msg_mouse_down, kInside, 1);
  pictures.Mouse(msg_mouse_up, kInside, 0);
  const std::int32_t second = pictures.Value();
  pictures.Mouse(msg_mouse_down, kInside, 1);
  pictures.Mouse(msg_mouse_up, kInside, 0);
  pictures.Mouse(msg_mouse_down, kInside, 1);
  const std::int32_t pressed = pictures.Value();
  pictures.Mouse(msg_mouse_moved, kOutside, 1);
  const std::int32_t out = pictures.Value();
  pictures.Mouse(msg_mouse_moved, kInside, 1);
  const std::int32_t back = pictures.Value();
  pictures.Mouse(msg_mouse_moved, kOutside, 1);
  pictures.Mouse(msg_mouse_up, kOutside, 0);
  const std::int32_t outside = pictures.Value();
  pictures.send(kFocus);
  pictures.Key(" ");
  const std::int32_t byKey = pictures.Value();
  const std::vector<std::int32_t> sent = pictures.Sent();
  widgets::PictureButton button({0, 0, 10, 10}, "toggle", gfx::Picture(),
                                gfx::Picture(), nullptr,
                                widgets::PictureButtonBehavior::two_state);
  accessibility::AccessibleInfo offInfo;
  button.get_accessible_info(&offInfo);
  button.set_value(widgets::control_on);
  accessibility::AccessibleInfo onInfo;
  button.get_accessible_info(&onInfo);
  button.set_behavior(widgets::PictureButtonBehavior::one_state);
  accessibility::AccessibleInfo pushInfo;
  button.get_accessible_info(&pushInfo);
  widgets::Button toggle({0, 0, 60, 24}, "toggle", "Mute", nullptr);
  toggle.set_behavior(widgets::Button::Behavior::toggle);
  toggle.set_value(widgets::control_on);
  accessibility::AccessibleInfo toggleInfo;
  toggle.get_accessible_info(&toggleInfo);

  // Then
  EXPECT_EQ(first, widgets::control_on);
  EXPECT_EQ(second, widgets::control_off);
  EXPECT_EQ(pressed, widgets::control_off);
  EXPECT_EQ(out, widgets::control_on);
  EXPECT_EQ(back, widgets::control_off);
  EXPECT_EQ(outside, widgets::control_on);
  EXPECT_EQ(byKey, widgets::control_off);
  EXPECT_EQ(sent, (std::vector<std::int32_t>{1, 0, 1, 0}));
  EXPECT_EQ(offInfo.role, accessibility::AccessibleRole::toggle_button);
  EXPECT_FALSE(offInfo.states.has(accessibility::AccessibleState::checked));
  EXPECT_TRUE(offInfo.actions.has(accessibility::AccessibleAction::click));
  EXPECT_TRUE(onInfo.states.has(accessibility::AccessibleState::checked));
  EXPECT_EQ(pushInfo.role, accessibility::AccessibleRole::button);
  EXPECT_EQ(toggleInfo.role, accessibility::AccessibleRole::toggle_button);
  EXPECT_TRUE(toggleInfo.states.has(accessibility::AccessibleState::checked));
  EXPECT_EQ(accessibility::accessible_role_name(
                accessibility::AccessibleRole::toggle_button),
            "togglebutton");
}

}  // namespace
