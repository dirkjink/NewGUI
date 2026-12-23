/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// Drag and drop: three sources to drag from and three places to drop on.
// A drag in the application is a message (View::drag_message()): the views
// the mouse passes get it in mouse_moved(), the one under the release gets it
// with was_dropped() (ADR-078). The color's message has no MIME field, so it
// stays in the application; the text's has "text/plain" (TypeCode::mime) and
// the file's "paths", so both also go to other applications, the text to any
// that takes text, the file to a file manager. From other applications text
// comes as msg_mime_data and files as msg_simple_data. The drop zone answers
// the drags of this application (Message::send_reply()), and the source shows
// the answer; the text view and the color control take what they understand
// by themselves.

#include <ngui_showcase/commands.hpp>
#include <ngui_showcase/showcase_window.hpp>
#include <ngui_showcase/topic_windows.hpp>

#include <libngui/app_defs.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/icon.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/rrect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/group_view.hpp>
#include <libngui/layout/layout_builder.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/locale/catalog.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/text/font.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/color_control.hpp>
#include <libngui/widgets/group_box.hpp>
#include <libngui/widgets/scroll_view.hpp>
#include <libngui/widgets/text_view.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <format>
#include <fstream>
#include <functional>
#include <ios>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

// The context of this file's texts, for LIBNGUI_TRANSLATE().
constexpr const char* translation_context = "Showcase";

namespace ngui_showcase_app {

namespace {

using namespace ngui;

// The color that is dragged; the message carries it in a TypeCode::color
// field, which ColorControl takes.
constexpr std::uint32_t msg_drag_color = four_char_code("DCOL");
// The drop zone's answer to a drag of this application, with the string
// "by".
constexpr std::uint32_t msg_drop_taken = four_char_code("DTKN");

// The orange of the color source.
constexpr gfx::Color dragged_color{0.95F, 0.55F, 0.10F, 1.0F};

// The side of the picture of a source.
constexpr float picture_side = 32;

// How far the mouse moves with the button down before a drag begins, so
// that a click is no drag.
constexpr float drag_distance = 4;

// The text the text source drags.
constexpr std::string_view dragged_text = "Hello from the NewGUI Showcase.";

// What a source drags.
enum class Payload : std::uint8_t { color, text, file };

// \a text as the bytes of a field.
std::span<const std::byte> bytes_of(std::string_view text) {
  return std::as_bytes(std::span(text.data(), text.size()));
}

// \a color as "#RRGGBB".
std::string hex(const gfx::Color& color) {
  const auto component = [](float value) {
    return static_cast<int>(std::lround(std::clamp(value, 0.0F, 1.0F) * 255));
  };
  return std::format("#{:02X}{:02X}{:02X}", component(color.r),
                     component(color.g), component(color.b));
}

// \a text shortened to \a most characters (bytes of UTF-8 that do not cut
// a character), on one line.
std::string shortened(std::string_view text, std::size_t most) {
  std::string line(text);
  std::ranges::replace(line, '\n', ' ');
  if (line.size() <= most) {
    return line;
  }
  std::size_t end = most;
  // back to the start of a character: continuation bytes are 10xxxxxx
  while (end > 0 && (static_cast<unsigned char>(line[end]) & 0xC0U) == 0x80U) {
    end--;
  }
  return line.substr(0, end) + "…";
}

// A source: a card with a picture, a title and what happens to it, that is
// dragged with the mouse. A drop zone of this application answers the drag;
// the answer comes back here and goes to the window's status line.
class DragSource : public View {
 public:
  DragSource(std::string_view name, Payload payload, std::string_view title,
             std::string_view detail)
      : View(name, ViewFlag::will_draw),
        payload_(payload),
        title_(title),
        detail_(detail),
        title_font_(text::Font::bold()) {
    set_accessible_name(title);
    if (payload_ == Payload::text) {
      icon_ =
          gfx::Icon::system("Device_Clipboard", {picture_side, picture_side});
    } else if (payload_ == Payload::file) {
      icon_ = gfx::Icon::system("File_Text", {picture_side, picture_side});
    }
  }

