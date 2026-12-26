// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#include <ngui_showcase/message_monitor.hpp>

#include <ngui_showcase/commands.hpp>

#include <libngui/app_defs.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/handler.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/group_view.hpp>
#include <libngui/layout/layout_builder.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/layout/split_view.hpp>
#include <libngui/locale/catalog.hpp>
#include <libngui/message.hpp>
#include <libngui/message_filter.hpp>
#include <libngui/text/font.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/button.hpp>
#include <libngui/widgets/check_box.hpp>
#include <libngui/widgets/column_list_view.hpp>
#include <libngui/widgets/column_types.hpp>
#include <libngui/widgets/control.hpp>
#include <libngui/widgets/label.hpp>
#include <libngui/widgets/scroll_view.hpp>
#include <libngui/widgets/text_view.hpp>
#include <libngui/window.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <format>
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

// A check box of the monitor changed: the filter settings are read anew.
constexpr std::uint32_t msg_monitor_option = four_char_code("MOPT");
// "Clear": the log is emptied.
constexpr std::uint32_t msg_monitor_clear = four_char_code("MCLR");

// The window's update message: logging any message draws the log, which asks
// for an update, so it is never logged.
constexpr std::uint32_t msg_window_update = four_char_code("_UPD");

// Shown only with "Mouse moves": what the mouse sends while it moves.
constexpr auto movement_commands = std::to_array<std::uint32_t>(
    {msg_mouse_moved, msg_mouse_idle, msg_drop_position});

// Shown only with "Internal": the window's messages to itself, about drawing,
// menus, tool tips, drags and the pulse, and the timers of its views (the
// caret's blink every 500 ms, the repeats of scroll bars and spinners).
constexpr auto internal_commands = std::to_array<std::uint32_t>(
    {four_char_code("_DIV"), four_char_code("_ACQ"), four_char_code("_ACH"),
     four_char_code("_DTK"), four_char_code("_MTT"), four_char_code("_MTH"),
     four_char_code("_MIC"), four_char_code("_TTC"), four_char_code("_TVB"),
     four_char_code("_TVP"), four_char_code("_SBR"), four_char_code("rept"),
     four_char_code("_ARQ"), four_char_code("_ANN"), msg_pulse});

// The columns of the log, by their logical field index.
constexpr std::int32_t number_column = 0;
constexpr std::int32_t command_column = 1;
constexpr std::int32_t target_column = 2;
constexpr std::int32_t fields_column = 3;

// \a text with its control characters escaped, as C writes them, in quotes.
std::string quoted(std::string_view text) {
  std::string out = "\"";
  for (const char c : text) {
    switch (c) {
      case '\n':
        out += "\\n";
        break;
      case '\t':
        out += "\\t";
        break;
      case '"':
        out += "\\\"";
        break;
      default:
        if (static_cast<unsigned char>(c) < 0x20) {
          out += std::format("\\x{:02x}", static_cast<unsigned char>(c));
        } else {
          out += c;
        }
    }
  }
  return out + "\"";
}

