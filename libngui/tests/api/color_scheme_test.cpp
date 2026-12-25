// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

// The application's colors: Haiku's light and dark ui colors,
// the colors of the system's choice (ColorScheme::system) and their change
// while the application runs (msg_colors_updated, Haiku's B_COLORS_UPDATED);
// the UI colors of views, which follow them.

#include "look/stub_look.hpp"
#include "support/fixed_text_system.hpp"
#include "support/pixel_backend.hpp"
#include "support/scoped_environment.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/looper.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/platform/headless_platform.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/label.hpp>
#include <libngui/widgets/text_view.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <thread>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::platform;
using namespace ngui::test;
using namespace std::chrono_literals;

gfx::Color rgb(int red, int green, int blue) {
  return gfx::Color::from_rgba8(static_cast<std::uint8_t>(red),
                                static_cast<std::uint8_t>(green),
                                static_cast<std::uint8_t>(blue), 255);
}

TEST(ColorSchemeTest, TheDarkColorsAreHaikus) {
  // What is tested: Palette::dark() against Haiku's _kDefaultColorsDark,
  // some colors of it; is_dark() of the light and the dark palette.
  // Success criteria: The panel background is 43, 43, 43, the tab
  // 227, 73, 17, the document background black, its text 234, 234, 234,
  // the failure color 255, 40, 54; the dark palette is dark, the light one
  // not.
  // Why it matters: Dark mode shows Haiku's own dark colors, as Haiku's
  // Appearance preferences do (as decided for this block).
  //
  // Given
  const look::Palette& dark = look::Palette::dark();

  // When / Then
  EXPECT_EQ(dark.get(look::ColorRole::panel_background), rgb(43, 43, 43));
  EXPECT_EQ(dark.get(look::ColorRole::window_tab), rgb(227, 73, 17));
  EXPECT_EQ(dark.get(look::ColorRole::document_background), rgb(0, 0, 0));
  EXPECT_EQ(dark.get(look::ColorRole::document_text), rgb(234, 234, 234));
  EXPECT_EQ(dark.get(look::ColorRole::failure), rgb(255, 40, 54));
  EXPECT_TRUE(dark.is_dark());
  EXPECT_FALSE(look::Palette::light().is_dark());
}

// A view that counts the msg_colors_updated it hears.
class ColorView : public View {
 public:
  ColorView(gfx::Rect frame, std::atomic<int>& updates)
      : View(frame, "color view", follow_all, ViewFlag::will_draw),
        updates_(updates) {}

  void message_received(Message* message) override {
    if (message->what == msg_colors_updated) {
      updates_++;
    }
    View::message_received(message);
  }

 private:
  std::atomic<int>& updates_;
};

// The application on the headless platform with a window "Colors": a view
// counting the colors' updates, a child of it with the parent's colors, a
// label in it, a text view with the system's colors.
class ColorApp {
 public:
  explicit ColorApp(extension::SystemColorScheme system)
      : app_("application/x-vnd.ngui-color-scheme-test") {
    text::TextSystem::set_default(&text_);
    HeadlessPlatform::Options options;
    options.color_scheme = system;
    auto owned = std::make_unique<HeadlessPlatform>(options);
    platform_ = owned.get();
    (void)app_.use_platform(std::move(owned));
    driver_ = std::make_unique<Driver>(app_);
    auto window = std::make_unique<Window>(gfx::Rect{100, 100, 300, 200},
                                           "Colors", WindowLook::titled);
    (void)window->use_backend(std::make_unique<PixelBackend>());
    auto view = std::make_unique<ColorView>(gfx::Rect{0, 0, 200, 50}, updates_);
    view->set_view_color(look::ColorRole::panel_background, look::darken1_tint);
    auto child = std::make_unique<View>(gfx::Rect{0, 0, 20, 20}, "child",
                                        follow_left_top, ViewFlags());
    View* child_view = child.get();
    view->add_child(std::move(child));
    view->add_child(std::make_unique<widgets::Label>("label", "Label"));
    window->add_child(std::move(view));
    child_view->adopt_parent_colors();
    auto text = std::make_unique<widgets::TextView>(
        gfx::Rect{0, 50, 200, 100}, "text", gfx::Rect{0, 0, 200, 50});
    window->add_child(std::move(text));
    window->show();
    window_ = *Looper::run(std::move(window));
    (void)driver_->wait_for_idle();
  }

