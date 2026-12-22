/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// Round corners and a shadow (specification 18.16): a window frame that
// cuts the content to rounded corners (WindowDecorator::content_shape()) and
// lets clicks through a shadow around it (WindowFrameLayout::input); open
// menus with the look's rounded corners (ControlLook::menu_corner_radius()).

#include "look/stub_decorator.hpp"
#include "look/stub_look.hpp"
#include "support/fixed_text_system.hpp"
#include "support/pixel_backend.hpp"
#include "support/scoped_look.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/dump.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/rrect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/look/material.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/platform/headless_platform.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/widgets/menu.hpp>
#include <libngui/widgets/menu_bar.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <expected>
#include <format>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::platform;
using namespace ngui::test;
using namespace std::chrono_literals;

// The dumps of the lists a RecordingBackend rendered, shared with the test;
// whether the menu item "New" was invoked.
struct Rendered {
  std::mutex lock;
  std::vector<std::string> dumps;
  std::atomic<bool> invoked = false;

  bool contains(const std::string& text) {
    const std::scoped_lock locked(lock);
    return std::ranges::any_of(dumps, [&text](const std::string& dump) {
      return dump.find(text) != std::string::npos;
    });
  }
};

// The test raster, keeping the text of each list it renders.
class RecordingBackend : public PixelBackend {
 public:
  explicit RecordingBackend(std::shared_ptr<Rendered> rendered)
      : rendered_(std::move(rendered)) {}

  void render(const gfx::DisplayList& list, gfx::Point origin) override {
    PixelBackend::render(list, origin);
    const std::scoped_lock locked(rendered_->lock);
    rendered_->dumps.push_back(gfx::dump_text(list));
  }

 private:
  std::shared_ptr<Rendered> rendered_;
};

// The stub's frame with a shadow of 10 around it and the content's bottom
// corners rounded by 8.
class RoundDecorator : public StubDecorator {
 public:
  using StubDecorator::StubDecorator;

  [[nodiscard]] gfx::Rect bounds() const override {
    const gfx::Rect frame = StubDecorator::bounds();
    return {frame.x0 - 10, frame.y0 - 10, frame.x1 + 10, frame.y1 + 10};
  }

  [[nodiscard]] gfx::RRect content_shape() const override {
    const gfx::Size size = content_size();
    return {.rect = {0, 0, size.w, size.h},
            .radii = {.tl = 0, .tr = 0, .br = 8, .bl = 8}};
  }
};

// The tint the look "round-glass" draws over a menu's material: white at
// 25 %.
constexpr gfx::Color glass_tint{1, 1, 1, 0.25F};

// The stub look "round", with the RoundDecorator as its frame and menus
// rounded by 6; with \a shadow, menus have a shadow 4 beside them, 30 above
// and 8 below, filled black at 25 % (at 20 % while DrawContext::materials);
// with \a glass also a material behind menus (18.20), tinted glass_tint. Its
// menu background fills the menu opaquely in green, or in the tint while
// DrawContext::materials.
class RoundLook : public StubLook {
 public:
  explicit RoundLook(bool shadow = false, bool glass = false)
      : shadow_(shadow), glass_(glass) {}

  look::LookInfo info() const override {
    if (glass_) {
      return {.id = "round-glass",
              .display_name = "Round with glass",
              .version = 1,
              .required = look::ConformanceLevel::c1,
              .extended_caps = {}};
    }
    if (shadow_) {
      return {.id = "round-shadow",
              .display_name = "Round with shadow",
              .version = 1,
              .required = look::ConformanceLevel::c1,
              .extended_caps = {}};
    }
    return {.id = "round",
            .display_name = "Round",
            .version = 1,
            .required = look::ConformanceLevel::c1,
            .extended_caps = {}};
  }

  std::optional<gfx::Color> material_tint(
      look::Material material,
      const look::Palette& /*palette*/) const override {
    if (glass_ && material == look::Material::menu) {
      return glass_tint;
    }
    return std::nullopt;
  }

  void draw_menu_background(look::DrawContext& context, gfx::Rect& rect,
                            const gfx::Color& /*unused*/,
                            look::ControlStateFlags /*unused*/,
                            look::BorderFlags /*unused*/) const override {
    context.canvas.fill_rect(
        rect,
        {.color = context.materials ? glass_tint : gfx::Color{0, 1, 0, 1}});
  }

