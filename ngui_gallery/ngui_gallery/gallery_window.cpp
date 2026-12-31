// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

// The window is a file browser, the kind of window that needs most of the
// controls at once: a menu bar, a toolbar, a sidebar of places, a table of
// files and an inspector with tabs of buttons, check boxes, radio buttons, a
// switch, a slider, a spinner, a color well and pop-up menus. Nothing in it
// touches a file: the files are made up, the controls only show themselves.

#include <ngui_gallery/gallery_window.hpp>

#include <ngui_gallery/gallery_views.hpp>

#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/icon.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/handler.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/grid_view.hpp>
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
#include <libngui/widgets/button.hpp>
#include <libngui/widgets/check_box.hpp>
#include <libngui/widgets/color_well.hpp>
#include <libngui/widgets/column_list_view.hpp>
#include <libngui/widgets/column_types.hpp>
#include <libngui/widgets/control.hpp>
#include <libngui/widgets/group_box.hpp>
#include <libngui/widgets/label.hpp>
#include <libngui/widgets/list_view.hpp>
#include <libngui/widgets/menu_bar.hpp>
#include <libngui/widgets/menu_field.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/widgets/option_pop_up.hpp>
#include <libngui/widgets/outline_list_view.hpp>
#include <libngui/widgets/pop_up_menu.hpp>
#include <libngui/widgets/radio_button.hpp>
#include <libngui/widgets/scroll_view.hpp>
#include <libngui/widgets/separator.hpp>
#include <libngui/widgets/slider.hpp>
#include <libngui/widgets/spinner.hpp>
#include <libngui/widgets/status_bar.hpp>
#include <libngui/widgets/string_item.hpp>
#include <libngui/widgets/switch.hpp>
#include <libngui/widgets/tab_view.hpp>
#include <libngui/widgets/text_field.hpp>
#include <libngui/widgets/text_view.hpp>
#include <libngui/window.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

// The context of this file's texts, for LIBNGUI_TRANSLATE().
constexpr const char* translation_context = "Gallery";