  ~ColorApp() {
    (void)window_.send_message(msg_quit_requested);
    EXPECT_TRUE(window_.wait_for_looper_quit(5s).has_value());
    driver_.reset();
    text::TextSystem::set_default(nullptr);
  }
  ColorApp(const ColorApp&) = delete;
  ColorApp& operator=(const ColorApp&) = delete;
  ColorApp(ColorApp&&) = delete;
  ColorApp& operator=(ColorApp&&) = delete;

  Driver& drive() { return *driver_; }

  HeadlessPlatform& platform() { return *platform_; }

  int updates() const { return updates_; }

  // The background of the view \a name as the window would draw it now.
  std::optional<gfx::Color> view_color_of(const char* name) {
    (void)driver_->wait_for_idle();
    std::optional<gfx::Color> color;
    (void)driver_->window("Colors").find(name).run(
        [&color](View& view) { color = view.view_color(); });
    return color;
  }

 private:
  TestEnvironment environment_;
  FixedTextSystem text_;
  Application app_;
  HeadlessPlatform* platform_ = nullptr;
  std::unique_ptr<Driver> driver_;
  Messenger window_;
  std::atomic<int> updates_ = 0;
};

TEST(ColorSchemeTest, UIColorsFollowTheApplicationsColors) {
  // What is tested: A window with a view whose background is the UI color
  // panel background darkened once (darken1_tint), a child that adopted
  // its parent's colors (adopt_parent_colors()) and a text view with the
  // system's colors; the application's colors are set to Haiku's dark
  // ones (Palette::set_current()), then light again.
  // Success criteria: The view hears msg_colors_updated each time; its
  // background, the child's and the text view's follow: the panel color
  // darkened of the dark palette, then of the light one; the text view's
  // is the document background of each.
  // Why it matters: Views keep the colors' roles, not the colors, as
  // Haiku's ui colors do; a change of the colors must reach every window
  // and view (B_COLORS_UPDATED).
  //
  // Given
  ColorApp app(extension::SystemColorScheme::light);
  const look::Palette& dark = look::Palette::dark();
  const look::Palette& light = look::Palette::light();

  // When
  look::Palette::set_current(dark);
  const std::optional<gfx::Color> view_dark = app.view_color_of("color view");
  const std::optional<gfx::Color> child_dark = app.view_color_of("child");
  const std::optional<gfx::Color> text_dark = app.view_color_of("text");
  const int after_dark = app.updates();
  look::Palette::set_current(light);
  const std::optional<gfx::Color> view_light = app.view_color_of("color view");
  const std::optional<gfx::Color> text_light = app.view_color_of("text");
  const int after_light = app.updates();

  // Then
  EXPECT_EQ(after_dark, 1);
  EXPECT_EQ(after_light, 2);
  EXPECT_EQ(view_dark,
            look::tint_color(dark.get(look::ColorRole::panel_background),
                             look::darken1_tint));
  EXPECT_EQ(child_dark, view_dark);
  EXPECT_EQ(text_dark, dark.get(look::ColorRole::document_background));
  EXPECT_EQ(view_light,
            look::tint_color(light.get(look::ColorRole::panel_background),
                             look::darken1_tint));
  EXPECT_EQ(text_light, light.get(look::ColorRole::document_background));
}

TEST(ColorSchemeTest, ALabelFollowsItsParentsColors) {
  // What is tested: A label (Label) in a view whose background is
  // the UI color panel background darkened once; the application's colors
  // are set to Haiku's dark ones (Palette::set_current()), then light again.
  // Success criteria: The label's background is its parent's each time:
  // the panel color darkened of the dark palette, then of the light one.
  // Why it matters: A label took its parent's color as a fixed color when
  // it was attached, not its role as Haiku does; after a change of the look
  // or the scheme it kept the old background (the macOS look in the demo
  // showed Haiku's gray around the counter).
  //
  // Given
  ColorApp app(extension::SystemColorScheme::light);
  const look::Palette& dark = look::Palette::dark();
  const look::Palette& light = look::Palette::light();

  // When
  look::Palette::set_current(dark);
  const std::optional<gfx::Color> label_dark = app.view_color_of("label");
  look::Palette::set_current(light);
  const std::optional<gfx::Color> label_light = app.view_color_of("label");

  // Then
  EXPECT_EQ(label_dark,
            look::tint_color(dark.get(look::ColorRole::panel_background),
                             look::darken1_tint));
  EXPECT_EQ(label_light,
            look::tint_color(light.get(look::ColorRole::panel_background),
                             look::darken1_tint));
}

