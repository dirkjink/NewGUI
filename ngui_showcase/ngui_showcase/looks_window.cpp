// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

// Looks and colors: the registered looks, for all windows or for this window
// only (Window::set_control_look()); a look plugin loaded from a file
// (LookRegistry::load_plugin()); light, dark or the system's colors, dark
// colors designed or inverted, and the accent color
// (Application::set_color_scheme(), set_dark_colors(), set_accent_color()),
// which are independent of the look; and the palette the window draws with
// now.

#include <ngui_showcase/commands.hpp>
#include <ngui_showcase/showcase_window.hpp>
#include <ngui_showcase/topic_windows.hpp>

#include <libngui/application.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/rrect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/grid_view.hpp>
#include <libngui/layout/group_view.hpp>
#include <libngui/layout/layout_builder.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/locale/catalog.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/button.hpp>
#include <libngui/widgets/color_well.hpp>
#include <libngui/widgets/control.hpp>
#include <libngui/widgets/file_panel.hpp>
#include <libngui/widgets/group_box.hpp>
#include <libngui/widgets/label.hpp>
#include <libngui/widgets/list_view.hpp>
#include <libngui/widgets/menu_field.hpp>
#include <libngui/widgets/option_pop_up.hpp>
#include <libngui/widgets/radio_button.hpp>
#include <libngui/widgets/scroll_view.hpp>
#include <libngui/widgets/string_item.hpp>
#include <libngui/widgets/text_field.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <format>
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

constexpr std::uint32_t msg_look_selected = four_char_code("KSEL");
constexpr std::uint32_t msg_for_all = four_char_code("KALL");
constexpr std::uint32_t msg_for_window = four_char_code("KWIN");
constexpr std::uint32_t msg_like_others = four_char_code("KOTH");
constexpr std::uint32_t msg_browse = four_char_code("KBRW");
constexpr std::uint32_t msg_browsed = four_char_code("KBRD");
constexpr std::uint32_t msg_load = four_char_code("KLOD");
constexpr std::uint32_t msg_accent_system = four_char_code("KAST");
constexpr std::uint32_t msg_accent_look = four_char_code("KALK");
constexpr std::uint32_t msg_accent_own = four_char_code("KAOW");
constexpr std::uint32_t msg_accent_color = four_char_code("KACC");
constexpr std::uint32_t msg_accent_fixed = four_char_code("KAFX");
constexpr std::uint32_t msg_fixed_color = four_char_code("KFXC");

// The level a look needs, as the list shows it.
const char* level_text(look::ConformanceLevel level) {
  switch (level) {
    case look::ConformanceLevel::c1:
      return "C1";
    case look::ConformanceLevel::c2:
      return "C2";
    case look::ConformanceLevel::extended:
      return LIBNGUI_TRANSLATE("extended");
  }
  return "";
}

// A swatch of one color of the palette the window draws with: it takes the
// color from its DrawContext, so it follows every change of look or colors.
class Swatch : public View {
 public:
  explicit Swatch(look::ColorRole role)
      : View(gfx::Rect{0, 0, 32, 20}, "", follow_left_top, ViewFlag::will_draw),
        role_(role) {
    set_explicit_min_size({32, 20});
    set_explicit_max_size({32, 20});
  }

  void draw(look::DrawContext& context) override {
    const gfx::Rect box = bounds();
    const gfx::RRect shape{
        .rect = {box.x0 + 0.5F, box.y0 + 0.5F, box.x1 - 0.5F, box.y1 - 0.5F},
        .radii = gfx::Radii::uniform(4)};
    context.canvas.fill_rrect(shape,
                              gfx::Paint{.color = context.palette.get(role_)});
    context.canvas.stroke_rrect(
        shape, gfx::Paint{.color = context.palette.get(
                              look::ColorRole::control_border)});
  }

 private:
  look::ColorRole role_;
};

