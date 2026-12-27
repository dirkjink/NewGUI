// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

// ngui-gallery: one window that shows how NewGUI looks, made to be put where
// people first meet the library (the README, the docs site). Without options
// it opens the window; its toolbar switches the look and the light or dark
// colors. With --snapshot it draws the window in every look, light and dark,
// into PNG files and quits, without a screen (the headless platform): the
// window in the frame of its look, on a transparent desktop with a shadow,
// reproducible from the sources.

#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/backend_registry.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/gfx/icon_utils.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/locale/locale_roster.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/headless_platform.hpp>
#include <libngui/platform/platform_registry.hpp>
#include <libngui/remote/install.hpp>
#include <libngui/sound/sound.hpp>
#include <libngui/svg/lunasvg_renderer.hpp>
#include <libngui/text/font_source.hpp>
#include <libngui/text/font_text_system.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/window.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <expected>
#include <filesystem>
#include <format>
#include <fstream>
#include <ios>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>
#ifdef NGUI_GALLERY_WITH_SKIA
#  include <libngui/gfx/skia_backend.hpp>
#endif
#ifdef NGUI_GALLERY_WITH_BLEND2D
#  include <libngui/gfx/blend2d_backend.hpp>
#endif
#ifdef NGUI_GALLERY_WITH_SDL3
#  include <libngui/platform/sdl_platform.hpp>
#  include <libngui/platform/sdl_sound_player.hpp>
#endif

#include <ngui_gallery/gallery_window.hpp>

