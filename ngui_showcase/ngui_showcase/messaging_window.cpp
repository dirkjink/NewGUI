/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// Messaging: how loopers talk. A message posted to this window with a command
// and a field of your own; a ping to every window, whose replies come back
// here; a synchronous question to the application, which waits for its
// reply; a message runner that sends a message every second; an alert that
// answers with a message (an Invoker); a notification of the system, whose
// click comes back as a message.

#include <ngui_showcase/commands.hpp>
#include <ngui_showcase/showcase_window.hpp>
#include <ngui_showcase/topic_windows.hpp>

#include <libngui/application.hpp>
#include <libngui/clock.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/invoker.hpp>
#include <libngui/layout/group_view.hpp>
#include <libngui/layout/layout_builder.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/locale/catalog.hpp>
#include <libngui/message.hpp>
#include <libngui/message_runner.hpp>
#include <libngui/messenger.hpp>
#include <libngui/notification.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/alert.hpp>
#include <libngui/widgets/button.hpp>
#include <libngui/widgets/control.hpp>
#include <libngui/widgets/group_box.hpp>
#include <libngui/widgets/label.hpp>
#include <libngui/widgets/switch.hpp>
#include <libngui/widgets/text_field.hpp>

#include <chrono>
#include <cstdint>
#include <format>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

// The context of this file's texts, for LIBNGUI_TRANSLATE().
constexpr const char* translation_context = "Showcase";

namespace ngui_showcase_app {

namespace {

using namespace ngui;

constexpr std::uint32_t msg_post = four_char_code("MPST");
constexpr std::uint32_t msg_ping_all = four_char_code("MPNG");
constexpr std::uint32_t msg_ask_app = four_char_code("MASK");
constexpr std::uint32_t msg_ticking = four_char_code("MTCK");
constexpr std::uint32_t msg_tick = four_char_code("TICK");
constexpr std::uint32_t msg_ask_alert = four_char_code("MALR");
constexpr std::uint32_t msg_answer = four_char_code("ANSR");
constexpr std::uint32_t msg_notify = four_char_code("MNTF");

// \a content in a box named \a name under \a label.
std::unique_ptr<View> section(std::string_view name, std::string_view label,
                              std::unique_ptr<View> content) {
  auto inner =
      std::make_unique<layout::GroupView>(layout::Orientation::vertical);
  layout::builder::Group<>(inner.get())
      .set_insets(layout::use_item_insets)
      .add(std::move(content));
  auto box = std::make_unique<widgets::GroupBox>(name);
  box->set_label(label);
  box->add_child(std::move(inner));
  return box;
}

// A row of a button named \a name and what it does.
std::unique_ptr<View> action(std::string_view name, std::string_view label,
                             std::uint32_t command,
                             std::string_view explanation) {
  auto row =
      std::make_unique<layout::GroupView>(layout::Orientation::horizontal);
  layout::builder::Group<>(row.get())
      .add(std::make_unique<widgets::Button>(
          name, label, std::make_unique<Message>(command)))
      .add(std::make_unique<widgets::Label>("", explanation))
      .add_glue();
  return row;
}

// The content is MessagingContent of messaging_window.ngui, built here by
// hand with the same names; its unnamed views have empty names (ADR-146,
// S4).
class MessagingWindow : public ShowcaseWindow {
 public:
  explicit MessagingWindow(gfx::Rect frame)
      : ShowcaseWindow(Topic::messaging, frame) {
    auto content =
        std::make_unique<layout::GroupView>(layout::Orientation::vertical);
    layout::builder::Group<>(content.get())
        .add(section("post_box", LIBNGUI_TRANSLATE("A message of your own"),
                     make_post()))
        .add(section("between_box", LIBNGUI_TRANSLATE("Between loopers"),
                     make_between()))
        .add(section("runner_box", LIBNGUI_TRANSLATE("Over time"),
                     make_runner()))
        .add_glue();
    set_content(
        LIBNGUI_TRANSLATE(
            "Each window is a looper with a thread of its own; loopers reach\n"
            "each other only through messengers. A message carries a command\n"
            "(four characters) and named fields; a reply goes back to the\n"
            "sender's messenger."),
        std::move(content));
  }