// The content is LooksContent of looks_window.ngui, built here by hand with
// the same names; its unnamed views have empty names (ADR-146, S4).
class LooksWindow : public ShowcaseWindow {
 public:
  explicit LooksWindow(gfx::Rect frame) : ShowcaseWindow(Topic::looks, frame) {
    auto left =
        std::make_unique<layout::GroupView>(layout::Orientation::vertical);
    layout::builder::Group<>(left.get())
        .add(make_looks(), 1.0F)
        .add(make_plugin());
    auto right =
        std::make_unique<layout::GroupView>(layout::Orientation::vertical);
    layout::builder::Group<>(right.get())
        .add(make_colors())
        .add(make_palette())
        .add_glue();
    auto content =
        std::make_unique<layout::GroupView>(layout::Orientation::horizontal);
    layout::builder::Group<>(content.get())
        .add(std::move(left), 1.0F)
        .add(std::move(right), 1.0F);
    set_content(
        LIBNGUI_TRANSLATE(
            "A look draws and measures the controls; the colors come from\n"
            "the palette, light or dark, independently of the look. A change\n"
            "reaches every window as a message (look changed, colors\n"
            "updated): watch the monitors of the other windows."),
        std::move(content));
    fill_looks();
    mark_color_radios();
  }

  void message_received(Message* message) override {
    switch (message->what) {
      case msg_look_selected:
        describe_look();
        return;
      case msg_for_all:
        if (const std::string id = selected_look(); !id.empty()) {
          use_for_all(id);
        }
        return;
      case msg_for_window:
        if (const std::string id = selected_look(); !id.empty()) {
          use_for_window(id);
        }
        return;
      case msg_like_others:
        (void)set_control_look("");
        set_status(LIBNGUI_TRANSLATE(
            "This window shows the application's look again."));
        return;
      case msg_browse:
        browse();
        return;
      case msg_browsed:
        if (const auto path = message->find_string("paths", 0)) {
          plugin_file_->set_text(*path);
        }
        return;
      case msg_load:
        load();
        return;
      case msg_accent_system:
        Application::set_accent_color(AccentColor::system);
        colors_chosen();
        set_status(LIBNGUI_TRANSLATE(
            "The system's accent color, while the colors follow the system."));
        return;
      case msg_accent_look:
        Application::set_accent_color(AccentColor::look);
        colors_chosen();
        set_status(LIBNGUI_TRANSLATE("The look's accent color."));
        return;
      case msg_accent_fixed:
      case msg_fixed_color:
        fixed_accent_->set_value(widgets::control_on);
        Application::set_accent_color(fixed_accents.at(fixed_index()).color);
        colors_chosen();
        set_status(
            std::string(LIBNGUI_TRANSLATE("A fixed accent color: ")) +
            LIBNGUI_TRANSLATE_NOCOLLECT(fixed_accents.at(fixed_index()).name));
        return;
      case msg_accent_own:
      case msg_accent_color:
        own_accent_->set_value(widgets::control_on);
        Application::set_accent_color(accent_well_->color());
        colors_chosen();
        set_status(
            LIBNGUI_TRANSLATE("An accent color of the application's own."));
        return;
      case msg_looks_registered:
        fill_looks();
        ShowcaseWindow::message_received(message);
        return;
      default:
        ShowcaseWindow::message_received(message);
    }
  }

 protected:
  void appearance_changed() override {
    mark_color_radios();
    describe_look();
  }