  // Where it reports what happened to its drags; without one it reports
  // nothing.
  void set_reporter(std::function<void(std::string_view)> reporter) {
    status_ = std::move(reporter);
  }

  void mouse_down(gfx::Point where) override {
    pressed_at_ = where;
    // the moves until the button goes up, also outside the card
    set_mouse_event_mask(EventMask::pointer);
  }

  void mouse_moved(gfx::Point where, MouseTransit transit,
                   const Message* dragged) override {
    if (pressed_at_.has_value() && dragged == nullptr &&
        std::hypot(where.x - pressed_at_->x, where.y - pressed_at_->y) >=
            drag_distance) {
      pressed_at_.reset();
      start_drag();
    }
    View::mouse_moved(where, transit, dragged);
  }

  void mouse_up(gfx::Point where) override {
    pressed_at_.reset();
    View::mouse_up(where);
  }

  // The answers to its drags.
  void message_received(Message* message) override {
    if (message->what == msg_drop_taken) {
      report(std::format("{} {} {}", title_, LIBNGUI_TRANSLATE("was taken by"),
                         message->get_string("by", "?")));
      return;
    }
    View::message_received(message);
  }

  void draw(look::DrawContext& context) override {
    const look::Palette& palette = context.palette;
    const gfx::Rect area = bounds();
    const gfx::Color base = palette.get(look::ColorRole::control_background);
    const gfx::RRect card{.rect = {area.x0 + 0.5F, area.y0 + 0.5F,
                                   area.x1 - 0.5F, area.y1 - 0.5F},
                          .radii = gfx::Radii::uniform(6)};
    context.canvas.fill_rrect(card, gfx::Paint{.color = base});
    context.canvas.stroke_rrect(
        card,
        gfx::Paint{.color = palette.get(look::ColorRole::control_border)});

    // the picture: the color itself, or an icon
    const float top = area.y0 + ((area.height() - picture_side) / 2);
    const gfx::Rect picture{area.x0 + 10, top, area.x0 + 10 + picture_side,
                            top + picture_side};
    if (payload_ == Payload::color) {
      const gfx::RRect swatch{.rect = picture, .radii = gfx::Radii::uniform(4)};
      context.canvas.fill_rrect(swatch, gfx::Paint{.color = dragged_color});
      context.canvas.stroke_rrect(
          swatch,
          gfx::Paint{.color = palette.get(look::ColorRole::control_border)});
    } else if (icon_.has_value()) {
      icon_->draw(context.canvas, {picture.x0, picture.y0}, context.scale);
    }

    const float left = picture.x1 + 10;
    const float middle = area.y0 + (area.height() / 2);
    look::DrawContext title = context;
    title.font = &title_font_;
    look().draw_label(
        title, title_, {left, area.y0, area.x1 - 8, middle}, base, {},
        layout::Alignment{.horizontal = layout::HorizontalAlignment::left,
                          .vertical = layout::VerticalAlignment::bottom});
    look().draw_label(
        context, detail_, {left, middle + 2, area.x1 - 8, area.y1}, base, {},
        layout::Alignment{.horizontal = layout::HorizontalAlignment::left,
                          .vertical = layout::VerticalAlignment::top});
  }

  gfx::Size min_size() override { return {210, height()}; }
  gfx::Size max_size() override { return {layout::size_unlimited, height()}; }
  gfx::Size preferred_size() override { return {240, height()}; }

 private:
  // Two lines of text or the picture, whichever is higher, with room around.
  static float height() {
    const float lines = std::ceil(text::Font::plain().size() * 2.8F);
    return std::max(lines, picture_side) + 14;
  }

  void start_drag() {
    Message drag(msg_drag_color);
    switch (payload_) {
      case Payload::color:
        (void)drag.add_color("RGBColor", dragged_color);
        break;
      case Payload::text:
        // the field that other applications and TextView take
        drag.what = msg_mime_data;
        (void)drag.add_data("text/plain", TypeCode::mime,
                            bytes_of(dragged_text));
        break;
      case Payload::file: {
        auto written = write_file();
        if (!written.has_value()) {
          report(written.error());
          return;
        }
        // "paths" leave the application as a text/uri-list of file:// URIs
        drag.what = msg_simple_data;
        (void)drag.add_string("paths", path_text(*written));
        break;
      }
    }
    drag_message(drag, bounds());
    report(std::format("{} {}", LIBNGUI_TRANSLATE("Dragging"), title_));
  }