  std::unique_ptr<look::WindowDecorator> create_window_decorator(
      const text::TextSystem& text) const override {
    return std::make_unique<RoundDecorator>(text);
  }

  float menu_corner_radius() const override { return 6; }

  look::Insets menu_shadow_insets() const override {
    return shadow_ ? look::Insets{.left = 4, .top = 30, .right = 4, .bottom = 8}
                   : look::Insets{.left = 0, .top = 0, .right = 0, .bottom = 0};
  }

  void draw_menu_shadow(look::DrawContext& context,
                        gfx::Rect menu) const override {
    context.canvas.fill_rect(
        {menu.x0 - 4, menu.y0 - 30, menu.x1 + 4, menu.y1 + 8},
        {.color = {0, 0, 0, context.materials ? 0.2F : 0.25F}});
  }

 private:
  bool shadow_;
  bool glass_;
};

// A window "Round" of 200 × 100 with a menu bar "File" (an item "New"),
// rendering with a RecordingBackend.
class RoundWindow : public Window {
 public:
  explicit RoundWindow(std::shared_ptr<Rendered> rendered)
      : Window({100, 100, 300, 200}, "Round"), rendered_(rendered) {
    (void)use_backend(std::make_unique<RecordingBackend>(std::move(rendered)));
    auto bar =
        std::make_unique<widgets::MenuBar>(gfx::Rect{0, 0, 200, 20}, "bar");
    auto file = std::make_unique<widgets::Menu>("File");
    (void)file->add_item(std::make_unique<widgets::MenuItem>(
        "New", std::make_unique<Message>(1)));
    (void)bar->add_item(std::move(file));
    add_child(std::move(bar));
  }

  void message_received(Message* message) override {
    if (message->what == 1) {
      rendered_->invoked = true;
    } else {
      Window::message_received(message);
    }
  }

 private:
  std::shared_ptr<Rendered> rendered_;
};

// The application on the headless platform with frames of the look "round"
// (or "round-shadow", whose menus have a shadow) and a RoundWindow.
// The look a RoundApp uses: \a look, else a round look with or without
// shadow.
const char* look_name(const char* look, bool shadow) {
  if (look != nullptr) {
    return look;
  }
  return shadow ? "round-shadow" : "round";
}

class RoundApp {
 public:
  explicit RoundApp(
      bool shadow = false, const char* look = nullptr, bool materials = false,
      extension::SystemColorScheme scheme = extension::SystemColorScheme::light)
      : look_((register_backend(), look_name(look, shadow))),
        app_("application/x-vnd.ngui-rounded-frames-test") {
    text::TextSystem::set_default(&text_);
    Application::set_window_frames(WindowFrames::look);
    HeadlessPlatform::Options options;
    options.materials = materials;
    options.color_scheme = scheme;
    (void)app_.use_platform(std::make_unique<HeadlessPlatform>(options));
    driver_ = std::make_unique<Driver>(app_);
    auto window = std::make_unique<RoundWindow>(rendered);
    window->show();
    window_ = *Looper::run(std::move(window));
    (void)driver_->wait_for_idle();
  }

  ~RoundApp() {
    (void)window_.send_message(msg_quit_requested);
    EXPECT_TRUE(window_.wait_for_looper_quit(5s).has_value());
    driver_.reset();
    Application::set_window_frames(WindowFrames::system);
    text::TextSystem::set_default(nullptr);
  }
  RoundApp(const RoundApp&) = delete;
  RoundApp& operator=(const RoundApp&) = delete;
  RoundApp(RoundApp&&) = delete;
  RoundApp& operator=(RoundApp&&) = delete;

  Driver& drive() { return *driver_; }

  std::shared_ptr<Rendered> rendered = std::make_shared<Rendered>();

 private:
  static bool register_backend() {
    static const bool registered =
        look::LookRegistry::get_default().add(
            "round", [] { return std::make_shared<const RoundLook>(); }) &&
        look::LookRegistry::get_default().add(
            "round-shadow",
            [] { return std::make_shared<const RoundLook>(true); }) &&
        look::LookRegistry::get_default().add("round-glass", [] {
          return std::make_shared<const RoundLook>(true, true);
        });
    return registered;
  }

  ScopedLook look_;
  FixedTextSystem text_;
  Application app_;
  std::unique_ptr<Driver> driver_;
  Messenger window_;
};