 private:
  // The list of looks, with buttons to use the selected one.
  std::unique_ptr<View> make_looks() {
    auto looks = std::make_unique<widgets::ListView>("looks");
    looks->set_selection_message(std::make_unique<Message>(msg_look_selected));
    looks->set_invocation_message(std::make_unique<Message>(msg_for_all));
    looks->set_accessible_name(LIBNGUI_TRANSLATE("Looks"));
    looks_ = looks.get();
    auto scroll = std::make_unique<widgets::ScrollView>(
        "", std::move(looks), ViewFlags{}, false, true);
    scroll->set_explicit_min_size({layout::size_unset, 90});
    auto info = std::make_unique<widgets::Label>("look_info", " ");
    look_info_ = info.get();
    auto buttons =
        std::make_unique<layout::GroupView>(layout::Orientation::horizontal);
    layout::builder::Group<>(buttons.get())
        .add(std::make_unique<widgets::Button>(
            "for_all", LIBNGUI_TRANSLATE("For all windows"),
            std::make_unique<Message>(msg_for_all)))
        .add(std::make_unique<widgets::Button>(
            "for_window", LIBNGUI_TRANSLATE("Only this window"),
            std::make_unique<Message>(msg_for_window)))
        .add(std::make_unique<widgets::Button>(
            "like_others", LIBNGUI_TRANSLATE("Like the others"),
            std::make_unique<Message>(msg_like_others)))
        .add_glue();
    auto group =
        std::make_unique<layout::GroupView>(layout::Orientation::vertical);
    layout::builder::Group<>(group.get())
        .set_insets(layout::use_item_insets)
        .add(std::move(scroll), 1.0F)
        .add(std::move(info))
        .add(std::move(buttons));
    auto box = std::make_unique<widgets::GroupBox>("looks_box");
    box->set_label(LIBNGUI_TRANSLATE("Looks"));
    box->add_child(std::move(group));
    return box;
  }

  // The plugin's file, to type or browse for, and "Load".
  std::unique_ptr<View> make_plugin() {
    auto file = std::make_unique<widgets::TextField>(
        "plugin_file", LIBNGUI_TRANSLATE("File:"), "",
        std::make_unique<Message>(msg_load));
    file->set_tool_tip(LIBNGUI_TRANSLATE("The plugin's path; Enter loads it"));
    plugin_file_ = file.get();
    auto buttons =
        std::make_unique<layout::GroupView>(layout::Orientation::horizontal);
    layout::builder::Group<>(buttons.get())
        .add_glue()
        .add(std::make_unique<widgets::Button>(
            "browse", LIBNGUI_TRANSLATE("Browse\u2026"),
            std::make_unique<Message>(msg_browse)))
        .add(std::make_unique<widgets::Button>(
            "load", LIBNGUI_TRANSLATE("Load"),
            std::make_unique<Message>(msg_load)));
    auto group =
        std::make_unique<layout::GroupView>(layout::Orientation::vertical);
    layout::builder::Group<>(group.get())
        .set_insets(layout::use_item_insets)
        .add(std::make_unique<widgets::Label>(
            "", LIBNGUI_TRANSLATE(
                    "A look plugin is a shared library made with\n"
                    "LIBNGUI_LOOK_PLUGIN(), built with the same compiler,\n"
                    "standard library and NewGUI version as this program;\n"
                    "the loader refuses others and says why.")))
        .add(std::move(file))
        .add(std::move(buttons));
    auto box = std::make_unique<widgets::GroupBox>("plugin_box");
    box->set_label(LIBNGUI_TRANSLATE("Look plugin"));
    box->add_child(std::move(group));
    return box;
  }

