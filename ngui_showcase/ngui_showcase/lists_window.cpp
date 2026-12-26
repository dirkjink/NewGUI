// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

// Lists and tables: a list whose items are dragged to another place (the
// drag carries a message, which the list receives when it is dropped), an
// outline list marked as a sidebar, and a column list view to sort, whose
// columns move, resize and hide. Selection and invocation (double click,
// Enter) send their messages to the window.

#include <ngui_showcase/commands.hpp>
#include <ngui_showcase/showcase_window.hpp>
#include <ngui_showcase/topic_windows.hpp>

#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/group_view.hpp>
#include <libngui/layout/layout_builder.hpp>
#include <libngui/layout/split_view.hpp>
#include <libngui/locale/catalog.hpp>
#include <libngui/message.hpp>
#include <libngui/sound/sound.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/button.hpp>
#include <libngui/widgets/column_list_view.hpp>
#include <libngui/widgets/column_types.hpp>
#include <libngui/widgets/list_view.hpp>
#include <libngui/widgets/outline_list_view.hpp>
#include <libngui/widgets/scroll_view.hpp>
#include <libngui/widgets/string_item.hpp>

#include <array>
#include <cstdint>
#include <ctime>
#include <format>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

// The context of this file's texts, for LIBNGUI_TRANSLATE().
constexpr const char* translation_context = "Showcase";

namespace ngui_showcase_app {

namespace {

using namespace ngui;

constexpr std::uint32_t msg_selected = four_char_code("LSEL");
constexpr std::uint32_t msg_invoked = four_char_code("LINV");
constexpr std::uint32_t msg_add = four_char_code("LADD");
constexpr std::uint32_t msg_remove = four_char_code("LREM");
// The drag of a list item, with its int32 "index".
constexpr std::uint32_t msg_move_item = four_char_code("LMOV");

// A list whose items are dragged to another place in it.
class ReorderList : public widgets::ListView {
 public:
  explicit ReorderList(std::string_view name) : widgets::ListView(name) {}

  bool initiate_drag(gfx::Point /* where*/, std::int32_t index,
                     bool /* was_selected*/) override {
    Message drag(msg_move_item);
    (void)drag.add_int32("index", index);
    drag_message(drag, item_frame(index));
    return true;
  }