// A mouse event \a what at \a where in \a window, the button down for
// msg_mouse_down, as the platform sends it.
std::expected<void, Error> mouse(HeadlessWindow& window, std::uint32_t what,
                                 gfx::Point where) {
  Message message(what);
  (void)message.add_point("where", where);
  (void)message.add_int32("buttons", what == msg_mouse_down ? 1 : 0);
  (void)message.add_int32("modifiers", 0);
  if (what == msg_mouse_down) {
    (void)message.add_int32("clicks", 1);
  }
  return window.send(message);
}

// Whether \a point lies in one of \a areas.
bool in_any(const std::vector<gfx::Rect>& areas, gfx::Point point) {
  return std::ranges::any_of(
      areas, [point](const gfx::Rect& area) { return area.contains(point); });
}

TEST(RoundedFramesTest, TheFrameCutsTheContentAndLetsClicksThroughItsShadow) {
  // What is tested: A window of 200 × 100 in a look whose frame is a title
  //   bar of 24 with a shadow of 10 around everything, the content's bottom
  //   corners rounded by 8; its frame as the window shows it and as it tells
  //   the platform.
  // Success criteria: The content lies 10 right and 34 down in the window;
  //   it is drawn under the rounded clip (10, 34, 210, 134) with radii
  //   0, 0, 8, 8. The window takes the mouse on the title bar and the
  //   content, not in the shadow beside them.
  // Why it matters: macOS's windows have round bottom corners and a soft
  //   shadow; the views fill their rectangles to the corners, and a click on
  //   the shadow belongs to the window below.
  //
  // Given
  RoundApp app;

  // When
  HeadlessWindow* window = app.drive().window("Round").platform_window();
  ASSERT_NE(window, nullptr);
  const extension::WindowFrameLayout layout = window->frame_layout();

  // Then
  EXPECT_EQ(layout.content_offset, (gfx::Point{10, 34}));
  EXPECT_TRUE(app.rendered->contains("rrect=[10 34 210 134] radii=(0 0 8 8)"));
  EXPECT_TRUE(in_any(layout.input, {100, 20}));
  EXPECT_TRUE(in_any(layout.input, {100, 80}));
  EXPECT_FALSE(in_any(layout.input, {5, 80}));
  EXPECT_FALSE(in_any(layout.input, {100, 139}));
}

// Opens the menu "File" of \a app's window with a click on its title and
// returns the popup it opened in, nullptr if none.
HeadlessWindow* open_file_menu(RoundApp& app) {
  const WindowRef window = app.drive().window("Round");
  HeadlessWindow* main = window.platform_window();
  if (main == nullptr) {
    return nullptr;
  }
  const gfx::Point offset = main->frame_layout().content_offset;
  const gfx::Point title{offset.x + 15, offset.y + 10};
  for (const std::uint32_t what :
       {msg_mouse_moved, msg_mouse_down, msg_mouse_up}) {
    if (!mouse(*main, what, title).has_value()) {
      return nullptr;
    }
  }
  (void)app.drive().wait_for_idle();
  for (HeadlessWindow* candidate : app.drive().platform().windows()) {
    if (candidate->is_popup() && candidate->parent() == main) {
      return candidate;
    }
  }
  return nullptr;
}

TEST(RoundedFramesTest, AnOpenMenuHasTheLooksRoundedCorners) {
  // What is tested: The menu "File" of the window above, opened with a
  //   click on its title, in a look whose menus are rounded by 6.
  // Success criteria: The menu's popup window is transparent, and the menu
  //   is drawn under a rounded clip of its popup's size with radius 6.
  // Why it matters: macOS's menus have round corners; the views of a menu
  //   fill their rectangles, so the popup must be cut to them and see
  //   through beside them.
  //
  // Given
  RoundApp app;

  // When
  HeadlessWindow* popup = open_file_menu(app);

  // Then
  ASSERT_NE(popup, nullptr);
  EXPECT_TRUE(popup->is_transparent());
  const gfx::Rect frame = popup->frame();
  EXPECT_TRUE(app.rendered->contains(std::format(
      "rrect=[0 0 {} {}] radii=(6 6 6 6)", frame.width(), frame.height())));
}

