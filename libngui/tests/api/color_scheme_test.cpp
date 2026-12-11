/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The application's colors (module G6): Haiku's light and dark ui colors,
// the colors of the system's choice (BColorScheme::System) and their change
// while the application runs (kColorsUpdated, Haiku's B_COLORS_UPDATED); the
// UI colors of views, which follow them.

#include <atomic>
#include <chrono>
#include <memory>
#include <optional>
#include <thread>
#include <vector>

#include <gtest/gtest.h>

#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/looper.hpp>
#include <libngui/platform/headless_platform.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/label.hpp>
#include <libngui/widgets/text_view.hpp>
#include <libngui/window.hpp>

#include "look/stub_look.hpp"
#include "support/fixed_text_system.hpp"
#include "support/pixel_backend.hpp"
#include "support/scoped_environment.hpp"

namespace {

using namespace ngui;
using namespace ngui::platform;
using namespace ngui::test;
using namespace std::chrono_literals;

gfx::Color Rgb(int red, int green, int blue) {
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
  EXPECT_EQ(dark.get(look::ColorRole::panel_background), Rgb(43, 43, 43));
  EXPECT_EQ(dark.get(look::ColorRole::window_tab), Rgb(227, 73, 17));
  EXPECT_EQ(dark.get(look::ColorRole::document_background), Rgb(0, 0, 0));
  EXPECT_EQ(dark.get(look::ColorRole::document_text), Rgb(234, 234, 234));
  EXPECT_EQ(dark.get(look::ColorRole::failure), Rgb(255, 40, 54));
  EXPECT_TRUE(dark.is_dark());
  EXPECT_FALSE(look::Palette::get_default().is_dark());
}

// A view that counts the kColorsUpdated it hears.
class ColorView : public BView {
 public:
  ColorView(gfx::Rect frame, std::atomic<int>& updates)
      : BView(frame, "color view", kFollowAll, BViewFlag::WillDraw),
        fUpdates(updates) {}

  void MessageReceived(BMessage* message) override {
    if (message->what == kColorsUpdated) {
      fUpdates++;
    }
    BView::MessageReceived(message);
  }

 private:
  std::atomic<int>& fUpdates;
};

// The application on the headless platform with a window "Colors": a view
// counting the colors' updates, a child of it with the parent's colors, a
// label in it, a text view with the system's colors.
class ColorApp {
 public:
  explicit ColorApp(extension::SystemColorScheme system)
      : fApp("application/x-vnd.ngui-color-scheme-test") {
    text::TextSystem::set_default(&fText);
    HeadlessPlatform::Options options;
    options.color_scheme = system;
    auto owned = std::make_unique<HeadlessPlatform>(options);
    fPlatform = owned.get();
    (void)fApp.UsePlatform(std::move(owned));
    fDriver = std::make_unique<Driver>(fApp);
    auto window = std::make_unique<BWindow>(gfx::Rect{100, 100, 300, 200},
                                            "Colors", BWindowLook::Titled);
    (void)window->UseBackend(std::make_unique<PixelBackend>());
    auto view = std::make_unique<ColorView>(gfx::Rect{0, 0, 200, 50}, fUpdates);
    view->SetViewUIColor(look::ColorRole::panel_background, look::darken1_tint);
    auto child = std::make_unique<BView>(gfx::Rect{0, 0, 20, 20}, "child",
                                         kFollowLeftTop, BViewFlags());
    BView* childView = child.get();
    view->AddChild(std::move(child));
    view->AddChild(std::make_unique<BStringView>("label", "Label"));
    window->AddChild(std::move(view));
    childView->AdoptParentColors();
    auto text = std::make_unique<BTextView>(gfx::Rect{0, 50, 200, 100}, "text",
                                            gfx::Rect{0, 0, 200, 50});
    window->AddChild(std::move(text));
    window->Show();
    fWindow = *BLooper::Run(std::move(window));
    (void)fDriver->wait_for_idle();
  }

