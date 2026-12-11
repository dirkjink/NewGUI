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
  return gfx::Color::FromRgba8(static_cast<std::uint8_t>(red),
                               static_cast<std::uint8_t>(green),
                               static_cast<std::uint8_t>(blue), 255);
}

TEST(ColorSchemeTest, TheDarkColorsAreHaikus) {
  // What is tested: Palette::Dark() against Haiku's _kDefaultColorsDark,
  // some colors of it; IsDark() of the light and the dark palette.
  // Success criteria: The panel background is 43, 43, 43, the tab
  // 227, 73, 17, the document background black, its text 234, 234, 234,
  // the failure color 255, 40, 54; the dark palette is dark, the light one
  // not.
  // Why it matters: Dark mode shows Haiku's own dark colors, as Haiku's
  // Appearance preferences do (as decided for this block).
  //
  // Given
  const Palette& dark = Palette::Dark();

  // When / Then
  EXPECT_EQ(dark.Get(BColorWhich::PanelBackground), Rgb(43, 43, 43));
  EXPECT_EQ(dark.Get(BColorWhich::WindowTab), Rgb(227, 73, 17));
  EXPECT_EQ(dark.Get(BColorWhich::DocumentBackground), Rgb(0, 0, 0));
  EXPECT_EQ(dark.Get(BColorWhich::DocumentText), Rgb(234, 234, 234));
  EXPECT_EQ(dark.Get(BColorWhich::Failure), Rgb(255, 40, 54));
  EXPECT_TRUE(dark.IsDark());
  EXPECT_FALSE(Palette::Default().IsDark());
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
  explicit ColorApp(SystemColorScheme system)
      : fApp("application/x-vnd.ngui-color-scheme-test") {
    text::TextSystem::set_default(&fText);
    HeadlessPlatform::Options options;
    options.colorScheme = system;
    auto owned = std::make_unique<HeadlessPlatform>(options);
    fPlatform = owned.get();
    (void)fApp.UsePlatform(std::move(owned));
    fDriver = std::make_unique<Driver>(fApp);
    auto window = std::make_unique<BWindow>(gfx::Rect{100, 100, 300, 200},
                                            "Colors", BWindowLook::Titled);
    (void)window->UseBackend(std::make_unique<PixelBackend>());
    auto view = std::make_unique<ColorView>(gfx::Rect{0, 0, 200, 50}, fUpdates);
    view->SetViewUIColor(BColorWhich::PanelBackground, kDarken1Tint);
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
  // panel background darkened once (kDarken1Tint), a child that adopted
  // its parent's colors (AdoptParentColors()) and a text view with the
  // system's colors; the application's colors are set to Haiku's dark
  // ones (Palette::SetCurrent()), then light again.
  // Success criteria: The view hears kColorsUpdated each time; its
  // background, the child's and the text view's follow: the panel color
  // darkened of the dark palette, then of the light one; the text view's
  // is the document background of each.
  // Why it matters: Views keep the colors' roles, not the colors, as
  // Haiku's ui colors do; a change of the colors must reach every window
  // and view (B_COLORS_UPDATED).
  //
  // Given
  ColorApp app(SystemColorScheme::Light);
  const Palette& dark = Palette::Dark();
  const Palette& light = Palette::Default();

  // When
  Palette::SetCurrent(dark);
  const std::optional<gfx::Color> viewDark = app.ViewColorOf("color view");
  const std::optional<gfx::Color> childDark = app.ViewColorOf("child");
  const std::optional<gfx::Color> textDark = app.ViewColorOf("text");
  const int afterDark = app.Updates();
  Palette::SetCurrent(light);
  const std::optional<gfx::Color> viewLight = app.ViewColorOf("color view");
  const std::optional<gfx::Color> textLight = app.ViewColorOf("text");
  const int afterLight = app.Updates();

  // Then
  EXPECT_EQ(afterDark, 1);
  EXPECT_EQ(afterLight, 2);
  EXPECT_EQ(viewDark,
            TintColor(dark.Get(BColorWhich::PanelBackground), kDarken1Tint));
  EXPECT_EQ(childDark, viewDark);
  EXPECT_EQ(textDark, dark.Get(BColorWhich::DocumentBackground));
  EXPECT_EQ(viewLight,
            TintColor(light.Get(BColorWhich::PanelBackground), kDarken1Tint));
  EXPECT_EQ(textLight, light.Get(BColorWhich::DocumentBackground));
}

TEST(ColorSchemeTest, ALabelFollowsItsParentsColors) {
  // What is tested: A label (BStringView) in a view whose background is
  // the UI color panel background darkened once; the application's colors
  // are set to Haiku's dark ones (Palette::SetCurrent()), then light again.
  // Success criteria: The label's background is its parent's each time:
  // the panel color darkened of the dark palette, then of the light one.
  // Why it matters: A label took its parent's color as a fixed color when
  // it was attached, not its role as Haiku does; after a change of the look
  // or the scheme it kept the old background (the macOS look in the demo
  // showed Haiku's gray around the counter).
  //
  // Given
  ColorApp app(SystemColorScheme::Light);
  const Palette& dark = Palette::Dark();
  const Palette& light = Palette::Default();

  // When
  Palette::SetCurrent(dark);
  const std::optional<gfx::Color> labelDark = app.ViewColorOf("label");
  Palette::SetCurrent(light);
  const std::optional<gfx::Color> labelLight = app.ViewColorOf("label");

  // Then
  EXPECT_EQ(labelDark,
            TintColor(dark.Get(BColorWhich::PanelBackground), kDarken1Tint));
  EXPECT_EQ(labelLight,
            TintColor(light.Get(BColorWhich::PanelBackground), kDarken1Tint));
}

TEST(ColorSchemeTest, TheColorsFollowTheSystemsChoice) {
  // What is tested: An application on a headless system set to dark, with
  // the colors of the system's choice (BColorScheme::System); the user
  // switches the system to light (kSystemColorsChanged); then the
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
  ColorApp app(SystemColorScheme::Dark);
  BApplication::SetColorScheme(BColorScheme::System);
  (void)app.Drive().wait_for_idle();
  const Palette atStart = Palette::Current();

  // When
  app.Platform().SetColorScheme(SystemColorScheme::Light);
  const auto deadline = std::chrono::steady_clock::now() + 5s;
  while (Palette::Current() != Palette::Default() &&
         std::chrono::steady_clock::now() < deadline) {
    std::this_thread::sleep_for(5ms);
  }
  (void)app.Drive().wait_for_idle();
  const Palette switched = Palette::Current();
  const int updates = app.Updates();
  BApplication::SetColorScheme(BColorScheme::Dark);
  const Palette chosen = Palette::Current();

  // Then
  EXPECT_EQ(atStart, Palette::Dark());
  EXPECT_EQ(switched, Palette::Default());
  EXPECT_GE(updates, 1);
  EXPECT_EQ(chosen, Palette::Dark());
}

TEST(ColorSchemeTest, TheAccentColorDerivesTheFocusColors) {
  // What is tested: Haiku's light colors with GNOME's blue accent, 53, 132,
  // 228 (Palette::WithAccent()).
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
  const Palette& light = Palette::Default();

  // When
  const Palette accented = light.WithAccent(Rgb(53, 132, 228));

  // Then
  EXPECT_EQ(accented.Get(BColorWhich::StatusBar), Rgb(53, 132, 228));
  EXPECT_EQ(accented.Get(BColorWhich::ControlHighlight), Rgb(96, 136, 184));
  EXPECT_EQ(accented.Get(BColorWhich::ControlMark), Rgb(37, 73, 116));
  EXPECT_EQ(accented.Get(BColorWhich::KeyboardNavigation), Rgb(0, 0, 185));
  EXPECT_EQ(accented.Get(BColorWhich::WindowTab),
            light.Get(BColorWhich::WindowTab));
  EXPECT_EQ(accented.Get(BColorWhich::PanelBackground),
            light.Get(BColorWhich::PanelBackground));
}

TEST(ColorSchemeTest, TheSystemsAccentColorIsTaken) {
  // What is tested: An application on a headless system set to dark with
  // GNOME's blue accent, with the colors of the system's choice; the user
  // chooses a green accent (SetAccentColor()), then none; then the
  // application asks for Haiku's dark colors itself (BColorScheme::Dark).
  // Success criteria: It shows Haiku's dark colors with the blue accent,
  // then with the green one, then without an accent; with
  // BColorScheme::Dark Haiku's dark colors without any accent.
  // Why it matters: Following the system means its accent color too, also
  // when the user changes it; a program choosing its colors gets Haiku's
  // own.
  //
  // Given
  ColorApp app(SystemColorScheme::Dark);
  app.Platform().SetAccentColor(Rgb(53, 132, 228));
  BApplication::SetColorScheme(BColorScheme::System);
  (void)app.Drive().wait_for_idle();
  const Palette blue = Palette::Current();
  const auto waitFor = [&app](const Palette& expected) {
    const auto deadline = std::chrono::steady_clock::now() + 5s;
    while (Palette::Current() != expected &&
           std::chrono::steady_clock::now() < deadline) {
      std::this_thread::sleep_for(5ms);
    }
    (void)app.Drive().wait_for_idle();
    return Palette::Current();
  };

  // When
  app.Platform().SetAccentColor(Rgb(46, 194, 126));
  const Palette green = waitFor(Palette::Dark().WithAccent(Rgb(46, 194, 126)));
  app.Platform().SetAccentColor(std::nullopt);
  const Palette none = waitFor(Palette::Dark());
  app.Platform().SetAccentColor(Rgb(53, 132, 228));
  (void)waitFor(Palette::Dark().WithAccent(Rgb(53, 132, 228)));
  BApplication::SetColorScheme(BColorScheme::Dark);
  const Palette chosen = Palette::Current();

  // Then
  EXPECT_EQ(blue, Palette::Dark().WithAccent(Rgb(53, 132, 228)));
  EXPECT_EQ(green, Palette::Dark().WithAccent(Rgb(46, 194, 126)));
  EXPECT_EQ(none, Palette::Dark());
  EXPECT_EQ(chosen, Palette::Dark());
}

// A look with colors of its own (ControlLook::Colors()): Haiku's, with the
// panel background 250, 240, 230 in light and 10, 20, 30 in dark, and the
// accent as the status bar's color.
class ColoredLook : public StubLook {
 public:
  LookInfo Info() const override {
    return {"colored", "Colored", 1, ConformanceLevel::C1, {}};
  }

  std::optional<Palette> Colors(
      bool dark, const std::optional<gfx::Color>& accent) const override {
    Palette colors = dark ? Palette::Dark() : Palette::Default();
    colors.Set(BColorWhich::PanelBackground,
               dark ? Rgb(10, 20, 30) : Rgb(250, 240, 230));
    if (accent.has_value()) {
      colors.Set(BColorWhich::StatusBar, *accent);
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
  // (Palette::WithAccent()).
  // Why it matters: A look such as the macOS one brings its colors as it
  // brings its fonts (specification 18.10); they must still follow the
  // system's light or dark choice and accent, and leave with the look.
  //
  // Given
  static const bool registered = LookRegistry::Default().Register(
      "colored", [] { return std::make_shared<const ColoredLook>(); });
  (void)registered;
  ColorApp app(SystemColorScheme::Dark);
  app.Platform().SetAccentColor(Rgb(53, 132, 228));
  BApplication::SetColorScheme(BColorScheme::System);
  (void)app.Drive().wait_for_idle();
  const int updatesBefore = app.Updates();
  const auto waitFor = [&app](const auto& expected) {
    const auto deadline = std::chrono::steady_clock::now() + 5s;
    while (!expected(Palette::Current()) &&
           std::chrono::steady_clock::now() < deadline) {
      std::this_thread::sleep_for(5ms);
    }
    (void)app.Drive().wait_for_idle();
    return Palette::Current();
  };

  // When
  ASSERT_TRUE(LookRegistry::Default().SetCurrent("colored").has_value());
  (void)app.Drive().wait_for_idle();
  const Palette dark = Palette::Current();
  const int updates = app.Updates();
  app.Platform().SetColorScheme(SystemColorScheme::Light);
  const Palette light = waitFor([](const Palette& palette) {
    return palette.Get(BColorWhich::PanelBackground) == Rgb(250, 240, 230);
  });
  ASSERT_TRUE(LookRegistry::Default().SetCurrent("be").has_value());
  const Palette haiku = Palette::Current();

  // Then
  EXPECT_EQ(dark.Get(BColorWhich::PanelBackground), Rgb(10, 20, 30));
  EXPECT_EQ(dark.Get(BColorWhich::StatusBar), Rgb(53, 132, 228));
  EXPECT_TRUE(dark.IsDark());
  EXPECT_GT(updates, updatesBefore);
  EXPECT_EQ(light.Get(BColorWhich::PanelBackground), Rgb(250, 240, 230));
  EXPECT_EQ(light.Get(BColorWhich::StatusBar), Rgb(53, 132, 228));
  EXPECT_EQ(haiku, Palette::Default().WithAccent(Rgb(53, 132, 228)));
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
  static const bool registered = LookRegistry::Default().Register(
      "colored", [] { return std::make_shared<const ColoredLook>(); });
  (void)registered;
  ColorApp app(SystemColorScheme::Dark);
  app.Platform().SetAccentColor(Rgb(53, 132, 228));
  BApplication::SetColorScheme(BColorScheme::System);
  (void)app.Drive().wait_for_idle();

  // When
  BApplication::SetAccentColor(BAccentColor::Look);
  const BAccentColor chosen = BApplication::AccentColor();
  const Palette haiku = Palette::Current();
  ASSERT_TRUE(LookRegistry::Default().SetCurrent("colored").has_value());
  const Palette own = Palette::Current();
  BApplication::SetAccentColor(BAccentColor::System);
  const Palette accented = Palette::Current();
  ASSERT_TRUE(LookRegistry::Default().SetCurrent("be").has_value());

  // Then
  EXPECT_EQ(chosen, BAccentColor::Look);
  EXPECT_EQ(haiku, Palette::Dark());
  EXPECT_EQ(own.Get(BColorWhich::PanelBackground), Rgb(10, 20, 30));
  EXPECT_EQ(own.Get(BColorWhich::StatusBar),
            Palette::Dark().Get(BColorWhich::StatusBar));
  EXPECT_EQ(accented.Get(BColorWhich::StatusBar), Rgb(53, 132, 228));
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
  ColorApp app(SystemColorScheme::Dark);
  app.Platform().SetAccentColor(Rgb(53, 132, 228));

  // When
  BApplication::SetColorScheme(BColorScheme::System);
  (void)app.Drive().wait_for_idle();
  const BAccentColor started = BApplication::AccentColor();
  const Palette shown = Palette::Current();
  BApplication::SetAccentColor(BAccentColor::System);

  // Then
  EXPECT_EQ(started, BAccentColor::Look);
  EXPECT_EQ(shown, Palette::Dark());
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
  static const bool registered = LookRegistry::Default().Register(
      "colored", [] { return std::make_shared<const ColoredLook>(); });
  (void)registered;
  ColorApp app(SystemColorScheme::Dark);
  app.Platform().SetAccentColor(Rgb(53, 132, 228));
  BApplication::SetColorScheme(BColorScheme::System);
  (void)app.Drive().wait_for_idle();
  const gfx::Color orange = Rgb(255, 128, 0);

  // When
  BApplication::SetAccentColor(orange);
  const BAccentColor whose = BApplication::AccentColor();
  const gfx::Color custom = BApplication::CustomAccentColor();
  const Palette own = Palette::Current();
  app.Platform().SetAccentColor(Rgb(46, 194, 126));
  (void)app.Drive().wait_for_idle();
  const Palette afterSystem = Palette::Current();
  BApplication::SetColorScheme(BColorScheme::Light);
  const Palette light = Palette::Current();
  ASSERT_TRUE(LookRegistry::Default().SetCurrent("colored").has_value());
  const Palette looks = Palette::Current();
  ASSERT_TRUE(LookRegistry::Default().SetCurrent("be").has_value());
  BApplication::SetAccentColor(BAccentColor::System);
  const Palette system = Palette::Current();
  BApplication::SetColorScheme(BColorScheme::System);

  // Then
  EXPECT_EQ(whose, BAccentColor::Custom);
  EXPECT_EQ(custom, orange);
  EXPECT_EQ(own, Palette::Dark().WithAccent(orange));
  EXPECT_EQ(afterSystem, Palette::Dark().WithAccent(orange));
  EXPECT_EQ(light, Palette::Default().WithAccent(orange));
  EXPECT_EQ(looks.Get(BColorWhich::StatusBar), orange);
  EXPECT_EQ(looks.Get(BColorWhich::PanelBackground), Rgb(250, 240, 230));
  EXPECT_EQ(system, Palette::Default());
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
  Palette shown;
  {
    const ScopedEnvironment variable("NGUI_ACCENT_COLOR", "#ff8000");
    ColorApp app(SystemColorScheme::Dark);
    app.Platform().SetAccentColor(Rgb(53, 132, 228));
    BApplication::SetColorScheme(BColorScheme::System);
    (void)app.Drive().wait_for_idle();
    fromColor = BApplication::AccentColor();
    color = BApplication::CustomAccentColor();
    shown = Palette::Current();
    BApplication::SetAccentColor(BAccentColor::System);
  }
  std::vector<BAccentColor> refused;
  for (const char* malformed : {"#ff80", "#gg8000"}) {
    // set anew each time: the test environment resets it to System
    BApplication::SetAccentColor(BAccentColor::Look);
    const ScopedEnvironment variable("NGUI_ACCENT_COLOR", malformed);
    ColorApp app(SystemColorScheme::Dark);
    refused.push_back(BApplication::AccentColor());
  }
  BApplication::SetAccentColor(BAccentColor::System);

  // Then
  EXPECT_EQ(fromColor, BAccentColor::Custom);
  EXPECT_EQ(color, Rgb(255, 128, 0));
  EXPECT_EQ(shown, Palette::Dark().WithAccent(Rgb(255, 128, 0)));
  EXPECT_EQ(refused, (std::vector<BAccentColor>{BAccentColor::Look,
                                                BAccentColor::Look}));
}

}  // namespace
