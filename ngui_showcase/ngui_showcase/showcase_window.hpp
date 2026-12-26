// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

#include <ngui_showcase/commands.hpp>

#include <libngui/error.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/handler.hpp>
#include <libngui/layout/group_view.hpp>
#include <libngui/message.hpp>
#include <libngui/view.hpp>
#include <libngui/window.hpp>

#include <expected>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>

namespace ngui::widgets {
class FilePanel;
class Label;
class Menu;
}  // namespace ngui::widgets

namespace ngui_showcase_app {

class MessageMonitor;

/// Loads the look plugin \a file (LookRegistry::load_plugin()), tells the
/// application, which tells every window (msg_looks_registered), and makes
/// the plugin's look the application's.
/// \param file The plugin's shared library.
/// \return The id of the plugin's look; the error of loading or switching.
std::expected<std::string, ngui::Error> load_look_plugin(
    const std::filesystem::path& file);

/// A window of the showcase: one topic, with the menus every window has and
/// a message monitor beside the topic.
///
/// The menus "Look" and "Colors" switch the look and the light or dark colors
/// of the whole application, independently of each other; "Colors" also
/// chooses whether dark colors are designed or inverted, and the accent color.
/// Every window hears the change (msg_look_changed, msg_colors_updated, and
/// msg_mark_colors for a setting that leaves the colors as they are) and marks
/// the new choice.
/// "Look" also loads a look plugin from a file. "Topics" opens the window of
/// each topic.
class ShowcaseWindow : public ngui::Window {
 public:
  /// A window for \a topic at \a frame, titled after it; closing it quits the
  /// application if \a quits.
  /// \param topic The topic it shows.
  /// \param frame Its frame on the screen.
  /// \param quits Whether closing it quits the application.
  ShowcaseWindow(Topic topic, ngui::gfx::Rect frame, bool quits = false);
  ~ShowcaseWindow() override;
  ShowcaseWindow(const ShowcaseWindow&) = delete;
  ShowcaseWindow& operator=(const ShowcaseWindow&) = delete;
  ShowcaseWindow(ShowcaseWindow&&) = delete;
  ShowcaseWindow& operator=(ShowcaseWindow&&) = delete;

  /// Dispatches \a message as every window does; afterwards a new look or
  /// new colors are marked in the menus and appearance_changed() is called.
  /// \param message The message.
  /// \param handler Its target, after the filters.
  void dispatch_message(ngui::Message* message,
                        ngui::Handler* handler) override;
  /// The commands of the menus, the application's broadcasts and pings.
  /// \param message The message.
  void message_received(ngui::Message* message) override;

  /// The topic it shows.
  /// \return Its topic.
  [[nodiscard]] Topic topic() const { return topic_; }

 protected:
  /// Puts the window together (ShowcaseFrame of showcase_window.ngui): the
  /// menu bar on top; below it, left, \a intro, \a content and the status
  /// line, right the message monitor. Called once, at the end of the
  /// subclass's constructor.
  /// \param intro What the topic shows, a few sentences.
  /// \param content The group the topic's component is set up into; the
  /// frame names it topic_content.
  void set_content(std::string_view intro,
                   std::unique_ptr<ngui::layout::GroupView> content);
  /// A menu of the topic's own, after "Topics"; before set_content().
  /// \param menu The menu, labeled by its constructor.
  /// \param name Its instance name in the topic's .ngui file, which it gets
  /// once it is in the menu bar (ADR-146, S4).
  void add_menu(std::unique_ptr<ngui::widgets::Menu> menu,
                std::string_view name);
  /// The status line below the topic: what was done last.
  /// \param text The text.
  void set_status(std::string_view text);
  /// The application's look or colors changed; the window has taken them.
  virtual void appearance_changed() {}

 private:
  // The menu "Look": the looks the backend can draw, then "Load plugin…".
  void fill_look_menu();
  // Marks the application's look in "Look".
  void mark_look();
  // Marks the application's color scheme, dark colors and accent in "Colors".
  void mark_colors();
  // Marks in "Showcase" whether sounds are on; without a player the item is
  // disabled.
  void mark_sounds();
  // Grows the window to the preferred size of its views, if it is smaller:
  // after it was put together and when the look changes.
  void grow_to_fit();
  // Opens the file panel for a look plugin.
  void choose_plugin();
  // Loads the plugin the file panel chose.
  void plugin_chosen(const ngui::Message& message);
  // Makes the look in the message the application's.
  void switch_look(const ngui::Message& message);

  Topic topic_;
  std::unique_ptr<ngui::widgets::Menu> topic_menu_;
  std::string topic_menu_name_;
  ngui::widgets::MenuItem* sounds_item_ = nullptr;
  ngui::widgets::Menu* look_menu_ = nullptr;
  ngui::widgets::Menu* colors_menu_ = nullptr;
  ngui::widgets::Menu* accent_menu_ = nullptr;
  ngui::widgets::Label* status_ = nullptr;
  MessageMonitor* monitor_ = nullptr;
  std::unique_ptr<ngui::widgets::FilePanel> plugin_panel_;
};

/// The window of \a topic.
/// \param topic The topic.
/// \param frame Its frame on the screen.
/// \return The window, not yet running.
std::unique_ptr<ShowcaseWindow> make_topic_window(Topic topic,
                                                  ngui::gfx::Rect frame);

}  // namespace ngui_showcase_app
