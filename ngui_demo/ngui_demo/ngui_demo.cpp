/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// A window with a button and a label in the BeOS look: a Button tracks
// the click as Haiku's does and sends its message to the window, which
// counts the clicks in a Label; Enter clicks it too, as it is the
// default button. Closing the window quits the application. It shows the
// toolkit end to end: the platform's events as messages to the window,
// distributed to views; the controls drawing through the look into their
// Canvas; the window putting the DisplayLists together, Skia rendering
// them, the presenter copying the changed area into the window; text
// shaped by the text subsystem with the bundled Noto Sans (and the
// system's fonts for characters it lacks), drawn by Skia with the same
// font file; the layout keeping both centered when the
// window is resized (layout::builder). Below them, in a GroupBox, a Slider
// drives a StatusBar while its thumb moves (its modification message);
// a ScrollView shows a list of check boxes that is longer than its room;
// a SplitView puts both side by side with a splitter to drag, on the
// first page of a TabView whose second page says what this is. A MenuBar
// on top resets the counter (after asking in a Alert), quits, or shows
// that page and an about alert (its menus open in popups of the window;
// Alt+Escape opens them from the keyboard, Alt+R resets). A MenuField
// chooses where the slider's hash marks are, a Spinner sets its exact
// value, a OptionPopUp its thumb, and
// a Separator heads the account fields; a right click on the label
// opens a context menu (a PopUpMenu) with the same commands as the
// menus. A page of colors has a ColorControl, with Haiku's 256-color
// palette at the click of a check box, color wells (ColorWell) in their
// three styles, which pick into the color control, and a mixer
// (ChannelSlider) with a mute switch of pictures (PictureButton). A
// TextView on a page of its own takes notes, styled by the Text menu
// (Alt+B bold, Alt+L large, Alt+P plain); a TextField asks for a name,
// and the label greets it when Enter is
// pressed or the field is left. A page with lists shows a ListView (its
// items dragged to another place) and a OutlineListView marked as a
// sidebar (macOS's look draws it as a source list); a page of files
// a ColumnListView (sortable by each title, its columns to move, resize
// and hide, its folders to expand).
// Text dragged from another application drops into the notes; files
// dropped on the window are listed in an alert. File > Open
// shows the system's file dialog (FilePanel). The texts are translated
// (LIBNGUI_TRANSLATE(), a German catalog comes with it; NGUI_LANGUAGE=x-pseudo
// pseudo-localizes them).

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <format>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/gfx/backend_registry.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/icon_utils.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/gfx/picture.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rrect.hpp>
#include <libngui/gfx/skia_backend.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/invoker.hpp>
#include <libngui/layout/group_view.hpp>
#include <libngui/layout/layout_builder.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/layout/split_view.hpp>
#include <libngui/locale/catalog.hpp>
#include <libngui/locale/date_format.hpp>
#include <libngui/locale/locale_roster.hpp>
#include <libngui/locale/number_format.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/mime_type.hpp>
#include <libngui/notification.hpp>
#include <libngui/platform/platform_registry.hpp>
#include <libngui/text/font.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/alert.hpp>
#include <libngui/widgets/button.hpp>
#include <libngui/widgets/channel_slider.hpp>
#include <libngui/widgets/check_box.hpp>
#include <libngui/widgets/color_control.hpp>
#include <libngui/widgets/color_well.hpp>
#include <libngui/widgets/column_list_view.hpp>
#include <libngui/widgets/column_types.hpp>
#include <libngui/widgets/control.hpp>
#include <libngui/widgets/file_panel.hpp>
#include <libngui/widgets/group_box.hpp>
#include <libngui/widgets/label.hpp>
#include <libngui/widgets/list_view.hpp>
#include <libngui/widgets/menu.hpp>
#include <libngui/widgets/menu_bar.hpp>
#include <libngui/widgets/menu_field.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/widgets/option_pop_up.hpp>
#include <libngui/widgets/outline_list_view.hpp>
#include <libngui/widgets/picture_button.hpp>
#include <libngui/widgets/pop_up_menu.hpp>
#include <libngui/widgets/scroll_view.hpp>
#include <libngui/widgets/separator.hpp>
#include <libngui/widgets/slider.hpp>
#include <libngui/widgets/spinner.hpp>
#include <libngui/widgets/status_bar.hpp>
#include <libngui/widgets/string_item.hpp>
#include <libngui/widgets/tab_view.hpp>
#include <libngui/widgets/text_field.hpp>
#include <libngui/widgets/text_view.hpp>
#include <libngui/window.hpp>
#ifdef NGUI_DEMO_WITH_BLEND2D
#include <libngui/gfx/blend2d_backend.hpp>
#endif
#include <libngui/platform/sdl_platform.hpp>
#include <libngui/svg/lunasvg_renderer.hpp>
#include <libngui/text/font_source.hpp>
#include <libngui/text/font_text_system.hpp>

// The context of this file's texts, for LIBNGUI_TRANSLATE().
constexpr const char* translation_context = "Demo";