TEST(ColorSchemeTest, AViewKeepsOutWhatIsNoColor) {
  // What is tested: set_view_color() of a view with a color whose red is
  // 2 and whose alpha is -1; then with a color whose blue is not a number;
  // then with a UI color and a tint that is not a number.
  // Success criteria: The first color is clamped to red 1 and alpha 0.
  // The two calls with NaN change nothing, so the view keeps that color
  // and has no UI color.
  // Why it matters: The looks turn the view's color into bytes, and the
  // conversion of NaN to an integer is undefined; a value outside its
  // domain is normalized, and NaN keeps the old value (ADR-138).
  //
  // Given
  const float nan = std::numeric_limits<float>::quiet_NaN();
  View view(gfx::Rect{0, 0, 20, 20}, "view", follow_left_top, ViewFlags());

  // When
  view.set_view_color(gfx::Color{2, 0.5F, 0.25F, -1});
  view.set_view_color(gfx::Color{0, 0, nan, 1});
  view.set_view_color(look::ColorRole::panel_background, nan);

  // Then
  EXPECT_EQ(view.view_color(), (gfx::Color{1, 0.5F, 0.25F, 0}));
  EXPECT_FALSE(view.view_color_role(nullptr).has_value());
}

TEST(ColorSchemeTest, TheColorsFollowTheSystemsChoice) {
  // What is tested: An application on a headless system set to dark, with
  // the colors of the system's choice (ColorScheme::system); the user
  // switches the system to light (system_colors_changed); then the
  // application asks for dark itself (ColorScheme::dark), and the system
  // stays light.
  // Success criteria: The application starts in Haiku's dark colors; after
  // the switch it shows the light ones and its window's view heard
  // msg_colors_updated; with ColorScheme::dark it is dark again although the
  // system is light.
  // Why it matters: By default NewGUI follows the user's light or dark
  // choice of the system, also while running; a program may still choose
  // itself (as decided for this block).
  //
  // Given
  ColorApp app(extension::SystemColorScheme::dark);
  Application::set_color_scheme(ColorScheme::system);
  (void)app.drive().wait_for_idle();
  const look::Palette at_start = look::Palette::current();

  // When
  app.platform().set_color_scheme(extension::SystemColorScheme::light);
  const auto deadline = std::chrono::steady_clock::now() + 5s;
  while (look::Palette::current() != look::Palette::light() &&
         std::chrono::steady_clock::now() < deadline) {
    std::this_thread::sleep_for(5ms);
  }
  (void)app.drive().wait_for_idle();
  const look::Palette switched = look::Palette::current();
  const int updates = app.updates();
  Application::set_color_scheme(ColorScheme::dark);
  const look::Palette chosen = look::Palette::current();

  // Then
  EXPECT_EQ(at_start, look::Palette::dark());
  EXPECT_EQ(switched, look::Palette::light());
  EXPECT_GE(updates, 1);
  EXPECT_EQ(chosen, look::Palette::dark());
}

TEST(ColorSchemeTest, TheAccentColorDerivesTheFocusColors) {
  // What is tested: Haiku's light colors with GNOME's blue accent, 53, 132,
  // 228 (Palette::with_accent()).
  // Success criteria: As Haiku's Appearance preferences derive them: the
  // status bar is the accent; the control highlight 96, 136, 184 (half
  // the saturation); the control mark 37, 73, 116 (less saturated, darker);
  // keyboard navigation 0, 0, 185 (the strongest channel only); the other
  // colors stay, the yellow tab too.
  // Why it matters: The system's accent color becomes the color of focus
  // and selection in NewGUI's controls, by Haiku's own rules (as decided
  // for this block).
  //
  // Given
  const look::Palette& light = look::Palette::light();

  // When
  const look::Palette accented = light.with_accent(rgb(53, 132, 228));

  // Then
  EXPECT_EQ(accented.get(look::ColorRole::status_bar), rgb(53, 132, 228));
  EXPECT_EQ(accented.get(look::ColorRole::control_highlight),
            rgb(96, 136, 184));
  EXPECT_EQ(accented.get(look::ColorRole::control_mark), rgb(37, 73, 116));
  EXPECT_EQ(accented.get(look::ColorRole::keyboard_navigation), rgb(0, 0, 185));
  EXPECT_EQ(accented.get(look::ColorRole::window_tab),
            light.get(look::ColorRole::window_tab));
  EXPECT_EQ(accented.get(look::ColorRole::panel_background),
            light.get(look::ColorRole::panel_background));
}