namespace ngui_gallery_app {

namespace {

using namespace ngui;

constexpr std::string_view usage =
    "usage: ngui-gallery [--snapshot <directory> [--scale <factor>] "
    "[--look <id>]...]\n"
    "\n"
    "Without options it opens the gallery window.\n"
    "\n"
    "  --snapshot <directory>  draws the window in every look, light and "
    "dark,\n"
    "                          into "
    "<directory>/gallery-<look>-<light|dark>.png\n"
    "                          without a screen, and quits\n"
    "  --scale <factor>        device pixels per logical pixel of the images,\n"
    "                          1 to 4 (default 1)\n"
    "  --look <id>             only this look; may be given more than once\n"
    "                          (default: every look registered)\n";

// What the command line asks for.
struct Options {
  // Where the screenshots go; none for the window on the screen.
  std::optional<std::filesystem::path> snapshot;
  float scale = 1;
  std::vector<std::string> looks;
};

// \a text as a decimal number ("2", "1.5"); std::nullopt unless it is one.
// Workaround (libc++ before LLVM 20, Xcode's): parsed by hand; it has no
// from_chars() for floats, and strtof() would follow the locale.
std::optional<float> decimal(std::string_view text) {
  float value = 0;
  // 0 before the point, after it the place of the next digit
  float place = 0;
  bool digits = false;
  for (const char c : text) {
    if (c >= '0' && c <= '9') {
      const auto digit = static_cast<float>(c - '0');
      if (place == 0) {
        value = (value * 10) + digit;
      } else {
        place /= 10;
        value += digit * place;
      }
      digits = true;
    } else if (c == '.' && place == 0) {
      place = 1;
    } else {
      return std::nullopt;
    }
  }
  if (!digits || !std::isfinite(value)) {
    return std::nullopt;
  }
  return value;
}

// The options of \a arguments (without the program's name); the message for
// the user if they are wrong, empty for --help.
std::expected<Options, std::string> parse_options(
    std::span<char* const> arguments) {
  Options options;
  for (std::size_t index = 0; index < arguments.size(); ++index) {
    const std::string_view argument(arguments[index]);
    if (argument == "--help" || argument == "-h") {
      return std::unexpected(std::string());
    }
    if (argument != "--snapshot" && argument != "--scale" &&
        argument != "--look") {
      return std::unexpected(std::format("unknown option {}", argument));
    }
    if (index + 1 == arguments.size()) {
      return std::unexpected(std::format("{} needs a value", argument));
    }
    const std::string_view value(arguments[++index]);
    if (argument == "--snapshot") {
      options.snapshot =
          std::filesystem::path(std::u8string(value.begin(), value.end()));
    } else if (argument == "--look") {
      options.looks.emplace_back(value);
    } else {
      const std::optional<float> scale = decimal(value);
      if (!scale || *scale < 1 || *scale > 4) {
        return std::unexpected(
            std::format("--scale needs a factor from 1 to 4, not {}", value));
      }
      options.scale = *scale;
    }
  }
  if (!options.snapshot.has_value() &&
      (options.scale != 1 || !options.looks.empty())) {
    return std::unexpected(
        std::string("--scale and --look belong to --snapshot"));
  }
  return options;
}

// The pixels of a window drawn once on a black desktop and once on a white one
// as one picture with transparency: where the desktop shows through, the
// two differ by how much of it shows (difference matting). The window's own
// pixels are equal in both; the shadow and the corners beside a tab become
// transparent.
std::expected<gfx::Bitmap, Error> cut_out(const gfx::Bitmap& on_black,
                                          const gfx::Bitmap& on_white) {
  if (on_black.bounds() != on_white.bounds() ||
      on_black.color_space() != gfx::ColorSpace::rgba32 ||
      on_white.color_space() != gfx::ColorSpace::rgba32) {
    return failure(ErrorCode::invalid_argument,
                   "the two pictures do not match");
  }
  gfx::Bitmap result(on_black.bounds(), gfx::ColorSpace::rgba32);
  if (auto made = result.init_check(); !made.has_value()) {
    return std::unexpected(made.error());
  }
  const std::span<const std::uint8_t> black = on_black.bits();
  const std::span<const std::uint8_t> white = on_white.bits();
  const std::span<std::uint8_t> out = result.bits();
  const auto width = static_cast<std::size_t>(on_black.bounds().width());
  const auto height = static_cast<std::size_t>(on_black.bounds().height());
  const auto stride_in = static_cast<std::size_t>(on_black.bytes_per_row());
  const auto stride_out = static_cast<std::size_t>(result.bytes_per_row());
  for (std::size_t y = 0; y < height; ++y) {
    for (std::size_t x = 0; x < width; ++x) {
      const std::size_t in = (y * stride_in) + (x * 4);
      const std::size_t at = (y * stride_out) + (x * 4);
      // B, G, R, A in memory; the desktop's share is the difference
      int shown = 0;
      for (std::size_t channel = 0; channel < 3; ++channel) {
        shown += std::max(0, white[in + channel] - black[in + channel]);
      }
      const int alpha = 255 - std::min(255, (shown + 1) / 3);
      for (std::size_t channel = 0; channel < 3; ++channel) {
        out[at + channel] =
            alpha == 0 ? 0
                       : static_cast<std::uint8_t>(std::min(
                             255, ((black[in + channel] * 255) + (alpha / 2)) /
                                      alpha));
      }
      out[at + 3] = static_cast<std::uint8_t>(alpha);
    }
  }
  return result;
}

// Writes \a bitmap as a PNG file to \a path.
std::expected<void, std::string> write_png(const gfx::Bitmap& bitmap,
                                           const std::filesystem::path& path) {
  const auto png = gfx::encode_png(bitmap);
  if (!png.has_value()) {
    return std::unexpected(png.error().message);
  }
  std::string bytes;
  bytes.reserve(png->size());
  for (const std::byte byte : *png) {
    bytes.push_back(static_cast<char>(std::to_integer<unsigned char>(byte)));
  }
  std::ofstream file(path, std::ios::binary | std::ios::trunc);
  file.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
  if (!file) {
    return std::unexpected(std::string("cannot write the file"));
  }
  return {};
}

class GalleryApp : public Application {
 public:
  GalleryApp(int argc, char** argv, Options options)
      : Application("application/x-vnd.ngui-gallery", argc, argv),
        options_(std::move(options)) {}