namespace ngui_demo_app {

namespace {

using namespace ngui;

constexpr std::uint32_t msg_clicked = four_char_code("CLCK");
constexpr std::uint32_t msg_progress = four_char_code("PRGS");
constexpr std::uint32_t msg_reset = four_char_code("RSET");
constexpr std::uint32_t msg_reset_answered = four_char_code("RSTA");
constexpr std::uint32_t msg_about = four_char_code("ABOT");
constexpr std::uint32_t msg_style_plain = four_char_code("SPLN");
constexpr std::uint32_t msg_style_bold = four_char_code("SBLD");
constexpr std::uint32_t msg_style_large = four_char_code("SLRG");
constexpr std::uint32_t msg_style_red = four_char_code("SRED");
constexpr std::uint32_t msg_hash_marks = four_char_code("HASH");
constexpr std::uint32_t msg_thumb = four_char_code("THMB");
constexpr std::uint32_t msg_exact = four_char_code("EXCT");
constexpr std::uint32_t msg_color = four_char_code("COLR");
constexpr std::uint32_t msg_palette_mode = four_char_code("PALM");
constexpr std::uint32_t msg_mixer = four_char_code("MIXR");
constexpr std::uint32_t msg_move_kit = four_char_code("MKIT");
constexpr std::uint32_t msg_mute = four_char_code("MUTE");
constexpr std::uint32_t msg_well = four_char_code("WELL");
constexpr std::uint32_t msg_name = four_char_code("NAME");
constexpr std::uint32_t msg_chosen = four_char_code("CHSN");
constexpr std::uint32_t msg_open = four_char_code("OPEN");
constexpr std::uint32_t msg_look = four_char_code("LOOK");
constexpr std::uint32_t msg_notify = four_char_code("NTFY");
constexpr std::uint32_t msg_blending = four_char_code("BLND");

// The message of the Notify menu's item for \a type.
std::unique_ptr<Message> notify_message(NotificationType type) {
  auto message = std::make_unique<Message>(msg_notify);
  (void)message->add_int32("type", static_cast<std::int32_t>(type));
  return message;
}

// The icon of \a type at \a side pixels, as Haiku's Tracker finds it, or
// nullptr (no renderer or no icon directory).
std::shared_ptr<const gfx::Bitmap> type_icon(std::string_view type,
                                             float side) {
  auto icon = std::make_shared<gfx::Bitmap>(gfx::Rect{0, 0, side, side},
                                            gfx::ColorSpace::rgba32);
  if (!gfx::IconUtils::get_type_icon(MimeType(type), *icon).has_value()) {
    return nullptr;
  }
  return icon;
}

// A file's name with its icon before it, as Tracker shows them in one
// column: the indentation of the rows in folders then moves both.
class IconNameField : public widgets::StringField {
 public:
  IconNameField(std::string_view name, std::shared_ptr<const gfx::Bitmap> icon)
      : widgets::StringField(name), icon_(std::move(icon)) {}

  [[nodiscard]] const gfx::Bitmap* icon() const { return icon_.get(); }

 private:
  std::shared_ptr<const gfx::Bitmap> icon_;
};

class IconNameColumn : public widgets::StringColumn {
 public:
  using widgets::StringColumn::StringColumn;

  void draw_field(widgets::Field* field, View* owner,
                  look::DrawContext& context, gfx::Rect rect,
                  const gfx::Color& text_color) override {
    constexpr float side = 16;
    if (const auto* named = dynamic_cast<IconNameField*>(field);
        named != nullptr && named->icon() != nullptr) {
      const gfx::Rect pixels = named->icon()->bounds();
      const float x = rect.x0 + text_margin;
      const float y = std::round(rect.y0 + ((rect.height() - side) / 2));
      context.canvas.draw_image(named->icon()->image(),
                                {0, 0, pixels.width(), pixels.height()},
                                {x, y, x + side, y + side});
    }
    rect.x0 += side + text_margin;
    widgets::StringColumn::draw_field(field, owner, context, rect, text_color);
  }
};

// Haiku's icons at 16, 32 and 64 pixels, one size a row: those NewGUI
// shows itself (alerts, notifications), file types, a flag. Each drawn for
// the device pixels, so they stay sharp on screens of a higher density.
// A list whose items are dragged to another place in it (ListView's
// initiate_drag() hook; the drag carries the item's index).
class KitList : public widgets::ListView {
 public:
  explicit KitList(std::string_view name) : widgets::ListView(name) {}

  bool initiate_drag(gfx::Point /* where*/, std::int32_t index,
                     bool /* was_selected*/) override {
    Message drag(msg_move_kit);
    (void)drag.add_int32("index", index);
    drag_message(drag, item_frame(index));
    return true;
  }

  void message_received(Message* message) override {
    if (message->was_dropped() && message->what == msg_move_kit) {
      const std::int32_t from = message->get_int32("index", -1);
      const std::int32_t to =
          index_of(convert_from_screen(message->drop_point()));
      if (from >= 0 && to >= 0 && move_item(from, to)) {
        select(to);
      }
      return;
    }
    widgets::ListView::message_received(message);
  }
};

class IconSheet : public View {
 public:
  IconSheet() : View("icons", ViewFlag::will_draw) {
    const float width =
        gap + (static_cast<float>(names.size()) * (largest + gap));
    const float height = gap + (16 + gap) + (32 + gap) + (largest + gap);
    set_explicit_min_size({width, height});
    set_explicit_preferred_size({width, height});
  }

  void draw(look::DrawContext& context) override {
    if (scale_ != context.scale) {
      icons_.clear();
      scale_ = context.scale;
    }
    float y = gap;
    for (const float side : {16.0F, 32.0F, largest}) {
      float x = gap;
      for (const std::string_view name : names) {
        const gfx::Bitmap* icon = icon_named(name, side);
        if (icon != nullptr) {
          const gfx::Rect pixels = icon->bounds();
          context.canvas.draw_image(icon->image(),
                                    {0, 0, pixels.width(), pixels.height()},
                                    {x, y, x + side, y + side});
        }
        x += largest + gap;
      }
      y += side + gap;
    }
  }

 private:
  static constexpr float gap = 8;
  static constexpr float largest = 64;
  static constexpr std::array<std::string_view, 11> names = {
      "Alert_Info",    "Alert_Idea",     "Alert_Warning",   "Alert_Stop",
      "Notify_Notice", "Notify_Achtung", "Notify_Danger",   "Folder_generic",
      "File_PDF",      "App_Generic_2",  "flags/DE Germany"};

  const gfx::Bitmap* icon_named(std::string_view name, float side) {
    const std::string key = std::string(name) + "@" + std::to_string(side);
    auto found = icons_.find(key);
    if (found == icons_.end()) {
      const float pixels = std::ceil(side * scale_);
      auto icon = std::make_unique<gfx::Bitmap>(gfx::Rect{0, 0, pixels, pixels},
                                                gfx::ColorSpace::rgba32);
      if (!gfx::IconUtils::get_system_icon(name, *icon).has_value()) {
        icon.reset();
      }
      found = icons_.emplace(key, std::move(icon)).first;
    }
    return found->second.get();
  }

  std::map<std::string, std::unique_ptr<gfx::Bitmap>> icons_;
  float scale_ = 1;
};

// The counter's label: a right click opens a context menu with the
// commands of the menus, which sends them to the window.
class CounterLabel : public widgets::Label {
 public:
  CounterLabel()
      : widgets::Label("label", LIBNGUI_TRANSLATE("Not clicked yet")) {
    // screen readers announce the count as it changes
    set_live_region(accessibility::AccessibleLive::polite);
  }