  void message_received(Message* message) override {
    if (message->was_dropped() && message->what == msg_move_item) {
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

// A row of the table: a name, a size (none for a folder) and a date.
std::unique_ptr<widgets::Row> file_row(std::string_view name,
                                       std::optional<std::uint64_t> size,
                                       std::time_t modified) {
  auto row = std::make_unique<widgets::Row>();
  (void)row->set_field(std::make_unique<widgets::StringField>(name), 0);
  if (size.has_value()) {
    (void)row->set_field(std::make_unique<widgets::SizeField>(*size), 1);
  }
  (void)row->set_field(std::make_unique<widgets::DateField>(modified), 2);
  return row;
}

// The content is ListsContent of lists_window.ngui, built here by hand with
// the same names; its unnamed views have empty names (ADR-146, S4).
class ListsWindow : public ShowcaseWindow {
 public:
  explicit ListsWindow(gfx::Rect frame) : ShowcaseWindow(Topic::lists, frame) {
    auto lists =
        std::make_unique<layout::SplitView>(layout::Orientation::horizontal);
    layout::builder::Split<>(lists.get())
        .add(make_reorder_list(), 1.0F)
        .add(make_outline(), 1.0F);
    auto page =
        std::make_unique<layout::SplitView>(layout::Orientation::vertical);
    layout::builder::Split<>(page.get())
        .add(std::move(lists), 1.0F)
        .add(make_table(), 1.0F);
    auto content =
        std::make_unique<layout::GroupView>(layout::Orientation::vertical);
    layout::builder::Group<>(content.get()).add(std::move(page), 1.0F);
    set_content(
        LIBNGUI_TRANSLATE(
            "Selecting sends the selection message, a double click or Enter\n"
            "the invocation message. Drag an item of the first list to\n"
            "another place: the drag carries a message, which the list gets\n"
            "back when it is dropped. Click a column title to sort the table."),
        std::move(content));
  }

  void message_received(Message* message) override {
    switch (message->what) {
      case msg_selected:
      case msg_invoked:
        describe(*message);
        return;
      case msg_add: {
        added_++;
        items_->add_item(std::make_unique<widgets::StringItem>(
            std::format("{} {}", LIBNGUI_TRANSLATE("New item"), added_)));
        items_->select(items_->count_items() - 1);
        items_->scroll_to_selection();
        return;
      }
      case msg_remove:
        if (const std::int32_t index = items_->current_selection();
            index >= 0) {
          (void)items_->remove_item(index);
          // not assigned to msg_remove: only here it is known that one went
          sound::play(sound::Cue::removed);
          set_status(LIBNGUI_TRANSLATE("Removed an item."));
        } else {
          sound::play(sound::Cue::limit);
        }
        return;
      default:
        ShowcaseWindow::message_received(message);
    }
  }

 private:
  // The list to reorder, with buttons to add and remove items.
  std::unique_ptr<View> make_reorder_list() {
    auto items = std::make_unique<ReorderList>("kits");
    for (const char* kit :
         {"Application Kit", "Interface Kit", "Storage Kit", "Support Kit",
          "Media Kit", "Network Kit", "Game Kit", "Translation Kit"}) {
      items->add_item(std::make_unique<widgets::StringItem>(kit));
    }
    items->item_at(6)->set_enabled(false);
    items->set_accessible_name(LIBNGUI_TRANSLATE("Kits"));
    items->set_selection_message(std::make_unique<Message>(msg_selected));
    items->set_invocation_message(std::make_unique<Message>(msg_invoked));
    items_ = items.get();
    auto scroll = std::make_unique<widgets::ScrollView>(
        "", std::move(items), ViewFlags{}, false, true);
    auto buttons =
        std::make_unique<layout::GroupView>(layout::Orientation::horizontal);
    layout::builder::Group<>(buttons.get())
        .add(std::make_unique<widgets::Button>(
            "add_button", LIBNGUI_TRANSLATE("Add"),
            std::make_unique<Message>(msg_add)))
        .add(std::make_unique<widgets::Button>(
            "remove_button", LIBNGUI_TRANSLATE("Remove"),
            std::make_unique<Message>(msg_remove)))
        .add_glue();
    auto side =
        std::make_unique<layout::GroupView>(layout::Orientation::vertical);
    layout::builder::Group<>(side.get())
        .add(std::move(scroll), 1.0F)
        .add(std::move(buttons));
    return side;
  }

  // An outline of classes, marked as a sidebar.
  std::unique_ptr<View> make_outline() {
    auto classes = std::make_unique<widgets::OutlineListView>("classes");
    classes->set_sidebar(true);
    classes->set_accessible_name(LIBNGUI_TRANSLATE("Classes"));
    const auto outline =
        std::to_array<const std::pair<const char*, std::uint32_t>>(
            {{"Interface Kit", 0},
             {"Controls", 1},
             {"Button", 2},
             {"CheckBox", 2},
             {"Slider", 2},
             {"Lists", 1},
             {"ListView", 2},
             {"ColumnListView", 2},
             {"Application Kit", 0},
             {"Looper", 1},
             {"Message", 1},
             {"Messenger", 1}});
    for (const auto& [name, level] : outline) {
      classes->add_item(std::make_unique<widgets::StringItem>(name, level));
    }
    classes->set_selection_message(std::make_unique<Message>(msg_selected));
    classes->set_invocation_message(std::make_unique<Message>(msg_invoked));
    classes_ = classes.get();
    return std::make_unique<widgets::ScrollView>("", std::move(classes),
                                                 ViewFlags{}, false, true);
  }

  // The table of files: folders with their files, by name, size and date.
  std::unique_ptr<View> make_table() {
    auto files = std::make_unique<widgets::ColumnListView>(
        "files", ViewFlag::navigable, BorderStyle::plain);
    files->set_accessible_name(LIBNGUI_TRANSLATE("Files"));
    auto name = std::make_unique<widgets::StringColumn>(
        LIBNGUI_TRANSLATE("Name"), 200.0F, 80.0F, 420.0F);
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
                                            .name = "Lagoon.png",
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
    // rows keep their place in memory while sorting moves them
    std::map<std::string, widgets::Row*, std::less<>> folders;
    for (const File& file : list) {
      widgets::Row* folder = nullptr;
      if (file.folder != nullptr) {
        auto found = folders.find(file.folder);
        if (found == folders.end()) {
          auto made = file_row(file.folder, std::nullopt, file.modified);
          found = folders.emplace(file.folder, made.get()).first;
          (void)files->add_row(std::move(made));
        }
        folder = found->second;
      }
      (void)files->add_row(file_row(file.name, file.size, file.modified),
                           folder);
    }
    files->expand_or_collapse(files->row_at(0), true);
    files->set_selection_message(std::make_unique<Message>(msg_selected));
    files->set_invocation_message(std::make_unique<Message>(msg_invoked));
    files_ = files.get();
    return files;
  }

  // What was selected or invoked, in the status line.
  void describe(const Message& message) {
    const void* source = message.get_pointer("source", nullptr);
    std::string what;
    if (source == static_cast<const void*>(static_cast<const View*>(files_))) {
      if (const widgets::Row* row = files_->next_selected()) {
        if (const auto* name =
                dynamic_cast<const widgets::StringField*>(row->get_field(0))) {
          what = name->string();
        }
      }
    } else {
      const widgets::ListView* list = items_;
      if (source ==
          static_cast<const void*>(static_cast<const View*>(classes_))) {
        list = classes_;
      }
      const std::int32_t index = message.get_int32("index", -1);
      if (const auto* item =
              dynamic_cast<const widgets::StringItem*>(list->item_at(index))) {
        what = item->text();
      }
    }
    if (what.empty()) {
      return;
    }
    set_status((message.what == msg_invoked ? LIBNGUI_TRANSLATE("Invoked: ")
                                            : LIBNGUI_TRANSLATE("Selected: ")) +
               what);
  }

  widgets::ListView* items_ = nullptr;
  widgets::OutlineListView* classes_ = nullptr;
  widgets::ColumnListView* files_ = nullptr;
  std::int32_t added_ = 0;
};

}  // namespace

std::unique_ptr<ShowcaseWindow> make_lists_window(gfx::Rect frame) {
  return std::make_unique<ListsWindow>(frame);
}

}  // namespace ngui_showcase_app
