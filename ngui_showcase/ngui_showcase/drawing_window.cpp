/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// Drawing: a view that draws itself with its Canvas (View::draw()): rects,
// rounded rects, ellipses, a ring, a linear gradient, a path, arcs, lines
// with their caps and Haiku's icons, in the colors of the window's palette.
// A click puts a mark where it lands: the window receives the mouse message,
// which the monitor shows with "where", and hands it to the view.

#include <ngui_showcase/commands.hpp>
#include <ngui_showcase/showcase_window.hpp>
#include <ngui_showcase/topic_windows.hpp>

#include <libngui/application.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/icon.hpp>
#include <libngui/gfx/line.hpp>
#include <libngui/gfx/linear_gradient.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/gfx/path.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/rrect.hpp>
#include <libngui/handler.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/group_view.hpp>
#include <libngui/layout/layout_builder.hpp>
#include <libngui/locale/catalog.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/button.hpp>
#include <libngui/widgets/check_box.hpp>
#include <libngui/widgets/control.hpp>
#include <libngui/widgets/slider.hpp>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <memory>
#include <numbers>
#include <string_view>
#include <utility>
#include <vector>

// The context of this file's texts, for LIBNGUI_TRANSLATE().
constexpr const char* translation_context = "Showcase";

namespace ngui_showcase_app {

namespace {

using namespace ngui;

constexpr std::uint32_t msg_radius = four_char_code("DRAD");
constexpr std::uint32_t msg_antialias = four_char_code("DAAL");
constexpr std::uint32_t msg_clear_marks = four_char_code("DCLR");
constexpr std::uint32_t msg_blending = four_char_code("DBLN");

// The icons on the canvas, as Haiku names them.
constexpr auto icon_names = std::to_array<std::string_view>(
    {"Alert_Info", "Alert_Warning", "Folder_generic", "App_Generic_2"});

// A five-pointed star around \a center.
gfx::Path star(gfx::Point center, float outer, float inner) {
  gfx::Path path;
  for (int point = 0; point < 10; point++) {
    const float radius = point % 2 == 0 ? outer : inner;
    const double angle = (-std::numbers::pi / 2) +
                         (static_cast<double>(point) * std::numbers::pi / 5);
    const gfx::Point at{
        center.x + (radius * static_cast<float>(std::cos(angle))),
        center.y + (radius * static_cast<float>(std::sin(angle)))};
    if (point == 0) {
      path.move_to(at);
    } else {
      path.line_to(at);
    }
  }
  path.close();
  return path;
}

// The canvas: shapes in the palette's colors, and the marks of clicks.
class CanvasView : public View {
 public:
  CanvasView()
      : View(gfx::Rect{0, 0, 520, 300}, "canvas", follow_all,
             ViewFlag::will_draw | ViewFlag::full_update_on_resize) {
    set_explicit_min_size({520, 300});
  }

  void set_radius(float radius) {
    radius_ = radius;
    invalidate();
  }

  void set_antialias(bool antialias) {
    antialias_ = antialias;
    invalidate();
  }

  void clear_marks() {
    marks_.clear();
    invalidate();
  }

  [[nodiscard]] std::size_t count_marks() const { return marks_.size(); }

  void mouse_down(gfx::Point where) override {
    marks_.push_back(where);
    invalidate();
  }