// Item \a index of the field \a field of \a message as text; the type's
// code in parentheses for types without a short form (nested messages,
// messengers, pointers, data).
std::string item_text(const Message& message, const FieldInfo& field,
                      std::int32_t index) {
  const std::string_view name = field.name;
  switch (field.type) {
    case TypeCode::boolean:
      return message.find_bool(name, index).value_or(false) ? "true" : "false";
    case TypeCode::int8:
      return std::to_string(message.find_int8(name, index).value_or(0));
    case TypeCode::uint8:
      return std::to_string(message.find_uint8(name, index).value_or(0));
    case TypeCode::int16:
      return std::to_string(message.find_int16(name, index).value_or(0));
    case TypeCode::uint16:
      return std::to_string(message.find_uint16(name, index).value_or(0));
    case TypeCode::int32:
      return std::to_string(message.find_int32(name, index).value_or(0));
    case TypeCode::uint32:
      return std::to_string(message.find_uint32(name, index).value_or(0));
    case TypeCode::int64:
      return std::to_string(message.find_int64(name, index).value_or(0));
    case TypeCode::uint64:
      return std::to_string(message.find_uint64(name, index).value_or(0));
    case TypeCode::float32:
      return std::format("{:g}", message.find_float(name, index).value_or(0));
    case TypeCode::float64:
      return std::format("{:g}", message.find_double(name, index).value_or(0));
    case TypeCode::string:
      return quoted(message.find_string(name, index).value_or(""));
    case TypeCode::point: {
      const gfx::Point point =
          message.find_point(name, index).value_or(gfx::Point{});
      return std::format("({:g} {:g})", point.x, point.y);
    }
    case TypeCode::rect: {
      const gfx::Rect rect =
          message.find_rect(name, index).value_or(gfx::Rect{});
      return std::format("[{:g} {:g} {:g} {:g}]", rect.x0, rect.y0, rect.x1,
                         rect.y1);
    }
    case TypeCode::size: {
      const gfx::Size size =
          message.find_size(name, index).value_or(gfx::Size{});
      return std::format("{:g}x{:g}", size.w, size.h);
    }
    case TypeCode::color: {
      const gfx::Color color =
          message.find_color(name, index).value_or(gfx::Color{0, 0, 0, 0});
      return std::format("#{:02x}{:02x}{:02x}",
                         static_cast<unsigned>(std::lround(color.r * 255)),
                         static_cast<unsigned>(std::lround(color.g * 255)),
                         static_cast<unsigned>(std::lround(color.b * 255)));
    }
    default:
      return "(" + command_code(static_cast<std::uint32_t>(field.type)) + ")";
  }
}

// The fields of \a message on one line, "name=value", several items of a
// field separated by commas. The time a message was sent ("when") and
// pointers say little at a glance; they are left to the detail view.
std::string compact_fields(const Message& message) {
  std::string compact;
  for (const FieldInfo& field : message.fields()) {
    if (field.name == "when" || field.type == TypeCode::pointer) {
      continue;
    }
    if (!compact.empty()) {
      compact += "  ";
    }
    compact += field.name + "=";
    for (std::int32_t index = 0; index < field.count; index++) {
      compact += (index > 0 ? "," : "") + item_text(message, field, index);
    }
  }
  return compact;
}

// Who \a target is, as the log names it: the window, a control by its label,
// a view or handler by its name.
std::string target_text(const Handler* target, const Window* window) {
  if (target == nullptr) {
    return "-";
  }
  if (target == window) {
    return LIBNGUI_TRANSLATE("window");
  }
  if (const auto* control = dynamic_cast<const widgets::Control*>(target);
      control != nullptr && !control->label().empty()) {
    return "\u201c" + std::string(control->label()) + "\u201d";
  }
  if (!target->name().empty()) {
    return target->name();
  }
  return dynamic_cast<const View*>(target) != nullptr
             ? LIBNGUI_TRANSLATE("a view")
             : LIBNGUI_TRANSLATE("a handler");
}

// A row of the log, which keeps the message in full for the detail view.
class LogRow : public widgets::Row {
 public:
  explicit LogRow(std::string detail) : detail_(std::move(detail)) {}

  [[nodiscard]] const std::string& detail() const { return detail_; }

 private:
  std::string detail_;
};

}  // namespace

// The log: a column list whose selection shows the message in full.
class MessageLog : public widgets::ColumnListView {
 public:
  MessageLog(std::string_view name, MessageMonitor* monitor)
      : widgets::ColumnListView(name, ViewFlag::navigable, BorderStyle::plain),
        monitor_(monitor) {}

  void selection_changed() override {
    const auto* row = dynamic_cast<const LogRow*>(next_selected());
    monitor_->show_detail(row != nullptr ? row->detail() : std::string());
    widgets::ColumnListView::selection_changed();
  }

 private:
  MessageMonitor* monitor_;
};

