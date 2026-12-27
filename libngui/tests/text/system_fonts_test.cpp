// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

// The interface font of the desktop for the font roles
// (Application::set_system_fonts(), LookInfo::system_fonts): asked of the
// platform, looked up among the installed fonts, and switched off again.

#include "look/stub_look.hpp"
#include "support/scoped_default.hpp"
#include "support/scoped_environment.hpp"
#include "support/scoped_look.hpp"
#include <libngui/application.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/platform/headless_platform.hpp>
#include <libngui/text/font.hpp>
#include <libngui/text/font_source.hpp>
#include <libngui/text/font_text_system.hpp>
#include <libngui/text/text_system.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::test;

// Installed fonts: "Desk Sans" with several styles, "Desk Sans Mono", and
// "Desk Thin", which has no bold. The files are any fonts.
class DeskFonts : public text::FontSource {
 public:
  [[nodiscard]] std::optional<text::FontLocation> fallback(
      char32_t /*code_point*/,
      const text::FontFamilyStyle& /*like*/) const override {
    return std::nullopt;
  }

  [[nodiscard]] std::vector<text::SourceFont> list() const override {
    const std::string file =
        std::string(LIBNGUI_TEST_FONTS_DIR) + "/VariableTest-Subset.ttf";
    std::uint32_t face = 0;
    const auto font = [&](const char* family, const char* style,
                          text::FontFaceFlags flags) {
      return text::SourceFont{.location = {.path = file, .face_index = face++},
                              .family = family,
                              .style = style,
                              .face = flags};
    };
    using text::FontFace;
    return {font("Desk Sans", "Condensed", FontFace::condensed),
            font("Desk Sans", "Bold Italic", FontFace::bold | FontFace::italic),
            font("Desk Sans", "SemiBold", FontFace::bold),
            font("Desk Sans", "Medium", FontFace::regular),
            font("Desk Sans", "Regular", FontFace::regular),
            font("Desk Sans", "Bold", FontFace::bold),
            font("Desk Sans Mono", "Regular", FontFace::regular),
            font("Desk Thin", "Light", FontFace::light)};
  }
};

// A look made for the desktop's font.
class DesktopLook : public StubLook {
 public:
  look::LookInfo info() const override {
    return {
        .id = "desktop-font",
        .display_name = "Desktop font",
        .version = 1,
        .required = look::ConformanceLevel::c1,
        .extended_caps = {},
        .fonts = {.plain = {.family = "Liberation Sans", .style = "Regular"},
                  .bold = {.family = "Liberation Sans", .style = "Bold"},
                  .fixed = {.family = "Liberation Mono", .style = "Regular"}},
        .system_fonts = true};
  }
};

void add_desktop_look() {
  static const bool registered =
      look::LookRegistry::get_default()
          .add("desktop-font",
               [] { return std::make_shared<const DesktopLook>(); })
          .has_value();
  (void)registered;
}

std::string name_of(const text::Font& font) {
  return font.family() + " " + font.style();
}

// The fonts of the roles by name: plain, bold, fixed.
std::vector<std::string> role_names() {
  return {name_of(text::Font::plain()), name_of(text::Font::bold()),
          name_of(text::Font::fixed())};
}

// A process in the look "be" whose desktop has the fonts \a names; the setting
// is back to SystemFonts::look at the end.
class FontApp {
 public:
  explicit FontApp(platform::extension::SystemFontNames names)
      : text_(std::move(
            *text::FontTextSystem::create(std::make_unique<DeskFonts>()))),
        default_text_(text_.get()),
        app_("application/x-vnd.ngui-system-fonts-test") {
    platform::HeadlessPlatform::Options options;
    options.system_fonts = std::move(names);
    (void)app_.use_platform(
        std::make_unique<platform::HeadlessPlatform>(options));
  }
  ~FontApp() { Application::set_system_fonts(SystemFonts::look); }
  FontApp(const FontApp&) = delete;
  FontApp& operator=(const FontApp&) = delete;
  FontApp(FontApp&&) = delete;
  FontApp& operator=(FontApp&&) = delete;

 private:
  ScopedLook look_{"be"};
  std::unique_ptr<text::FontTextSystem> text_;
  ScopedDefault<text::TextSystem> default_text_;
  Application app_;
};