  void draw(look::DrawContext& context) override {
    const look::Palette& palette = context.palette;
    gfx::Canvas& canvas = context.canvas;
    const gfx::Color accent = palette.get(look::ColorRole::status_bar);
    const gfx::Color text = palette.get(look::ColorRole::document_text);
    const gfx::Color border = palette.get(look::ColorRole::control_border);
    const auto paint = [this](gfx::Color color, float width = 1.0F) {
      return gfx::Paint{
          .color = color, .stroke_width = width, .antialias = antialias_};
    };

    // the paper
    const gfx::Rect area = bounds();
    canvas.fill_rect(area,
                     paint(palette.get(look::ColorRole::document_background)));
    canvas.stroke_rect(
        {area.x0 + 0.5F, area.y0 + 0.5F, area.x1 - 0.5F, area.y1 - 0.5F},
        paint(border));

    // a rounded rect filled with a gradient from the accent to the success
    // color, its radius from the slider
    const gfx::Rect card{20, 20, 180, 120};
    const std::array<gfx::GradientStop, 2> stops = {
        gfx::GradientStop{.offset = 0, .color = accent},
        gfx::GradientStop{.offset = 1,
                          .color = palette.get(look::ColorRole::success)}};
    gfx::Paint gradient = paint(accent);
    if (auto made = gfx::LinearGradient::create({card.x0, card.y0},
                                                {card.x1, card.y1}, stops)) {
      gradient.gradient = *made;
    }
    canvas.fill_rrect({.rect = card, .radii = gfx::Radii::uniform(radius_)},
                      gradient);
    canvas.stroke_rrect({.rect = card, .radii = gfx::Radii::uniform(radius_)},
                        paint(text));

    // an ellipse and a ring
    canvas.fill_ellipse({200, 20, 300, 120},
                        paint(palette.get(look::ColorRole::failure)));
    const gfx::Rect outer{320, 20, 420, 120};
    canvas.fill_ring(
        {.rect = outer, .radii = gfx::Radii::uniform(50)},
        {.rect = {340, 40, 400, 100}, .radii = gfx::Radii::uniform(30)},
        paint(palette.get(look::ColorRole::link_text)));

    // a star, filled and outlined
    const gfx::Path shape = star({470, 70}, 45, 18);
    canvas.fill_path(shape,
                     paint(palette.get(look::ColorRole::control_highlight)));
    canvas.stroke_path(shape, paint(text, 1.5F));

    // arcs as progress rings
    for (int index = 0; index < 4; index++) {
      const float left = 20 + (static_cast<float>(index) * 70);
      const gfx::Rect oval{left, 150, left + 50, 200};
      canvas.stroke_arc(oval, 0, 360, paint(border, 6));
      gfx::Paint arc = paint(accent, 6);
      arc.cap = gfx::Paint::Cap::round;
      canvas.stroke_arc(oval, -90, 90.0F * static_cast<float>(index + 1), arc);
    }

    // lines with their caps
    const std::array<gfx::Paint::Cap, 3> caps = {
        gfx::Paint::Cap::butt, gfx::Paint::Cap::round, gfx::Paint::Cap::square};
    for (std::size_t index = 0; index < caps.size(); index++) {
      const float y = 150 + (static_cast<float>(index) * 25);
      gfx::Paint line = paint(text, 9);
      line.cap = caps.at(index);
      const std::array<gfx::Point, 2> points = {gfx::Point{320, y},
                                                gfx::Point{480, y}};
      canvas.stroke_polyline(points, false, line);
    }

    // a fan of thin lines, each in its own color
    std::vector<gfx::Line> fan;
    for (int index = 0; index <= 12; index++) {
      const double angle = std::numbers::pi * static_cast<double>(index) / 12;
      const float amount = static_cast<float>(index) / 12;
      fan.push_back(gfx::Line{
          .p0 = {100, 290},
          .p1 = {100 + (80 * static_cast<float>(std::cos(angle))),
                 290 - (70 * static_cast<float>(std::sin(angle)))},
          .color = {(accent.r * (1 - amount)) + (text.r * amount),
                    (accent.g * (1 - amount)) + (text.g * amount),
                    (accent.b * (1 - amount)) + (text.b * amount), 1}});
    }
    canvas.draw_lines(fan, 1.5F, gfx::Paint::Cap::round);

    // Haiku's icons, drawn for the scale of the window
    draw_icons(context, {240, 230});

    // the marks of the clicks
    for (const gfx::Point& mark : marks_) {
      const gfx::RRect dot{
          .rect = {mark.x - 6, mark.y - 6, mark.x + 6, mark.y + 6},
          .radii = gfx::Radii::uniform(6)};
      canvas.fill_rrect(dot, paint(accent));
      canvas.stroke_rrect(dot, paint(text));
    }
  }

 private:
  void draw_icons(look::DrawContext& context, gfx::Point origin) const {
    float x = origin.x;
    for (const gfx::Icon& icon : icons_) {
      icon.draw(context.canvas, {x, origin.y}, context.scale);
      x += icon.size().w + 12;
    }
  }

