// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

// What a look decides about labels, fields and focus rings since interface
// version 29: the font role of the labels of buttons, boxes and column titles
// and the color of the latter (specification 18.11, 18.14, 18.17), the
// background of text fields (18.13) and the ring around a button (18.14).

#include "look/stub_look.hpp"
#include "support/scoped_default.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/glyph_run.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/rrect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/text/font.hpp>
#include <libngui/text/font_text_system.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/button.hpp>
#include <libngui/widgets/column_list_view.hpp>
#include <libngui/widgets/column_types.hpp>
#include <libngui/widgets/group_box.hpp>
#include <libngui/widgets/spinner.hpp>
#include <libngui/widgets/text_field.hpp>
#include <libngui/widgets/text_view.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::test;

const gfx::Color title_color = gfx::Color::from_rgba8(90, 91, 92, 255);
const gfx::Color field_color = gfx::Color::from_rgba8(230, 231, 232, 255);
const gfx::Color disabled_color = gfx::Color::from_rgba8(240, 241, 242, 255);
const gfx::Color invalid_color = gfx::Color::from_rgba8(250, 200, 200, 255);
constexpr look::Insets ring_room{.left = 3, .top = 4, .right = 5, .bottom = 6};

// What LabelLook was asked to draw.
struct Seen {
  std::vector<std::string> label_styles;
  std::vector<gfx::Rect> frames;
  std::vector<look::ControlStateFlags> frame_flags;
  std::vector<gfx::Rect> rings;
  std::optional<gfx::Color> panel;
};
Seen& seen() {
  static Seen value;
  return value;
}

// A look that uses every hook of interface version 29.
class LabelLook : public StubLook {
 public:
  look::LookInfo info() const override {
    return {.id = "labels",
            .display_name = "Labels",
            .version = 1,
            .required = look::ConformanceLevel::c1,
            .extended_caps = {}};
  }

  std::optional<gfx::Color> text_control_background(
      const look::Palette& /*palette*/, const gfx::Color& panel,
      look::ControlStateFlags flags) const override {
    seen().panel = panel;
    if (flags.has(look::ControlState::disabled)) {
      return disabled_color;
    }
    return flags.has(look::ControlState::invalid) ? invalid_color : field_color;
  }
  text::FontRole button_font_role() const override {
    return text::FontRole::bold;
  }
  text::FontRole group_label_font_role() const override {
    return text::FontRole::plain;
  }
  text::FontRole column_title_font_role() const override {
    return text::FontRole::bold;
  }
  gfx::Color column_title_text_color(
      const look::Palette& /*palette*/) const override {
    return title_color;
  }
  look::Insets button_focus_insets(
      const text::TextSystem& /*text*/,
      look::ControlStateFlags /*flags*/) const override {
    return ring_room;
  }
  void draw_button_focus_ring(look::DrawContext& /*context*/,
                              const gfx::Rect& rect, const gfx::Color& /*base*/,
                              look::ControlStateFlags flags) const override {
    EXPECT_TRUE(flags.has(look::ControlState::focused));
    seen().rings.push_back(rect);
  }

  void do_draw_button_frame(look::DrawContext& /*context*/, gfx::Rect& rect,
                            const std::optional<gfx::Radii>& /*radii*/,
                            const gfx::Color& /*base*/,
                            const gfx::Color& /*background*/,
                            look::ControlStateFlags flags,
                            look::BorderFlags /*borders*/) const override {
    seen().frames.push_back(rect);
    seen().frame_flags.push_back(flags);
  }

  using StubLook::draw_label;
  void draw_label(look::DrawContext& context, std::string_view /*label*/,
                  gfx::ImageHandle /*icon*/, gfx::Rect /*rect*/,
                  const gfx::Color& /*base*/, look::ControlStateFlags /*flags*/,
                  const layout::Alignment& /*alignment*/,
                  const gfx::Color* /*text_color*/) const override {
    seen().label_styles.push_back(
        context.font != nullptr ? context.font->style() : "none");
  }
};

void use_look(Window& window, std::string_view id) {
  static const bool registered =
      look::LookRegistry::get_default()
          .add("labels", [] { return std::make_shared<const LabelLook>(); })
          .has_value();
  (void)registered;
  ASSERT_TRUE(window.set_control_look(id).has_value());
}