const std::vector<std::string> liberation = {"Liberation Sans Regular",
                                             "Liberation Sans Bold",
                                             "Liberation Mono Regular"};

TEST(SystemFontsTest, TheSettingChoosesThemInAnyLook) {
  // What is tested: The fonts of the roles in the look "be", which does not
  //   ask for the desktop's, on a desktop with "Desk Sans" and "Desk Sans
  //   Mono": by default, with SystemFonts::on set before the application has
  //   its platform, and switched off again.
  // Success criteria: "be" keeps its own fonts by default. Switched on they are
  //   the desktop's: the regular style, the bold one of the same family and the
  //   monospaced font. Off, they are the look's again.
  // Why it matters: Looks from before must not change; whoever wants the
  //   desktop's font in one of them can have it.
  //
  // Given
  const platform::extension::SystemFontNames desk = {.plain = "Desk Sans",
                                                     .fixed = "Desk Sans Mono"};

  // When
  std::vector<std::string> by_default;
  {
    const FontApp app(desk);
    by_default = role_names();
  }
  Application::set_system_fonts(SystemFonts::on);
  const FontApp app(desk);
  const std::vector<std::string> on = role_names();
  Application::set_system_fonts(SystemFonts::off);
  const std::vector<std::string> off = role_names();

  // Then
  EXPECT_EQ(by_default, liberation);
  EXPECT_EQ(on, (std::vector<std::string>{"Desk Sans Regular", "Desk Sans Bold",
                                          "Desk Sans Mono Regular"}));
  EXPECT_EQ(off, liberation);
}

TEST(SystemFontsTest, ALookAsksForThem) {
  // What is tested: An application started in a look that asks for the
  //   desktop's font, then SystemFonts::off; another one started in "be".
  // Success criteria: The first has the desktop's fonts as soon as it has a
  //   platform, before any window is made, and its look's when they are
  //   switched off; the second those of "be".
  // Why it matters: A window measures its text when it is made: with the font
  //   coming later, it would be laid out twice.
  //
  // Given
  add_desktop_look();

  // When
  std::vector<std::string> in_look;
  std::vector<std::string> off;
  {
    const ScopedEnvironment look("NGUI_CONTROL_LOOK", "desktop-font");
    const FontApp app({.plain = "Desk Sans", .fixed = "Desk Sans Mono"});
    in_look = role_names();
    Application::set_system_fonts(SystemFonts::off);
    off = role_names();
  }
  const FontApp app({.plain = "Desk Sans", .fixed = "Desk Sans Mono"});

  // Then
  EXPECT_EQ(in_look.front(), "Desk Sans Regular");
  EXPECT_EQ(off, liberation);
  EXPECT_EQ(role_names(), liberation);
}

TEST(SystemFontsTest, ANameMayHaveAStyleOrNoFont) {
  // What is tested: SystemFonts::on with a desktop that names a family with a
  //   style ("Desk Sans Medium"), a family without a bold style ("Desk Thin"),
  //   a font that is not installed and none at all.
  // Success criteria: The named style for plain and the family's "Bold" for
  //   bold; the look's bold font where the family has none; the look's fonts
  //   for a font that is not there.
  // Why it matters: GNOME's setting holds any font the user chose, also one
  //   that was removed since. Text must stay readable in every case.
  //
  // Given
  Application::set_system_fonts(SystemFonts::on);
  const auto names_with = [](platform::extension::SystemFontNames names) {
    Application::set_system_fonts(SystemFonts::on);
    const FontApp app(std::move(names));
    return role_names();
  };

  // When
  const auto medium = names_with({.plain = "Desk Sans Medium", .fixed = {}});
  const auto thin = names_with({.plain = "Desk Thin", .fixed = {}});
  const auto missing =
      names_with({.plain = "Gone Sans", .fixed = "Gone Mono Regular"});
  const auto none = names_with({});

  // Then
  EXPECT_EQ(medium,
            (std::vector<std::string>{"Desk Sans Medium", "Desk Sans Bold",
                                      "Liberation Mono Regular"}));
  EXPECT_EQ(thin,
            (std::vector<std::string>{"Desk Thin Light", "Liberation Sans Bold",
                                      "Liberation Mono Regular"}));
  EXPECT_EQ(missing, liberation);
  EXPECT_EQ(none, liberation);
}

}  // namespace