// The content is MonitorContent of message_monitor.ngui, built here by hand
// with the same names; its unnamed views have empty names (ADR-146, S4).
MessageMonitor::MessageMonitor(std::string_view name)
    : layout::GroupView(name, layout::Orientation::vertical) {
  auto title = std::make_unique<widgets::Label>(
      "monitor_title", LIBNGUI_TRANSLATE("Messages to this window"));
  // a font is no property in version 1 of the language
  const text::Font bold = text::Font::bold();
  title->set_font(bold);
  auto count = std::make_unique<widgets::Label>("message_count", "");
  count_ = count.get();
  auto clear = std::make_unique<widgets::Button>(
      "clear", LIBNGUI_TRANSLATE("Clear"),
      std::make_unique<Message>(msg_monitor_clear));
  clear_ = clear.get();

  auto mouse_moves = std::make_unique<widgets::CheckBox>(
      "mouse_moves", LIBNGUI_TRANSLATE("Mouse moves"),
      std::make_unique<Message>(msg_monitor_option));
  mouse_moves->set_tool_tip(LIBNGUI_TRANSLATE(
      "Also shows what the mouse sends while it moves over the window"));
  mouse_moves_ = mouse_moves.get();
  auto internal = std::make_unique<widgets::CheckBox>(
      "internal", LIBNGUI_TRANSLATE("Internal"),
      std::make_unique<Message>(msg_monitor_option));
  internal->set_tool_tip(LIBNGUI_TRANSLATE(
      "Also shows the window's messages to itself: menus, tool tips, the "
      "pulse"));
  internal_ = internal.get();
  auto pause = std::make_unique<widgets::CheckBox>(
      "pause", LIBNGUI_TRANSLATE("Pause"),
      std::make_unique<Message>(msg_monitor_option));
  pause_ = pause.get();

  auto log = std::make_unique<MessageLog>("log", this);
  log->set_accessible_name(LIBNGUI_TRANSLATE("Messages"));
  log->set_sorting_enabled(false);
  log->add_column(
      std::make_unique<widgets::IntegerColumn>(
          "#", 40.0F, 30.0F, 80.0F, layout::HorizontalAlignment::right),
      number_column);
  log->add_column(std::make_unique<widgets::StringColumn>(
                      LIBNGUI_TRANSLATE("Message"), 145.0F, 60.0F, 400.0F,
                      text::TruncationMode::end),
                  command_column);
  log->add_column(std::make_unique<widgets::StringColumn>(
                      LIBNGUI_TRANSLATE("To"), 80.0F, 40.0F, 300.0F,
                      text::TruncationMode::end),
                  target_column);
  log->add_column(std::make_unique<widgets::StringColumn>(
                      LIBNGUI_TRANSLATE("Fields"), 360.0F, 60.0F, 2000.0F,
                      text::TruncationMode::end),
                  fields_column);
  log_ = log.get();
  // the fixed font, which the language cannot name, goes to the constructor
  const text::Font fixed = text::Font::fixed();
  auto detail = std::make_unique<widgets::TextView>("detail", &fixed, nullptr);
  detail->make_editable(false);
  detail->set_accessible_name(LIBNGUI_TRANSLATE("Selected message"));
  detail_ = detail.get();
  auto detail_scroll = std::make_unique<widgets::ScrollView>(
      "", std::move(detail), ViewFlags{}, false, true);
  detail_scroll->set_explicit_min_size({layout::size_unset, 60});

  auto split =
      std::make_unique<layout::SplitView>(layout::Orientation::vertical);
  layout::builder::Split<>(split.get())
      .add(std::move(log), 3.0F)
      .add(std::move(detail_scroll), 1.0F);

  // narrower than its columns want, so that the topic gets the room; the log
  // scrolls sideways, and the splitter widens it
  set_explicit_preferred_size({420, layout::size_unset});
  auto head =
      std::make_unique<layout::GroupView>(layout::Orientation::horizontal);
  layout::builder::Group<>(head.get())
      .add(std::move(title))
      .add_glue()
      .add(std::move(count))
      .add(std::move(clear));
  auto options =
      std::make_unique<layout::GroupView>(layout::Orientation::horizontal);
  layout::builder::Group<>(options.get())
      .add(std::move(mouse_moves))
      .add(std::move(internal))
      .add(std::move(pause))
      .add_glue();
  layout::builder::Group<>(this)
      .add(std::move(head))
      .add(std::move(options))
      .add(std::move(split));
  update_count();
}