  void mouse_down(gfx::Point where) override {
    const Message* current = window()->current_message();
    if (current == nullptr || (current->get_int32("buttons", 0) & 2) == 0) {
      return;
    }
    auto menu = std::make_unique<widgets::PopUpMenu>("context", false, false);
    menu->add_item(std::make_unique<widgets::MenuItem>(
        LIBNGUI_TRANSLATE("Reset"), std::make_unique<Message>(msg_reset)));
    menu->add_item(std::make_unique<widgets::MenuItem>(
        LIBNGUI_TRANSLATE("About"), std::make_unique<Message>(msg_about)));
    (void)widgets::PopUpMenu::go(std::move(menu), convert_to_screen(where),
                                 {.auto_invoke = true});
  }
};

// Shows the paths of the files chosen in the file dialog in an alert.
void show_chosen_paths(const Message& message) {
  std::string text = LIBNGUI_TRANSLATE("Chosen:");
  for (std::int32_t i = 0; auto path = message.find_string("paths", i); i++) {
    text += "\n" + std::string(*path);
  }
  (void)widgets::Alert::go(
      std::make_unique<widgets::Alert>(LIBNGUI_TRANSLATE("Open"), text,
                                       LIBNGUI_TRANSLATE("OK")),
      [](std::int32_t) {});
}

// Shows the paths of files dropped on the window in an alert.
void show_dropped_paths(const Message& message) {
  // files dragged from the file manager onto a view that does not
  // take them (text goes into the notes)
  std::string text = LIBNGUI_TRANSLATE("Dropped:");
  for (std::int32_t i = 0; auto path = message.find_string("paths", i); i++) {
    text += "\n" + std::string(*path);
  }
  (void)widgets::Alert::go(
      std::make_unique<widgets::Alert>(LIBNGUI_TRANSLATE("Drop"), text,
                                       LIBNGUI_TRANSLATE("OK")),
      [](std::int32_t) {});
}

// Sets the look the message names for every window.
void switch_look(const Message& message) {
  // the look of every window, at run time (specification 18.5)
  const std::string id(message.get_string("id", ""));
  if (const auto result = look::LookRegistry::get_default().set_current(id);
      !result) {
    std::fputs(std::format("{}\n", result.error().message).c_str(), stderr);
  }
}

// Sends a notification of the type the message names.
void send_notification(const Message& message) {
  // a notification of the system, with Haiku's icon of its type
  const auto type = static_cast<NotificationType>(message.get_int32("type", 0));
  Notification notification(type);
  notification.set_group("NewGUI");
  notification.set_title(LIBNGUI_TRANSLATE("NewGUI demo"));
  notification.set_content(
      LIBNGUI_TRANSLATE("A notification with Haiku's icon of its type."));
  if (const auto sent = notification.send(); !sent.has_value()) {
    std::fputs(std::format("{}\n", sent.error().message).c_str(), stderr);
  }
}

// The window: counts the clicks of its button in its label; shows the
// value of its slider in its status bar.
class CounterWindow : public Window {
 public:
  CounterWindow()
      : Window(gfx::Rect{100, 100, 620, 440}, "NewGUI", WindowLook::titled,
               WindowFlag::quit_on_window_close |
                   WindowFlag::auto_update_size_limits) {
    auto label = std::make_unique<CounterLabel>();
    label_ = label.get();
    auto button = std::make_unique<widgets::Button>(
        LIBNGUI_TRANSLATE("Click me"), std::make_unique<Message>(msg_clicked));
    widgets::Button* click_me = button.get();
    // Tooltips show when the mouse rests over a view (W6b).
    button->set_tool_tip(
        LIBNGUI_TRANSLATE("Counts the clicks.\nEnter clicks it too."));
    auto slider = std::make_unique<widgets::Slider>(
        "slider", LIBNGUI_TRANSLATE("Value"),
        std::make_unique<Message>(msg_progress), 0, 100,
        layout::Orientation::horizontal);
    slider->set_modification_message(std::make_unique<Message>(msg_progress));
    slider->set_limit_labels("0 %", "100 %");
    slider->set_hash_marks(HashMarkLocation::bottom_or_right);
    slider->set_hash_mark_count(11);
    slider->set_tool_tip(
        LIBNGUI_TRANSLATE("Drag the thumb or use the arrow keys"));
    slider_ = slider.get();
    // Where the slider's hash marks are, chosen in a menu field.
    auto marks = std::make_unique<widgets::PopUpMenu>("marks");
    auto locations =
        std::to_array<const std::pair<const char*, HashMarkLocation>>(
            {{LIBNGUI_TRANSLATE("None"), HashMarkLocation::none},
             {LIBNGUI_TRANSLATE("Top"), HashMarkLocation::top_or_left},
             {LIBNGUI_TRANSLATE("Bottom"), HashMarkLocation::bottom_or_right},
             {LIBNGUI_TRANSLATE("Both"), HashMarkLocation::both}});
    for (const auto& [name, location] : locations) {
      auto message = std::make_unique<Message>(msg_hash_marks);
      (void)message->add_int32("where", static_cast<std::int32_t>(location));
      marks->add_item(
          std::make_unique<widgets::MenuItem>(name, std::move(message)));
    }
    marks->item_at(2)->set_marked(true);
    auto marks_field = std::make_unique<widgets::MenuField>(
        "marks", LIBNGUI_TRANSLATE("Hash marks:"), std::move(marks));
    marks_field->set_tool_tip(
        LIBNGUI_TRANSLATE("Where the slider draws its marks"));
    // the slider's thumb, an option pop-up: its value is the chosen
    // option's (ThumbStyle)
    // the slider's value as a number to step or type, a Spinner
    auto exact = std::make_unique<widgets::Spinner>(
        "exact", LIBNGUI_TRANSLATE("Exact value:"),
        std::make_unique<Message>(msg_exact));
    exact->set_range(0, 100);
    exact_ = exact.get();
    auto thumb = std::make_unique<widgets::OptionPopUp>(
        "thumb", LIBNGUI_TRANSLATE("Thumb:"),
        std::make_unique<Message>(msg_thumb));
    (void)thumb->add_option(
        LIBNGUI_TRANSLATE("Block"),
        static_cast<std::int32_t>(widgets::ThumbStyle::block));
    (void)thumb->add_option(
        LIBNGUI_TRANSLATE("Triangle"),
        static_cast<std::int32_t>(widgets::ThumbStyle::triangle));
    auto name = std::make_unique<widgets::TextField>(
        "name", LIBNGUI_TRANSLATE("Name:"), "",
        std::make_unique<Message>(msg_name));
    name->set_tool_tip(LIBNGUI_TRANSLATE("Enter sends the name"));
    name_ = name.get();
    // a password field: its text view hides typing (bullets)
    auto password = std::make_unique<widgets::TextField>(
        "password", LIBNGUI_TRANSLATE("Password:"), "", nullptr);
    password->text_view()->hide_typing(true);
    password->set_tool_tip(
        LIBNGUI_TRANSLATE("Shown as bullets; cannot be copied"));
    auto status = std::make_unique<widgets::StatusBar>(
        "status", LIBNGUI_TRANSLATE("Progress: "), " %");
    status->set_to(0, {}, "0");
    status_ = status.get();

    // The slider and the status bar in a labeled box.
    auto progress =
        std::make_unique<layout::GroupView>(layout::Orientation::vertical);
    layout::builder::Group<>(progress.get())
        .set_insets(layout::use_item_insets)
        .add(std::move(slider))
        .add(std::move(exact))
        .add(std::move(marks_field))
        .add(std::move(thumb))
        .add(std::make_unique<widgets::Separator>(LIBNGUI_TRANSLATE("Account")))
        .add(std::move(name))
        .add(std::move(password))
        .add(std::move(status));
    auto box = std::make_unique<widgets::GroupBox>("progress box");
    box->set_label(LIBNGUI_TRANSLATE("Progress"));
    box->add_child(std::move(progress));

    // A list of options, longer than the room for it: the scroll view
    // sets up its bar from the list's preferred size.
    auto options =
        std::make_unique<layout::GroupView>(layout::Orientation::vertical);
    layout::builder::Group<> options_builder(options.get());
    options_builder.set_insets(layout::use_half_item_insets);
    for (int i = 1; i <= 12; i++) {
      auto option = std::make_unique<widgets::CheckBox>(
          "Option " + std::to_string(i), nullptr);
      option->set_tool_tip("Check box " + std::to_string(i) + " of 12");
      options_builder.add(std::move(option));
    }
    auto scroll_view = std::make_unique<widgets::ScrollView>(
        "options", std::move(options), ViewFlags{}, false, true);
    scroll_view->set_explicit_min_size({layout::size_unset, 60});
    scroll_view->set_explicit_preferred_size({layout::size_unset, 110});

    // The box and the list side by side, on the first of two pages.
    auto split =
        std::make_unique<layout::SplitView>(layout::Orientation::horizontal);
    layout::builder::Split<>(split.get())
        .add(std::move(box), 2.0F)
        .add(std::move(scroll_view), 1.0F);
    auto tabs = std::make_unique<widgets::TabView>("tabs");
    tabs->add_tab(std::move(split));
    tabs->tab_at(0)->set_label(LIBNGUI_TRANSLATE("Panels"));
    // A page to type notes on: a text view that scrolls, styled by the
    // Text menu.
    auto notes = std::make_unique<widgets::TextView>("notes");
    notes->set_stylable(true);
    notes->set_text(
        "Type here. Shift and the arrows select, a double click selects "
        "a word, a triple click a line. The Text menu styles the selection.\n"
        "Characters the bundled Noto Sans lacks come from the system's fonts: "
        "\u2192 \u65e5\u672c\u8a9e \ud55c\uad6d\uc5b4 \u0e44\u0e17\u0e22 "
        "\u0395\u03bb\u03bb\u03b7\u03bd\u03b9\u03ba\u03ac\n"
        "Right to left: \u05e9\u05dc\u05d5\u05dd (123) "
        "\u0645\u0631\u062d\u0628\u0627\n"
        "\u05e9\u05dc\u05d5\u05dd \u05e2\u05d5\u05dc\u05dd!\n");
    notes_ = notes.get();
    auto notes_scroll = std::make_unique<widgets::ScrollView>(
        "notes scroll", std::move(notes), ViewFlags{}, false, true);
    tabs->add_tab(std::move(notes_scroll));
    tabs->tab_at(1)->set_label(LIBNGUI_TRANSLATE("Notes"));
    // A page with a list: a double click or Enter names the item in the
    // label; an item dragged to another place moves there.
    auto kits = std::make_unique<KitList>("kits");
    for (const char* kit :
         {"Application Kit", "Interface Kit", "Storage Kit", "Support Kit",
          "Media Kit", "Network Kit", "Game Kit", "Device Kit",
          "Translation Kit", "Mail Kit"}) {
      kits->add_item(std::make_unique<widgets::StringItem>(kit));
    }
    kits->item_at(6)->set_enabled(false);
    kits->set_invocation_message(std::make_unique<Message>(msg_chosen));
    kits_ = kits.get();
    auto kits_scroll = std::make_unique<widgets::ScrollView>(
        "kits scroll", std::move(kits), ViewFlags{}, false, true);
    // Beside it an outline of the classes: the latches or Right and
    // Left expand and collapse. Marked as a sidebar, drawn as one where
    // the look has its own (macOS's source list), else as any list.
    auto classes = std::make_unique<widgets::OutlineListView>("classes");
    classes->set_sidebar(true);
    auto outline = std::to_array<const std::pair<const char*, std::uint32_t>>(
        {{"Interface Kit", 0},
         {"Controls", 1},
         {"Button", 2},
         {"CheckBox", 2},
         {"Slider", 2},
         {"Lists", 1},
         {"ListView", 2},
         {"OutlineListView", 2},
         {"Text", 1},
         {"TextView", 2},
         {"TextField", 2},
         {"Application Kit", 0},
         {"BLooper", 1},
         {"BMessage", 1}});
    for (const auto& [className, level] : outline) {
      classes->add_item(
          std::make_unique<widgets::StringItem>(className, level));
    }
    classes->collapse(classes->full_list_item_at(8));
    classes->set_invocation_message(std::make_unique<Message>(msg_chosen));
    classes_ = classes.get();
    auto classes_scroll = std::make_unique<widgets::ScrollView>(
        "classes scroll", std::move(classes), ViewFlags{}, false, true);
    auto lists =
        std::make_unique<layout::SplitView>(layout::Orientation::horizontal);
    layout::builder::Split<>(lists.get())
        .add(std::move(kits_scroll), 1.0F)
        .add(std::move(classes_scroll), 1.0F);
    tabs->add_tab(std::move(lists));
    tabs->tab_at(2)->set_label(LIBNGUI_TRANSLATE("Lists"));
    tabs->add_tab(make_files());
    tabs->tab_at(3)->set_label(LIBNGUI_TRANSLATE("Files"));
    // scrolled sideways rather than widening the window
    auto icons_scroll = std::make_unique<widgets::ScrollView>(
        "icons scroll", std::make_unique<IconSheet>(), ViewFlags{}, true,
        false);
    icons_scroll->set_explicit_min_size({100, layout::size_unset});
    icons_scroll->set_explicit_preferred_size({300, layout::size_unset});
    icons_scroll->set_explicit_max_size(
        {layout::size_unlimited, layout::size_unlimited});
    tabs->add_tab(std::move(icons_scroll));
    tabs->tab_at(4)->set_label(LIBNGUI_TRANSLATE("Icons"));
    tabs->add_tab(make_colors());
    tabs->tab_at(5)->set_label(LIBNGUI_TRANSLATE("Colors"));
    // A string view is no larger than its text; as a page it takes the
    // tab view's room, or the window could not become wider (a card
    // layout is no wider than its narrowest page).
    auto about = std::make_unique<widgets::Label>(
        "About", "NewGUI: Haiku's Interface Kit on SDL3 and Skia");
    about->set_explicit_max_size(
        {layout::size_unlimited, layout::size_unlimited});
    tabs->add_tab(std::move(about));

    // The menus. The look menu has every look the backend can draw;
    // choosing one switches all windows at once.
    auto looks = std::make_unique<widgets::Menu>(LIBNGUI_TRANSLATE("Look"));
    looks->set_radio_mode(true);
    const std::string current(
        look::LookRegistry::get_default().current()->info().id);
    for (const look::LookInfo& look :
         look::LookRegistry::get_default().available()) {
      auto message = std::make_unique<Message>(msg_look);
      (void)message->add_string("id", std::string(look.id));
      auto item = std::make_unique<widgets::MenuItem>(look.display_name,
                                                      std::move(message));
      item->set_marked(look.id == current);
      looks->add_item(std::move(item));
    }
    // blending in linear light, for all windows (specification 24.1)
    auto options_menu =
        std::make_unique<widgets::Menu>(LIBNGUI_TRANSLATE("Options"));
    auto blending = std::make_unique<widgets::MenuItem>(
        LIBNGUI_TRANSLATE("Linear blending"),
        std::make_unique<Message>(msg_blending));
    blending->set_marked(Application::blending() ==
                         gfx::extension::Blending::linear);
    blending_ = blending.get();
    options_menu->add_item(std::move(blending));
    auto menu_bar = std::make_unique<widgets::MenuBar>("menu bar");
    layout::builder::Menu<>(menu_bar.get())
        .add_menu(LIBNGUI_TRANSLATE("File"))
        .add_item(LIBNGUI_TRANSLATE("Open\u2026"), msg_open, 'O')
        .add_item(LIBNGUI_TRANSLATE("Reset"), msg_reset, 'R')
        .add_separator()
        .add_item(LIBNGUI_TRANSLATE("Quit"), msg_quit_requested, 'Q')
        .end()
        .add_menu(LIBNGUI_TRANSLATE("Text"))
        .add_item(LIBNGUI_TRANSLATE("Plain"), msg_style_plain, 'P')
        .add_item(LIBNGUI_TRANSLATE("Bold"), msg_style_bold, 'B')
        .add_item(LIBNGUI_TRANSLATE("Large"), msg_style_large, 'L')
        .add_item(LIBNGUI_TRANSLATE("Red"), msg_style_red)
        .end()
        .add_menu(std::move(looks))
        .end()
        .add_menu(std::move(options_menu))
        .end()
        .add_menu(LIBNGUI_TRANSLATE("Notify"))
        .add_item(LIBNGUI_TRANSLATE("Information"),
                  notify_message(NotificationType::information))
        .add_item(LIBNGUI_TRANSLATE("Important"),
                  notify_message(NotificationType::important))
        .add_item(LIBNGUI_TRANSLATE("Error"),
                  notify_message(NotificationType::error))
        .end()
        .add_menu(LIBNGUI_TRANSLATE("Help"))
        .add_item(LIBNGUI_TRANSLATE("About"), msg_about)
        .end();
    tabs_ = tabs.get();

    // The menu bar on top, without insets; below it the label and the
    // button stay centered and the tab view takes the width; the window
    // cannot become smaller than they and the window insets.
    layout::builder::Group<>(this, layout::Orientation::vertical, 0)
        .add(std::move(menu_bar))
        .add_group(layout::Orientation::vertical)
        .set_insets(layout::use_window_insets)
        .add_glue()
        .add_group(layout::Orientation::horizontal)
        .add_glue()
        .add(std::move(label))
        .add_glue()
        .end()
        .add_group(layout::Orientation::horizontal)
        .add_glue()
        .add(std::move(button))
        .add_glue()
        .end()
        .add_glue()
        .add(std::move(tabs))
        .end();

    click_me->make_default(true);
  }