// The bundled fonts, in which bold is wider than plain.
std::unique_ptr<text::TextSystem> bundled() {
  return std::move(*text::FontTextSystem::create_bundled());
}

void record(View& view) {
  const gfx::extension::Caps caps;
  const look::Palette palette = look::Palette::current();
  (void)view.record_tree({.caps = caps,
                          .palette = palette,
                          .text = text::TextSystem::get_default(),
                          .scale = 1});
}

// A column that notes how its title is drawn.
class TitleColumn : public widgets::StringColumn {
 public:
  using StringColumn::StringColumn;

  void draw_title(View* /*parent*/, look::DrawContext& context,
                  gfx::Rect /*rect*/, const gfx::Color& color) override {
    style = context.font != nullptr ? context.font->style() : "none";
    text_color = color;
  }

  std::string style;
  std::optional<gfx::Color> text_color;
};

TEST(LookLabelsTest, AButtonsLabelHasTheRoleTheLookWants) {
  // What is tested: The preferred size of a button "Settings" and the font its
  //   label is drawn in, in a look with bold labels; then with a font of the
  //   program's; and a button in the look "be".
  // Success criteria: In the bold look the label is drawn bold, and the button
  //   is as much wider as the bold label is, besides the look's room for the
  //   ring. The program's font goes before the look's. In "be" the button is
  //   measured in the plain font.
  // Why it matters: GTK's buttons have bold labels. Measured plain and drawn
  //   bold, a label would be cut off.
  //
  // Given
  const auto text = bundled();
  const ScopedDefault<text::TextSystem> scoped(text.get());
  Window window({0, 0, 400, 200}, "buttons");
  use_look(window, "labels");
  auto* button = dynamic_cast<widgets::Button*>(
      window.add_child(std::make_unique<widgets::Button>(
          "button", "A long label for a button", nullptr)));
  const float bold = text->string_width(button->label(), text::FontRole::bold);
  const float plain =
      text->string_width(button->label(), text::FontRole::plain);
  seen() = {};

  // When
  const gfx::Size size = button->preferred_size();
  button->resize_to(size.w, size.h);
  record(*button);
  const std::vector<std::string> by_role = seen().label_styles;
  button->set_font(text::Font::plain());
  const gfx::Size own_size = button->preferred_size();
  record(*button);

  // Then
  ASSERT_GT(std::ceil(bold), std::ceil(plain));
  EXPECT_EQ(by_role, std::vector<std::string>{"Bold"});
  EXPECT_EQ(seen().label_styles.back(), "Regular");
  EXPECT_EQ(size.w - own_size.w, std::ceil(bold) - std::ceil(plain));
}

TEST(LookLabelsTest, AButtonKeepsRoomForItsFocusRing) {
  // What is tested: A button of its preferred size in a look that keeps the
  //   room 3, 4, 5, 6 around buttons: where its frame is drawn, without the
  //   focus and with it in an active window; its size against that of a look
  //   that keeps none.
  // Success criteria: The frame lies inside the room in both cases, and never
  //   hears of the focus; with the focus the ring is drawn once, around the
  //   whole button. The preferred size has the room in it.
  // Why it matters: GTK's focus ring lies outside a button. Drawn at the
  //   view's edge it would be cut off, drawn inside it covers the button.
  //
  // Given
  class NoRoom : public LabelLook {
   public:
    look::LookInfo info() const override {
      look::LookInfo info = LabelLook::info();
      info.id = "labels-no-room";
      return info;
    }
    look::Insets button_focus_insets(
        const text::TextSystem& /*text*/,
        look::ControlStateFlags /*flags*/) const override {
      return {.left = 0, .top = 0, .right = 0, .bottom = 0};
    }
  };
  static const bool registered =
      look::LookRegistry::get_default()
          .add("labels-no-room",
               [] { return std::make_shared<const NoRoom>(); })
          .has_value();
  (void)registered;
  const auto text = bundled();
  const ScopedDefault<text::TextSystem> scoped(text.get());
  Window window({0, 0, 400, 200}, "ring");
  use_look(window, "labels-no-room");
  auto* button = dynamic_cast<widgets::Button*>(window.add_child(
      std::make_unique<widgets::Button>("button", "OK", nullptr)));
  const gfx::Size bare = button->preferred_size();
  use_look(window, "labels");
  button->invalidate_layout();
  const gfx::Size size = button->preferred_size();
  button->resize_to(size.w, size.h);
  seen() = {};

  // When
  record(*button);
  const std::size_t rings_without = seen().rings.size();
  Message active(msg_window_activated);
  (void)active.add_bool("active", true);
  window.dispatch_message(&active, &window);
  button->make_focus(true);
  button->invalidate();
  record(*button);

  // Then
  const gfx::Rect inside{3, 4, size.w - 5, size.h - 6};
  EXPECT_EQ(size, (gfx::Size{bare.w + 8, bare.h + 10}));
  EXPECT_EQ(rings_without, 0U);
  EXPECT_EQ(seen().rings, (std::vector<gfx::Rect>{{0, 0, size.w, size.h}}));
  EXPECT_EQ(seen().frames, (std::vector<gfx::Rect>{inside, inside}));
  for (const look::ControlStateFlags flags : seen().frame_flags) {
    EXPECT_FALSE(flags.has(look::ControlState::focused));
  }
}

