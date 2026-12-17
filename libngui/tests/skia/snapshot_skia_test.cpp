/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/application.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/test/image_compare.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/control.hpp>
#include <libngui/window.hpp>

#include <chrono>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include <gtest/gtest.h>

#include <libngui/app_defs.hpp>
#include <libngui/gfx/backend_registry.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/skia_backend.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/platform/headless_platform.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/test/gtest.hpp>
#include <libngui/test/image.hpp>
#include <libngui/text/font_text_system.hpp>
#include <libngui/widgets/button.hpp>
#include <libngui/widgets/check_box.hpp>
#include <libngui/widgets/group_box.hpp>
#include <libngui/widgets/menu_field.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/widgets/pop_up_menu.hpp>
#include <libngui/widgets/radio_button.hpp>
#include <libngui/widgets/status_bar.hpp>
#include <libngui/widgets/switch.hpp>
#include <libngui/widgets/text_field.hpp>

namespace {

using namespace ngui;
using namespace ngui::test;
using namespace std::chrono_literals;

// A form drawn by Skia: a box with a button, a checked check box, a text
// field with text, and a menu field with a pop-up menu.
class FormWindow : public Window {
 public:
  FormWindow() : Window({100, 100, 340, 260}, "Form", WindowLook::titled) {
    (void)use_backend(std::make_unique<gfx::SkiaBackend>());
    auto box =
        std::make_unique<widgets::GroupBox>(gfx::Rect{10, 10, 230, 150}, "box");
    box->add_child(std::make_unique<widgets::Button>(
        gfx::Rect{10, 10, 90, 35}, "ok", "OK", std::make_unique<Message>(1)));
    auto check = std::make_unique<widgets::CheckBox>(
        gfx::Rect{10, 45, 200, 65}, "check", "Save automatically", nullptr);
    check->set_value(widgets::control_on);
    box->add_child(std::move(check));
    box->add_child(std::make_unique<widgets::TextField>(
        gfx::Rect{10, 75, 210, 100}, "name", "Name:", "Haiku", nullptr));
    auto pop_up = std::make_unique<widgets::PopUpMenu>("size");
    for (const char* label : {"Small", "Medium", "Large"}) {
      pop_up->add_item(std::make_unique<widgets::MenuItem>(
          label, std::make_unique<Message>(2)));
    }
    pop_up->item_at(1)->set_marked(true);
    auto field = std::make_unique<widgets::MenuField>(
        gfx::Rect{10, 108, 200, 132}, "size", "Size:", std::move(pop_up), true);
    field->set_divider(40);
    box->add_child(std::move(field));
    add_child(std::move(box));
  }
};

// A window "Accent" drawn by Skia with what the accent color paints
// (Palette::with_accent()): a checked check box with the keyboard focus, a
// selected radio button, a switch that is on and a status bar at 40 of
// 100.
class AccentWindow : public Window {
 public:
  AccentWindow() : Window({100, 100, 320, 230}, "Accent", WindowLook::titled) {
    (void)use_backend(std::make_unique<gfx::SkiaBackend>());
    View& panel = *add_child(std::make_unique<View>(
        gfx::Rect{0, 0, 220, 130}, "panel", follow_all, ViewFlag::will_draw));
    panel.set_view_color(look::ColorRole::panel_background);
    auto check = std::make_unique<widgets::CheckBox>(gfx::Rect{10, 10, 110, 30},
                                                     "check", "Check", nullptr);
    check->set_value(widgets::control_on);
    widgets::CheckBox& focused =
        dynamic_cast<widgets::CheckBox&>(*panel.add_child(std::move(check)));
    auto radio = std::make_unique<widgets::RadioButton>(
        gfx::Rect{120, 10, 210, 30}, "radio", "Radio", nullptr);
    radio->set_value(widgets::control_on);
    panel.add_child(std::move(radio));
    auto on = std::make_unique<widgets::Switch>(gfx::Rect{10, 38, 210, 62},
                                                "switch", "Switch", nullptr);
    on->set_value(widgets::control_on);
    panel.add_child(std::move(on));
    auto bar = std::make_unique<widgets::StatusBar>(gfx::Rect{10, 70, 210, 120},
                                                    "bar", "Status");
    bar->set_to(40);
    panel.add_child(std::move(bar));
    focused.make_focus(true);
  }
};

// The application with the bundled fonts, its form (or the window that
// \a make_window makes once the application runs) open.
class FormApp {
 public:
  explicit FormApp(std::unique_ptr<Window> (*make_window)() = nullptr)
      : text_(std::move(*text::FontTextSystem::create_bundled())),
        app_("application/x-vnd.ngui-snapshot-skia-test") {
    (void)gfx::SkiaBackend::add_to_registry(
        gfx::BackendRegistry::get_default());
    text::TextSystem::set_default(text_.get());
    driver_ = std::make_unique<Driver>(app_);
    std::unique_ptr<Window> window =
        make_window != nullptr ? make_window() : std::make_unique<FormWindow>();
    title_ = window->title();
    window->show();
    window_ = *Looper::run(std::move(window));
    (void)driver_->wait_for_idle();
  }