MessageMonitor::~MessageMonitor() = default;

void MessageMonitor::attached_to_window() {
  layout::GroupView::attached_to_window();
  // their messages come here, through the window's queue and its filters
  for (widgets::Control* control : std::to_array<widgets::Control*>(
           {mouse_moves_, internal_, pause_, clear_})) {
    (void)control->set_target(this);
  }
  // Every message of the window, before its handler: the filter only looks.
  filter_ = window()->add_common_filter(std::make_unique<MessageFilter>(
      std::nullopt,
      [this](Message* message, Handler** target, MessageFilter* /* filter*/) {
        record(*message, *target);
        return FilterResult::dispatch;
      }));
}

void MessageMonitor::detached_from_window() {
  if (filter_ != nullptr) {
    (void)window()->remove_common_filter(filter_);
    filter_ = nullptr;
  }
  layout::GroupView::detached_from_window();
}

void MessageMonitor::message_received(Message* message) {
  switch (message->what) {
    case msg_monitor_option:
      update_count();
      return;
    case msg_monitor_clear:
      log_->make_empty();
      detail_->set_text("");
      seen_ = 0;
      shown_ = 0;
      update_count();
      return;
    default:
      layout::GroupView::message_received(message);
  }
}

void MessageMonitor::show_detail(const std::string& detail) {
  detail_->set_text(detail);
}

bool MessageMonitor::is_hidden(std::uint32_t what) const {
  if (std::ranges::find(movement_commands, what) != movement_commands.end()) {
    return mouse_moves_->value() != widgets::control_on;
  }
  if (std::ranges::find(internal_commands, what) != internal_commands.end()) {
    return internal_->value() != widgets::control_on;
  }
  return false;
}

void MessageMonitor::record(const Message& message, const Handler* target) {
  // Not even counted: showing the count would ask for the next update.
  if (message.what == msg_window_update) {
    return;
  }
  seen_++;
  // the count shows at the next message logged; changing the label now would
  // make each hidden message draw
  if (pause_->value() == widgets::control_on || is_hidden(message.what)) {
    return;
  }
  shown_++;
  const std::string code = command_code(message.what);
  const std::string name = command_name(message.what);
  const std::string to = target_text(target, window());
  std::string detail = message.to_string();
  detail += LIBNGUI_TRANSLATE("to: ") + to + "\n";
  if (message.was_dropped()) {
    detail += LIBNGUI_TRANSLATE("dropped\n");
  }
  if (message.is_reply()) {
    detail += LIBNGUI_TRANSLATE("a reply\n");
  }

  auto row = std::make_unique<LogRow>(std::move(detail));
  (void)row->set_field(std::make_unique<widgets::IntegerField>(seen_),
                       number_column);
  (void)row->set_field(std::make_unique<widgets::StringField>(
                           name.empty() ? code : code + "  " + name),
                       command_column);
  (void)row->set_field(std::make_unique<widgets::StringField>(to),
                       target_column);
  (void)row->set_field(
      std::make_unique<widgets::StringField>(compact_fields(message)),
      fields_column);
  const widgets::Row* added = row.get();
  (void)log_->add_row(std::move(row));
  // the oldest go; a selected one too, which clears the detail
  while (log_->count_rows() > max_rows) {
    (void)log_->remove_row(log_->row_at(0));
  }
  log_->scroll_to(added);
  update_count();
}

void MessageMonitor::update_count() {
  count_->set_text(std::format("{} {}, {} {}", seen_, LIBNGUI_TRANSLATE("seen"),
                               shown_, LIBNGUI_TRANSLATE("shown")));
}

}  // namespace ngui_showcase_app