  // Light, dark or the system's colors, dark colors designed or inverted, and
  // the accent color.
  std::unique_ptr<View> make_colors() {
    auto schemes =
        std::make_unique<layout::GroupView>(layout::Orientation::horizontal);
    layout::builder::Group<> scheme_builder(schemes.get());
    struct Choice {
      const char* name;
      const char* label;
      ColorScheme scheme;
    };
    const auto choices =
        std::to_array<Choice>({{.name = "light_radio",
                                .label = LIBNGUI_TRANSLATE("Light"),
                                .scheme = ColorScheme::light},
                               {.name = "dark_radio",
                                .label = LIBNGUI_TRANSLATE("Dark"),
                                .scheme = ColorScheme::dark},
                               {.name = "system_radio",
                                .label = LIBNGUI_TRANSLATE("As the system"),
                                .scheme = ColorScheme::system}});
    for (const auto& [name, label, scheme] : choices) {
      // handled by every window: msg_color_scheme
      auto message = std::make_unique<Message>(msg_color_scheme);
      (void)message->add_int32("scheme", static_cast<std::int32_t>(scheme));
      auto radio = std::make_unique<widgets::RadioButton>(name, label,
                                                          std::move(message));
      scheme_radios_.push_back(radio.get());
      scheme_builder.add(std::move(radio));
    }
    scheme_builder.add_glue();

    auto darks =
        std::make_unique<layout::GroupView>(layout::Orientation::horizontal);
    layout::builder::Group<> dark_builder(darks.get());
    dark_builder.add(std::make_unique<widgets::Label>(
        "", LIBNGUI_TRANSLATE("Dark colors:")));
    struct DarkChoice {
      const char* name;
      const char* label;
      DarkColors dark_colors;
    };
    const auto dark_choices = std::to_array<DarkChoice>(
        {{.name = "designed_radio",
          .label = LIBNGUI_TRANSLATE("Designed"),
          .dark_colors = DarkColors::designed},
         {.name = "inverted_radio",
          .label = LIBNGUI_TRANSLATE("Inverted from light"),
          .dark_colors = DarkColors::inverted}});
    for (const auto& [name, label, dark_colors] : dark_choices) {
      // handled by every window: msg_dark_colors
      auto message = std::make_unique<Message>(msg_dark_colors);
      (void)message->add_int32("dark_colors",
                               static_cast<std::int32_t>(dark_colors));
      auto radio = std::make_unique<widgets::RadioButton>(name, label,
                                                          std::move(message));
      dark_radios_.push_back(radio.get());
      dark_builder.add(std::move(radio));
    }
    dark_builder.add_glue();

    auto accents =
        std::make_unique<layout::GroupView>(layout::Orientation::horizontal);
    auto system = std::make_unique<widgets::RadioButton>(
        "system_accent", LIBNGUI_TRANSLATE("The system's"),
        std::make_unique<Message>(msg_accent_system));
    system_accent_ = system.get();
    auto look = std::make_unique<widgets::RadioButton>(
        "look_accent", LIBNGUI_TRANSLATE("The look's"),
        std::make_unique<Message>(msg_accent_look));
    look_accent_ = look.get();
    auto fixed = std::make_unique<widgets::RadioButton>(
        "fixed_accent", LIBNGUI_TRANSLATE("Fixed:"),
        std::make_unique<Message>(msg_accent_fixed));
    fixed_accent_ = fixed.get();
    auto colors = std::make_unique<widgets::OptionPopUp>(
        "fixed_color", "", std::make_unique<Message>(msg_fixed_color));
    for (std::int32_t index = 0; const FixedAccent& each : fixed_accents) {
      (void)colors->add_option(LIBNGUI_TRANSLATE_NOCOLLECT(each.name), index++);
    }
    // without a label its menu field needs the name for screen readers
    colors->menu_field()->set_accessible_name(
        LIBNGUI_TRANSLATE("Fixed accent color"));
    fixed_color_ = colors.get();
    auto own = std::make_unique<widgets::RadioButton>(
        "own_accent", LIBNGUI_TRANSLATE("Own:"),
        std::make_unique<Message>(msg_accent_own));
    own_accent_ = own.get();
    auto well = std::make_unique<widgets::ColorWell>(
        "accent", std::make_unique<Message>(msg_accent_color));
    // version 1 of the language has no color literals (S8)
    well->set_color(gfx::Color::from_rgba8(232, 110, 20));
    well->set_accessible_name(LIBNGUI_TRANSLATE("Accent color"));
    accent_well_ = well.get();
    layout::builder::Group<>(accents.get())
        .add(std::move(system))
        .add(std::move(look))
        .add(std::move(fixed))
        .add(std::move(colors))
        .add(std::move(own))
        .add(std::move(well))
        .add_glue();

    auto group =
        std::make_unique<layout::GroupView>(layout::Orientation::vertical);
    layout::builder::Group<>(group.get())
        .set_insets(layout::use_item_insets)
        .add(std::move(schemes))
        .add(std::move(darks))
        .add(std::make_unique<widgets::Label>(
            "", LIBNGUI_TRANSLATE("Accent color:")))
        .add(std::move(accents));
    auto box = std::make_unique<widgets::GroupBox>("colors_box");
    box->set_label(LIBNGUI_TRANSLATE("Colors"));
    box->add_child(std::move(group));
    return box;
  }