  void ready_to_run() override {
    if (options_.snapshot.has_value()) {
      if (!take_snapshots(*options_.snapshot)) {
        exit_code_ = 1;
      }
      (void)post_message(msg_quit_requested);
      return;
    }
    auto window = std::make_unique<GalleryWindow>(
        gfx::Rect{80, 60, 80 + 1240, 60 + 760}, Presentation::window);
    window->show();
    if (auto running = Looper::run(std::move(window)); !running.has_value()) {
      std::fputs(std::format("{}\n", running.error().message).c_str(), stderr);
      exit_code_ = 1;
      (void)post_message(msg_quit_requested);
    }
  }

  // 0, or 1 if the window or a screenshot failed.
  [[nodiscard]] int exit_code() const { return exit_code_; }

 private:
  // The window in each look asked for, light and dark, as PNG files in
  // \a directory; false after the first that fails, with the reason on
  // stderr.
  [[nodiscard]] bool take_snapshots(
      const std::filesystem::path& directory) const {
    look::LookRegistry& registry = look::LookRegistry::get_default();
    const std::vector<std::string> looks =
        options_.looks.empty() ? registry.ids() : options_.looks;
    std::error_code error;
    std::filesystem::create_directories(directory, error);
    if (error) {
      return failed(std::format("cannot make {}: {}", directory.string(),
                                error.message()));
    }
    for (const std::string& id : looks) {
      if (auto set = registry.set_current(id); !set.has_value()) {
        return failed(std::format("look {}: {}", id, set.error().message));
      }
      for (const auto& [scheme, name] :
           {std::pair{ColorScheme::light, "light"},
            std::pair{ColorScheme::dark, "dark"}}) {
        Application::set_color_scheme(scheme);
        auto picture = take_snapshot();
        if (!picture.has_value()) {
          return failed(std::format("look {}, {}: {}", id, name,
                                    picture.error().message));
        }
        const std::filesystem::path file =
            directory / std::format("gallery-{}-{}.png", id, name);
        if (auto written = write_png(*picture, file); !written.has_value()) {
          return failed(std::format("{}: {}", file.string(), written.error()));
        }
        std::fputs(
            std::format("{} ({} x {})\n", file.string(),
                        picture->bounds().width(), picture->bounds().height())
                .c_str(),
            stdout);
      }
    }
    return true;
  }

  // The window in the current look and colors, on a transparent desktop.
  static std::expected<gfx::Bitmap, Error> take_snapshot() {
    auto window = std::make_unique<GalleryWindow>(gfx::Rect{0, 0, 100, 100},
                                                  Presentation::screenshot);
    window->show();
    auto running = Looper::run(std::move(window));
    if (!running.has_value()) {
      return std::unexpected(running.error());
    }
    const Messenger messenger = *running;
    // black again, for a frame drawn after the content (DesktopFrame)
    (void)messenger.send_message(Message(msg_set_desktop));
    auto on_black = Window::snapshot(messenger).get();
    std::expected<gfx::Bitmap, Error> picture =
        failure(ErrorCode::not_found, "no snapshot");
    if (on_black.has_value()) {
      Message white(msg_set_desktop);
      (void)white.add_bool("white", true);
      Message reply;
      if (auto sent = messenger.send_message(white, &reply);
          !sent.has_value()) {
        picture = std::unexpected(sent.error());
      } else if (auto on_white = Window::snapshot(messenger).get();
                 on_white.has_value()) {
        picture = cut_out(*on_black, *on_white);
      } else {
        picture = std::unexpected(on_white.error());
      }
    } else {
      picture = std::unexpected(on_black.error());
    }
    (void)messenger.send_message(msg_quit_requested);
    return picture;
  }

  static bool failed(std::string_view reason) {
    std::fputs(std::format("ngui-gallery: {}\n", reason).c_str(), stderr);
    return false;
  }

