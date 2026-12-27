// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

// Look plugins for LookPluginTest, one source for every kind of plugin the
// loader must handle; LIBNGUI_TEST_PLUGIN_VARIANT chooses:
// 0 a look plugin with the look "plugin-look" (the StubLook, which shrinks
//   each frame by 1 on every side and draws icons as the Flat look),
// 1 a plugin for another interface version: it declines every version,
// 2 a plugin built otherwise: another build key,
// 3 a shared library without the functions of a look plugin,
// 4 a look plugin whose look takes the id "plugin-look" again.

#include "look/stub_decorator.hpp"
#include "look/stub_look.hpp"
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/glyph_run.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/extension/look_plugin.hpp>
#include <libngui/look/flat_look.hpp>
#include <libngui/look/window_decorator.hpp>
#include <libngui/text/text_system.hpp>

#include <cstdint>  // IWYU pragma: keep, variants 0 and 4 use it
#include <memory>
#include <string>  // IWYU pragma: keep, variants 0 and 4 use it
#include <string_view>

namespace {

class PluginLook : public ngui::test::StubLook {
 public:
  ngui::look::LookInfo info() const override {
    return {.id = "plugin-look",
            .display_name = "Plugin look",
            .version = 1,
            .required = ngui::look::ConformanceLevel::c1,
            .extended_caps = {}};
  }

  // a window frame of the plugin's own (18.9)
  std::unique_ptr<ngui::look::WindowDecorator> create_window_decorator(
      const ngui::text::TextSystem& text) const override {
    return std::make_unique<ngui::test::StubDecorator>(text);
  }

  using StubLook::draw_label;

  // a control's icon as NewGUI's looks draw it, by the plugin's copy of them
  void draw_label(ngui::look::DrawContext& context, std::string_view label,
                  ngui::gfx::ImageHandle icon, ngui::gfx::Rect rect,
                  const ngui::gfx::Color& base,
                  ngui::look::ControlStateFlags flags,
                  const ngui::layout::Alignment& alignment,
                  const ngui::gfx::Color* text_color) const override {
    flat_->draw_label(context, label, icon, rect, base, flags, alignment,
                      text_color);
  }

 private:
  std::shared_ptr<const ngui::look::ControlLook> flat_ =
      ngui::look::create_flat_look();
};

#if LIBNGUI_TEST_PLUGIN_VARIANT != 1 && LIBNGUI_TEST_PLUGIN_VARIANT != 3
// handed over by a raw pointer: the plugin interface is a C one
ngui::look::ControlLook* create_plugin_look() {
  return std::make_unique<PluginLook>().release();
}
#endif

}  // namespace

#if LIBNGUI_TEST_PLUGIN_VARIANT == 0 || LIBNGUI_TEST_PLUGIN_VARIANT == 4

LIBNGUI_LOOK_PLUGIN(create_plugin_look)

#elif LIBNGUI_TEST_PLUGIN_VARIANT == 1

LIBNGUI_LOOK_PLUGIN_EXPORT ngui::look::ControlLook* ngui_create_control_look(
    std::uint32_t /* interfaceVersion*/) {
  // built for an interface version the toolkit does not have (L12)
  return nullptr;
}

LIBNGUI_LOOK_PLUGIN_EXPORT void ngui_destroy_control_look(
    ngui::look::ControlLook* look) {
  const std::unique_ptr<ngui::look::ControlLook> owned(look);
}

LIBNGUI_LOOK_PLUGIN_EXPORT const char* ngui_look_plugin_build_key() {
  static const std::string key = ngui::look::extension::look_plugin_build_key();
  return key.c_str();
}

#elif LIBNGUI_TEST_PLUGIN_VARIANT == 2

LIBNGUI_LOOK_PLUGIN_EXPORT ngui::look::ControlLook* ngui_create_control_look(
    std::uint32_t /* interfaceVersion*/) {
  return create_plugin_look();
}

LIBNGUI_LOOK_PLUGIN_EXPORT void ngui_destroy_control_look(
    ngui::look::ControlLook* look) {
  const std::unique_ptr<ngui::look::ControlLook> owned(look);
}

LIBNGUI_LOOK_PLUGIN_EXPORT const char* ngui_look_plugin_build_key() {
  return "ngui 0.0; another compiler";
}

#elif LIBNGUI_TEST_PLUGIN_VARIANT == 3

LIBNGUI_LOOK_PLUGIN_EXPORT int ngui_test_not_a_look_plugin() { return 3; }

#endif