TEST(ColorSchemeTest, TheSystemsAccentColorIsTaken) {
  // What is tested: An application on a headless system set to dark with
  // GNOME's blue accent, with the colors of the system's choice; the user
  // chooses a green accent (set_accent_color()), then none; then the
  // application asks for Haiku's dark colors itself (ColorScheme::dark).
  // Success criteria: It shows Haiku's dark colors with the blue accent,
  // then with the green one, then without an accent; with
  // ColorScheme::dark Haiku's dark colors without any accent.
  // Why it matters: Following the system means its accent color too, also
  // when the user changes it; a program choosing its colors gets Haiku's
  // own.
  //
  // Given
  ColorApp app(extension::SystemColorScheme::dark);
  app.platform().set_accent_color(rgb(53, 132, 228));
  Application::set_color_scheme(ColorScheme::system);
  (void)app.drive().wait_for_idle();
  const look::Palette blue = look::Palette::current();
  const auto wait_for = [&app](const look::Palette& expected) {
    const auto deadline = std::chrono::steady_clock::now() + 5s;
    while (look::Palette::current() != expected &&
           std::chrono::steady_clock::now() < deadline) {
      std::this_thread::sleep_for(5ms);
    }
    (void)app.drive().wait_for_idle();
    return look::Palette::current();
  };

  // When
  app.platform().set_accent_color(rgb(46, 194, 126));
  const look::Palette green =
      wait_for(look::Palette::dark().with_accent(rgb(46, 194, 126)));
  app.platform().set_accent_color(std::nullopt);
  const look::Palette none = wait_for(look::Palette::dark());
  app.platform().set_accent_color(rgb(53, 132, 228));
  (void)wait_for(look::Palette::dark().with_accent(rgb(53, 132, 228)));
  Application::set_color_scheme(ColorScheme::dark);
  const look::Palette chosen = look::Palette::current();

  // Then
  EXPECT_EQ(blue, look::Palette::dark().with_accent(rgb(53, 132, 228)));
  EXPECT_EQ(green, look::Palette::dark().with_accent(rgb(46, 194, 126)));
  EXPECT_EQ(none, look::Palette::dark());
  EXPECT_EQ(chosen, look::Palette::dark());
}

// A look with colors of its own (ControlLook::colors()): Haiku's, with the
// panel background 250, 240, 230 in light and 10, 20, 30 in dark, and the
// accent as the status bar's color.
class ColoredLook : public StubLook {
 public:
  look::LookInfo info() const override {
    return {.id = "colored",
            .display_name = "Colored",
            .version = 1,
            .required = look::ConformanceLevel::c1,
            .extended_caps = {}};
  }

  std::optional<look::Palette> colors(
      bool dark, const std::optional<gfx::Color>& accent) const override {
    look::Palette colors =
        dark ? look::Palette::dark() : look::Palette::light();
    colors.set(look::ColorRole::panel_background,
               dark ? rgb(10, 20, 30) : rgb(250, 240, 230));
    if (accent.has_value()) {
      colors.set(look::ColorRole::status_bar, *accent);
    }
    return colors;
  }
};