  ~FormApp() {
    (void)window_.send_message(msg_quit_requested);
    (void)window_.wait_for_looper_quit(5s);
    driver_.reset();
    text::TextSystem::set_default(nullptr);
  }
  FormApp(const FormApp&) = delete;
  FormApp& operator=(const FormApp&) = delete;
  FormApp(FormApp&&) = delete;
  FormApp& operator=(FormApp&&) = delete;

  Driver& drive() { return *driver_; }

  WindowRef window() { return driver_->window(title_); }

 private:
  TestEnvironment environment_;
  std::string title_;
  std::unique_ptr<text::FontTextSystem> text_;
  Application app_;
  std::unique_ptr<Driver> driver_;
  Messenger window_;
};

// Whether \a part is \a whole's pixels from (\a left, \a top) on.
bool is_part_of(const Image& part, const Image& whole, std::int32_t left,
                std::int32_t top) {
  if (part.is_empty()) {
    return false;
  }
  for (std::int32_t y = 0; y < part.height(); y++) {
    for (std::int32_t x = 0; x < part.width(); x++) {
      if (!(part.at(x, y) == whole.at(left + x, top + y))) {
        return false;
      }
    }
  }
  return true;
}

TEST(SnapshotSkiaTest, SnapshotsAreWhatTheWindowShows) {
  // What is tested: A form drawn by Skia: the frame it shows
  // (capture_frame()) and its snapshot; a snapshot of the OK button's area;
  // the box's own snapshot (View::snapshot()); a snapshot at scale 2; the
  // snapshot as a PNG; the window against its reference snapshot
  // (LIBNGUI_EXPECT_IMAGE_SNAPSHOT with the window).
  // Success criteria: The snapshot is the frame shown, pixel for pixel
  // (rule S2). The area and the box are exactly those parts of it. At
  // scale 2 it is twice as large. The PNG, decoded, is the snapshot. The
  // window matches SnapshotSkiaTest_Form.be.light.skia.{1,2}x.png within the
  // text tolerance. Why it matters: Screenshots must show what users see, so
  // that tests, reports and documentation can rely on them
  // (specification 19.1).
  //
  // Given
  FormApp app;
  const WindowRef window = app.window();

  // When
  const auto shown = window.capture_frame();
  const auto snapshot = window.snapshot();
  const std::optional<gfx::Rect> ok = window.find("ok").frame();
  const std::optional<gfx::Rect> box_frame = window.find("box").frame();
  ngui::SnapshotOptions button;
  button.area = ok;
  const auto button_shot = window.snapshot(button);
  std::optional<std::expected<gfx::Bitmap, Error>> box_shot;
  (void)window.find("box").run([&](View& box) { box_shot = box.snapshot(); });
  ngui::SnapshotOptions twice;
  twice.scale = 2;
  const auto doubled = window.snapshot(twice);
  ASSERT_TRUE(snapshot.has_value()) << snapshot.error().message;
  const auto png = gfx::encode_png(*snapshot, "skia");

  // Then
  ASSERT_TRUE(shown.has_value()) << shown.error().message;
  const Image image = Image::from_bitmap(*snapshot);
  EXPECT_EQ(Image::from_bitmap(*shown), image);
  if (!ok.has_value()) {
    FAIL() << "ok has no value";
  }
  ASSERT_TRUE(button_shot.has_value());
  EXPECT_TRUE(is_part_of(Image::from_bitmap(*button_shot), image,
                         static_cast<std::int32_t>(ok->x0),
                         static_cast<std::int32_t>(ok->y0)));
  if (!box_frame.has_value()) {
    FAIL() << "box_frame has no value";
  }
  if (!box_shot.has_value() || !box_shot->has_value()) {
    FAIL() << "box_shot has no value";
  }
  EXPECT_TRUE(is_part_of(Image::from_bitmap(**box_shot), image,
                         static_cast<std::int32_t>(box_frame->x0),
                         static_cast<std::int32_t>(box_frame->y0)));
  ASSERT_TRUE(doubled.has_value());
  EXPECT_EQ(doubled->bounds().width(), 2 * snapshot->bounds().width());
  ASSERT_TRUE(png.has_value()) << png.error().message;
  const auto decoded = decode_png(*png);
  ASSERT_TRUE(decoded.has_value());
  EXPECT_EQ(*decoded, image);
  for (const float scale : {1.0F, 2.0F}) {
    LIBNGUI_EXPECT_IMAGE_SNAPSHOT(window, "Form",
                                  {.look = "be",
                                   .scheme = "light",
                                   .backend = "skia",
                                   .scale = scale,
                                   .tolerance = Tolerance::text()});
  }
}

// Makes a look current for the life of the object, then "be" again.
class CurrentLook {
 public:
  explicit CurrentLook(std::string_view id) {
    (void)look::LookRegistry::get_default().set_current(id);
  }