  void message_received(Message* message) override {
    switch (message->what) {
      case msg_progress: {
        const std::int32_t value = slider_->value();
        status_->set_to(static_cast<float>(value), {}, std::to_string(value));
        // invokes only if the value changed, so no loop
        exact_->set_value(value);
        return;
      }
      case msg_color:
      case msg_well:
        on_color(*message);
        return;
      case msg_mixer:
        on_mixer(*message);
        return;
      case msg_mute:
        label_->set_text(message->get_int32("be:value", 0) ==
                                 widgets::control_on
                             ? LIBNGUI_TRANSLATE("Muted")
                             : LIBNGUI_TRANSLATE("Sound on"));
        return;
      case msg_palette_mode:
        color_->set_palette_mode(palette_->value() == widgets::control_on);
        return;
      case msg_exact: {
        slider_->set_value(exact_->value());
        const std::int32_t value = slider_->value();
        status_->set_to(static_cast<float>(value), {}, std::to_string(value));
        return;
      }
      case msg_name:
        on_name();
        return;
      case msg_chosen:
        on_chosen(*message);
        return;
      case msg_thumb:
        slider_->set_style(static_cast<widgets::ThumbStyle>(
            message->get_int32("be:value", 0)));
        return;
      case msg_hash_marks:
        slider_->set_hash_marks(
            static_cast<HashMarkLocation>(message->get_int32("where", 0)));
        return;
      case msg_reset:
        on_reset();
        return;
      case msg_reset_answered:
        on_reset_answered(*message);
        return;
      case msg_style_plain:
      case msg_style_bold:
      case msg_style_large:
      case msg_style_red:
        style(message->what);
        return;
      case msg_open:
        on_open();
        return;
      case msg_refs_received:
        show_chosen_paths(*message);
        return;
      case msg_cancel:
        return;
      case msg_simple_data:
        if (message->was_dropped()) {
          show_dropped_paths(*message);
          return;
        }
        break;
      case msg_look:
        switch_look(*message);
        return;
      case msg_blending:
        on_blending();
        return;
      case msg_notify:
        send_notification(*message);
        return;
      case msg_about:
        on_about();
        return;
      case msg_clicked:
        on_clicked();
        return;
      default:
        break;
    }
    Window::message_received(message);
  }