  void report(std::string_view text) const {
    if (status_) {
      status_(text);
    }
  }

  // A small text file in the temporary directory, written anew for each
  // drag, so that a file manager has something to copy.
  static std::expected<std::filesystem::path, std::string> write_file() {
    std::error_code error;
    const std::filesystem::path directory =
        std::filesystem::temp_directory_path(error);
    if (error) {
      return std::unexpected(error.message());
    }
    std::filesystem::path file = directory / "NewGUI Showcase.txt";
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    out << "This file was dragged out of the NewGUI Showcase.\n";
    if (!out) {
      return std::unexpected(std::format(
          "{} {}", LIBNGUI_TRANSLATE("Could not write"), path_text(file)));
    }
    return file;
  }

  // \a path as UTF-8.
  static std::string path_text(const std::filesystem::path& path) {
    const std::u8string text = path.u8string();
    return {text.begin(), text.end()};
  }

  Payload payload_;
  std::string title_;
  std::string detail_;
  std::function<void(std::string_view)> status_;
  text::Font title_font_;
  std::optional<gfx::Icon> icon_;
  // where the button went down, until the drag begins or the button is up
  std::optional<gfx::Point> pressed_at_;
};

// The place to drop on: it lights up while something it can show is dragged
// over it, and shows what was dropped, from where, and the fields it came
// with. It answers drags of this application.
class DropZone : public View {
 public:
  explicit DropZone(std::string_view name) : View(name, ViewFlag::will_draw) {}

  // Where it reports what was dropped; without one it reports nothing.
  void set_reporter(std::function<void(std::string_view)> reporter) {
    status_ = std::move(reporter);
  }

  void mouse_moved(gfx::Point where, MouseTransit transit,
                   const Message* dragged) override {
    const bool over = dragged != nullptr && (transit == MouseTransit::entered ||
                                             transit == MouseTransit::inside);
    if (over != hovering_) {
      hovering_ = over;
      invalidate();
    }
    View::mouse_moved(where, transit, dragged);
  }

  void message_received(Message* message) override {
    if (message->was_dropped()) {
      hovering_ = false;
      take(*message);
      return;
    }
    View::message_received(message);
  }

  void draw(look::DrawContext& context) override {
    const look::Palette& palette = context.palette;
    const gfx::Rect area = bounds();
    const gfx::Color accent = palette.get(look::ColorRole::status_bar);
    gfx::Color base = palette.get(look::ColorRole::document_background);
    if (hovering_) {
      // a tint of the accent, so that the text stays readable
      base = {(base.r * 0.8F) + (accent.r * 0.2F),
              (base.g * 0.8F) + (accent.g * 0.2F),
              (base.b * 0.8F) + (accent.b * 0.2F), 1};
    }
    const gfx::RRect zone{
        .rect = {area.x0 + 1, area.y0 + 1, area.x1 - 1, area.y1 - 1},
        .radii = gfx::Radii::uniform(8)};
    context.canvas.fill_rrect(zone, gfx::Paint{.color = base});
    context.canvas.stroke_rrect(
        zone,
        gfx::Paint{.color = hovering_
                                ? accent
                                : palette.get(look::ColorRole::control_border),
                   .stroke_width = 2});

    if (lines_.empty() || hovering_) {
      look().draw_label(
          context,
          hovering_ ? LIBNGUI_TRANSLATE("Release to drop.")
                    : LIBNGUI_TRANSLATE("Drop a color, a text or files here."),
          {area.x0 + 12, area.y0, area.x1 - 12, area.y1}, base, {},
          layout::Alignment{.horizontal = layout::HorizontalAlignment::center,
                            .vertical = layout::VerticalAlignment::middle});
      return;
    }

    // what was dropped, a line each, and the color beside it
    const float line = std::ceil(text::Font::plain().size() * 1.6F);
    float right = area.x1 - 12;
    if (color_.has_value()) {
      const gfx::RRect swatch{
          .rect = {area.x1 - 60, area.y0 + 12, area.x1 - 12, area.y0 + 60},
          .radii = gfx::Radii::uniform(4)};
      context.canvas.fill_rrect(swatch, gfx::Paint{.color = *color_});
      context.canvas.stroke_rrect(
          swatch,
          gfx::Paint{.color = palette.get(look::ColorRole::control_border)});
      right = swatch.rect.x0 - 8;
    }
    float top = area.y0 + 10;
    for (const std::string& text : lines_) {
      if (top + line > area.y1 - 6) {
        break;
      }
      look().draw_label(
          context, text, {area.x0 + 12, top, right, top + line}, base, {},
          layout::Alignment{.horizontal = layout::HorizontalAlignment::left,
                            .vertical = layout::VerticalAlignment::middle});
      top += line;
    }
  }