  ~CurrentLook() { (void)look::LookRegistry::get_default().set_current("be"); }

  CurrentLook(const CurrentLook&) = delete;
  CurrentLook& operator=(const CurrentLook&) = delete;
  CurrentLook(CurrentLook&&) = delete;
  CurrentLook& operator=(CurrentLook&&) = delete;
};

TEST(SnapshotSkiaTest, TheFormInTheHaikuLook) {
  // What is tested: The form of SnapshotsAreWhatTheWindowShows, opened
  // while the Haiku look is current, against its reference snapshot.
  // Success criteria: It matches
  // SnapshotSkiaTest_Form.haiku.light.skia.{1,2}x.png within the text
  // tolerance: the same controls and texts as in the BeOS look, drawn with
  // Haiku's gradients and rounded corners. Why it matters: The ported look must
  // work with real controls, their layout and their labels, not only method by
  // method; the reference, checked by eye against Haiku, pins that.
  //
  // Given
  const CurrentLook haiku("haiku");
  FormApp app;

  // When
  const WindowRef window = app.window();

  // Then
  for (const float scale : {1.0F, 2.0F}) {
    LIBNGUI_EXPECT_IMAGE_SNAPSHOT(window, "Form",
                                  {.look = "haiku",
                                   .scheme = "light",
                                   .backend = "skia",
                                   .scale = scale,
                                   .tolerance = Tolerance::text()});
  }
}

TEST(SnapshotSkiaTest, TheFormInTheDarkColors) {
  // What is tested: The form of SnapshotsAreWhatTheWindowShows in the BeOS
  // look after the application switched to Haiku's dark colors
  // (ColorScheme::dark), against its reference snapshot.
  // Success criteria: It matches SnapshotSkiaTest_Form.be.dark.skia.{1,2}x.png
  // within the text tolerance: the same controls on Haiku's dark panel, a
  // black text field with light text, light labels.
  // Why it matters: Dark mode shows Haiku's dark colors through the looks
  // and the views' UI colors; the reference, checked by eye, pins that the
  // whole window follows (module G6).
  //
  // Given
  FormApp app;

  // When
  Application::set_color_scheme(ColorScheme::dark);
  ASSERT_TRUE(app.drive().wait_for_idle().has_value());
  const WindowRef window = app.window();

  // Then
  for (const float scale : {1.0F, 2.0F}) {
    LIBNGUI_EXPECT_IMAGE_SNAPSHOT(window, "Form",
                                  {.look = "be",
                                   .scheme = "dark",
                                   .backend = "skia",
                                   .scale = scale,
                                   .tolerance = Tolerance::text()});
  }
  Application::set_color_scheme(ColorScheme::light);
}

TEST(SnapshotSkiaTest, TheAccentColorMatchesItsSnapshots) {
  // What is tested: The window "Accent" (active, with a checked check box
  //   that has the focus, a selected radio button, a switch that is on and
  //   a status bar) after the application chose an orange accent color of
  //   its own (set_accent_color(color)), in the looks "be", "haiku" and
  //   "flat", in the light and in the dark colors (ColorScheme), against
  //   its reference snapshots.
  // Success criteria: Each matches SnapshotSkiaTest_Accent.<look>.<scheme>
  //   .skia.{1,2}x.png within the text tolerance: the
  //   check mark, the radio dot, the switch and the status bar's fill in
  //   the colors Haiku's Appearance preferences derive from the accent, the
  //   focus mark (BeOS: the label's underline, Haiku and flat: the check
  //   box's frame) in its navigation color, the rest in the scheme's
  //   colors.
  // Why it matters: An accent applies in every scheme (module G6) and
  //   changes four roles only; one window per look and scheme pins them.
  //
  // Given
  for (const char* look : {"be", "haiku", "flat"}) {
    const CurrentLook current(look);
    for (const auto& [scheme, scheme_name] :
         {std::pair{ColorScheme::light, "light"},
          std::pair{ColorScheme::dark, "dark"}}) {
      FormApp app([]() -> std::unique_ptr<Window> {
        return std::make_unique<AccentWindow>();
      });

      // When
      Application::set_color_scheme(scheme);
      Application::set_accent_color(gfx::Color::from_rgba8(232, 110, 20));
      const WindowRef window = app.window();
      window.platform_window()->activate();
      ASSERT_TRUE(app.drive().wait_for_idle().has_value());

      // Then
      for (const float scale : {1.0F, 2.0F}) {
        LIBNGUI_EXPECT_IMAGE_SNAPSHOT(window, "Accent",
                                      {.look = look,
                                       .scheme = scheme_name,
                                       .backend = "skia",
                                       .scale = scale,
                                       .tolerance = Tolerance::text()});
      }
      Application::set_color_scheme(ColorScheme::light);
      Application::set_accent_color(AccentColor::system);
    }
  }
}

TEST(SnapshotSkiaTest, TheFormInLinearLight) {
  // What is tested: The form of SnapshotsAreWhatTheWindowShows in the BeOS
  // look after the application switched to blending in linear light
  // (Application::set_blending(linear)), against its reference snapshot.
  // Success criteria: It matches
  // SnapshotSkiaTest_LinearForm.be.light.skia.{1,2}x.png within the text
  // tolerance: the same controls and colors, with lighter antialiased edges and
  // text and gradients that run in linear light. Why it matters: The reference,
  // checked by eye, pins what linear blending does to a whole window
  // (specification 24.1).
  //
  // Given
  FormApp app;

  // When
  Application::set_blending(gfx::extension::Blending::linear);
  ASSERT_TRUE(app.drive().wait_for_idle().has_value());
  const WindowRef window = app.window();

  // Then
  for (const float scale : {1.0F, 2.0F}) {
    LIBNGUI_EXPECT_IMAGE_SNAPSHOT(window, "LinearForm",
                                  {.look = "be",
                                   .scheme = "light",
                                   .backend = "skia",
                                   .scale = scale,
                                   .tolerance = Tolerance::text()});
  }
  Application::set_blending(gfx::extension::Blending::encoded);
}

TEST(SnapshotSkiaTest, PartialFramesShowWhatFullFramesShow) {
  // What is tested: The form on the headless platform; the check box
  // clicked, a letter typed into the text field, the check box clicked
  // again, each followed by the frame the window presents.
  // Success criteria: After each change the presented frame (rastered
  // only where views changed) is pixel for pixel what the window draws
  // whole for a snapshot.
  // Why it matters: A window rasters only the changed areas
  // (specification 24.12); what it shows must not depend on that.
  //
  // Given
  FormApp app;
  WindowRef window = app.window();
  const auto shown = [&app]() -> Image {
    for (platform::HeadlessWindow* platform_window :
         app.drive().platform().windows()) {
      const auto frame = platform_window->last_frame();
      if (!platform_window->is_popup() && frame != nullptr) {
        return Image::from_cpu_pixels({.width = frame->width,
                                       .height = frame->height,
                                       .stride = frame->stride,
                                       .format = frame->format,
                                       .bytes = frame->bytes});
      }
    }
    return {};
  };
  const auto whole = [&window]() {
    const auto snapshot = window.snapshot();
    return snapshot.has_value() ? Image::from_bitmap(*snapshot) : Image();
  };

  // When / Then
  ASSERT_TRUE(
      app.drive().click(window.find<widgets::CheckBox>("check")).has_value());
  ASSERT_TRUE(app.drive().wait_for_idle().has_value());
  EXPECT_EQ(shown(), whole());
  ASSERT_TRUE(app.drive()
                  .type(window.find<widgets::TextField>("name"), "s")
                  .has_value());
  ASSERT_TRUE(app.drive().wait_for_idle().has_value());
  EXPECT_EQ(shown(), whole());
  ASSERT_TRUE(
      app.drive().click(window.find<widgets::CheckBox>("check")).has_value());
  ASSERT_TRUE(app.drive().wait_for_idle().has_value());
  EXPECT_EQ(shown(), whole());
}

TEST(SnapshotSkiaTest, TheFormInTheFlatLook) {
  // What is tested: The form of SnapshotsAreWhatTheWindowShows, opened
  // while the flat look is current, against its reference snapshot.
  // Success criteria: It matches
  // SnapshotSkiaTest_Form.flat.light.skia.{1,2}x.png within the text tolerance:
  // the same controls, texts and layout as in the Haiku look, with the flat
  // look's buttons, menu field, text field and frames. Why it matters: The flat
  // look derives from the Haiku look and keeps its metrics; with real controls,
  // their layout and labels it must look as Haiku's flat look does.
  //
  // Given
  const CurrentLook flat("flat");
  FormApp app;

  // When
  const WindowRef window = app.window();

  // Then
  for (const float scale : {1.0F, 2.0F}) {
    LIBNGUI_EXPECT_IMAGE_SNAPSHOT(window, "Form",
                                  {.look = "flat",
                                   .scheme = "light",
                                   .backend = "skia",
                                   .scale = scale,
                                   .tolerance = Tolerance::text()});
  }
}

TEST(SnapshotSkiaTest, SwitchingTheLookIsLikeStartingInIt) {
  // What is tested: The form opened in the BeOS look, then the current
  // look switched to "haiku" while it runs, then back to "be".
  // Success criteria: After the switch the window matches
  // SnapshotSkiaTest_Form.haiku.light.skia.{1,2}x.png, the reference of the
  // form started in the Haiku look; after switching back it is pixel for pixel
  // the image from before the switch.
  // Why it matters: Specification 18.7: after SetCurrent(b) in a running
  // window, the image must be the one after a restart with look b; that
  // holds only if the window lays out and draws everything anew (L11).
  //
  // Given
  const CurrentLook be("be");
  FormApp app;
  const WindowRef window = app.window();
  const auto before = window.snapshot();

  // When
  ASSERT_TRUE(
      look::LookRegistry::get_default().set_current("haiku").has_value());
  ASSERT_TRUE(app.drive().wait_for_idle().has_value());

  // Then
  for (const float scale : {1.0F, 2.0F}) {
    LIBNGUI_EXPECT_IMAGE_SNAPSHOT(window, "Form",
                                  {.look = "haiku",
                                   .scheme = "light",
                                   .backend = "skia",
                                   .scale = scale,
                                   .tolerance = Tolerance::text()});
  }

  // When
  ASSERT_TRUE(look::LookRegistry::get_default().set_current("be").has_value());
  ASSERT_TRUE(app.drive().wait_for_idle().has_value());
  const auto after = window.snapshot();

  // Then
  ASSERT_TRUE(before.has_value() && after.has_value());
  EXPECT_EQ(Image::from_bitmap(*after), Image::from_bitmap(*before));
}

TEST(SnapshotSkiaTest, PopupsAreLaidOverWhenAsked) {
  // What is tested: The form with its menu field's pop-up menu open
  // (clicked by the driver): a snapshot without and one with its popups.
  // Success criteria: Both have the window's size. Outside the menu they
  // are the same; inside it they differ (the menu is laid over), as
  // rule S3 has it.
  // Why it matters: A screenshot of an open menu shows the menu, as the
  // user sees it, only when asked for.
  //
  // Given
  FormApp app;
  const WindowRef window = app.window();
  ASSERT_TRUE(app.drive().click(window.find("size")).has_value());
  ASSERT_TRUE(app.drive().wait_for_idle().has_value());
  gfx::Rect menu{0, 0, 0, 0};
  for (WindowRef const& other : app.drive().windows()) {
    platform::HeadlessWindow* platform_window = other.platform_window();
    if (platform_window != nullptr && platform_window->is_popup()) {
      menu = platform_window->frame();
    }
  }

  // When
  const auto without = window.snapshot();
  ngui::SnapshotOptions popups;
  popups.include_popups = true;
  const auto with = window.snapshot(popups);

  // Then
  ASSERT_GT(menu.width(), 0);
  ASSERT_TRUE(without.has_value());
  ASSERT_TRUE(with.has_value());
  const Image plain = Image::from_bitmap(*without);
  const Image laid = Image::from_bitmap(*with);
  ASSERT_EQ(plain.width(), laid.width());
  ASSERT_EQ(plain.height(), laid.height());
  const gfx::Rect frame = window.frame();
  const gfx::Rect inside{menu.x0 - frame.x0, menu.y0 - frame.y0,
                         menu.x1 - frame.x0, menu.y1 - frame.y0};
  int different_inside = 0;
  int different_outside = 0;
  for (std::int32_t y = 0; y < plain.height(); y++) {
    for (std::int32_t x = 0; x < plain.width(); x++) {
      if (plain.at(x, y) == laid.at(x, y)) {
        continue;
      }
      const bool in = static_cast<float>(x) >= inside.x0 &&
                      static_cast<float>(x) < inside.x1 &&
                      static_cast<float>(y) >= inside.y0 &&
                      static_cast<float>(y) < inside.y1;
      (in ? different_inside : different_outside)++;
    }
  }
  EXPECT_GT(different_inside, 100);
  EXPECT_EQ(different_outside, 0);
}

TEST(SnapshotSkiaTest, ABitmapBecomesAPngByThePreferredBackend) {
  // What is tested: gfx::encode_png() without a backend name, with Skia
  // registered, of a 2 × 1 B_RGB32 bitmap with a red and a blue pixel.
  // Success criteria: The PNG decodes to 2 × 1 pixels, red then blue,
  // opaque.
  // Why it matters: Programs save bitmaps without knowing the backends;
  // the preferred one must encode them with their colors in order.
  //
  // Given
  (void)gfx::SkiaBackend::add_to_registry(gfx::BackendRegistry::get_default());
  gfx::Bitmap bitmap({0, 0, 2, 1}, gfx::ColorSpace::rgb32);
  const std::span<std::uint8_t> bits = bitmap.bits();
  // B, G, R, unused in memory
  bits[2] = 0xff;
  bits[4] = 0xff;

  // When
  const auto png = gfx::encode_png(bitmap);

  // Then
  ASSERT_TRUE(png.has_value()) << png.error().message;
  const auto decoded = decode_png(*png);
  ASSERT_TRUE(decoded.has_value()) << decoded.error().message;
  EXPECT_EQ(decoded->width(), 2);
  EXPECT_EQ(decoded->height(), 1);
  EXPECT_EQ(decoded->at(0, 0), (Rgba8{.r = 255, .g = 0, .b = 0, .a = 255}));
  EXPECT_EQ(decoded->at(1, 0), (Rgba8{.r = 0, .g = 0, .b = 255, .a = 255}));
}

}  // namespace