TEST(LookLabelsTest, OnlyTheDefaultButtonMayHaveRoomForItsRing) {
  // What is tested: A button in a look that keeps the room 3 around the
  //   default button and none around others: its preferred size and where its
  //   frame is drawn, before and after make_default(true).
  // Success criteria: As the default button it wants 6 more in width and
  //   height, and its frame lies 3 inside the view; before, the frame fills it.
  // Why it matters: In Adwaita only the ring of the accented button lies
  //   outside. Room around every button would make them smaller than the fields
  //   beside them.
  //
  // Given
  class DefaultRoom : public LabelLook {
   public:
    look::LookInfo info() const override {
      look::LookInfo info = LabelLook::info();
      info.id = "labels-default-room";
      return info;
    }
    look::Insets button_focus_insets(
        const text::TextSystem& /*text*/,
        look::ControlStateFlags flags) const override {
      const float room =
          flags.has(look::ControlState::default_button) ? 3.0F : 0.0F;
      return {.left = room, .top = room, .right = room, .bottom = room};
    }
  };
  (void)look::LookRegistry::get_default().add("labels-default-room", [] {
    return std::make_shared<const DefaultRoom>();
  });
  const auto text = bundled();
  const ScopedDefault<text::TextSystem> scoped(text.get());
  Window window({0, 0, 400, 200}, "default ring");
  use_look(window, "labels-default-room");
  auto* button = dynamic_cast<widgets::Button*>(window.add_child(
      std::make_unique<widgets::Button>("button", "OK", nullptr)));
  const gfx::Size plain = button->preferred_size();
  button->resize_to(plain.w, plain.h);
  seen() = {};
  record(*button);

  // When
  button->make_default(true);
  button->invalidate_layout();
  const gfx::Size standard = button->preferred_size();
  button->resize_to(standard.w, standard.h);
  button->invalidate();
  record(*button);

  // Then
  EXPECT_EQ(seen().frames,
            (std::vector<gfx::Rect>{{0, 0, plain.w, plain.h},
                                    {3, 3, standard.w - 3, standard.h - 3}}));
  EXPECT_EQ(standard, (gfx::Size{plain.w + 6, plain.h + 6}));
}

TEST(LookLabelsTest, ABoxsLabelHasTheRoleTheLookWants) {
  // What is tested: The width a box needs for a long label, in a look with
  //   plain labels and, after msg_look_changed, in the look "be".
  // Success criteria: The width differs by as much as the bold label is wider
  //   than the plain one, less the looks' other frames; the box's font() is the
  //   plain one, then the bold one.
  // Why it matters: GTK's frames have regular labels, Haiku's bold ones. A box
  //   must follow when the look changes while it is open.
  //
  // Given
  const auto text = bundled();
  const ScopedDefault<text::TextSystem> scoped(text.get());
  Window window({0, 0, 400, 200}, "boxes");
  use_look(window, "labels");
  auto* box = dynamic_cast<widgets::GroupBox*>(
      window.add_child(std::make_unique<widgets::GroupBox>("box")));
  box->set_label("A long label for a box that has nothing else in it");

  // When
  const std::string plain = box->font().style();
  use_look(window, "be");
  Message changed(msg_look_changed);
  box->message_received(&changed);
  const std::string bold = box->font().style();

  // Then
  EXPECT_EQ(plain, "Regular");
  EXPECT_EQ(bold, "Bold");
}