 private:
  widgets::Label* label_ = nullptr;
  widgets::Slider* slider_ = nullptr;
  widgets::Spinner* exact_ = nullptr;
  widgets::ColorControl* color_ = nullptr;
  widgets::CheckBox* palette_ = nullptr;
  widgets::ListView* kits_ = nullptr;
  widgets::OutlineListView* classes_ = nullptr;
  widgets::ColumnListView* files_ = nullptr;
  widgets::MenuItem* blending_ = nullptr;
  widgets::StatusBar* status_ = nullptr;
  widgets::TabView* tabs_ = nullptr;
  std::unique_ptr<widgets::FilePanel> open_panel_;
  widgets::TextView* notes_ = nullptr;

  // The page of files: folders with their files, by name, size and date;
  // a double click or Enter names the row in the label. Left of the
  // horizontal scroll bar, how many files there are.
  // A page with a ColorControl (its ramps, or Haiku's 256-color palette
  // with the check box); a chosen color is shown in the label.
  std::unique_ptr<View> make_colors() {
    auto page = std::make_unique<View>(gfx::Rect{0, 0, 420, 230}, "colors",
                                       follow_all, ViewFlag::will_draw);
    page->set_view_color(look::ColorRole::panel_background);
    color_ = dynamic_cast<widgets::ColorControl*>(
        page->add_child(std::make_unique<widgets::ColorControl>(
            gfx::Point{10, 10}, widgets::ColorControlLayout::cells32x8, 8.0F,
            "color", std::make_unique<Message>(msg_color))));
    color_->set_value(gfx::Color::from_rgba8(51, 102, 152));
    const float below = color_->frame().y1 + 10;
    palette_ = dynamic_cast<widgets::CheckBox*>(
        page->add_child(std::make_unique<widgets::CheckBox>(
            gfx::Rect{10, below, 300, below + 20}, "palette",
            LIBNGUI_TRANSLATE("Haiku's 256-color palette"),
            std::make_unique<Message>(msg_palette_mode))));
    // a mixer of three channels (ChannelSlider): the primary button
    // moves them together, the secondary one alone
    const float mixer_top = below + 30;
    auto mixer = std::make_unique<widgets::ChannelSlider>(
        gfx::Rect{10, mixer_top, 260, mixer_top + 80}, "mixer",
        LIBNGUI_TRANSLATE("Mixer"), std::make_unique<Message>(msg_mixer), 3);
    mixer->set_limit_labels("0", "100");
    for (std::int32_t channel = 0; channel < 3; channel++) {
      (void)mixer->set_value_for(channel, 25 * (channel + 1));
    }
    (void)page->add_child(std::move(mixer));
    // beside it a mute switch of pictures (PictureButton, two states):
    // a green light while the sound is on, a red one while muted
    const auto lamp = [](gfx::Color fill, gfx::Color light) {
      gfx::Canvas canvas({0, 0, 32, 32});
      canvas.fill_rrect(
          {.rect = {1, 1, 31, 31}, .radii = gfx::Radii::uniform(6)},
          gfx::Paint{.color = fill});
      canvas.fill_ellipse({10, 10, 22, 22}, gfx::Paint{.color = light});
      return gfx::Picture(canvas.finish());
    };
    auto mute = std::make_unique<widgets::PictureButton>(
        gfx::Rect{275, mixer_top + 24, 307, mixer_top + 56}, "mute",
        lamp(gfx::Color::from_rgba8(90, 90, 90),
             gfx::Color::from_rgba8(110, 220, 90)),
        lamp(gfx::Color::from_rgba8(150, 30, 30),
             gfx::Color::from_rgba8(255, 120, 100)),
        std::make_unique<Message>(msg_mute),
        widgets::PictureButtonBehavior::two_state);
    mute->set_accessible_name(LIBNGUI_TRANSLATE("Mute"));
    (void)page->add_child(std::move(mute));
    // color wells in their three styles: a click opens a picker
    const auto styles = std::to_array<look::ColorWellStyle>(
        {look::ColorWellStyle::standard, look::ColorWellStyle::minimal,
         look::ColorWellStyle::expanded});
    const auto names =
        std::to_array<const char*>({"well", "minimal well", "expanded well"});
    for (std::size_t index = 0; index < 3; index++) {
      const float top = mixer_top + (static_cast<float>(index) * 32);
      auto well = std::make_unique<widgets::ColorWell>(
          gfx::Rect{330, top, 410, top + 28}, names.at(index),
          std::make_unique<Message>(msg_well), styles.at(index));
      well->set_color(gfx::Color::from_rgba8(51, 102, 152));
      well->set_accessible_name(LIBNGUI_TRANSLATE("Color"));
      (void)page->add_child(std::move(well));
    }
    return page;
  }

