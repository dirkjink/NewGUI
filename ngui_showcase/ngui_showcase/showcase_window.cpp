// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#include <ngui_showcase/showcase_window.hpp>

#include <ngui_showcase/commands.hpp>
#include <ngui_showcase/message_monitor.hpp>
#include <ngui_showcase/topic_windows.hpp>

#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/handler.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/group_view.hpp>
#include <libngui/layout/layout_builder.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/layout/split_view.hpp>
#include <libngui/locale/catalog.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/sound/sound.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/alert.hpp>
#include <libngui/widgets/file_panel.hpp>
#include <libngui/widgets/label.hpp>
#include <libngui/widgets/menu.hpp>
#include <libngui/widgets/menu_bar.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/widgets/separator.hpp>
#include <libngui/window.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The context of this file's texts, for LIBNGUI_TRANSLATE().
constexpr const char* translation_context = "Showcase";

namespace ngui_showcase_app {

namespace {

using namespace ngui;

// Shows \a text in an alert that only needs to be closed.
void show_alert(std::string_view title, std::string_view text,
                widgets::AlertType type) {
  auto alert =
      std::make_unique<widgets::Alert>(title, text, LIBNGUI_TRANSLATE("OK"), "",
                                       "", ButtonWidth::as_usual, type);
  (void)widgets::Alert::go(std::move(alert), [](std::int32_t) {});
}

// The message of the menu item for \a topic.
std::unique_ptr<Message> topic_message(Topic topic) {
  auto message = std::make_unique<Message>(msg_open_topic);
  (void)message->add_int32("topic", static_cast<std::int32_t>(topic));
  return message;
}

// The message of the menu item for \a scheme.
std::unique_ptr<Message> scheme_message(ColorScheme scheme) {
  auto message = std::make_unique<Message>(msg_color_scheme);
  (void)message->add_int32("scheme", static_cast<std::int32_t>(scheme));
  return message;
}

// The message of the menu item for \a dark_colors.
std::unique_ptr<Message> dark_colors_message(DarkColors dark_colors) {
  auto message = std::make_unique<Message>(msg_dark_colors);
  (void)message->add_int32("dark_colors",
                           static_cast<std::int32_t>(dark_colors));
  return message;
}

// The message of the menu item for \a accent, the system's or the look's.
std::unique_ptr<Message> accent_message(AccentColor accent) {
  auto message = std::make_unique<Message>(msg_accent);
  (void)message->add_int32("accent", static_cast<std::int32_t>(accent));
  return message;
}

// The message of the menu item for the fixed accent color at \a index.
std::unique_ptr<Message> fixed_accent_message(std::int32_t index) {
  auto message = std::make_unique<Message>(msg_fixed_accent);
  (void)message->add_int32("index", index);
  return message;
}

}  // namespace

std::expected<std::string, Error> load_look_plugin(
    const std::filesystem::path& file) {
  look::LookRegistry& registry = look::LookRegistry::get_default();
  auto loaded = registry.load_plugin(file);
  if (!loaded.has_value()) {
    return std::unexpected(loaded.error());
  }
  // every window makes its menu "Look" anew
  Message told(msg_plugin_loaded);
  (void)told.add_string("id", *loaded);
  (void)app_messenger().send_message(told);
  if (auto made = registry.set_current(*loaded); !made.has_value()) {
    return std::unexpected(made.error());
  }
  return *loaded;
}

ShowcaseWindow::ShowcaseWindow(Topic topic, gfx::Rect frame, bool quits)
    : Window(frame, topic_title(topic), WindowLook::titled,
             quits ? WindowFlag::quit_on_window_close |
                         WindowFlag::auto_update_size_limits
                   : WindowFlags(WindowFlag::auto_update_size_limits)),
      topic_(topic) {}

ShowcaseWindow::~ShowcaseWindow() = default;

void ShowcaseWindow::add_menu(std::unique_ptr<widgets::Menu> menu,
                              std::string_view name) {
  topic_menu_ = std::move(menu);
  topic_menu_name_ = name;
}

// The frame is ShowcaseFrame of showcase_window.ngui, built here by hand with
// the same names; its unnamed views have empty names (ADR-146, S4).
void ShowcaseWindow::set_content(std::string_view intro,
                                 std::unique_ptr<layout::GroupView> content) {
  auto menu_bar = std::make_unique<widgets::MenuBar>("menu_bar");
  layout::builder::Menu<> menus(menu_bar.get());
  // the application's commands
  menus.add_menu(LIBNGUI_TRANSLATE("Showcase"))
      .add_item(LIBNGUI_TRANSLATE("Overview"), topic_message(Topic::overview))
      .add_item(LIBNGUI_TRANSLATE("Sounds"), msg_toggle_sounds)
      .get_item(sounds_item_)
      .add_separator()
      .add_item(LIBNGUI_TRANSLATE("Close window"), msg_quit_requested, 'W')
      .add_item(LIBNGUI_TRANSLATE("Quit"), msg_quit_all, 'Q')
      .end();
  // a window per topic, opened or brought to the front
  auto topics = std::make_unique<widgets::Menu>(LIBNGUI_TRANSLATE("Topics"));
  char shortcut = '1';
  for (const Topic each : all_topics) {
    auto item = std::make_unique<widgets::MenuItem>(
        topic_title(each), topic_message(each),
        static_cast<std::uint32_t>(static_cast<unsigned char>(shortcut++)));
    item->set_marked(each == topic_);
    topics->add_item(std::move(item));
  }
  menus.add_menu(std::move(topics)).end();
  const bool own_menu = topic_menu_ != nullptr;
  if (own_menu) {
    menus.add_menu(std::move(topic_menu_)).end();
  }
  // the look of every window, and a look from a plugin
  auto looks = std::make_unique<widgets::Menu>(LIBNGUI_TRANSLATE("Look"));
  look_menu_ = looks.get();
  menus.add_menu(std::move(looks)).end();
  fill_look_menu();
  // the accent color: the system's, the look's, an own one chosen in the
  // window "Looks and colors", or a fixed one
  auto accents = std::make_unique<widgets::Menu>(LIBNGUI_TRANSLATE("Accent"));
  layout::builder::Menu<> accent_items(accents.get());
  accent_items
      .add_item(LIBNGUI_TRANSLATE("The system's"),
                accent_message(AccentColor::system))
      .add_item(LIBNGUI_TRANSLATE("The look's"),
                accent_message(AccentColor::look))
      .add_item(LIBNGUI_TRANSLATE("Own color\u2026"),
                topic_message(Topic::looks))
      .add_separator();
  for (std::int32_t index = 0; const FixedAccent& fixed : fixed_accents) {
    accent_items.add_item(LIBNGUI_TRANSLATE_NOCOLLECT(fixed.name),
                          fixed_accent_message(index++));
  }
  // light or dark, and where dark colors come from, independent of the look
  menus.add_menu(LIBNGUI_TRANSLATE("Colors"))
      .get_menu(colors_menu_)
      .add_item(LIBNGUI_TRANSLATE("Light"), scheme_message(ColorScheme::light))
      .add_item(LIBNGUI_TRANSLATE("Dark"), scheme_message(ColorScheme::dark))
      .add_item(LIBNGUI_TRANSLATE("As the system"),
                scheme_message(ColorScheme::system))
      .add_separator()
      .add_item(LIBNGUI_TRANSLATE("Designed dark colors"),
                dark_colors_message(DarkColors::designed))
      .add_item(LIBNGUI_TRANSLATE("Inverted dark colors"),
                dark_colors_message(DarkColors::inverted))
      .add_separator()
      .add_menu(std::move(accents))
      .get_menu(accent_menu_)
      .end()
      .end();
  // its name after it is in the menu: its item has taken the title
  accent_menu_->set_name("accent_menu");
  mark_colors();
  mark_sounds();
  // A menu's name is its instance name, its label is on the item that opens
  // it (ADR-146, S4).
  std::vector<std::string> names = {"showcase_menu", "topics_menu"};
  if (own_menu) {
    names.push_back(topic_menu_name_);
  }
  names.insert(names.end(), {"look_menu", "colors_menu"});
  for (std::int32_t index = 0; const std::string& name : names) {
    menu_bar->submenu_at(index++)->set_name(name);
  }

  auto intro_label = std::make_unique<widgets::Label>("intro", intro);
  auto status = std::make_unique<widgets::Label>(
      "status", LIBNGUI_TRANSLATE("Nothing done yet."));
  status->set_explicit_max_size({layout::size_unlimited, layout::size_unset});
  status_ = status.get();
  auto monitor = std::make_unique<MessageMonitor>("monitor");
  monitor_ = monitor.get();
  // the topic's component, which its window has set up into this group
  content->set_name("topic_content");

  // the topic left, its messages right
  auto topic_side =
      std::make_unique<layout::GroupView>(layout::Orientation::vertical);
  topic_side->set_name("topic_side");
  layout::builder::Group<>(topic_side.get())
      .set_insets(0, 0, layout::use_half_item_insets, 0)
      .add(std::move(intro_label))
      .add(std::make_unique<widgets::Separator>(layout::Orientation::horizontal,
                                                BorderStyle::fancy))
      .add(std::move(content), 1.0F)
      .add(std::make_unique<widgets::Separator>(layout::Orientation::horizontal,
                                                BorderStyle::fancy))
      .add(std::move(status));
  auto split =
      std::make_unique<layout::SplitView>(layout::Orientation::horizontal);
  layout::builder::Split<>(split.get())
      .add(std::move(topic_side), 3.0F)
      .add(std::move(monitor), 1.0F);
  auto inset =
      std::make_unique<layout::GroupView>(layout::Orientation::vertical);
  layout::builder::Group<>(inset.get())
      .set_insets(layout::use_window_insets)
      .add(std::move(split));

  // the component's root, which the window puts into itself
  auto frame =
      std::make_unique<layout::GroupView>(layout::Orientation::vertical, 0.0F);
  layout::builder::Group<>(frame.get())
      .add(std::move(menu_bar))
      .add(std::move(inset));
  layout::builder::Group<>(this, layout::Orientation::vertical, 0.0F)
      .add(std::move(frame));
  grow_to_fit();
}

void ShowcaseWindow::grow_to_fit() {
  // Not beyond a common screen: the topic and the monitor scroll or
  // shorten their texts below their preferred size.
  constexpr float widest = 1500;
  constexpr float highest = 920;
  const gfx::Size preferred = root_view()->preferred_size();
  const gfx::Rect now = frame();
  const float width = std::max(now.width(), std::min(preferred.w, widest));
  const float height = std::max(now.height(), std::min(preferred.h, highest));
  if (width > now.width() || height > now.height()) {
    resize_to(width, height);
  }
}

void ShowcaseWindow::set_status(std::string_view text) {
  if (status_ != nullptr) {
    status_->set_text(text);
  }
}

void ShowcaseWindow::fill_look_menu() {
  (void)look_menu_->remove_items(0, look_menu_->count_items());
  for (const look::LookInfo& look :
       look::LookRegistry::get_default().available()) {
    auto message = std::make_unique<Message>(msg_switch_look);
    (void)message->add_string("id", look.id);
    look_menu_->add_item(std::make_unique<widgets::MenuItem>(
        look.display_name, std::move(message)));
  }
  (void)look_menu_->add_separator_item();
  look_menu_->add_item(std::make_unique<widgets::MenuItem>(
      LIBNGUI_TRANSLATE("Load look plugin\u2026"),
      std::make_unique<Message>(msg_choose_plugin), 'L'));
  mark_look();
}

void ShowcaseWindow::mark_look() {
  const auto current = look::LookRegistry::get_default().current();
  const std::string id =
      current != nullptr ? std::string(current->info().id) : std::string();
  for (std::int32_t index = 0; index < look_menu_->count_items(); index++) {
    widgets::MenuItem* item = look_menu_->item_at(index);
    const Message* message = item->message();
    item->set_marked(message != nullptr && message->what == msg_switch_look &&
                     message->get_string("id", "") == id);
  }
}

void ShowcaseWindow::mark_colors() {
  const auto scheme = static_cast<std::int32_t>(Application::color_scheme());
  const auto dark_colors =
      static_cast<std::int32_t>(Application::dark_colors());
  for (std::int32_t index = 0; index < colors_menu_->count_items(); index++) {
    widgets::MenuItem* item = colors_menu_->item_at(index);
    const Message* message = item->message();
    item->set_marked(message != nullptr &&
                     ((message->what == msg_color_scheme &&
                       message->get_int32("scheme", -1) == scheme) ||
                      (message->what == msg_dark_colors &&
                       message->get_int32("dark_colors", -1) == dark_colors)));
  }
  // the system's, the look's, a fixed color, or an own color that is none
  const AccentColor accent = Application::accent_color();
  const std::int32_t fixed = current_fixed_accent();
  for (std::int32_t index = 0; index < accent_menu_->count_items(); index++) {
    widgets::MenuItem* item = accent_menu_->item_at(index);
    const Message* message = item->message();
    bool marked = false;
    if (message == nullptr) {
      marked = false;
    } else if (message->what == msg_accent) {
      marked =
          accent != AccentColor::custom &&
          message->get_int32("accent", -1) == static_cast<std::int32_t>(accent);
    } else if (message->what == msg_open_topic) {
      marked = accent == AccentColor::custom && fixed < 0;
    } else if (message->what == msg_fixed_accent) {
      marked = fixed >= 0 && message->get_int32("index", -1) == fixed;
    }
    item->set_marked(marked);
  }
}

void ShowcaseWindow::mark_sounds() {
  const bool has_player = sound::Player::get_default() != nullptr;
  sounds_item_->set_enabled(has_player);
  sounds_item_->set_marked(has_player && sound::is_enabled());
}

void ShowcaseWindow::choose_plugin() {
  if (plugin_panel_ == nullptr) {
    // in the platform's choice of folder
    plugin_panel_ = std::make_unique<widgets::FilePanel>(
        widgets::FilePanelMode::open, Messenger(this), std::string_view(),
        widgets::NodeFlavors{}, false,
        std::make_unique<Message>(msg_plugin_chosen));
    plugin_panel_->set_title(LIBNGUI_TRANSLATE("Load a look plugin"));
    plugin_panel_->add_filter(LIBNGUI_TRANSLATE("Look plugins"),
                              "so;dll;dylib");
    plugin_panel_->add_filter(LIBNGUI_TRANSLATE("All files"), "*");
  }
  if (auto shown = plugin_panel_->show(); !shown.has_value()) {
    show_alert(LIBNGUI_TRANSLATE("Load look plugin"), shown.error().message,
               widgets::AlertType::warning);
  }
}

void ShowcaseWindow::plugin_chosen(const Message& message) {
  const auto path = message.find_string("paths", 0);
  if (!path.has_value()) {
    return;
  }
  const std::filesystem::path file(std::u8string(path->begin(), path->end()));
  if (auto loaded = load_look_plugin(file); loaded.has_value()) {
    set_status(LIBNGUI_TRANSLATE("Loaded the look plugin ") + *loaded);
  } else {
    show_alert(LIBNGUI_TRANSLATE("Load look plugin"), loaded.error().message,
               widgets::AlertType::stop);
  }
}

void ShowcaseWindow::switch_look(const Message& message) {
  const std::string id(message.get_string("id", ""));
  if (auto made = look::LookRegistry::get_default().set_current(id);
      !made.has_value()) {
    show_alert(LIBNGUI_TRANSLATE("Look"), made.error().message,
               widgets::AlertType::warning);
    mark_look();
  }
}

void ShowcaseWindow::dispatch_message(Message* message, Handler* handler) {
  Window::dispatch_message(message, handler);
  // The window handles these itself and does not pass them to
  // message_received(): the menus follow afterwards.
  if (handler != this) {
    return;
  }
  if (message->what == msg_look_changed) {
    // Another look measures otherwise: its fonts and frames may need more
    // room. The window takes the new look with its next layout, which the
    // update it has just asked for does; the message comes after it.
    (void)post_message(msg_grow_to_fit);
    mark_look();
    appearance_changed();
  } else if (message->what == msg_colors_updated) {
    mark_colors();
    appearance_changed();
  }
}

void ShowcaseWindow::message_received(Message* message) {
  switch (message->what) {
    case msg_open_topic:
    case msg_app_status:
    case msg_toggle_sounds:
      (void)app_messenger().send_message(*message);
      return;
    case msg_quit_all:
      (void)app_messenger().send_message(msg_quit_requested);
      return;
    case msg_activate:
      activate();
      return;
    case msg_switch_look:
      switch_look(*message);
      return;
    case msg_color_scheme:
      Application::set_color_scheme(
          static_cast<ColorScheme>(message->get_int32("scheme", 0)));
      (void)app_messenger().send_message(msg_colors_chosen);
      return;
    case msg_dark_colors:
      // changes the colors only while they are dark: every window marks the
      // choice on msg_mark_colors
      Application::set_dark_colors(
          static_cast<DarkColors>(message->get_int32("dark_colors", 0)));
      (void)app_messenger().send_message(msg_colors_chosen);
      return;
    case msg_accent:
      Application::set_accent_color(
          static_cast<AccentColor>(message->get_int32("accent", 0)));
      (void)app_messenger().send_message(msg_colors_chosen);
      return;
    case msg_fixed_accent: {
      const std::int32_t index = message->get_int32("index", -1);
      if (index >= 0 &&
          static_cast<std::size_t>(index) < fixed_accents.size()) {
        Application::set_accent_color(
            fixed_accents.at(static_cast<std::size_t>(index)).color);
        (void)app_messenger().send_message(msg_colors_chosen);
      }
      return;
    }
    case msg_choose_plugin:
      choose_plugin();
      return;
    case msg_plugin_chosen:
      plugin_chosen(*message);
      return;
    case msg_cancel:
      return;
    case msg_looks_registered:
      fill_look_menu();
      return;
    case msg_mark_colors:
      mark_colors();
      appearance_changed();
      return;
    case msg_mark_sounds:
      mark_sounds();
      return;
    case msg_grow_to_fit:
      // Measured anew: the first layout after a look change still has
      // preferred sizes from the old look's fonts (941 x 553 instead of
      // 958 x 608 for the overview, from "be" to "haiku").
      root_view()->invalidate_layout(true);
      grow_to_fit();
      return;
    case msg_ping: {
      Message pong(msg_pong);
      (void)pong.add_string("from", title());
      (void)message->send_reply(pong);
      return;
    }
    default:
      Window::message_received(message);
  }
}

std::unique_ptr<ShowcaseWindow> make_topic_window(Topic topic,
                                                  ngui::gfx::Rect frame) {
  switch (topic) {
    case Topic::overview:
      return make_overview_window(frame);
    case Topic::controls:
      return make_controls_window(frame);
    case Topic::text:
      return make_text_window(frame);
    case Topic::lists:
      return make_lists_window(frame);
    case Topic::layout:
      return make_layout_window(frame);
    case Topic::looks:
      return make_looks_window(frame);
    case Topic::messaging:
      return make_messaging_window(frame);
    case Topic::drawing:
      return make_drawing_window(frame);
    case Topic::drag_drop:
      return make_drag_drop_window(frame);
  }
  return make_overview_window(frame);
}

}  // namespace ngui_showcase_app