namespace ngui_gallery_app {

namespace {

using namespace ngui;

constexpr std::uint32_t msg_look = four_char_code("GLOK");
constexpr std::uint32_t msg_colors = four_char_code("GCLR");
constexpr std::uint32_t msg_accent = four_char_code("GACC");
constexpr std::uint32_t msg_own_accent = four_char_code("GOWN");
constexpr std::uint32_t msg_file_chosen = four_char_code("GFIL");
constexpr std::uint32_t msg_about = four_char_code("GABT");
constexpr std::uint32_t msg_sounds = four_char_code("GSND");
constexpr std::uint32_t msg_larger = four_char_code("GLRG");
constexpr std::uint32_t msg_smaller = four_char_code("GSML");
constexpr std::uint32_t msg_normal_size = four_char_code("GNRM");
// "Apply", which applies nothing but can be heard.
constexpr std::uint32_t msg_applied = four_char_code("GAPL");
// The menu items and controls that only show themselves.
constexpr std::uint32_t msg_shown = four_char_code("GSHW");

// How much View > Larger and View > Smaller change the interface's scale.
constexpr float ui_scale_step = 0.25F;

// The options of the toolbar's "Colors:": the color scheme, and for a dark one
// whether its colors are the look's dark ones, made by hand, or computed from
// its light ones (DarkColors, ADR-159).
enum class ColorsOption : std::uint8_t {
  light,
  dark,
  dark_inverted,
  system,
  system_inverted
};

// The options of the toolbar's "Accent:" before the fixed colors: the
// system's (only while the colors follow the system), the look's, and the
// color of the well beside it. The fixed colors follow, from
// first_fixed_accent_option on.
constexpr std::int32_t system_accent_option = 0;
constexpr std::int32_t look_accent_option = 1;
constexpr std::int32_t own_accent_option = 2;
constexpr std::int32_t first_fixed_accent_option = 3;

// The fixed accent colors of "Accent:", each the application's own
// (AccentColor::custom).
struct FixedAccent {
  const char* name;
  gfx::Color color;
};
constexpr auto fixed_accents = std::to_array<FixedAccent>({
    {.name = LIBNGUI_TRANSLATE_MARK("Blue"),
     .color = gfx::Color::from_rgba8(0x2F, 0x6F, 0xDE)},
    {.name = LIBNGUI_TRANSLATE_MARK("Purple"),
     .color = gfx::Color::from_rgba8(0x8E, 0x4E, 0xC6)},
    {.name = LIBNGUI_TRANSLATE_MARK("Pink"),
     .color = gfx::Color::from_rgba8(0xD6, 0x40, 0x9F)},
    {.name = LIBNGUI_TRANSLATE_MARK("Red"),
     .color = gfx::Color::from_rgba8(0xD9, 0x3F, 0x3F)},
    {.name = LIBNGUI_TRANSLATE_MARK("Orange"),
     .color = gfx::Color::from_rgba8(0xE8, 0x79, 0x0F)},
    {.name = LIBNGUI_TRANSLATE_MARK("Yellow"),
     .color = gfx::Color::from_rgba8(0xE0, 0xB0, 0x00)},
    {.name = LIBNGUI_TRANSLATE_MARK("Green"),
     .color = gfx::Color::from_rgba8(0x3A, 0x9E, 0x4A)},
    {.name = LIBNGUI_TRANSLATE_MARK("Graphite"),
     .color = gfx::Color::from_rgba8(0x7D, 0x7F, 0x86)},
});

// The content of a screenshot, in logical pixels; higher in a look whose
// controls need more.
constexpr gfx::Size screenshot_size{1260, 670};
// The row of the table: high enough for an icon.
constexpr float row_height = 22;
// The icons in the lists.
constexpr gfx::Size small_icon{16, 16};

// A file of the made-up folder.
struct File {
  const char* name;
  const char* icon;    // Haiku's icon
  std::uint64_t size;  // 0: a folder, without one
  const char* modified;
  const char* kind;
  std::int32_t synced;  // percent
};

constexpr auto folder = std::to_array<File>({
    {.name = "libngui",
     .icon = "Folder_development",
     .size = 0,
     .modified = LIBNGUI_TRANSLATE_MARK("Today, 09:41"),
     .kind = LIBNGUI_TRANSLATE_MARK("Folder"),
     .synced = 100},
    {.name = "docs",
     .icon = "Folder_generic",
     .size = 0,
     .modified = LIBNGUI_TRANSLATE_MARK("Today, 09:12"),
     .kind = LIBNGUI_TRANSLATE_MARK("Folder"),
     .synced = 100},
    {.name = "ngui_gallery",
     .icon = "Folder_apps",
     .size = 0,
     .modified = LIBNGUI_TRANSLATE_MARK("Today, 09:40"),
     .kind = LIBNGUI_TRANSLATE_MARK("Folder"),
     .synced = 64},
    {.name = "ngui_replay",
     .icon = "Folder_apps",
     .size = 0,
     .modified = LIBNGUI_TRANSLATE_MARK("Yesterday, 18:02"),
     .kind = LIBNGUI_TRANSLATE_MARK("Folder"),
     .synced = 100},
    {.name = "ngui_demo",
     .icon = "Folder_apps",
     .size = 0,
     .modified = LIBNGUI_TRANSLATE_MARK("14 Dec 2026, 11:20"),
     .kind = LIBNGUI_TRANSLATE_MARK("Folder"),
     .synced = 100},
    {.name = "ngui_hey",
     .icon = "Folder_apps",
     .size = 0,
     .modified = LIBNGUI_TRANSLATE_MARK("10 Dec 2026, 15:05"),
     .kind = LIBNGUI_TRANSLATE_MARK("Folder"),
     .synced = 100},
    {.name = "vcpkg-ports",
     .icon = "Folder_config",
     .size = 0,
     .modified = LIBNGUI_TRANSLATE_MARK("2 Dec 2026, 16:45"),
     .kind = LIBNGUI_TRANSLATE_MARK("Folder"),
     .synced = 100},
    {.name = "CMakeLists.txt",
     .icon = "File_SourceCode",
     .size = 2'216,
     .modified = LIBNGUI_TRANSLATE_MARK("Today, 09:38"),
     .kind = LIBNGUI_TRANSLATE_MARK("CMake script"),
     .synced = 100},
    {.name = "CMakePresets.json",
     .icon = "File_Text",
     .size = 9'874,
     .modified = LIBNGUI_TRANSLATE_MARK("12 Dec 2026, 08:15"),
     .kind = LIBNGUI_TRANSLATE_MARK("JSON document"),
     .synced = 100},
    {.name = "CONVENTION.md",
     .icon = "File_Text",
     .size = 65'410,
     .modified = LIBNGUI_TRANSLATE_MARK("Yesterday, 21:30"),
     .kind = LIBNGUI_TRANSLATE_MARK("Markdown document"),
     .synced = 100},
    {.name = "README.md",
     .icon = "File_Text",
     .size = 18'842,
     .modified = LIBNGUI_TRANSLATE_MARK("Today, 09:41"),
     .kind = LIBNGUI_TRANSLATE_MARK("Markdown document"),
     .synced = 100},
    {.name = "LICENSE",
     .icon = "File_Text",
     .size = 1'077,
     .modified = LIBNGUI_TRANSLATE_MARK("3 Jan 2026, 10:00"),
     .kind = LIBNGUI_TRANSLATE_MARK("Plain text"),
     .synced = 100},
    {.name = "logo.svg",
     .icon = "File_Image_2",
     .size = 6'113,
     .modified = LIBNGUI_TRANSLATE_MARK("30 Nov 2026, 14:02"),
     .kind = LIBNGUI_TRANSLATE_MARK("SVG image"),
     .synced = 100},
    {.name = "screenshot.png",
     .icon = "File_Image_1",
     .size = 412'668,
     .modified = LIBNGUI_TRANSLATE_MARK("Today, 09:39"),
     .kind = LIBNGUI_TRANSLATE_MARK("PNG image"),
     .synced = 28},
    {.name = "specification.pdf",
     .icon = "File_PDF",
     .size = 2'841'120,
     .modified = LIBNGUI_TRANSLATE_MARK("9 Dec 2026, 17:55"),
     .kind = LIBNGUI_TRANSLATE_MARK("PDF document"),
     .synced = 100},
    {.name = "talk.mp4",
     .icon = "File_Video",
     .size = 186'204'512,
     .modified = LIBNGUI_TRANSLATE_MARK("1 Dec 2026, 19:30"),
     .kind = LIBNGUI_TRANSLATE_MARK("MPEG-4 video"),
     .synced = 45},
    {.name = "jingle.ogg",
     .icon = "File_Audio",
     .size = 921'344,
     .modified = LIBNGUI_TRANSLATE_MARK("29 Nov 2026, 22:10"),
     .kind = LIBNGUI_TRANSLATE_MARK("Ogg audio"),
     .synced = 100},
    {.name = "newgui-0.1.0.tar.xz",
     .icon = "File_Archive_XZ",
     .size = 3'402'761,
     .modified = LIBNGUI_TRANSLATE_MARK("28 Nov 2026, 12:00"),
     .kind = LIBNGUI_TRANSLATE_MARK("XZ archive"),
     .synced = 100},
});
// The file the window opens with chosen.
constexpr std::string_view first_choice = "README.md";

// The file named \a name of the folder; nullptr if there is none.
const File* find_file(std::string_view name) {
  for (const File& file : folder) {
    if (name == file.name) {
      return &file;
    }
  }
  return nullptr;
}

// A size as a person reads it, as SizeColumn shows it.
std::string readable_size(std::uint64_t size) {
  constexpr auto units = std::to_array<const char*>({"KiB", "MiB", "GiB"});
  if (size < 1024) {
    return std::format("{} {}", size, LIBNGUI_TRANSLATE("bytes"));
  }
  auto value = static_cast<double>(size) / 1024.0;
  std::size_t unit = 0;
  while (value >= 1024.0 && unit + 1 < units.size()) {
    value /= 1024.0;
    unit++;
  }
  return std::format("{:.1f} {}", value, units.at(unit));
}

// The text \a text, named \a name, in the left column of a form.
std::unique_ptr<widgets::Label> form_label(std::string_view name,
                                           std::string_view text) {
  return std::make_unique<widgets::Label>(name, text);
}

// \a views side by side.
template <typename... Views>
std::unique_ptr<View> row_of(std::unique_ptr<Views>... views) {
  auto row =
      std::make_unique<layout::GroupView>(layout::Orientation::horizontal);
  layout::builder::Group<> builder(row.get());
  (builder.add(std::move(views)), ...);
  builder.add_glue();
  return row;
}

// \a buttons at the right.
template <typename... Buttons>
std::unique_ptr<View> buttons_row(std::unique_ptr<Buttons>... buttons) {
  auto row =
      std::make_unique<layout::GroupView>(layout::Orientation::horizontal);
  layout::builder::Group<> builder(row.get());
  builder.add_glue();
  (builder.add(std::move(buttons)), ...);
  return row;
}

// The menus: most items only show themselves.
std::unique_ptr<widgets::MenuBar> make_menu_bar() {
  auto menu_bar = std::make_unique<widgets::MenuBar>("menu_bar");
  layout::builder::Menu<>(menu_bar.get())
      .add_menu(LIBNGUI_TRANSLATE("File"))
      .add_item(LIBNGUI_TRANSLATE("New window"), msg_shown, 'N')
      .add_item(LIBNGUI_TRANSLATE("Open"), msg_shown, 'O')
      .add_separator()
      .add_item(LIBNGUI_TRANSLATE("Close window"), msg_quit_requested, 'W')
      .end()
      .add_menu(LIBNGUI_TRANSLATE("Edit"))
      .add_item(LIBNGUI_TRANSLATE("Cut"), msg_cut, 'X')
      .add_item(LIBNGUI_TRANSLATE("Copy"), msg_copy, 'C')
      .add_item(LIBNGUI_TRANSLATE("Paste"), msg_paste, 'V')
      .add_separator()
      .add_item(LIBNGUI_TRANSLATE("Select all"), msg_select_all, 'A')
      .end()
      .add_menu(LIBNGUI_TRANSLATE("View"))
      .add_item(LIBNGUI_TRANSLATE("As list"), msg_shown)
      .set_marked(true)
      .add_item(LIBNGUI_TRANSLATE("As icons"), msg_shown)
      .add_separator()
      .add_item(LIBNGUI_TRANSLATE("Show hidden files"), msg_shown)
      .add_separator()
      .add_item(LIBNGUI_TRANSLATE("Larger"), msg_larger, '+')
      .add_item(LIBNGUI_TRANSLATE("Smaller"), msg_smaller, '-')
      .add_item(LIBNGUI_TRANSLATE("Normal size"), msg_normal_size, '0')
      .add_separator()
      .add_item(LIBNGUI_TRANSLATE("Sounds"), msg_sounds)
      .end()
      .add_menu(LIBNGUI_TRANSLATE("Go"))
      .add_item(LIBNGUI_TRANSLATE("Back"), msg_shown)
      .add_item(LIBNGUI_TRANSLATE("Forward"), msg_shown)
      .set_enabled(false)
      .add_item(LIBNGUI_TRANSLATE("Up"), msg_shown)
      .end()
      .add_menu(LIBNGUI_TRANSLATE("Help"))
      .add_item(LIBNGUI_TRANSLATE("About NewGUI Gallery"), msg_about)
      .end();
  // The builder names a menu after its label; the menus get the names that
  // scripting addresses, and their items keep the labels.
  const auto names = std::to_array<std::string_view>(
      {"file_menu", "edit_menu", "view_menu", "go_menu", "help_menu"});
  for (std::size_t index = 0; index < names.size(); ++index) {
    if (widgets::Menu* menu =
            menu_bar->submenu_at(static_cast<std::int32_t>(index))) {
      menu->set_name(names.at(index));
    }
  }
  return menu_bar;
}

// The inspector's first page: the file's name, place and comment.
std::unique_ptr<View> make_general_page() {
  auto name = std::make_unique<widgets::TextField>(
      "name_field", LIBNGUI_TRANSLATE("Name:"), first_choice,
      std::make_unique<Message>(msg_shown));
  auto place = std::make_unique<widgets::TextField>(
      "location_field", LIBNGUI_TRANSLATE("Location:"), "~/Projects/NewGUI",
      std::make_unique<Message>(msg_shown));
  place->set_enabled(false);
  auto comment = std::make_unique<widgets::TextView>("comment_view");
  // the label beside it names it for assistive technology
  comment->set_accessible_name(LIBNGUI_TRANSLATE("Comment:"));
  comment->set_text(LIBNGUI_TRANSLATE(
      "The first thing people read about NewGUI: what it is, how to build "
      "it and where the documents are."));
  auto comment_scroll = std::make_unique<widgets::ScrollView>(
      "", std::move(comment), ViewFlags{}, false, true);

  auto page = std::make_unique<layout::GridView>("general_page");
  layout::builder::Grid<>(page.get())
      .set_insets(layout::use_window_insets)
      .add_text_control(std::move(name), 0, 0)
      .add_text_control(std::move(place), 0, 1)
      .add(form_label("comment_label", LIBNGUI_TRANSLATE("Comment:")), 0, 2)
      .add(std::move(comment_scroll), 1, 2)
      .add_glue(0, 3, 2);
  return page;
}

// The inspector's page that shows most controls at once.
std::unique_ptr<View> make_appearance_page() {
  auto sort = std::make_unique<widgets::PopUpMenu>("sort_menu");
  for (const char* column :
       {LIBNGUI_TRANSLATE("Name"), LIBNGUI_TRANSLATE("Size"),
        LIBNGUI_TRANSLATE("Modified"), LIBNGUI_TRANSLATE("Kind")}) {
    sort->add_item(std::make_unique<widgets::MenuItem>(
        column, std::make_unique<Message>(msg_shown)));
  }
  sort->item_at(0)->set_marked(true);
  auto sort_field = std::make_unique<widgets::MenuField>(
      "sort_field", LIBNGUI_TRANSLATE("Sort by:"), std::move(sort));

  auto as_list = std::make_unique<widgets::RadioButton>(
      "as_list_button", LIBNGUI_TRANSLATE("List"),
      std::make_unique<Message>(msg_shown));
  as_list->set_value(widgets::control_on);
  auto as_icons = std::make_unique<widgets::RadioButton>(
      "as_icons_button", LIBNGUI_TRANSLATE("Icons"),
      std::make_unique<Message>(msg_shown));

  auto icon_size = std::make_unique<widgets::Slider>(
      "icon_size_slider", "", std::make_unique<Message>(msg_shown), 16, 64,
      layout::Orientation::horizontal);
  icon_size->set_value(32);
  icon_size->set_accessible_name(LIBNGUI_TRANSLATE("Icon size:"));
  icon_size->set_hash_marks(HashMarkLocation::bottom_or_right);
  icon_size->set_hash_mark_count(7);
  icon_size->set_limit_labels(LIBNGUI_TRANSLATE("Small"),
                              LIBNGUI_TRANSLATE("Large"));

  auto label_color = std::make_unique<widgets::ColorWell>(
      "label_color_well", std::make_unique<Message>(msg_shown),
      look::ColorWellStyle::expanded);
  label_color->set_accessible_name(LIBNGUI_TRANSLATE("Label color:"));
  label_color->set_color(gfx::Color::from_rgba8(0xE8, 0x8A, 0x1A, 0xFF));

  auto lines = std::make_unique<widgets::Spinner>(
      "preview_lines_spinner", "", std::make_unique<Message>(msg_shown));
  lines->set_range(0, 20);
  lines->set_value(3);
  lines->set_accessible_name(LIBNGUI_TRANSLATE("Preview lines:"));

  // which columns the table shows
  auto columns =
      std::make_unique<layout::GridView>(layout::use_default_spacing, 0.0F);
  layout::builder::Grid<> column_grid(columns.get());
  column_grid.set_insets(layout::use_item_insets);
  std::int32_t place = 0;
  for (const auto& [name, label] :
       std::to_array<std::pair<const char*, const char*>>(
           {{"size_check", LIBNGUI_TRANSLATE("Size")},
            {"modified_check", LIBNGUI_TRANSLATE("Modified")},
            {"kind_check", LIBNGUI_TRANSLATE("Kind")},
            {"synced_check", LIBNGUI_TRANSLATE("Synced")}})) {
    auto check = std::make_unique<widgets::CheckBox>(
        name, label, std::make_unique<Message>(msg_shown));
    check->set_value(widgets::control_on);
    column_grid.add(std::move(check), place % 2, place / 2);
    place++;
  }
  auto columns_box = std::make_unique<widgets::GroupBox>("columns_box");
  columns_box->set_label(LIBNGUI_TRANSLATE("Columns"));
  columns_box->add_child(std::move(columns));

  auto hidden = std::make_unique<widgets::CheckBox>(
      "hidden_check", LIBNGUI_TRANSLATE("Show hidden files"),
      std::make_unique<Message>(msg_shown));
  auto extensions = std::make_unique<widgets::CheckBox>(
      "extensions_check", LIBNGUI_TRANSLATE("Show extensions of some files"),
      std::make_unique<Message>(msg_shown));
  extensions->set_value(widgets::control_partially_on);
  auto sync = std::make_unique<widgets::Switch>(
      "sync_switch", LIBNGUI_TRANSLATE("Sync automatically"),
      std::make_unique<Message>(msg_shown));
  sync->set_value(widgets::control_on);

  auto revert = std::make_unique<widgets::Button>(
      "revert_button", LIBNGUI_TRANSLATE("Revert"),
      std::make_unique<Message>(msg_shown));
  revert->set_enabled(false);
  auto apply = std::make_unique<widgets::Button>(
      "apply_button", LIBNGUI_TRANSLATE("Apply"),
      std::make_unique<Message>(msg_applied));
  widgets::Button* apply_button = apply.get();

  // the settings with a label in a form, the switches under it
  auto form = std::make_unique<layout::GridView>();
  layout::builder::Grid<>(form.get())
      .add_menu_field(std::move(sort_field), 0, 0)
      .add(form_label("view_as_label", LIBNGUI_TRANSLATE("View as:")), 0, 1)
      .add(row_of(std::move(as_list), std::move(as_icons)), 1, 1)
      .add(form_label("icon_size_label", LIBNGUI_TRANSLATE("Icon size:")), 0, 2)
      .add(std::move(icon_size), 1, 2)
      .add(form_label("label_color_label", LIBNGUI_TRANSLATE("Label color:")),
           0, 3)
      .add(row_of(std::move(label_color)), 1, 3)
      .add(form_label("preview_lines_label",
                      LIBNGUI_TRANSLATE("Preview lines:")),
           0, 4)
      .add(row_of(std::move(lines)), 1, 4)
      .set_column_weight(1, 1.0F);
  auto page = std::make_unique<layout::GroupView>(
      "appearance_page", layout::Orientation::vertical);
  layout::builder::Group<>(page.get())
      .set_insets(layout::use_window_insets)
      .add(std::move(form))
      .add(std::move(columns_box))
      .add(std::move(hidden))
      .add(std::move(extensions))
      .add(std::move(sync))
      .add_glue()
      .add(buttons_row(std::move(revert), std::move(apply)));
  // Enter applies; the default button once it is in the window. The analyzer
  // loses the button on its way into the row, which owns it.
  // NOLINTNEXTLINE(clang-analyzer-cplusplus.NewDelete)
  apply_button->make_default(true);
  return page;
}

// The inspector's last page.
std::unique_ptr<View> make_sharing_page() {
  auto share = std::make_unique<widgets::CheckBox>(
      "share_check", LIBNGUI_TRANSLATE("Share in the local network"),
      std::make_unique<Message>(msg_shown));
  share->set_value(widgets::control_on);
  auto read_only = std::make_unique<widgets::RadioButton>(
      "read_only_button", LIBNGUI_TRANSLATE("Read only"),
      std::make_unique<Message>(msg_shown));
  read_only->set_value(widgets::control_on);
  auto read_write = std::make_unique<widgets::RadioButton>(
      "read_write_button", LIBNGUI_TRANSLATE("Read and write"),
      std::make_unique<Message>(msg_shown));
  auto shared_as = std::make_unique<widgets::TextField>(
      "shared_as_field", LIBNGUI_TRANSLATE("Shared as:"), "NewGUI",
      std::make_unique<Message>(msg_shown));

  auto page =
      std::make_unique<layout::GroupView>(layout::Orientation::vertical);
  page->set_name("sharing_page");
  layout::builder::Group<>(page.get())
      .set_insets(layout::use_window_insets)
      .add(std::move(share))
      .add(std::move(read_only))
      .add(std::move(read_write))
      .add(std::move(shared_as))
      .add_glue();
  return page;
}

}  // namespace

GalleryWindow::GalleryWindow(gfx::Rect frame, Presentation presentation)
    : Window(frame, LIBNGUI_TRANSLATE("NewGUI Gallery"), WindowLook::titled,
             presentation == Presentation::window
                 ? WindowFlag::quit_on_window_close |
                       WindowFlag::auto_update_size_limits
                 : WindowFlags(WindowFlag::not_resizable)) {
  auto content =
      std::make_unique<layout::GroupView>(layout::Orientation::vertical, 0.0F);
  auto panes =
      std::make_unique<layout::SplitView>(layout::Orientation::horizontal);
  layout::builder::Split<>(panes.get())
      .add(make_sidebar(), 0.0F)
      .add(make_files(), 1.0F)
      .add(make_inspector(), 0.0F);
  auto status = std::make_unique<widgets::Label>("status_label", "");
  status->set_explicit_max_size({layout::size_unlimited, layout::size_unset});
  status_ = status.get();
  // A view, not a nested layout (add_group()): gallery_window.ngui writes a
  // VGroup here, and the tree has to be the same.
  auto main_area =
      std::make_unique<layout::GroupView>(layout::Orientation::vertical);
  layout::builder::Group<>(main_area.get())
      .set_insets(layout::use_half_item_insets)
      .add(std::move(panes), 1.0F)
      .add(std::move(status));
  // View > Larger also where + needs the Shift key, as on a US keyboard
  add_shortcut('+', Modifier::shift, std::make_unique<Message>(msg_larger));
  add_shortcut('=', {}, std::make_unique<Message>(msg_larger));
  add_shortcut('=', Modifier::shift, std::make_unique<Message>(msg_larger));
  auto menu_bar = make_menu_bar();
  sounds_item_ = menu_bar->find_item(msg_sounds);
  layout::builder::Group<>(content.get())
      .add(std::move(menu_bar))
      .add(make_toolbar())
      .add(
          std::make_unique<widgets::Separator>(layout::Orientation::horizontal))
      .add(std::move(main_area), 1.0F);

  if (presentation == Presentation::window) {
    layout::builder::Group<>(this, layout::Orientation::vertical, 0)
        .add(std::move(content));
  } else {
    content->set_explicit_size(
        {screenshot_size.w,
         std::max(screenshot_size.h, content->min_size().h)});
    auto desktop = std::make_unique<DesktopFrame>(
        LIBNGUI_TRANSLATE("NewGUI Gallery"), look());
    desktop_ = desktop.get();
    layout::builder::Group<>(desktop.get()).add(std::move(content));
    layout::builder::Group<>(this, layout::Orientation::vertical, 0)
        .add(std::move(desktop));
    const gfx::Size size = root_view()->preferred_size();
    resize_to(size.w, size.h);
  }
  sound::assign(msg_applied, sound::Cue::done);
  show_sounds();
  show_look_and_colors();
  show_selection();
  files_->make_focus(true);
}

GalleryWindow::~GalleryWindow() = default;

void GalleryWindow::message_received(Message* message) {
  switch (message->what) {
    case msg_look: {
      const std::int32_t index = message->get_int32("be:value", -1);
      if (index >= 0 && static_cast<std::size_t>(index) < looks_.size()) {
        (void)look::LookRegistry::get_default().set_current(
            looks_.at(static_cast<std::size_t>(index)));
      }
      return;
    }
    case msg_colors: {
      const auto option =
          static_cast<ColorsOption>(message->get_int32("be:value", 0));
      // where dark colors come from first, so that a dark scheme comes once
      Application::set_dark_colors(option == ColorsOption::dark_inverted ||
                                           option ==
                                               ColorsOption::system_inverted
                                       ? DarkColors::inverted
                                       : DarkColors::designed);
      switch (option) {
        case ColorsOption::light:
          Application::set_color_scheme(ColorScheme::light);
          break;
        case ColorsOption::dark:
        case ColorsOption::dark_inverted:
          Application::set_color_scheme(ColorScheme::dark);
          break;
        case ColorsOption::system:
        case ColorsOption::system_inverted:
          Application::set_color_scheme(ColorScheme::system);
          break;
      }
      return;
    }
    case msg_accent: {
      const std::int32_t option = message->get_int32("be:value", 0);
      if (option == system_accent_option) {
        Application::set_accent_color(AccentColor::system);
      } else if (option == look_accent_option) {
        Application::set_accent_color(AccentColor::look);
      } else if (option == own_accent_option) {
        Application::set_accent_color(accent_well_->color());
      } else if (option >= first_fixed_accent_option &&
                 static_cast<std::size_t>(option - first_fixed_accent_option) <
                     fixed_accents.size()) {
        Application::set_accent_color(
            fixed_accents
                .at(static_cast<std::size_t>(option -
                                             first_fixed_accent_option))
                .color);
      }
      return;
    }
    case msg_own_accent:
      // the well's color is the own accent: choosing it chooses "Own", also
      // when the colors stay as they are
      Application::set_accent_color(accent_well_->color());
      show_look_and_colors();
      return;
    case msg_file_chosen:
      show_selection();
      return;
    case msg_about: {
      auto alert = std::make_unique<widgets::Alert>(
          LIBNGUI_TRANSLATE("About NewGUI Gallery"),
          LIBNGUI_TRANSLATE(
              "NewGUI Gallery shows in one window how NewGUI looks: every\n"
              "control here is the library's own, drawn by the look chosen\n"
              "in the toolbar, light or dark."),
          LIBNGUI_TRANSLATE("OK"), "", "", ButtonWidth::as_usual,
          widgets::AlertType::info);
      (void)widgets::Alert::go(std::move(alert), [](std::int32_t) {});
      return;
    }
    case msg_set_desktop:
      if (desktop_ != nullptr) {
        desktop_->set_desktop(message->get_bool("white", false)
                                  ? gfx::Color(1, 1, 1, 1)
                                  : gfx::Color(0, 0, 0, 1));
      }
      (void)message->send_reply(msg_desktop_set);
      return;
    case msg_sounds:
      sound::set_enabled(!sound::is_enabled());
      show_sounds();
      return;
    // the whole interface in steps of a quarter
    case msg_larger:
      Application::set_ui_scale(Application::ui_scale() + ui_scale_step);
      return;
    case msg_smaller:
      Application::set_ui_scale(Application::ui_scale() - ui_scale_step);
      return;
    case msg_normal_size:
      Application::set_ui_scale(1);
      return;
    case msg_applied:
    case msg_shown:
      return;
    default:
      Window::message_received(message);
  }
}

void GalleryWindow::show_sounds() {
  const bool has_player = sound::Player::get_default() != nullptr;
  sounds_item_->set_enabled(has_player);
  sounds_item_->set_marked(has_player && sound::is_enabled());
}

void GalleryWindow::dispatch_message(Message* message, Handler* target) {
  Window::dispatch_message(message, target);
  // The window handles these itself and does not pass them to
  // message_received().
  if (target != this) {
    return;
  }
  if (message->what == msg_look_changed ||
      message->what == msg_colors_updated) {
    show_look_and_colors();
  }
}

std::unique_ptr<View> GalleryWindow::make_toolbar() {
  auto back = std::make_unique<ToolButton>(
      "back_button", "Action_GoBack_3", std::make_unique<Message>(msg_shown));
  // icons without a label: what a screen reader says, and the mouse's tip
  back->set_accessible_name(LIBNGUI_TRANSLATE("Back"));
  back->set_tool_tip(LIBNGUI_TRANSLATE("Back"));
  auto forward =
      std::make_unique<ToolButton>("forward_button", "Action_GoForward_3",
                                   std::make_unique<Message>(msg_shown));
  forward->set_accessible_name(LIBNGUI_TRANSLATE("Forward"));
  forward->set_enabled(false);
  auto up = std::make_unique<ToolButton>("up_button", "Action_GoUp_3_Large",
                                         std::make_unique<Message>(msg_shown));
  up->set_accessible_name(LIBNGUI_TRANSLATE("Up"));
  up->set_tool_tip(LIBNGUI_TRANSLATE("Up"));
  auto home = std::make_unique<ToolButton>(
      "home_button", "Action_GoHome_3", std::make_unique<Message>(msg_shown));
  home->set_accessible_name(LIBNGUI_TRANSLATE("Home"));
  home->set_tool_tip(LIBNGUI_TRANSLATE("Home"));
  auto path = std::make_unique<widgets::Label>(
      "path_label", LIBNGUI_TRANSLATE("Home \u203a Projects \u203a NewGUI"));
  auto search = std::make_unique<widgets::TextField>(
      "search_field", LIBNGUI_TRANSLATE("Search:"), "",
      std::make_unique<Message>(msg_shown));
  search->set_explicit_preferred_size({230, layout::size_unset});

  auto looks = std::make_unique<widgets::OptionPopUp>(
      "look_popup", LIBNGUI_TRANSLATE("Look:"),
      std::make_unique<Message>(msg_look));
  std::int32_t index = 0;
  for (const look::LookInfo& info :
       look::LookRegistry::get_default().available()) {
    looks_.emplace_back(info.id);
    (void)looks->add_option(info.display_name, index++);
  }
  looks->set_explicit_max_size({200, layout::size_unset});
  look_popup_ = looks.get();
  auto colors = std::make_unique<widgets::OptionPopUp>(
      "colors_popup", LIBNGUI_TRANSLATE("Colors:"),
      std::make_unique<Message>(msg_colors));
  for (const auto& [name, option] :
       std::to_array<std::pair<const char*, ColorsOption>>({
           {LIBNGUI_TRANSLATE("Light"), ColorsOption::light},
           {LIBNGUI_TRANSLATE("Dark"), ColorsOption::dark},
           {LIBNGUI_TRANSLATE("Dark, inverted"), ColorsOption::dark_inverted},
           {LIBNGUI_TRANSLATE("System"), ColorsOption::system},
           {LIBNGUI_TRANSLATE("System, inverted"),
            ColorsOption::system_inverted},
       })) {
    (void)colors->add_option(name, static_cast<std::int32_t>(option));
  }
  colors->set_tool_tip(LIBNGUI_TRANSLATE(
      "Inverted: the dark colors computed from the look's light ones; "
      "System: light or dark as the system"));
  colors_popup_ = colors.get();
  auto accent = std::make_unique<widgets::OptionPopUp>(
      "accent_popup", LIBNGUI_TRANSLATE("Accent:"),
      std::make_unique<Message>(msg_accent));
  (void)accent->add_option(LIBNGUI_TRANSLATE("System"), system_accent_option);
  (void)accent->add_option(LIBNGUI_TRANSLATE("Look"), look_accent_option);
  (void)accent->add_option(LIBNGUI_TRANSLATE("Own"), own_accent_option);
  for (std::int32_t option = first_fixed_accent_option;
       const FixedAccent& fixed : fixed_accents) {
    (void)accent->add_option(LIBNGUI_TRANSLATE_NOCOLLECT(fixed.name), option++);
  }
  accent->set_tool_tip(LIBNGUI_TRANSLATE(
      "The system's accent color shows while the colors follow the system"));
  accent_popup_ = accent.get();
  auto own = std::make_unique<widgets::ColorWell>(
      "accent_well", std::make_unique<Message>(msg_own_accent));
  own->set_accessible_name(LIBNGUI_TRANSLATE("Own accent color"));
  own->set_tool_tip(LIBNGUI_TRANSLATE("Own accent color"));
  own->set_color(gfx::Color::from_rgba8(0x1F, 0x9E, 0x9A));
  accent_well_ = own.get();

  auto toolbar = std::make_unique<layout::GroupView>(
      "toolbar", layout::Orientation::horizontal);
  layout::builder::Group<>(toolbar.get())
      .set_insets(layout::use_half_item_insets)
      .add(std::move(back))
      .add(std::move(forward))
      .add(std::move(up))
      .add(std::move(home))
      .add_strut(6)
      .add(std::move(path))
      .add_glue()
      .add(std::move(search))
      .add(std::make_unique<widgets::Separator>(layout::Orientation::vertical))
      .add(std::move(looks))
      .add(std::move(colors))
      .add(std::move(accent))
      .add(std::move(own));
  return toolbar;
}

std::unique_ptr<View> GalleryWindow::make_sidebar() {
  struct Place {
    const char* name;
    const char* icon;  // empty: a heading
    std::uint32_t level;
  };
  const auto places = std::to_array<Place>({
      {.name = LIBNGUI_TRANSLATE("Favorites"), .icon = "", .level = 0},
      {.name = LIBNGUI_TRANSLATE("Home"), .icon = "Folder_home", .level = 1},
      {.name = LIBNGUI_TRANSLATE("Desktop"), .icon = "Misc_Window", .level = 1},
      {.name = LIBNGUI_TRANSLATE("Documents"),
       .icon = "Folder_generic",
       .level = 1},
      {.name = LIBNGUI_TRANSLATE("Downloads"),
       .icon = "Folder_download",
       .level = 1},
      {.name = LIBNGUI_TRANSLATE("Projects"),
       .icon = "Folder_development",
       .level = 1},
      {.name = "NewGUI", .icon = "Folder_haiku", .level = 2},
      {.name = LIBNGUI_TRANSLATE("Website"), .icon = "File_HTML", .level = 2},
      {.name = LIBNGUI_TRANSLATE("Devices"), .icon = "", .level = 0},
      {.name = "Haiku", .icon = "Device_Harddisk_boot", .level = 1},
      {.name = LIBNGUI_TRANSLATE("USB stick"),
       .icon = "Device_Pendrive",
       .level = 1},
      {.name = LIBNGUI_TRANSLATE("Server"), .icon = "Device_NAS", .level = 1},
      {.name = LIBNGUI_TRANSLATE("Trash"), .icon = "Trash_Full", .level = 0},
  });
  auto list = std::make_unique<widgets::OutlineListView>("places_list");
  list->set_accessible_name(LIBNGUI_TRANSLATE("Places"));
  list->set_sidebar(true);
  std::int32_t chosen = 0;
  for (const Place& place : places) {
    if (std::string_view(place.name) == "NewGUI") {
      chosen = list->full_list_count_items();
    }
    auto item = std::make_unique<widgets::StringItem>(place.name, place.level);
    // a heading has no icon
    if (!std::string_view(place.icon).empty()) {
      item->set_icon(gfx::Icon::system(place.icon, small_icon));
    }
    list->add_item(std::move(item));
  }
  list->select(chosen);
  list->set_selection_message(std::make_unique<Message>(msg_shown));
  auto scroll = std::make_unique<widgets::ScrollView>("", std::move(list),
                                                      ViewFlags{}, false, true);

  // how full the disk is, under the places
  auto disk = std::make_unique<widgets::StatusBar>(
      "disk_bar", "Haiku", LIBNGUI_TRANSLATE("38.2 GiB free"));
  disk->set_to(62);
  auto sidebar = std::make_unique<layout::GroupView>(
      "sidebar", layout::Orientation::vertical);
  sidebar->set_explicit_min_size({190, layout::size_unset});
  sidebar->set_explicit_preferred_size({200, layout::size_unset});
  sidebar->set_explicit_max_size({260, layout::size_unlimited});
  layout::builder::Group<>(sidebar.get())
      .add(std::move(scroll), 1.0F)
      .add(std::move(disk));
  return sidebar;
}

std::unique_ptr<View> GalleryWindow::make_files() {
  auto files = std::make_unique<widgets::ColumnListView>(
      "files_list", ViewFlag::navigable, BorderStyle::plain, false);
  files->set_accessible_name(LIBNGUI_TRANSLATE("Files"));
  files->set_latch_width(0);
  auto name_column = std::make_unique<widgets::StringColumn>(
      LIBNGUI_TRANSLATE("Name"), 210.0F, 100.0F, 480.0F);
  files->add_column(std::move(name_column), 0);
  files->add_column(std::make_unique<widgets::SizeColumn>(
                        LIBNGUI_TRANSLATE("Size"), 80.0F, 50.0F, 160.0F,
                        layout::HorizontalAlignment::right),
                    1);
  files->add_column(std::make_unique<widgets::StringColumn>(
                        LIBNGUI_TRANSLATE("Modified"), 130.0F, 60.0F, 260.0F),
                    2);
  files->add_column(std::make_unique<widgets::StringColumn>(
                        LIBNGUI_TRANSLATE("Kind"), 140.0F, 60.0F, 260.0F),
                    3);
  files->add_column(std::make_unique<widgets::GraphColumn>(
                        LIBNGUI_TRANSLATE("Synced"), 90.0F, 60.0F, 200.0F),
                    4);
  widgets::Row* chosen = nullptr;
  // files of the same kind share their icon, which is drawn once
  std::map<std::string_view, gfx::Icon> icons;
  for (const File& file : folder) {
    const auto icon =
        icons.try_emplace(file.icon, gfx::Icon::system(file.icon, small_icon))
            .first;
    auto row = std::make_unique<widgets::Row>(row_height);
    (void)row->set_field(
        std::make_unique<widgets::StringField>(file.name, icon->second), 0);
    if (file.size > 0) {
      (void)row->set_field(std::make_unique<widgets::SizeField>(file.size), 1);
    }
    (void)row->set_field(std::make_unique<widgets::StringField>(
                             LIBNGUI_TRANSLATE_NOCOLLECT(file.modified)),
                         2);
    (void)row->set_field(std::make_unique<widgets::StringField>(
                             LIBNGUI_TRANSLATE_NOCOLLECT(file.kind)),
                         3);
    (void)row->set_field(std::make_unique<widgets::IntegerField>(file.synced),
                         4);
    if (first_choice == file.name) {
      chosen = row.get();
    }
    (void)files->add_row(std::move(row));
  }
  // folders first, in the order given
  files->set_sorting_enabled(false);
  files->set_focus_row(chosen, true);
  files->set_selection_message(std::make_unique<Message>(msg_file_chosen));
  files_ = files.get();
  return files;
}

std::unique_ptr<View> GalleryWindow::make_inspector() {
  auto header = std::make_unique<InfoHeader>("info_header");
  header_ = header.get();
  auto tabs = std::make_unique<widgets::TabView>("inspector_tabs");
  tabs->add_tab(make_general_page());
  tabs->add_tab(make_appearance_page());
  tabs->add_tab(make_sharing_page());
  // a tab shows its page's name, unless it gets a label of its own: the
  // pages keep the names that scripting addresses
  const auto labels = std::to_array<const char*>(
      {LIBNGUI_TRANSLATE("General"), LIBNGUI_TRANSLATE("Appearance"),
       LIBNGUI_TRANSLATE("Sharing")});
  for (std::size_t index = 0; index < labels.size(); ++index) {
    tabs->tab_at(static_cast<std::int32_t>(index))->set_label(labels.at(index));
  }
  tabs->select(1);

  auto inspector = std::make_unique<layout::GroupView>(
      "inspector", layout::Orientation::vertical);
  inspector->set_explicit_min_size({340, layout::size_unset});
  inspector->set_explicit_preferred_size({340, layout::size_unset});
  inspector->set_explicit_max_size({400, layout::size_unlimited});
  layout::builder::Group<>(inspector.get())
      .set_insets(layout::use_half_item_insets, 0, 0, 0)
      .add(std::move(header))
      .add(std::move(tabs), 1.0F);
  return inspector;
}

void GalleryWindow::show_look_and_colors() {
  const std::string current(
      look::LookRegistry::get_default().current()->info().id);
  for (std::size_t index = 0; index < looks_.size(); ++index) {
    if (looks_.at(index) == current) {
      look_popup_->set_value(static_cast<std::int32_t>(index));
    }
  }
  // the scheme the application chose, light or dark at once, or the
  // system's, and where dark colors come from
  const bool inverted = Application::dark_colors() == DarkColors::inverted;
  ColorsOption colors = ColorsOption::system;
  switch (Application::color_scheme()) {
    case ColorScheme::light:
      colors = ColorsOption::light;
      break;
    case ColorScheme::dark:
      colors = inverted ? ColorsOption::dark_inverted : ColorsOption::dark;
      break;
    case ColorScheme::system:
      colors = inverted ? ColorsOption::system_inverted : ColorsOption::system;
      break;
  }
  colors_popup_->set_value(static_cast<std::int32_t>(colors));
  // whose accent; an own one that is a fixed color shows as that color
  std::int32_t accent = system_accent_option;
  switch (Application::accent_color()) {
    case AccentColor::system:
      accent = system_accent_option;
      break;
    case AccentColor::look:
      accent = look_accent_option;
      break;
    case AccentColor::custom: {
      const gfx::Color own = Application::custom_accent_color();
      accent = own_accent_option;
      for (std::int32_t option = first_fixed_accent_option;
           const FixedAccent& fixed : fixed_accents) {
        if (fixed.color == own) {
          accent = option;
        }
        option++;
      }
      break;
    }
  }
  accent_popup_->set_value(accent);
}

void GalleryWindow::show_selection() {
  const widgets::Row* row = files_->next_selected();
  const File* file = nullptr;
  if (row != nullptr) {
    if (const auto* name =
            dynamic_cast<const widgets::StringField*>(row->get_field(0))) {
      file = find_file(name->string());
    }
  }
  if (file == nullptr) {
    header_->set_file("", "", "");
    status_->set_text(
        std::format("{} {}", folder.size(), LIBNGUI_TRANSLATE("items")));
    return;
  }
  const std::string kind = LIBNGUI_TRANSLATE_NOCOLLECT(file->kind);
  header_->set_file(file->name,
                    file->size > 0 ? std::format("{} \u00b7 {}", kind,
                                                 readable_size(file->size))
                                   : kind,
                    file->icon);
  status_->set_text(std::format("{} {} \u00b7 {} {}", folder.size(),
                                LIBNGUI_TRANSLATE("items"),
                                LIBNGUI_TRANSLATE("chosen:"), file->name));
}

}  // namespace ngui_gallery_app