  std::unique_ptr<View> make_files() {
    auto files = std::make_unique<widgets::ColumnListView>(
        "files", ViewFlag::navigable, BorderStyle::plain);
    files->set_accessible_name(LIBNGUI_TRANSLATE("Files"));
    auto name = std::make_unique<IconNameColumn>(LIBNGUI_TRANSLATE("Name"),
                                                 200.0F, 80.0F, 420.0F);
    widgets::Column* name_column = name.get();
    files->add_column(std::move(name), 0);
    files->add_column(std::make_unique<widgets::SizeColumn>(
                          LIBNGUI_TRANSLATE("Size"), 90.0F, 50.0F, 200.0F,
                          layout::HorizontalAlignment::right),
                      1);
    files->add_column(std::make_unique<widgets::DateColumn>(
                          LIBNGUI_TRANSLATE("Modified"), 170.0F, 60.0F, 400.0F),
                      2);
    files->set_sort_column(name_column, false, true);

    struct File {
      const char* folder;
      const char* name;
      std::uint64_t size;
      std::time_t modified;
    };
    const auto list = std::to_array<File>({{.folder = "Documents",
                                            .name = "Letter.txt",
                                            .size = 2'348,
                                            .modified = 1'764'000'000},
                                           {.folder = "Documents",
                                            .name = "Notes.md",
                                            .size = 512,
                                            .modified = 1'764'150'000},
                                           {.folder = "Pictures",
                                            .name = "Cat.png",
                                            .size = 256'000,
                                            .modified = 1'760'000'000},
                                           {.folder = "Pictures",
                                            .name = "Holiday.jpg",
                                            .size = 3'400'000,
                                            .modified = 1'750'000'000},
                                           {.folder = nullptr,
                                            .name = "README",
                                            .size = 1'024,
                                            .modified = 1'764'100'000}});
    auto row = [](const char* row_name, std::optional<std::uint64_t> size,
                  std::time_t modified) {
      auto made = std::make_unique<widgets::Row>();
      // with the icon of its type as Tracker shows it; a folder has no
      // size
      const MimeType type = size.has_value()
                                ? MimeType::guess_mime_type(row_name)
                                : MimeType(directory_mime_type);
      (void)made->set_field(
          std::make_unique<IconNameField>(row_name, type_icon(type.type(), 16)),
          0);
      if (size.has_value()) {
        (void)made->set_field(std::make_unique<widgets::SizeField>(*size), 1);
      }
      (void)made->set_field(std::make_unique<widgets::DateField>(modified), 2);
      return made;
    };
    // the folders as they come; rows keep their place in memory while
    // sorting moves them
    std::map<std::string, widgets::Row*, std::less<>> folders;
    int file_count = 0;
    for (const File& file : list) {
      widgets::Row* folder = nullptr;
      if (file.folder != nullptr) {
        auto found = folders.find(file.folder);
        if (found == folders.end()) {
          auto made = row(file.folder, std::nullopt, file.modified);
          found = folders.emplace(file.folder, made.get()).first;
          files->add_row(std::move(made));
        }
        folder = found->second;
      }
      files->add_row(row(file.name, file.size, file.modified), folder);
      file_count++;
    }
    files->expand_or_collapse(files->row_at(0), true);

    std::string count_text =
        LIBNGUI_TRANSLATE_PLURAL("%d file", "%d files", file_count);
    if (const std::size_t at = count_text.find("%d"); at != std::string::npos) {
      count_text.replace(at, 2, std::to_string(file_count));
    }
    auto status = std::make_unique<widgets::Label>("file count", count_text);
    status->resize_to(90, 14);
    (void)files->add_status_view(std::move(status));
    files->set_invocation_message(std::make_unique<Message>(msg_chosen));
    files_ = files.get();
    return files;
  }

  // The Text menu: the selected notes (or what is typed next) plain, bold,
  // large or red.
  void style(std::uint32_t what) {
    if (what == msg_style_plain) {
      const text::Font plain = text::Font::plain();
      const gfx::Color text =
          look::Palette::get_default().get(look::ColorRole::document_text);
      notes_->set_font_and_color(&plain, text::font_all, &text);
    } else if (what == msg_style_bold) {
      const text::Font font = text::Font::bold();
      notes_->set_font_and_color(&font, text::FontMode::family_and_style);
    } else if (what == msg_style_large) {
      text::Font font;
      font.set_size(20);
      notes_->set_font_and_color(&font, text::FontMode::size);
    } else {
      const gfx::Color red = gfx::Color::from_rgba8(200, 0, 0);
      notes_->set_font_and_color(nullptr, text::FontModeFlags{}, &red);
    }
  }

  // A well's color into the color control (msg_well), and the color
  // control's color as hex in the label.
  void on_color(const Message& message) {
    if (message.what == msg_well) {
      // a well's color into the color control
      const auto* source =
          static_cast<const View*>(message.get_pointer("source", nullptr));
      if (const auto* well = dynamic_cast<const widgets::ColorWell*>(source)) {
        color_->set_value(well->color());
      }
    }
    const gfx::Color color = color_->value_as_color();
    const std::string hex =
        std::format("#{:02x}{:02x}{:02x}",
                    static_cast<unsigned>(std::lround(color.r * 255)),
                    static_cast<unsigned>(std::lround(color.g * 255)),
                    static_cast<unsigned>(std::lround(color.b * 255)));
    label_->set_text(LIBNGUI_TRANSLATE("Color: ") + hex);
  }

  // The mixer's channel values in the label.
  void on_mixer(const Message& message) {
    std::string values;
    for (std::int32_t i = 0;
         auto value = message.find_int32("be:channel_value", i); i++) {
      values += (i > 0 ? ", " : "") + std::to_string(*value);
    }
    label_->set_text(LIBNGUI_TRANSLATE("Mixer: ") + values);
  }

  // The name typed into the text field as a greeting in the label.
  void on_name() {
    const std::string name(name_->text());
    label_->set_text(name.empty() ? LIBNGUI_TRANSLATE("Not clicked yet")
                                  : LIBNGUI_TRANSLATE("Hello, ") + name);
  }

  // A row of the table, an item of the list or of the outline chosen.
  void on_chosen(const Message& message) {
    if (message.get_pointer("source", nullptr) ==
        static_cast<const View*>(files_)) {
      on_row_chosen();
    } else {
      on_item_chosen(message);
    }
  }

  // The table: the name of the selected row in the label.
  void on_row_chosen() {
    // the table: the name of the selected row
    if (const widgets::Row* row = files_->current_selection()) {
      if (const auto* name =
              dynamic_cast<const widgets::StringField*>(row->get_field(0))) {
        label_->set_text(LIBNGUI_TRANSLATE("Chosen: ") + name->string());
      }
    }
  }

  // The list or the outline: the text of the chosen item in the label.
  void on_item_chosen(const Message& message) {
    // the list or the outline
    const widgets::ListView* source = kits_;
    if (message.get_pointer("source", nullptr) ==
        static_cast<const widgets::ListView*>(classes_)) {
      source = classes_;
    }
    const auto* item = dynamic_cast<const widgets::StringItem*>(
        source->item_at(message.get_int32("index", -1)));
    if (item != nullptr) {
      label_->set_text(LIBNGUI_TRANSLATE("Chosen: ") + item->text());
    }
  }

  // Asks whether to reset the click counter.
  void on_reset() {
    // asks first: "Cancel" (Escape) or "Reset" (Enter); the answer
    // comes back as msg_reset_answered with "which"
    auto alert = std::make_unique<widgets::Alert>(
        LIBNGUI_TRANSLATE("Reset"),
        LIBNGUI_TRANSLATE("Reset the click counter?"),
        LIBNGUI_TRANSLATE("Cancel"), LIBNGUI_TRANSLATE("Reset"), "",
        ButtonWidth::as_usual, widgets::AlertType::warning);
    alert->set_shortcut(0, keys::escape);
    (void)widgets::Alert::go(
        std::move(alert),
        std::make_unique<Invoker>(std::make_unique<Message>(msg_reset_answered),
                                  Messenger(this)));
  }

  // Resets the click counter when the answer was "Reset".
  void on_reset_answered(const Message& message) {
    if (message.get_int32("which", 0) == 1) {
      clicks_ = 0;
      label_->set_text(LIBNGUI_TRANSLATE("Not clicked yet"));
    }
  }

  // Shows the file dialog, made on first use.
  void on_open() {
    // the system's file dialog (FilePanel); the choice comes as
    // msg_refs_received, then msg_cancel as it closes
    if (open_panel_ == nullptr) {
      open_panel_ = std::make_unique<widgets::FilePanel>(
          widgets::FilePanelMode::open, Messenger(this));
      open_panel_->set_title(LIBNGUI_TRANSLATE("Open files"));
      open_panel_->add_filter(LIBNGUI_TRANSLATE("Text"), "txt;md");
      open_panel_->add_filter(LIBNGUI_TRANSLATE("All files"), "*");
    }
    if (auto shown = open_panel_->show(); !shown.has_value()) {
      (void)widgets::Alert::go(
          std::make_unique<widgets::Alert>(LIBNGUI_TRANSLATE("Open"),
                                           shown.error().message,
                                           LIBNGUI_TRANSLATE("OK")),
          [](std::int32_t) {});
    }
  }

  // Switches between linear and encoded blending.
  void on_blending() {
    // every window blends anew, the icons stay as Haiku draws them
    const bool linear = !blending_->is_marked();
    blending_->set_marked(linear);
    Application::set_blending(linear ? gfx::extension::Blending::linear
                                     : gfx::extension::Blending::encoded);
  }

  // Shows the "About" page and an alert with today's date and a number.
  void on_about() {
    // an info alert, which only needs to be closed
    // the last page, "About"
    tabs_->select(tabs_->count_tabs() - 1);
    // with today's date and a number as the user's locale writes them
    const std::time_t now = std::time(nullptr);
    const std::string text =
        std::string(LIBNGUI_TRANSLATE(
            "NewGUI\n\nHaiku's Interface Kit on SDL3 and Skia.")) +
        "\n\n" +
        locale::DateFormat().format(now, locale::DateFormatStyle::long_form) +
        ", " +
        locale::TimeFormat().format(now, locale::TimeFormatStyle::short_form) +
        "\n" + locale::NumberFormat().format(1234567.89, 2);
    (void)widgets::Alert::go(
        std::make_unique<widgets::Alert>(LIBNGUI_TRANSLATE("About"), text,
                                         LIBNGUI_TRANSLATE("OK")),
        [](std::int32_t) {});
  }

  // Counts a click and shows the count in the label.
  void on_clicked() {
    clicks_++;
    // "Clicked %d times" in the forms of the language
    std::string text = LIBNGUI_TRANSLATE_PLURAL("Clicked %d time",
                                                "Clicked %d times", clicks_);
    if (const std::size_t at = text.find("%d"); at != std::string::npos) {
      text.replace(at, 2, std::to_string(clicks_));
    }
    label_->set_text(text);
  }

  widgets::TextField* name_ = nullptr;
  int clicks_ = 0;
};

class DemoApp : public Application {
 public:
  DemoApp(int argc, char** argv)
      : Application("application/x-vnd.ngui-demo", argc, argv) {}

  void ready_to_run() override {
    auto window = std::make_unique<CounterWindow>();
    window->show();
    (void)Looper::run(std::move(window));
  }
};

int run(int argc, char** argv) {
  (void)gfx::SkiaBackend::add_to_registry(gfx::BackendRegistry::get_default());
#ifdef NGUI_DEMO_WITH_BLEND2D
  // the second backend: NGUI_BACKEND=blend2d draws with it
  (void)gfx::Blend2DBackend::add_to_registry(
      gfx::BackendRegistry::get_default());
#endif
  // The text system of all windows; it lives until the end of main(). The
  // bundled fonts, with the system's (fontconfig, DirectWrite) for what
  // they lack.
  auto fonts = text::FontTextSystem::create(text::system_font_source());
  if (!fonts.has_value()) {
    std::fputs(std::format("{}\n", fonts.error().message).c_str(), stderr);
    return 1;
  }
  text::TextSystem::set_default(fonts->get());
  // The texts in the user's language: locale/<language>/LC_MESSAGES/
  // ngui-demo.mo beside the executable (German comes with it);
  // NGUI_LANGUAGE=x-pseudo shows them pseudo-localized.
  (void)locale::LocaleRoster::get_default()->load_catalog("ngui-demo");
  // Vector icons (Haiku's, as SVG) drawn by lunasvg; those not built into
  // NewGUI from icons/haiku beside the executable
  // (libngui/data/icons/haiku/svg).
  const svg::LunaSvgRenderer icons;
  gfx::VectorIconRenderer::set_default(&icons);
  if (argc > 0) {
    const std::string executable(*argv);
    const std::filesystem::path directory =
        std::filesystem::path(
            std::u8string(executable.begin(), executable.end()))
            .parent_path();
    gfx::IconUtils::set_system_icon_directory(directory / "icons" / "haiku");
  }
  // SDL3, or the platform NGUI_PLATFORM names (headless for tests)
  (void)platform::SdlPlatform::add_to_registry(
      platform::PlatformRegistry::get_default());
  DemoApp app(argc, argv);
  if (auto used = app.use_platform(std::string_view()); !used.has_value()) {
    std::fputs(std::format("{}\n", used.error().message).c_str(), stderr);
    return 1;
  }
  const int result = app.run();
  gfx::VectorIconRenderer::set_default(nullptr);
  text::TextSystem::set_default(nullptr);
  return result;
}

}  // namespace

}  // namespace ngui_demo_app

int main(int argc, char** argv) { return ngui_demo_app::run(argc, argv); }