  void message_received(Message* message) override {
    switch (message->what) {
      case msg_post:
        post_own();
        return;
      case msg_ping_all:
        ping_all();
        return;
      case msg_pong:
        pongs_++;
        set_status(std::format("{} {} ({} {})", LIBNGUI_TRANSLATE("Pong from"),
                               message->get_string("from", "?"), pongs_,
                               LIBNGUI_TRANSLATE("replies")));
        return;
      case msg_ask_app:
        ask_application();
        return;
      case msg_ticking:
        set_ticking(message->get_int32("be:value", 0) == widgets::control_on);
        return;
      case msg_tick:
        ticks_++;
        ticks_label_->set_text(
            std::format("{} {}", ticks_, LIBNGUI_TRANSLATE("ticks")));
        return;
      case msg_ask_alert:
        ask_in_alert();
        return;
      case msg_answer:
        show_answer(message->get_int32("which", -1));
        return;
      case msg_notify:
        notify();
        return;
      case msg_notification_clicked:
        set_status(LIBNGUI_TRANSLATE("The notification was clicked."));
        return;
      default:
        ShowcaseWindow::message_received(message);
    }
  }

 private:
  // A command and a text to post to this window.
  std::unique_ptr<View> make_post() {
    auto command = std::make_unique<widgets::TextField>(
        "command", LIBNGUI_TRANSLATE("Command:"), "HELO", nullptr);
    command->set_tool_tip(LIBNGUI_TRANSLATE("Four characters, such as HELO"));
    command_ = command.get();
    auto text = std::make_unique<widgets::TextField>(
        "text", LIBNGUI_TRANSLATE("Field \"text\":"),
        LIBNGUI_TRANSLATE("Hello, window"), nullptr);
    text_ = text.get();
    auto group =
        std::make_unique<layout::GroupView>(layout::Orientation::vertical);
    layout::builder::Group<>(group.get())
        .add(std::move(command))
        .add(std::move(text))
        .add(action("post", LIBNGUI_TRANSLATE("Post"), msg_post,
                    LIBNGUI_TRANSLATE("to this window's queue")));
    return group;
  }

  // Pings, a synchronous question and an alert.
  static std::unique_ptr<View> make_between() {
    auto group =
        std::make_unique<layout::GroupView>(layout::Orientation::vertical);
    layout::builder::Group<>(group.get())
        .add(action("ping_all", LIBNGUI_TRANSLATE("Ping all"), msg_ping_all,
                    LIBNGUI_TRANSLATE("every window replies \"PONG\"")))
        .add(action("ask_app", LIBNGUI_TRANSLATE("Ask the application"),
                    msg_ask_app,
                    LIBNGUI_TRANSLATE("waits for the reply (synchronous)")))
        .add(action("ask_alert", LIBNGUI_TRANSLATE("Ask in an alert"),
                    msg_ask_alert,
                    LIBNGUI_TRANSLATE("its answer comes as a message")))
        .add(action("notify", LIBNGUI_TRANSLATE("Notify"), msg_notify,
                    LIBNGUI_TRANSLATE("a notification of the system")));
    return group;
  }

  // A switch for a message runner and its count.
  std::unique_ptr<View> make_runner() {
    auto ticking = std::make_unique<widgets::Switch>(
        "ticking", LIBNGUI_TRANSLATE("A message every second"),
        std::make_unique<Message>(msg_ticking));
    auto ticks = std::make_unique<widgets::Label>("ticks", "0");
    ticks_label_ = ticks.get();
    auto group =
        std::make_unique<layout::GroupView>(layout::Orientation::horizontal);
    layout::builder::Group<>(group.get())
        .add(std::move(ticking))
        .add(std::move(ticks))
        .add_glue();
    return group;
  }