  gfx::Size min_size() override { return {220, 120}; }
  gfx::Size max_size() override {
    return {layout::size_unlimited, layout::size_unlimited};
  }
  gfx::Size preferred_size() override { return {320, 180}; }

 private:
  void take(Message& message) {
    lines_.clear();
    color_.reset();
    // a drag of this application has somewhere to answer to; a drop from
    // another application has not
    const bool ours = message.return_address().is_valid();
    lines_.emplace_back(ours ? LIBNGUI_TRANSLATE("From this application:")
                             : LIBNGUI_TRANSLATE("From another application:"));

    std::vector<std::string> what;
    for (const FieldInfo& field : message.fields(TypeCode::color)) {
      if (auto color = message.find_color(field.name)) {
        color_ = *color;
        what.push_back(
            std::format("{} {}", LIBNGUI_TRANSLATE("the color"), hex(*color)));
        break;
      }
    }
    if (auto text = message.find_data("text/plain", TypeCode::mime)) {
      std::string dropped;
      for (const std::byte byte : *text) {
        dropped.push_back(static_cast<char>(byte));
      }
      what.push_back(std::format("{} \"{}\"", LIBNGUI_TRANSLATE("the text"),
                                 shortened(dropped, 60)));
    }
    for (const FieldInfo& field : message.fields(TypeCode::string)) {
      if (field.name != "paths") {
        continue;
      }
      for (std::int32_t index = 0; index < field.count; index++) {
        if (auto path = message.find_string("paths", index)) {
          what.push_back(std::format("{} {}", LIBNGUI_TRANSLATE("the file"),
                                     shortened(*path, 70)));
        }
      }
    }
    if (what.empty()) {
      what.emplace_back(LIBNGUI_TRANSLATE("nothing it can show"));
    }
    for (const std::string& line : what) {
      lines_.push_back("  " + line);
    }

    // the MIME types it came with, as other applications offered them
    std::string types;
    for (const FieldInfo& field : message.fields(TypeCode::mime)) {
      types += (types.empty() ? "" : ", ") + field.name;
    }
    if (!types.empty()) {
      lines_.push_back(
          std::format("{} {}", LIBNGUI_TRANSLATE("MIME types:"), types));
    }
    const gfx::Point at = convert_from_screen(message.drop_point());
    lines_.push_back(std::format("{} {}, {}", LIBNGUI_TRANSLATE("Dropped at"),
                                 std::lround(at.x), std::lround(at.y)));

    if (ours) {
      Message answer(msg_drop_taken);
      (void)answer.add_string("by", LIBNGUI_TRANSLATE("the drop zone"));
      (void)message.send_reply(answer);
    }
    if (status_) {
      status_(
          std::format("{} {}", LIBNGUI_TRANSLATE("Dropped:"), what.front()));
    }
    invalidate();
  }