TEST(RoundedFramesTest, ARoundedMenuHasNoBorderAroundTheLooksEdge) {
  // What is tested: The menu "File" opened as above in a look whose menus
  //   are rounded by 6 (and whose menu background fills them green).
  // Success criteria: The menu fills its popup: its background is filled
  //   from the popup's corner (0, 0) to its far corner, and the popup
  //   strokes no border of Haiku's B_BORDERED_WINDOW_LOOK around it.
  // Why it matters: A look that rounds menus draws their edge itself
  //   (draw_menu_background()); Haiku's one pixel border around it showed on
  //   macOS as a dark line outside macOS's own edge (desktop test,
  //   2026-12-05).
  //
  // Given
  RoundApp app;

  // When
  HeadlessWindow* popup = open_file_menu(app);

  // Then
  ASSERT_NE(popup, nullptr);
  const gfx::Rect frame = popup->frame();
  EXPECT_TRUE(app.rendered->contains(
      std::format("FillRect rect=[0 0 {} {}] color=(0 1 0 1)", frame.width(),
                  frame.height())));
  EXPECT_FALSE(app.rendered->contains("StrokeRect"));
}

TEST(RoundedFramesTest, AnOpenMenuCastsTheLooksShadow) {
  // What is tested: The menu "File" of the window above, opened with a
  //   click on its title, in a look whose menus have a shadow 4 beside
  //   them, 30 above and 8 below; then a click on its item "New", 4 + 20
  //   right and 30 + 12 down in its popup window.
  // Success criteria: The popup window is transparent and 8 wider and 38
  //   higher than the menu; it takes the mouse only on the menu, at
  //   (4, 30) in it. The shadow is drawn over the whole popup, the menu
  //   beside it. The click invokes "New": the popup's mouse positions are
  //   the menu's, less the shadow.
  // Why it matters: macOS's menus cast a soft shadow; it lies outside the
  //   menu, so the popup must be larger, and a click on the shadow belongs
  //   to what is below.
  //
  // Given
  RoundApp app(true);
  HeadlessWindow* popup = open_file_menu(app);
  ASSERT_NE(popup, nullptr);
  // (the click closes the menu and its popup)
  const gfx::Rect frame = popup->frame();
  const gfx::Rect menu{4, 30, frame.width() - 4, frame.height() - 8};
  const bool transparent = popup->is_transparent();
  const extension::WindowFrameLayout layout = popup->frame_layout();

  // When
  // (the menu takes the item under the mouse once it has seen it move)
  const gfx::Point item{4 + 20, 30 + 12};
  ASSERT_TRUE(mouse(*popup, msg_mouse_moved, item).has_value());
  ASSERT_TRUE(app.drive().wait_for_idle().has_value());
  ASSERT_TRUE(mouse(*popup, msg_mouse_down, item).has_value());
  ASSERT_TRUE(mouse(*popup, msg_mouse_up, item).has_value());
  ASSERT_TRUE(app.drive().wait_for_idle().has_value());

  // Then
  EXPECT_TRUE(transparent);
  ASSERT_EQ(layout.input.size(), 1U);
  EXPECT_EQ(layout.input[0], menu);
  EXPECT_TRUE(app.rendered->contains(
      std::format("FillRect rect=[0 0 {} {}]", frame.width(), frame.height())));
  EXPECT_TRUE(app.rendered->invoked);
}

TEST(RoundedFramesTest, AMenuOverAMaterialKeepsTheLooksShadowBesideIt) {
  // What is tested: The menu "File" opened with a click on its title, in a
  //   look whose menus are rounded by 6, have a shadow (4 beside, 30 above,
  //   8 below) and want a material tinted white at 25 % (material_tint()),
  //   on a platform with materials (has_materials()).
  // Success criteria: The popup window is transparent, 8 wider and 38
  //   higher than the menu, and takes the mouse only on the menu; it asks
  //   for one material, the menu's rectangle at (4, 30) rounded by 6. The
  //   look draws its shadow and the menu background knowing of the
  //   material (DrawContext::materials: the shadow at 20 %, the background
  //   in the tint), and nothing fills the menu opaquely: neither the look's
  //   green nor the menu frame's view color.
  // Why it matters: macOS draws a menu as blurred glass over what lies
  //   behind it. The window system's shadow has a dark rim that macOS's
  //   menus do not have, so the look draws the shadow, but only beside the
  //   glass: under it, it would show through.
  //
  // Given
  RoundApp app(true, "round-glass", true);

  // When
  HeadlessWindow* popup = open_file_menu(app);

  // Then
  ASSERT_NE(popup, nullptr);
  EXPECT_TRUE(popup->is_transparent());
  const gfx::Rect frame = popup->frame();
  const gfx::Rect menu{4, 30, frame.width() - 4, frame.height() - 8};
  const std::vector<extension::MaterialArea> materials = popup->materials();
  ASSERT_EQ(materials.size(), 1U);
  EXPECT_EQ(materials[0],
            (extension::MaterialArea{menu, 6, look::Material::menu}));
  const extension::WindowFrameLayout layout = popup->frame_layout();
  ASSERT_EQ(layout.input.size(), 1U);
  EXPECT_EQ(layout.input[0], menu);
  EXPECT_TRUE(app.rendered->contains("color=(0 0 0 0.2)"));
  EXPECT_TRUE(app.rendered->contains("color=(1 1 1 0.25)"));
  EXPECT_FALSE(app.rendered->contains("color=(0 1 0 1)"));
  EXPECT_FALSE(app.rendered->contains("color=(0 0 0 0.25)"));
}