  // Posts the message the fields describe to this window.
  void post_own() {
    const std::string code(command_->text());
    if (code.size() != 4) {
      set_status(LIBNGUI_TRANSLATE("The command must have four characters."));
      return;
    }
    std::uint32_t what = 0;
    for (const char c : code) {
      what = (what << 8U) | static_cast<unsigned char>(c);
    }
    Message message(what);
    (void)message.add_string("text", text_->text());
    (void)message.add_int64(
        "when", std::chrono::duration_cast<std::chrono::microseconds>(
                    Clock::get_default().now())
                    .count());
    if (auto posted = post_message(message); !posted.has_value()) {
      set_status(posted.error().message);
      return;
    }
    set_status(LIBNGUI_TRANSLATE("Posted ") + code);
  }

  // A ping to every window; the replies come to this window.
  void ping_all() {
    pongs_ = 0;
    const Message ping(msg_ping);
    for (const Messenger& window : Application::windows()) {
      (void)window.send_message(ping, Messenger(this));
    }
    set_status(LIBNGUI_TRANSLATE("Pinged every window."));
  }

  // Asks the application and waits for the reply.
  void ask_application() {
    Message reply;
    const auto asked = app_messenger().send_message(
        Message(msg_app_status), &reply, std::chrono::seconds(2));
    if (!asked.has_value()) {
      set_status(asked.error().message);
      return;
    }
    set_status(std::format("{} {}, {} {}", LIBNGUI_TRANSLATE("Windows:"),
                           reply.get_int32("windows", 0),
                           LIBNGUI_TRANSLATE("looks:"),
                           reply.get_string("looks", "")));
  }

  // Starts or stops the message runner.
  void set_ticking(bool on) {
    if (!on) {
      runner_.reset();
      set_status(LIBNGUI_TRANSLATE("The message runner stopped."));
      return;
    }
    runner_ = std::make_unique<MessageRunner>(
        Messenger(this), Message(msg_tick), std::chrono::seconds(1));
    set_status(LIBNGUI_TRANSLATE("A message runner sends TICK every second."));
  }

  // An alert whose answer comes back as msg_answer.
  void ask_in_alert() {
    auto alert = std::make_unique<widgets::Alert>(
        LIBNGUI_TRANSLATE("A question"),
        LIBNGUI_TRANSLATE("What would you like to drink?"),
        LIBNGUI_TRANSLATE("Tea"), LIBNGUI_TRANSLATE("Coffee"),
        LIBNGUI_TRANSLATE("Water"), ButtonWidth::as_usual,
        widgets::AlertType::idea);
    (void)widgets::Alert::go(
        std::move(alert),
        std::make_unique<Invoker>(std::make_unique<Message>(msg_answer),
                                  Messenger(this)));
  }

  // The button of the alert that was pressed, by its index.
  void show_answer(std::int32_t which) {
    const char* drink = LIBNGUI_TRANSLATE("Water");
    if (which == 0) {
      drink = LIBNGUI_TRANSLATE("Tea");
    } else if (which == 1) {
      drink = LIBNGUI_TRANSLATE("Coffee");
    }
    set_status(LIBNGUI_TRANSLATE("The alert's answer: ") + std::string(drink));
  }

  // A notification of the system; a click comes back as a message.
  void notify() {
    Notification notification(NotificationType::information);
    notification.set_group(LIBNGUI_TRANSLATE("NewGUI Showcase"));
    notification.set_title(LIBNGUI_TRANSLATE("A notification"));
    notification.set_content(
        LIBNGUI_TRANSLATE("Sent from the window \"Messaging\"."));
    const Message clicked(msg_notification_clicked);
    notification.set_on_click_message(&clicked);
    if (auto sent = notification.send(); !sent.has_value()) {
      set_status(sent.error().message);
      return;
    }
    set_status(LIBNGUI_TRANSLATE("Sent a notification."));
  }

  widgets::TextField* command_ = nullptr;
  widgets::TextField* text_ = nullptr;
  widgets::Label* ticks_label_ = nullptr;
  std::unique_ptr<MessageRunner> runner_;
  std::int32_t pongs_ = 0;
  std::int32_t ticks_ = 0;
};

}  // namespace

std::unique_ptr<ShowcaseWindow> make_messaging_window(gfx::Rect frame) {
  return std::make_unique<MessagingWindow>(frame);
}

}  // namespace ngui_showcase_app