TEST(ColorSchemeTest, ALookWithColorsOfItsOwnBringsThem) {
  // What is tested: An application on a headless system set to dark with
  // GNOME's blue accent, with the colors of the system's choice; the look
  // "colored", which has colors of its own, becomes the current one; the
  // system switches to light; the look "be" becomes current again.
  // Success criteria: With "colored" the application shows the look's dark
  // colors, which got the system's accent (the status bar blue), and the
  // window heard msg_colors_updated; after the switch the look's light ones;
  // with "be" again Haiku's light colors with the accent
  // (Palette::with_accent()).
  // Why it matters: A look such as the macOS one brings its colors as it
  // brings its fonts (specification 18.10); they must still follow the
  // system's light or dark choice and accent, and leave with the look.
  //
  // Given
  static const bool registered =
      look::LookRegistry::get_default()
          .add("colored", [] { return std::make_shared<const ColoredLook>(); })
          .has_value();
  (void)registered;
  ColorApp app(extension::SystemColorScheme::dark);
  app.platform().set_accent_color(rgb(53, 132, 228));
  Application::set_color_scheme(ColorScheme::system);
  (void)app.drive().wait_for_idle();
  const int updates_before = app.updates();
  const auto wait_for = [&app](const auto& expected) {
    const auto deadline = std::chrono::steady_clock::now() + 5s;
    while (!expected(look::Palette::current()) &&
           std::chrono::steady_clock::now() < deadline) {
      std::this_thread::sleep_for(5ms);
    }
    (void)app.drive().wait_for_idle();
    return look::Palette::current();
  };

  // When
  ASSERT_TRUE(
      look::LookRegistry::get_default().set_current("colored").has_value());
  (void)app.drive().wait_for_idle();
  const look::Palette dark = look::Palette::current();
  const int updates = app.updates();
  app.platform().set_color_scheme(extension::SystemColorScheme::light);
  const look::Palette light = wait_for([](const look::Palette& palette) {
    return palette.get(look::ColorRole::panel_background) == rgb(250, 240, 230);
  });
  ASSERT_TRUE(look::LookRegistry::get_default().set_current("be").has_value());
  const look::Palette haiku = look::Palette::current();

  // Then
  EXPECT_EQ(dark.get(look::ColorRole::panel_background), rgb(10, 20, 30));
  EXPECT_EQ(dark.get(look::ColorRole::status_bar), rgb(53, 132, 228));
  EXPECT_TRUE(dark.is_dark());
  EXPECT_GT(updates, updates_before);
  EXPECT_EQ(light.get(look::ColorRole::panel_background), rgb(250, 240, 230));
  EXPECT_EQ(light.get(look::ColorRole::status_bar), rgb(53, 132, 228));
  EXPECT_EQ(haiku, look::Palette::light().with_accent(rgb(53, 132, 228)));
}

TEST(ColorSchemeTest, TheDarkColorsCanBeComputedFromTheLightOnes) {
  // What is tested: An application on a headless system set to dark with
  //   GNOME's blue accent, following the system;
  //   set_dark_colors(DarkColors::inverted) with the look "be", then with
  //   the look "colored", which has colors of its own; the system switches
  //   to light and back; then the look "be" and DarkColors::designed again.
  // Success criteria: With "be" the application shows Haiku's light colors
  //   inverted, with the accent, and the window heard msg_colors_updated;
  //   with "colored" that look's light colors inverted, not its dark ones,
  //   with the accent as it is. In the light scheme the look's light colors
  //   stay as they are. With DarkColors::designed Haiku's dark colors come
  //   back.
  // Why it matters: The choice is the application's, whatever the look, and
  //   must outlast each change of look and scheme; Palette::set_current()
  //   does not.
  //
  // Given
  static const bool registered =
      look::LookRegistry::get_default()
          .add("colored", [] { return std::make_shared<const ColoredLook>(); })
          .has_value();
  (void)registered;
  const gfx::Color blue = rgb(53, 132, 228);
  ColorApp app(extension::SystemColorScheme::dark);
  app.platform().set_accent_color(blue);
  Application::set_color_scheme(ColorScheme::system);
  (void)app.drive().wait_for_idle();
  const int before = app.updates();

  // When
  Application::set_dark_colors(DarkColors::inverted);
  const DarkColors chosen = Application::dark_colors();
  const look::Palette haiku = look::Palette::current();
  (void)app.drive().wait_for_idle();
  const int after = app.updates();
  ASSERT_TRUE(
      look::LookRegistry::get_default().set_current("colored").has_value());
  const look::Palette own = look::Palette::current();
  app.platform().set_color_scheme(extension::SystemColorScheme::light);
  (void)app.drive().wait_for_idle();
  const look::Palette light = look::Palette::current();
  app.platform().set_color_scheme(extension::SystemColorScheme::dark);
  (void)app.drive().wait_for_idle();
  const look::Palette again = look::Palette::current();
  ASSERT_TRUE(look::LookRegistry::get_default().set_current("be").has_value());
  Application::set_dark_colors(DarkColors::designed);
  const look::Palette designed = look::Palette::current();

  // Then
  const look::Palette own_light =
      ColoredLook().colors(false, blue).value_or(look::Palette());
  EXPECT_EQ(chosen, DarkColors::inverted);
  EXPECT_EQ(
      haiku,
      look::Palette::light().with_accent(blue).with_inverted_brightness());
  EXPECT_EQ(haiku.get(look::ColorRole::status_bar), blue);
  EXPECT_EQ(after, before + 1);
  EXPECT_EQ(own, own_light.with_inverted_brightness());
  EXPECT_EQ(own.get(look::ColorRole::status_bar), blue);
  EXPECT_EQ(light, own_light);
  EXPECT_EQ(again, own);
  EXPECT_EQ(designed, look::Palette::dark().with_accent(blue));
}