  // Swatches of the palette's main roles, with their names.
  static std::unique_ptr<View> make_palette() {
    const auto roles = std::to_array<std::pair<look::ColorRole, const char*>>(
        {{look::ColorRole::panel_background, "panel_background"},
         {look::ColorRole::panel_text, "panel_text"},
         {look::ColorRole::document_background, "document_background"},
         {look::ColorRole::document_text, "document_text"},
         {look::ColorRole::control_background, "control_background"},
         {look::ColorRole::control_border, "control_border"},
         {look::ColorRole::control_highlight, "control_highlight"},
         {look::ColorRole::control_mark, "control_mark"},
         {look::ColorRole::menu_selected_background,
          "menu_selected_background"},
         {look::ColorRole::list_selected_background,
          "list_selected_background"},
         {look::ColorRole::status_bar, "status_bar"},
         {look::ColorRole::keyboard_navigation, "keyboard_navigation"},
         {look::ColorRole::success, "success"},
         {look::ColorRole::failure, "failure"}});
    auto grid = std::make_unique<layout::GridView>("palette");
    layout::builder::Grid<> builder(grid.get());
    builder.set_insets(layout::use_item_insets);
    std::int32_t index = 0;
    for (const auto& [role, name] : roles) {
      const std::int32_t column = (index % 2) * 2;
      const std::int32_t row = index / 2;
      builder.add(std::make_unique<Swatch>(role), column, row);
      builder.add(std::make_unique<widgets::Label>("", name), column + 1, row);
      index++;
    }
    auto box = std::make_unique<widgets::GroupBox>("palette_box");
    box->set_label(LIBNGUI_TRANSLATE("The palette of this window"));
    box->add_child(std::move(grid));
    return box;
  }

  // The registered looks the backend can draw, into the list.
  void fill_looks() {
    looks_->make_empty();
    ids_.clear();
    for (const look::LookInfo& info :
         look::LookRegistry::get_default().available()) {
      looks_->add_item(std::make_unique<widgets::StringItem>(
          std::format("{}  ({})", info.display_name, info.id)));
      ids_.emplace_back(info.id);
    }
    describe_look();
  }

  // The id of the selected look; empty if none is selected.
  [[nodiscard]] std::string selected_look() const {
    const std::int32_t index = looks_->current_selection();
    if (index < 0 || static_cast<std::size_t>(index) >= ids_.size()) {
      return {};
    }
    return ids_[static_cast<std::size_t>(index)];
  }

  // What the selected look is, below the list.
  void describe_look() {
    const std::string id = selected_look();
    if (id.empty()) {
      look_info_->set_text(LIBNGUI_TRANSLATE("Select a look."));
      return;
    }
    const look::LookRegistry& registry = look::LookRegistry::get_default();
    const auto found = registry.find(id, registry.backend_caps());
    if (!found.has_value()) {
      look_info_->set_text(found.error().message);
      return;
    }
    const look::LookInfo info = (*found)->info();
    const auto current = registry.current();
    const bool is_current = current != nullptr && current->info().id == id;
    look_info_->set_text(std::format(
        "{} {}, {} {}, {}{}", LIBNGUI_TRANSLATE("version"), info.version,
        LIBNGUI_TRANSLATE("level"), level_text(info.required),
        info.fonts.plain.family.empty()
            ? LIBNGUI_TRANSLATE("the text system's fonts")
            : std::string(info.fonts.plain.family),
        is_current ? LIBNGUI_TRANSLATE(", current") : ""));
  }

  // \a id for every window.
  void use_for_all(const std::string& id) {
    if (auto made = look::LookRegistry::get_default().set_current(id);
        !made.has_value()) {
      set_status(made.error().message);
      return;
    }
    set_status(LIBNGUI_TRANSLATE("Every window shows the look ") + id);
  }

  // \a id for this window only, as for a preview.
  void use_for_window(const std::string& id) {
    if (auto made = set_control_look(id); !made.has_value()) {
      set_status(made.error().message);
      return;
    }
    set_status(LIBNGUI_TRANSLATE("Only this window shows the look ") + id);
  }