  ~ColorApp() {
    (void)fWindow.SendMessage(kQuitRequested);
    (void)fWindow.WaitForLooperQuit(5s);
    fDriver.reset();
    text::TextSystem::set_default(nullptr);
  }

  Driver& Drive() { return *fDriver; }

  HeadlessPlatform& Platform() { return *fPlatform; }

  int Updates() const { return fUpdates; }

  // The background of the view \a name as the window would draw it now.
  std::optional<gfx::Color> ViewColorOf(const char* name) {
    (void)fDriver->wait_for_idle();
    std::optional<gfx::Color> color;
    (void)fDriver->window("Colors").find(name).run(
        [&color](BView& view) { color = view.ViewColor(); });
    return color;
  }

 private:
  TestEnvironment fEnvironment;
  FixedTextSystem fText;
  BApplication fApp;
  HeadlessPlatform* fPlatform = nullptr;
  std::unique_ptr<Driver> fDriver;
  BMessenger fWindow;
  std::atomic<int> fUpdates = 0;
};

TEST(ColorSchemeTest, UIColorsFollowTheApplicationsColors) {
  // What is tested: A window with a view whose background is the UI color
  // panel background darkened once (darken1_tint), a child that adopted
  // its parent's colors (AdoptParentColors()) and a text view with the
  // system's colors; the application's colors are set to Haiku's dark
  // ones (Palette::set_current()), then light again.
  // Success criteria: The view hears kColorsUpdated each time; its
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
  const look::Palette& light = look::Palette::get_default();

  // When
  look::Palette::set_current(dark);
  const std::optional<gfx::Color> viewDark = app.ViewColorOf("color view");
  const std::optional<gfx::Color> childDark = app.ViewColorOf("child");
  const std::optional<gfx::Color> textDark = app.ViewColorOf("text");
  const int afterDark = app.Updates();
  look::Palette::set_current(light);
  const std::optional<gfx::Color> viewLight = app.ViewColorOf("color view");
  const std::optional<gfx::Color> textLight = app.ViewColorOf("text");
  const int afterLight = app.Updates();

  // Then
  EXPECT_EQ(afterDark, 1);
  EXPECT_EQ(afterLight, 2);
  EXPECT_EQ(viewDark,
            look::tint_color(dark.get(look::ColorRole::panel_background),
                             look::darken1_tint));
  EXPECT_EQ(childDark, viewDark);
  EXPECT_EQ(textDark, dark.get(look::ColorRole::document_background));
  EXPECT_EQ(viewLight,
            look::tint_color(light.get(look::ColorRole::panel_background),
                             look::darken1_tint));
  EXPECT_EQ(textLight, light.get(look::ColorRole::document_background));
}

TEST(ColorSchemeTest, ALabelFollowsItsParentsColors) {
  // What is tested: A label (BStringView) in a view whose background is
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
  const look::Palette& light = look::Palette::get_default();

  // When
  look::Palette::set_current(dark);
  const std::optional<gfx::Color> labelDark = app.ViewColorOf("label");
  look::Palette::set_current(light);
  const std::optional<gfx::Color> labelLight = app.ViewColorOf("label");

  // Then
  EXPECT_EQ(labelDark,
            look::tint_color(dark.get(look::ColorRole::panel_background),
                             look::darken1_tint));
  EXPECT_EQ(labelLight,
            look::tint_color(light.get(look::ColorRole::panel_background),
                             look::darken1_tint));
}

TEST(ColorSchemeTest, TheColorsFollowTheSystemsChoice) {
  // What is tested: An application on a headless system set to dark, with
  // the colors of the system's choice (BColorScheme::System); the user
  // switches the system to light (system_colors_changed); then the
  // application asks for dark itself (BColorScheme::Dark), and the system
  // stays light.
  // Success criteria: The application starts in Haiku's dark colors; after
  // the switch it shows the light ones and its window's view heard
  // kColorsUpdated; with BColorScheme::Dark it is dark again although the
  // system is light.
  // Why it matters: By default NewGUI follows the user's light or dark
  // choice of the system, also while running; a program may still choose
  // itself (as decided for this block).
  //
  // Given
  ColorApp app(extension::SystemColorScheme::dark);
  BApplication::SetColorScheme(BColorScheme::System);
  (void)app.Drive().wait_for_idle();
  const look::Palette atStart = look::Palette::current();

  // When
  app.Platform().set_color_scheme(extension::SystemColorScheme::light);
  const auto deadline = std::chrono::steady_clock::now() + 5s;
  while (look::Palette::current() != look::Palette::get_default() &&
         std::chrono::steady_clock::now() < deadline) {
    std::this_thread::sleep_for(5ms);
  }
  (void)app.Drive().wait_for_idle();
  const look::Palette switched = look::Palette::current();
  const int updates = app.Updates();
  BApplication::SetColorScheme(BColorScheme::Dark);
  const look::Palette chosen = look::Palette::current();

  // Then
  EXPECT_EQ(atStart, look::Palette::dark());
  EXPECT_EQ(switched, look::Palette::get_default());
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
  const look::Palette& light = look::Palette::get_default();

  // When
  const look::Palette accented = light.with_accent(Rgb(53, 132, 228));

  // Then
  EXPECT_EQ(accented.get(look::ColorRole::status_bar), Rgb(53, 132, 228));
  EXPECT_EQ(accented.get(look::ColorRole::control_highlight),
            Rgb(96, 136, 184));
  EXPECT_EQ(accented.get(look::ColorRole::control_mark), Rgb(37, 73, 116));
  EXPECT_EQ(accented.get(look::ColorRole::keyboard_navigation), Rgb(0, 0, 185));
  EXPECT_EQ(accented.get(look::ColorRole::window_tab),
            light.get(look::ColorRole::window_tab));
  EXPECT_EQ(accented.get(look::ColorRole::panel_background),
            light.get(look::ColorRole::panel_background));
}

TEST(ColorSchemeTest, TheSystemsAccentColorIsTaken) {
  // What is tested: An application on a headless system set to dark with
  // GNOME's blue accent, with the colors of the system's choice; the user
  // chooses a green accent (set_accent_color()), then none; then the
  // application asks for Haiku's dark colors itself (BColorScheme::Dark).
  // Success criteria: It shows Haiku's dark colors with the blue accent,
  // then with the green one, then without an accent; with
  // BColorScheme::Dark Haiku's dark colors without any accent.
  // Why it matters: Following the system means its accent color too, also
  // when the user changes it; a program choosing its colors gets Haiku's
  // own.
  //
  // Given
  ColorApp app(extension::SystemColorScheme::dark);
  app.Platform().set_accent_color(Rgb(53, 132, 228));
  BApplication::SetColorScheme(BColorScheme::System);
  (void)app.Drive().wait_for_idle();
  const look::Palette blue = look::Palette::current();
  const auto waitFor = [&app](const look::Palette& expected) {
    const auto deadline = std::chrono::steady_clock::now() + 5s;
    while (look::Palette::current() != expected &&
           std::chrono::steady_clock::now() < deadline) {
      std::this_thread::sleep_for(5ms);
    }
    (void)app.Drive().wait_for_idle();
    return look::Palette::current();
  };

  // When
  app.Platform().set_accent_color(Rgb(46, 194, 126));
  const look::Palette green =
      waitFor(look::Palette::dark().with_accent(Rgb(46, 194, 126)));
  app.Platform().set_accent_color(std::nullopt);
  const look::Palette none = waitFor(look::Palette::dark());
  app.Platform().set_accent_color(Rgb(53, 132, 228));
  (void)waitFor(look::Palette::dark().with_accent(Rgb(53, 132, 228)));
  BApplication::SetColorScheme(BColorScheme::Dark);
  const look::Palette chosen = look::Palette::current();

  // Then
  EXPECT_EQ(blue, look::Palette::dark().with_accent(Rgb(53, 132, 228)));
  EXPECT_EQ(green, look::Palette::dark().with_accent(Rgb(46, 194, 126)));
  EXPECT_EQ(none, look::Palette::dark());
  EXPECT_EQ(chosen, look::Palette::dark());
}

// A look with colors of its own (ControlLook::colors()): Haiku's, with the
// panel background 250, 240, 230 in light and 10, 20, 30 in dark, and the
// accent as the status bar's color.
class ColoredLook : public StubLook {
 public:
  look::LookInfo info() const override {
    return {"colored", "Colored", 1, look::ConformanceLevel::c1, {}};
  }