TEST(RoundedFramesTest, AMenuDrawsItsShadowWhereThePlatformHasNoMaterials) {
  // What is tested: The menu "File" opened as above in the same look, which
  //   wants a material for menus, on a platform without materials.
  // Success criteria: The popup asks for no material; it is 8 wider and 38
  //   higher than the menu, with the look's shadow; the look draws the menu
  //   background opaquely (green), not in the tint.
  // Why it matters: Where the window system draws no material, a look that
  //   wants one must look as before.
  //
  // Given
  RoundApp app(true, "round-glass", false);

  // When
  HeadlessWindow* popup = open_file_menu(app);

  // Then
  ASSERT_NE(popup, nullptr);
  EXPECT_TRUE(popup->materials().empty());
  const extension::WindowFrameLayout layout = popup->frame_layout();
  ASSERT_EQ(layout.input.size(), 1U);
  const gfx::Rect frame = popup->frame();
  EXPECT_EQ(layout.input[0],
            (gfx::Rect{4, 30, frame.width() - 4, frame.height() - 8}));
  EXPECT_TRUE(app.rendered->contains("color=(0 1 0 1)"));
  EXPECT_TRUE(app.rendered->contains("color=(0 0 0 0.25)"));
  EXPECT_FALSE(app.rendered->contains("color=(1 1 1 0.25)"));
}

TEST(RoundedFramesTest, AMenuHasNoMaterialUnlessTheLookWantsOne) {
  // What is tested: The menu "File" opened as above in the look
  //   "round-shadow", which wants no material, on a platform with
  //   materials.
  // Success criteria: The popup asks for no material and draws the look's
  //   shadow and its opaque menu background.
  // Why it matters: Materials are the look's choice (material_tint(), none
  //   by default); Haiku's looks stay as they are on macOS.
  //
  // Given
  RoundApp app(true, "round-shadow", true);

  // When
  HeadlessWindow* popup = open_file_menu(app);

  // Then
  ASSERT_NE(popup, nullptr);
  EXPECT_TRUE(popup->materials().empty());
  EXPECT_TRUE(app.rendered->contains("color=(0 0 0 0.25)"));
  EXPECT_TRUE(app.rendered->contains("color=(0 1 0 1)"));
}

TEST(RoundedFramesTest, AMaterialIsDarkWhereTheWindowDrawsDark) {
  // What is tested: The menu "File" opened as above in the look
  //   "round-glass" on a platform with materials, light and dark (the
  //   system's color scheme, which the window's palette follows).
  // Success criteria: The menu's material is light (MaterialArea::dark
  //   false) on the light system, dark on the dark one.
  // Why it matters: macOS's material takes an appearance of its own; it
  //   must be the one the window draws in, or a light material lies under
  //   the dark palette's white text (desktop test on macOS, 2026-12-05).
  //
  // Given
  bool light = true;
  bool dark = false;
  {
    RoundApp app(true, "round-glass", true);
    HeadlessWindow* popup = open_file_menu(app);
    ASSERT_NE(popup, nullptr);
    const std::vector<extension::MaterialArea> materials = popup->materials();
    ASSERT_EQ(materials.size(), 1U);
    light = materials[0].dark;
  }

  // When
  {
    RoundApp app(true, "round-glass", true, extension::SystemColorScheme::dark);
    HeadlessWindow* popup = open_file_menu(app);
    ASSERT_NE(popup, nullptr);
    const std::vector<extension::MaterialArea> materials = popup->materials();
    ASSERT_EQ(materials.size(), 1U);
    dark = materials[0].dark;
  }

  // Then
  EXPECT_FALSE(light);
  EXPECT_TRUE(dark);
}

}  // namespace