  // The file panel, to choose the plugin's file.
  void browse() {
    if (panel_ == nullptr) {
      // in the platform's choice of folder
      panel_ = std::make_unique<widgets::FilePanel>(
          widgets::FilePanelMode::open, Messenger(this), std::string_view(),
          widgets::NodeFlavors{}, false,
          std::make_unique<Message>(msg_browsed));
      panel_->set_title(LIBNGUI_TRANSLATE("Choose a look plugin"));
      panel_->add_filter(LIBNGUI_TRANSLATE("Look plugins"), "so;dll;dylib");
      panel_->add_filter(LIBNGUI_TRANSLATE("All files"), "*");
    }
    if (auto shown = panel_->show(); !shown.has_value()) {
      set_status(shown.error().message);
    }
  }

  // Loads the plugin in the field and makes its look the application's.
  void load() {
    const std::string text(plugin_file_->text());
    if (text.empty()) {
      set_status(LIBNGUI_TRANSLATE("Type a plugin's path or browse for it."));
      return;
    }
    const std::filesystem::path file(std::u8string(text.begin(), text.end()));
    if (auto loaded = load_look_plugin(file); loaded.has_value()) {
      set_status(LIBNGUI_TRANSLATE("Loaded; every window shows the look ") +
                 *loaded);
    } else {
      set_status(LIBNGUI_TRANSLATE("Not loaded: ") + loaded.error().message);
    }
  }

  // The index into fixed_accents of the pop-up's choice.
  [[nodiscard]] std::size_t fixed_index() const {
    const std::int32_t value = fixed_color_->value();
    return value >= 0 && static_cast<std::size_t>(value) < fixed_accents.size()
               ? static_cast<std::size_t>(value)
               : 0;
  }

  // Tells every window that a color setting changed, which may leave the
  // colors as they are (msg_colors_chosen).
  static void colors_chosen() {
    (void)app_messenger().send_message(msg_colors_chosen);
  }

  // The radio buttons of the application's color scheme, dark colors and
  // accent on, and the fixed color or the own one shown.
  void mark_color_radios() {
    const auto mark = [](const std::vector<widgets::RadioButton*>& radios,
                         const char* field, std::int32_t value) {
      for (widgets::RadioButton* radio : radios) {
        const Message* message = radio->message();
        if (message != nullptr && message->get_int32(field, -1) == value) {
          radio->set_value(widgets::control_on);
        }
      }
    };
    mark(scheme_radios_, "scheme",
         static_cast<std::int32_t>(Application::color_scheme()));
    mark(dark_radios_, "dark_colors",
         static_cast<std::int32_t>(Application::dark_colors()));
    switch (Application::accent_color()) {
      case AccentColor::system:
        system_accent_->set_value(widgets::control_on);
        break;
      case AccentColor::look:
        look_accent_->set_value(widgets::control_on);
        break;
      case AccentColor::custom:
        if (const std::int32_t fixed = current_fixed_accent(); fixed >= 0) {
          fixed_color_->set_value(fixed);
          fixed_accent_->set_value(widgets::control_on);
        } else {
          accent_well_->set_color(Application::custom_accent_color());
          own_accent_->set_value(widgets::control_on);
        }
        break;
    }
  }

  widgets::ListView* looks_ = nullptr;
  widgets::Label* look_info_ = nullptr;
  widgets::TextField* plugin_file_ = nullptr;
  widgets::RadioButton* system_accent_ = nullptr;
  widgets::RadioButton* look_accent_ = nullptr;
  widgets::RadioButton* fixed_accent_ = nullptr;
  widgets::OptionPopUp* fixed_color_ = nullptr;
  widgets::RadioButton* own_accent_ = nullptr;
  widgets::ColorWell* accent_well_ = nullptr;
  std::vector<widgets::RadioButton*> scheme_radios_;
  std::vector<widgets::RadioButton*> dark_radios_;
  std::vector<std::string> ids_;
  std::unique_ptr<widgets::FilePanel> panel_;
};

}  // namespace

std::unique_ptr<ShowcaseWindow> make_looks_window(gfx::Rect frame) {
  return std::make_unique<LooksWindow>(frame);
}

}  // namespace ngui_showcase_app