TEST(LookLabelsTest, ColumnTitlesHaveTheLooksFontAndColor) {
  // What is tested: The title of a column drawn in a look with bold gray
  //   titles and in the look "be", the width the column wants for its title,
  //   and the title with a color the program set.
  // Success criteria: Bold and the look's color, then the plain font and the
  //   panel's text color; the wanted width is that of the bold title and the
  //   margins. The program's color goes before the look's.
  // Why it matters: GTK's column titles are bold and gray; a width measured in
  //   the plain font would cut them off.
  //
  // Given
  const auto text = bundled();
  const ScopedDefault<text::TextSystem> scoped(text.get());
  Window window({0, 0, 400, 200}, "columns");
  use_look(window, "labels");
  auto* list = dynamic_cast<widgets::ColumnListView*>(
      window.add_child(std::make_unique<widgets::ColumnListView>(
          gfx::Rect{0, 0, 300, 150}, "list", follow_left_top, ViewFlags{},
          BorderStyle::none)));
  auto made = std::make_unique<TitleColumn>("Modification date", 120.0F, 10.0F,
                                            500.0F, text::TruncationMode::end);
  const TitleColumn* column = made.get();
  list->add_column(std::move(made), 0);
  const auto draw = [&] {
    for (std::int32_t i = 0; i < list->count_children(); i++) {
      list->child_at(i)->invalidate();
    }
    record(*list);
  };

  // When
  draw();
  const std::string style = column->style;
  const std::optional<gfx::Color> color = column->text_color;
  const float width = column->get_preferred_width(nullptr, list);
  list->set_color(widgets::ColumnListViewColor::header_text,
                  gfx::Color{1, 0, 0, 1});
  draw();
  const std::optional<gfx::Color> own = column->text_color;
  use_look(window, "be");
  draw();

  // Then
  EXPECT_EQ(style, "Bold");
  EXPECT_EQ(color, title_color);
  EXPECT_EQ(width,
            text->string_width("Modification date", text::FontRole::bold) +
                (2 * widgets::TitledColumn::text_margin));
  EXPECT_EQ(own, (gfx::Color{1, 0, 0, 1}));
  EXPECT_EQ(column->style, "none");
}

TEST(LookLabelsTest, TextFieldsHaveTheLooksBackground) {
  // What is tested: The background of the text view in a text field and in a
  //   spinner, in a look with a color for fields; the field disabled and marked
  //   as invalid; both after a change to the look "be" (msg_look_changed).
  // Success criteria: Both have the look's color, for which it was given the
  //   color around the field, and its other ones disabled and invalid. In "be"
  //   both have the color of documents again.
  // Why it matters: GTK's entries are a tint of the window without a border.
  //   The text view fills its own area: if it kept the color of documents, a
  //   white box would lie in the gray field.
  //
  // Given
  Window window({0, 0, 400, 200}, "fields");
  use_look(window, "labels");
  const gfx::Color document =
      look::Palette::current().get(look::ColorRole::document_background);
  const gfx::Color panel =
      look::Palette::current().get(look::ColorRole::panel_background);
  seen() = {};
  auto* field = dynamic_cast<widgets::TextField*>(window.add_child(
      std::make_unique<widgets::TextField>("field", "", "text", nullptr)));
  auto* spinner = dynamic_cast<widgets::Spinner*>(window.add_child(
      std::make_unique<widgets::Spinner>("spinner", "", nullptr)));

  // When
  const auto field_background = field->text_view()->view_color();
  const auto spinner_background = spinner->text_view()->view_color();
  const std::optional<gfx::Color> around = seen().panel;
  field->mark_as_invalid(true);
  const auto invalid = field->text_view()->view_color();
  field->mark_as_invalid(false);
  field->set_enabled(false);
  const auto disabled = field->text_view()->view_color();
  field->set_enabled(true);
  use_look(window, "be");
  Message changed(msg_look_changed);
  field->message_received(&changed);
  spinner->message_received(&changed);

  // Then
  EXPECT_EQ(field_background, field_color);
  EXPECT_EQ(spinner_background, field_color);
  EXPECT_EQ(around, panel);
  EXPECT_EQ(invalid, invalid_color);
  EXPECT_EQ(disabled, disabled_color);
  EXPECT_EQ(field->text_view()->view_color(), document);
  EXPECT_EQ(spinner->text_view()->view_color(), document);
}

}  // namespace