TEST(ColorSchemeTest, TheApplicationCanKeepTheLooksAccent) {
  // What is tested: An application on a headless system set to dark with
  // GNOME's blue accent, with the colors of the system's choice;
  // set_accent_color(AccentColor::look) with the look "be", then with the
  // look "colored", which has colors of its own; then
  // set_accent_color(AccentColor::system) again.
  // Success criteria: With Look the application shows Haiku's dark colors
  // without the accent, and "colored" its dark colors without it (its
  // status bar Haiku's); accent_color() says Look; back with System the
  // look's colors take the blue accent again.
  // Why it matters: A look such as the macOS one brings measured accent
  // colors; an application may keep them instead of the desktop's, on
  // every platform, and change its mind while it runs.
  //
  // Given
  static const bool registered =
      look::LookRegistry::get_default()
          .add("colored", [] { return std::make_shared<const ColoredLook>(); })
          .has_value();
  (void)registered;
  ColorApp app(extension::SystemColorScheme::dark);
  app.platform().set_accent_color(rgb(53, 132, 228));
  Application::set_color_scheme(ColorScheme::system);
  (void)app.drive().wait_for_idle();

  // When
  Application::set_accent_color(AccentColor::look);
  const AccentColor chosen = Application::accent_color();
  const look::Palette haiku = look::Palette::current();
  ASSERT_TRUE(
      look::LookRegistry::get_default().set_current("colored").has_value());
  const look::Palette own = look::Palette::current();
  Application::set_accent_color(AccentColor::system);
  const look::Palette accented = look::Palette::current();
  ASSERT_TRUE(look::LookRegistry::get_default().set_current("be").has_value());

  // Then
  EXPECT_EQ(chosen, AccentColor::look);
  EXPECT_EQ(haiku, look::Palette::dark());
  EXPECT_EQ(own.get(look::ColorRole::panel_background), rgb(10, 20, 30));
  EXPECT_EQ(own.get(look::ColorRole::status_bar),
            look::Palette::dark().get(look::ColorRole::status_bar));
  EXPECT_EQ(accented.get(look::ColorRole::status_bar), rgb(53, 132, 228));
  EXPECT_EQ(Application::accent_color(), AccentColor::system);
}

TEST(ColorSchemeTest, TheEnvironmentChoosesWhoseAccent) {
  // What is tested: An application started with NGUI_ACCENT_COLOR=look on
  // a headless system set to dark with GNOME's blue accent, with the
  // colors of the system's choice.
  // Success criteria: accent_color() is Look and the application shows
  // Haiku's dark colors without the accent.
  // Why it matters: As the color scheme, the choice can be made without
  // changing the program, e.g. to see the look's own colors on a desktop
  // with an accent of its own.
  //
  // Given
  const ScopedEnvironment variable("NGUI_ACCENT_COLOR", "look");
  ColorApp app(extension::SystemColorScheme::dark);
  app.platform().set_accent_color(rgb(53, 132, 228));

  // When
  Application::set_color_scheme(ColorScheme::system);
  (void)app.drive().wait_for_idle();
  const AccentColor started = Application::accent_color();
  const look::Palette shown = look::Palette::current();
  Application::set_accent_color(AccentColor::system);

  // Then
  EXPECT_EQ(started, AccentColor::look);
  EXPECT_EQ(shown, look::Palette::dark());
}