  Options options_;
  int exit_code_ = 0;
};

// The directory of the program, from its first argument, as an absolute
// path: the icons lie beside the program.
std::filesystem::path program_directory(int argc, char* const* argv) {
  if (argc < 1) {
    return {};
  }
  const std::string executable(*argv);
  const std::filesystem::path directory =
      std::filesystem::path(std::u8string(executable.begin(), executable.end()))
          .parent_path();
  std::error_code error;
  const std::filesystem::path absolute =
      std::filesystem::absolute(directory, error);
  return error ? directory : absolute.lexically_normal();
}

int run(int argc, char** argv) {
  const std::span<char* const> all(argv,
                                   static_cast<std::size_t>(std::max(argc, 0)));
  const std::span<char* const> arguments = all.empty() ? all : all.subspan(1);
  auto options = parse_options(arguments);
  if (!options.has_value()) {
    if (options.error().empty()) {
      std::fputs(std::string(usage).c_str(), stdout);
      return 0;
    }
    std::fputs(
        std::format("ngui-gallery: {}\n\n{}", options.error(), usage).c_str(),
        stderr);
    return 2;
  }
#ifdef NGUI_GALLERY_WITH_SKIA
  (void)gfx::SkiaBackend::add_to_registry(gfx::BackendRegistry::get_default());
#endif
#ifdef NGUI_GALLERY_WITH_BLEND2D
  // NGUI_BACKEND=blend2d chooses it where both are there
  (void)gfx::Blend2DBackend::add_to_registry(
      gfx::BackendRegistry::get_default());
#endif
  // The text system of all windows, alive until the end of run(): the bundled
  // fonts, with the system's for what they lack.
  auto fonts = text::FontTextSystem::create(text::system_font_source());
  if (!fonts.has_value()) {
    std::fputs(std::format("{}\n", fonts.error().message).c_str(), stderr);
    return 1;
  }
  text::TextSystem::set_default(fonts->get());
  // locale/<language>/LC_MESSAGES/ngui-gallery.mo beside the program
  (void)locale::LocaleRoster::get_default().load_catalog("ngui-gallery");
  // Haiku's icons, drawn by lunasvg; those NewGUI does not build in from
  // icons/haiku beside the program
  const svg::LunaSvgRenderer icons;
  gfx::VectorIconRenderer::set_default(&icons);
  gfx::IconUtils::set_system_icon_directory(program_directory(argc, argv) /
                                            "icons" / "haiku");
#ifdef NGUI_GALLERY_WITH_SDL3
  // SDL3, or the platform NGUI_PLATFORM names (headless for tests)
  (void)platform::SdlPlatform::add_to_registry(
      platform::PlatformRegistry::get_default());
#endif
  // Remote control and recording, where the user asks for them
  // (NGUI_REMOTE_CONTROL, NGUI_RECORD): ngui-hey reaches the views by the
  // names of gallery_window.ngui
  remote::install();
  const bool snapshot = options->snapshot.has_value();
  platform::HeadlessPlatform::Options screen;
  screen.scale = options->scale;
  // The window on the screen has the frame of its look, as in the screenshots,
  // where DesktopFrame draws it. Before the application, whose constructor
  // reads NGUI_WINDOW_FRAMES: the variable wins.
  if (!snapshot) {
    Application::set_window_frames(WindowFrames::look);
  }
  GalleryApp app(argc, argv, std::move(*options));
  // the screenshots on a virtual screen of their scale, the window on the
  // platform the registry prefers
  auto used = snapshot
                  ? app.use_platform(
                        std::make_unique<platform::HeadlessPlatform>(screen))
                  : app.use_platform(std::string_view());
  if (!used.has_value()) {
    std::fputs(std::format("{}\n", used.error().message).c_str(), stderr);
    return 1;
  }
#ifdef NGUI_GALLERY_WITH_SDL3
  // The sounds of alerts and commands (ADR-163), on from the start; the menu
  // item "Sounds" switches them off. Not for the screenshots, nor on a
  // platform without windows.
  std::optional<platform::SdlSoundPlayer> sounds;
  if (app.platform()->name() == "sdl3") {
    sound::Player::set_default(&sounds.emplace());
  }
#endif
  const int result = app.run();
  gfx::VectorIconRenderer::set_default(nullptr);
  text::TextSystem::set_default(nullptr);
  return result != 0 ? result : app.exit_code();
}

}  // namespace

}  // namespace ngui_gallery_app

int main(int argc, char** argv) { return ngui_gallery_app::run(argc, argv); }