  std::vector<gfx::Point> marks_;
  // Haiku's icons at 48 logical pixels; each draws itself for the scale of
  // the window.
  std::vector<gfx::Icon> icons_ = [] {
    std::vector<gfx::Icon> icons;
    icons.reserve(icon_names.size());
    for (const std::string_view name : icon_names) {
      icons.push_back(gfx::Icon::system(name, {48, 48}));
    }
    return icons;
  }();
  float radius_ = 12;
  bool antialias_ = true;
};

// The content is DrawingContent of drawing_window.ngui, built here by hand
// with the same names; its unnamed views have empty names (ADR-146, S4).
class DrawingWindow : public ShowcaseWindow {
 public:
  explicit DrawingWindow(gfx::Rect frame)
      : ShowcaseWindow(Topic::drawing, frame) {
    auto canvas = std::make_unique<CanvasView>();
    canvas->set_accessible_name(LIBNGUI_TRANSLATE("Canvas"));
    canvas_ = canvas.get();
    auto radius = std::make_unique<widgets::Slider>(
        "radius", LIBNGUI_TRANSLATE("Corner radius"),
        std::make_unique<Message>(msg_radius), 0, 50,
        layout::Orientation::horizontal);
    radius->set_modification_message(std::make_unique<Message>(msg_radius));
    radius->set_value(12);
    radius_ = radius.get();
    auto antialias = std::make_unique<widgets::CheckBox>(
        "antialias", LIBNGUI_TRANSLATE("Anti-aliasing"),
        std::make_unique<Message>(msg_antialias));
    antialias->set_value(widgets::control_on);
    auto blending = std::make_unique<widgets::CheckBox>(
        "blending", LIBNGUI_TRANSLATE("Linear blending (all windows)"),
        std::make_unique<Message>(msg_blending));
    blending->set_value(Application::blending() ==
                                gfx::extension::Blending::linear
                            ? widgets::control_on
                            : widgets::control_off);
    auto options =
        std::make_unique<layout::GroupView>(layout::Orientation::horizontal);
    layout::builder::Group<>(options.get())
        .add(std::move(antialias))
        .add(std::move(blending))
        .add_glue()
        .add(std::make_unique<widgets::Button>(
            "clear_marks", LIBNGUI_TRANSLATE("Clear marks"),
            std::make_unique<Message>(msg_clear_marks)));
    auto content =
        std::make_unique<layout::GroupView>(layout::Orientation::vertical);
    layout::builder::Group<>(content.get())
        .add(std::move(canvas), 1.0F)
        .add(std::move(radius))
        .add(std::move(options));
    set_content(
        LIBNGUI_TRANSLATE(
            "The view below draws itself with its Canvas, in the colors of\n"
            "the window's palette: switch to dark colors or another look and\n"
            "it follows. Click it: the mouse message reaches the window, "
            "which\n"
            "hands it to the view, and a mark appears."),
        std::move(content));
  }

  void message_received(Message* message) override {
    switch (message->what) {
      case msg_radius:
        canvas_->set_radius(static_cast<float>(radius_->value()));
        set_status(std::format("{} {}", LIBNGUI_TRANSLATE("Corner radius:"),
                               radius_->value()));
        return;
      case msg_antialias:
        canvas_->set_antialias(message->get_int32("be:value", 0) ==
                               widgets::control_on);
        return;
      case msg_blending:
        Application::set_blending(message->get_int32("be:value", 0) ==
                                          widgets::control_on
                                      ? gfx::extension::Blending::linear
                                      : gfx::extension::Blending::encoded);
        return;
      case msg_clear_marks:
        canvas_->clear_marks();
        set_status(LIBNGUI_TRANSLATE("No marks."));
        return;
      default:
        ShowcaseWindow::message_received(message);
    }
  }

  void dispatch_message(Message* message, Handler* handler) override {
    const std::size_t marks = canvas_->count_marks();
    ShowcaseWindow::dispatch_message(message, handler);
    if (canvas_->count_marks() != marks) {
      set_status(std::format("{} {}", LIBNGUI_TRANSLATE("Marks:"),
                             canvas_->count_marks()));
    }
  }

 private:
  CanvasView* canvas_ = nullptr;
  widgets::Slider* radius_ = nullptr;
};

}  // namespace

std::unique_ptr<ShowcaseWindow> make_drawing_window(gfx::Rect frame) {
  return std::make_unique<DrawingWindow>(frame);
}

}  // namespace ngui_showcase_app