TEST(ColorSchemeTest, TheApplicationsOwnAccentHoldsEverywhere) {
  // What is tested: An application on a headless system set to dark with
  //   GNOME's blue accent, following the system; set_accent_color() with an
  //   orange of its own; then the system's accent becomes green; then the
  //   application chooses Haiku's light colors (ColorScheme::light); then
  //   the look "colored", which has colors of its own; then
  //   set_accent_color(AccentColor::system) again.
  // Success criteria: accent_color() is Custom and custom_accent_color() the
  //   orange; Haiku's dark colors with the orange, also after the system's
  //   change; Haiku's light colors with the orange; the look's light colors
  //   with the orange (its status bar); back with System and Light no
  //   accent (Haiku's light colors).
  // Why it matters: An application may show its own accent color, light
  //   and dark, whatever the user chose for the system; before, it could
  //   set the palette only until the next change of the system's colors
  //   replaced it.
  //
  // Given
  static const bool registered =
      look::LookRegistry::get_default()
          .add("colored", [] { return std::make_shared<const ColoredLook>(); })
          .has_value();
  (void)registered;
  ColorApp app(extension::SystemColorScheme::dark);
  app.platform().set_accent_color(rgb(53, 132, 228));
  Application::set_color_scheme(ColorScheme::system);
  (void)app.drive().wait_for_idle();
  const gfx::Color orange = rgb(255, 128, 0);

  // When
  Application::set_accent_color(orange);
  const AccentColor whose = Application::accent_color();
  const gfx::Color custom = Application::custom_accent_color();
  const look::Palette own = look::Palette::current();
  app.platform().set_accent_color(rgb(46, 194, 126));
  (void)app.drive().wait_for_idle();
  const look::Palette after_system = look::Palette::current();
  Application::set_color_scheme(ColorScheme::light);
  const look::Palette light = look::Palette::current();
  ASSERT_TRUE(
      look::LookRegistry::get_default().set_current("colored").has_value());
  const look::Palette looks = look::Palette::current();
  ASSERT_TRUE(look::LookRegistry::get_default().set_current("be").has_value());
  Application::set_accent_color(AccentColor::system);
  const look::Palette system = look::Palette::current();
  Application::set_color_scheme(ColorScheme::system);

  // Then
  EXPECT_EQ(whose, AccentColor::custom);
  EXPECT_EQ(custom, orange);
  EXPECT_EQ(own, look::Palette::dark().with_accent(orange));
  EXPECT_EQ(after_system, look::Palette::dark().with_accent(orange));
  EXPECT_EQ(light, look::Palette::light().with_accent(orange));
  EXPECT_EQ(looks.get(look::ColorRole::status_bar), orange);
  EXPECT_EQ(looks.get(look::ColorRole::panel_background), rgb(250, 240, 230));
  EXPECT_EQ(system, look::Palette::light());
}

TEST(ColorSchemeTest, TheEnvironmentGivesTheApplicationsOwnAccent) {
  // What is tested: An application started with NGUI_ACCENT_COLOR=#ff8000
  //   on a headless system set to dark with GNOME's blue accent, following
  //   the system; and parse_hex_color()'s refusals, through NGUI_ACCENT_COLOR
  //   set to "#ff80" and "#gg8000" in two more applications.
  // Success criteria: accent_color() is Custom, custom_accent_color() 255,
  //   128, 0, and Haiku's dark colors carry it; the malformed values leave
  //   the choice as it was (Look, set before).
  // Why it matters: As the other choices, an own accent color can be given
  //   without changing the program; a malformed value must not take effect.
  //
  // Given / When
  AccentColor from_color{};
  gfx::Color color{};
  look::Palette shown;
  {
    const ScopedEnvironment variable("NGUI_ACCENT_COLOR", "#ff8000");
    ColorApp app(extension::SystemColorScheme::dark);
    app.platform().set_accent_color(rgb(53, 132, 228));
    Application::set_color_scheme(ColorScheme::system);
    (void)app.drive().wait_for_idle();
    from_color = Application::accent_color();
    color = Application::custom_accent_color();
    shown = look::Palette::current();
    Application::set_accent_color(AccentColor::system);
  }
  std::vector<AccentColor> refused;
  for (const char* malformed : {"#ff80", "#gg8000"}) {
    // set anew each time: the test environment resets it to System
    Application::set_accent_color(AccentColor::look);
    const ScopedEnvironment variable("NGUI_ACCENT_COLOR", malformed);
    const ColorApp app(extension::SystemColorScheme::dark);
    refused.push_back(Application::accent_color());
  }
  Application::set_accent_color(AccentColor::system);

  // Then
  EXPECT_EQ(from_color, AccentColor::custom);
  EXPECT_EQ(color, rgb(255, 128, 0));
  EXPECT_EQ(shown, look::Palette::dark().with_accent(rgb(255, 128, 0)));
  EXPECT_EQ(refused,
            (std::vector<AccentColor>{AccentColor::look, AccentColor::look}));
}

}  // namespace