  std::function<void(std::string_view)> status_;
  std::vector<std::string> lines_;
  std::optional<gfx::Color> color_;
  bool hovering_ = false;
};

// \a content in a box labeled \a label.
std::unique_ptr<widgets::GroupBox> boxed(std::string_view name,
                                         std::string_view label,
                                         std::unique_ptr<View> content) {
  auto box = std::make_unique<widgets::GroupBox>(name);
  box->set_label(label);
  box->add_child(std::move(content));
  return box;
}

// The content is DragDropContent of drag_drop_window.ngui, built here by
// hand with the same names; its unnamed views have empty names (ADR-146,
// S4).
class DragDropWindow : public ShowcaseWindow {
 public:
  explicit DragDropWindow(gfx::Rect frame)
      : ShowcaseWindow(Topic::drag_drop, frame) {
    auto color_source = std::make_unique<DragSource>(
        "color_source", Payload::color, LIBNGUI_TRANSLATE("A color"),
        LIBNGUI_TRANSLATE("Stays in this application"));
    auto text_source = std::make_unique<DragSource>(
        "text_source", Payload::text, LIBNGUI_TRANSLATE("A text"),
        LIBNGUI_TRANSLATE("Also to other programs"));
    auto file_source = std::make_unique<DragSource>(
        "file_source", Payload::file, LIBNGUI_TRANSLATE("A file"),
        LIBNGUI_TRANSLATE("Also to a file manager"));
    auto drop_zone = std::make_unique<DropZone>("drop_zone");
    drop_zone->set_accessible_name(LIBNGUI_TRANSLATE("Drop zone"));
    // the application state they take after they are made
    const auto status = [this](std::string_view text) { set_status(text); };
    for (DragSource* source :
         {color_source.get(), text_source.get(), file_source.get()}) {
      source->set_reporter(status);
    }
    drop_zone->set_reporter(status);

    auto sources =
        std::make_unique<layout::GroupView>(layout::Orientation::vertical);
    layout::builder::Group<>(sources.get())
        .set_insets(layout::use_half_item_insets)
        .add(std::move(color_source))
        .add(std::move(text_source))
        .add(std::move(file_source))
        .add_glue();
    auto zone =
        std::make_unique<layout::GroupView>(layout::Orientation::vertical);
    layout::builder::Group<>(zone.get())
        .set_insets(layout::use_half_item_insets)
        .add(std::move(drop_zone), 1.0F);
    auto top =
        std::make_unique<layout::GroupView>(layout::Orientation::horizontal);
    layout::builder::Group<>(top.get())
        .add(boxed("sources_box", LIBNGUI_TRANSLATE("Drag from here"),
                   std::move(sources)))
        .add(boxed("zone_box", LIBNGUI_TRANSLATE("Drop here"), std::move(zone)),
             1.0F);

    // views of the toolkit that take drops by themselves
    auto notes = std::make_unique<widgets::TextView>("notes");
    notes->set_text(
        LIBNGUI_TRANSLATE("A text view takes dropped text where the mouse "
                          "is. Select some of this text and drag it to the "
                          "drop zone or to another program."));
    notes->set_accessible_name(LIBNGUI_TRANSLATE("Notes"));
    auto notes_scroll = std::make_unique<widgets::ScrollView>(
        "", std::move(notes), ViewFlags{}, false, true);
    notes_scroll->set_explicit_min_size({180, 80});
    auto color = std::make_unique<widgets::ColorControl>(
        "color_control", widgets::ColorControlLayout::cells32x8, 4.0F);
    auto views =
        std::make_unique<layout::GroupView>(layout::Orientation::horizontal);
    layout::builder::Group<>(views.get())
        .set_insets(layout::use_half_item_insets)
        .add(std::move(notes_scroll), 1.0F)
        .add(std::move(color));

    auto content =
        std::make_unique<layout::GroupView>(layout::Orientation::vertical);
    layout::builder::Group<>(content.get())
        .add(std::move(top), 1.0F)
        .add(boxed("views_box",
                   LIBNGUI_TRANSLATE("Views that take what they understand"),
                   std::move(views)));
    set_content(
        LIBNGUI_TRANSLATE(
            "Drag a source onto the places on the right, or out of this\n"
            "application: the color stays inside, the text goes to any\n"
            "program that takes text, the file to a file manager. Text and\n"
            "files from other programs can be dropped here too."),
        std::move(content));
  }
};

}  // namespace

std::unique_ptr<ShowcaseWindow> make_drag_drop_window(gfx::Rect frame) {
  return std::make_unique<DragDropWindow>(frame);
}

}  // namespace ngui_showcase_app