  std::optional<look::Palette> colors(
      bool dark, const std::optional<gfx::Color>& accent) const override {
    look::Palette colors =
        dark ? look::Palette::dark() : look::Palette::get_default();
    colors.set(look::ColorRole::panel_background,
               dark ? Rgb(10, 20, 30) : Rgb(250, 240, 230));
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
  // window heard kColorsUpdated; after the switch the look's light ones;
  // with "be" again Haiku's light colors with the accent
  // (Palette::with_accent()).
  // Why it matters: A look such as the macOS one brings its colors as it
  // brings its fonts (specification 18.10); they must still follow the
  // system's light or dark choice and accent, and leave with the look.
  //
  // Given
  static const bool registered = look::LookRegistry::get_default().add(
      "colored", [] { return std::make_shared<const ColoredLook>(); });
  (void)registered;
  ColorApp app(extension::SystemColorScheme::dark);
  app.Platform().set_accent_color(Rgb(53, 132, 228));
  BApplication::SetColorScheme(BColorScheme::System);
  (void)app.Drive().wait_for_idle();
  const int updatesBefore = app.Updates();
  const auto waitFor = [&app](const auto& expected) {
    const auto deadline = std::chrono::steady_clock::now() + 5s;
    while (!expected(look::Palette::current()) &&
           std::chrono::steady_clock::now() < deadline) {
      std::this_thread::sleep_for(5ms);
    }
    (void)app.Drive().wait_for_idle();
    return look::Palette::current();
  };

  // When
  ASSERT_TRUE(
      look::LookRegistry::get_default().set_current("colored").has_value());
  (void)app.Drive().wait_for_idle();
  const look::Palette dark = look::Palette::current();
  const int updates = app.Updates();
  app.Platform().set_color_scheme(extension::SystemColorScheme::light);
  const look::Palette light = waitFor([](const look::Palette& palette) {
    return palette.get(look::ColorRole::panel_background) == Rgb(250, 240, 230);
  });
  ASSERT_TRUE(look::LookRegistry::get_default().set_current("be").has_value());
  const look::Palette haiku = look::Palette::current();

  // Then
  EXPECT_EQ(dark.get(look::ColorRole::panel_background), Rgb(10, 20, 30));
  EXPECT_EQ(dark.get(look::ColorRole::status_bar), Rgb(53, 132, 228));
  EXPECT_TRUE(dark.is_dark());
  EXPECT_GT(updates, updatesBefore);
  EXPECT_EQ(light.get(look::ColorRole::panel_background), Rgb(250, 240, 230));
  EXPECT_EQ(light.get(look::ColorRole::status_bar), Rgb(53, 132, 228));
  EXPECT_EQ(haiku, look::Palette::get_default().with_accent(Rgb(53, 132, 228)));
}

TEST(ColorSchemeTest, TheApplicationCanKeepTheLooksAccent) {
  // What is tested: An application on a headless system set to dark with
  // GNOME's blue accent, with the colors of the system's choice;
  // SetAccentColor(BAccentColor::Look) with the look "be", then with the
  // look "colored", which has colors of its own; then
  // SetAccentColor(BAccentColor::System) again.
  // Success criteria: With Look the application shows Haiku's dark colors
  // without the accent, and "colored" its dark colors without it (its
  // status bar Haiku's); AccentColor() says Look; back with System the
  // look's colors take the blue accent again.
  // Why it matters: A look such as the macOS one brings measured accent
  // colors; an application may keep them instead of the desktop's, on
  // every platform, and change its mind while it runs.
  //
  // Given
  static const bool registered = look::LookRegistry::get_default().add(
      "colored", [] { return std::make_shared<const ColoredLook>(); });
  (void)registered;
  ColorApp app(extension::SystemColorScheme::dark);
  app.Platform().set_accent_color(Rgb(53, 132, 228));
  BApplication::SetColorScheme(BColorScheme::System);
  (void)app.Drive().wait_for_idle();

  // When
  BApplication::SetAccentColor(BAccentColor::Look);
  const BAccentColor chosen = BApplication::AccentColor();
  const look::Palette haiku = look::Palette::current();
  ASSERT_TRUE(
      look::LookRegistry::get_default().set_current("colored").has_value());
  const look::Palette own = look::Palette::current();
  BApplication::SetAccentColor(BAccentColor::System);
  const look::Palette accented = look::Palette::current();
  ASSERT_TRUE(look::LookRegistry::get_default().set_current("be").has_value());

  // Then
  EXPECT_EQ(chosen, BAccentColor::Look);
  EXPECT_EQ(haiku, look::Palette::dark());
  EXPECT_EQ(own.get(look::ColorRole::panel_background), Rgb(10, 20, 30));
  EXPECT_EQ(own.get(look::ColorRole::status_bar),
            look::Palette::dark().get(look::ColorRole::status_bar));
  EXPECT_EQ(accented.get(look::ColorRole::status_bar), Rgb(53, 132, 228));
  EXPECT_EQ(BApplication::AccentColor(), BAccentColor::System);
}

TEST(ColorSchemeTest, TheEnvironmentChoosesWhoseAccent) {
  // What is tested: An application started with NGUI_ACCENT_COLOR=look on
  // a headless system set to dark with GNOME's blue accent, with the
  // colors of the system's choice.
  // Success criteria: AccentColor() is Look and the application shows
  // Haiku's dark colors without the accent.
  // Why it matters: As the color scheme, the choice can be made without
  // changing the program, e.g. to see the look's own colors on a desktop
  // with an accent of its own.
  //
  // Given
  const ScopedEnvironment variable("NGUI_ACCENT_COLOR", "look");
  ColorApp app(extension::SystemColorScheme::dark);
  app.Platform().set_accent_color(Rgb(53, 132, 228));

  // When
  BApplication::SetColorScheme(BColorScheme::System);
  (void)app.Drive().wait_for_idle();
  const BAccentColor started = BApplication::AccentColor();
  const look::Palette shown = look::Palette::current();
  BApplication::SetAccentColor(BAccentColor::System);

  // Then
  EXPECT_EQ(started, BAccentColor::Look);
  EXPECT_EQ(shown, look::Palette::dark());
}

TEST(ColorSchemeTest, TheApplicationsOwnAccentHoldsEverywhere) {
  // What is tested: An application on a headless system set to dark with
  //   GNOME's blue accent, following the system; SetAccentColor() with an
  //   orange of its own; then the system's accent becomes green; then the
  //   application chooses Haiku's light colors (BColorScheme::Light); then
  //   the look "colored", which has colors of its own; then
  //   SetAccentColor(BAccentColor::System) again.
  // Success criteria: AccentColor() is Custom and CustomAccentColor() the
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
  static const bool registered = look::LookRegistry::get_default().add(
      "colored", [] { return std::make_shared<const ColoredLook>(); });
  (void)registered;
  ColorApp app(extension::SystemColorScheme::dark);
  app.Platform().set_accent_color(Rgb(53, 132, 228));
  BApplication::SetColorScheme(BColorScheme::System);
  (void)app.Drive().wait_for_idle();
  const gfx::Color orange = Rgb(255, 128, 0);

  // When
  BApplication::SetAccentColor(orange);
  const BAccentColor whose = BApplication::AccentColor();
  const gfx::Color custom = BApplication::CustomAccentColor();
  const look::Palette own = look::Palette::current();
  app.Platform().set_accent_color(Rgb(46, 194, 126));
  (void)app.Drive().wait_for_idle();
  const look::Palette afterSystem = look::Palette::current();
  BApplication::SetColorScheme(BColorScheme::Light);
  const look::Palette light = look::Palette::current();
  ASSERT_TRUE(
      look::LookRegistry::get_default().set_current("colored").has_value());
  const look::Palette looks = look::Palette::current();
  ASSERT_TRUE(look::LookRegistry::get_default().set_current("be").has_value());
  BApplication::SetAccentColor(BAccentColor::System);
  const look::Palette system = look::Palette::current();
  BApplication::SetColorScheme(BColorScheme::System);

  // Then
  EXPECT_EQ(whose, BAccentColor::Custom);
  EXPECT_EQ(custom, orange);
  EXPECT_EQ(own, look::Palette::dark().with_accent(orange));
  EXPECT_EQ(afterSystem, look::Palette::dark().with_accent(orange));
  EXPECT_EQ(light, look::Palette::get_default().with_accent(orange));
  EXPECT_EQ(looks.get(look::ColorRole::status_bar), orange);
  EXPECT_EQ(looks.get(look::ColorRole::panel_background), Rgb(250, 240, 230));
  EXPECT_EQ(system, look::Palette::get_default());
}

TEST(ColorSchemeTest, TheEnvironmentGivesTheApplicationsOwnAccent) {
  // What is tested: An application started with NGUI_ACCENT_COLOR=#ff8000
  //   on a headless system set to dark with GNOME's blue accent, following
  //   the system; and ParseHexColor()'s refusals, through NGUI_ACCENT_COLOR
  //   set to "#ff80" and "#gg8000" in two more applications.
  // Success criteria: AccentColor() is Custom, CustomAccentColor() 255,
  //   128, 0, and Haiku's dark colors carry it; the malformed values leave
  //   the choice as it was (Look, set before).
  // Why it matters: As the other choices, an own accent color can be given
  //   without changing the program; a malformed value must not take effect.
  //
  // Given / When
  BAccentColor fromColor;
  gfx::Color color;
  look::Palette shown;
  {
    const ScopedEnvironment variable("NGUI_ACCENT_COLOR", "#ff8000");
    ColorApp app(extension::SystemColorScheme::dark);
    app.Platform().set_accent_color(Rgb(53, 132, 228));
    BApplication::SetColorScheme(BColorScheme::System);
    (void)app.Drive().wait_for_idle();
    fromColor = BApplication::AccentColor();
    color = BApplication::CustomAccentColor();
    shown = look::Palette::current();
    BApplication::SetAccentColor(BAccentColor::System);
  }
  std::vector<BAccentColor> refused;
  for (const char* malformed : {"#ff80", "#gg8000"}) {
    // set anew each time: the test environment resets it to System
    BApplication::SetAccentColor(BAccentColor::Look);
    const ScopedEnvironment variable("NGUI_ACCENT_COLOR", malformed);
    ColorApp app(extension::SystemColorScheme::dark);
    refused.push_back(BApplication::AccentColor());
  }
  BApplication::SetAccentColor(BAccentColor::System);

  // Then
  EXPECT_EQ(fromColor, BAccentColor::Custom);
  EXPECT_EQ(color, Rgb(255, 128, 0));
  EXPECT_EQ(shown, look::Palette::dark().with_accent(Rgb(255, 128, 0)));
  EXPECT_EQ(refused, (std::vector<BAccentColor>{BAccentColor::Look,
                                                BAccentColor::Look}));
}

}  // namespace
