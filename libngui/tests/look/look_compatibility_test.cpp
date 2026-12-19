/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// Rule L9 for each capability of the extended profile, and the look plugin
// loader on directories it cannot read or that hold no plugins.

#include <libngui/error.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/look/be_look.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/look_registry.hpp>

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace {

using namespace ngui;

// Every capability of the extended profile by name, and a backend's caps
// with all of them but the one named.
std::vector<std::pair<std::string, bool gfx::extension::Caps::*>>
extended_caps() {
  using Caps = gfx::extension::Caps;
  return {{"gpu_surfaces", &Caps::gpu_surfaces},
          {"affine_transform", &Caps::affine_transform},
          {"path_clip", &Caps::path_clip},
          {"bezier_paths", &Caps::bezier_paths},
          {"concave_polygons", &Caps::concave_polygons},
          {"radial_gradient", &Caps::radial_gradient},
          {"conic_gradient", &Caps::conic_gradient},
          {"blend_modes", &Caps::blend_modes},
          {"offscreen_targets", &Caps::offscreen_targets},
          {"blur_filter", &Caps::blur_filter},
          {"linear_blending", &Caps::linear_blending}};
}

TEST(LookCompatibilityTest, EachExtendedCapabilityIsChecked) {
  // What is tested: is_compatible() of an Extended look that needs one
  // capability, for each of the eleven capabilities of the extended
  // profile, on a backend that has every capability but that one and on
  // one that has them all.
  // Success criteria: Incompatible where the one capability is missing,
  // compatible where all are there.
  // Why it matters: Rule L9 (specification 18.4): a look that needs, say,
  // a blur filter must not be activated on a backend without it, whatever
  // else the backend offers.
  //
  // Given
  gfx::extension::Caps everything;
  for (const auto& [name, field] : extended_caps()) {
    everything.*field = true;
  }

  for (const auto& [name, field] : extended_caps()) {
    look::LookInfo info = {.id = "needy",
                           .display_name = "Needy",
                           .version = 1,
                           .required = look::ConformanceLevel::extended,
                           .extended_caps = {}};
    info.extended_caps.*field = true;
    gfx::extension::Caps lacking = everything;
    lacking.*field = false;

    // When
    const bool on_lacking = look::is_compatible(info, lacking);
    const bool on_everything = look::is_compatible(info, everything);

    // Then
    EXPECT_FALSE(on_lacking) << name;
    EXPECT_TRUE(on_everything) << name;
  }
}

TEST(LookCompatibilityTest, ALookThatCannotBeUsedIsNamedInTheError) {
  // What is tested: find() of a registry for a look whose factory makes
  // nothing, and for the look "be" on a backend that does not claim the
  // core profile.
  // Success criteria: Both are not_supported, and each message names "the
  // look" with its id and says what is wrong: it cannot be made, or it
  // needs capabilities the backend does not have.
  // Why it matters: The messages are read by people (a look chosen in the
  // settings that does not appear); a rename had garbled them into "the
  // made ... cannot be made".
  //
  // Given
  look::LookRegistry registry;
  (void)registry.add("empty",
                     [] { return std::shared_ptr<const look::ControlLook>(); });
  (void)registry.add("be", look::create_be_look);
  const gfx::extension::Caps core;
  gfx::extension::Caps broken;
  broken.core = false;

  // When
  const auto unmade = registry.find("empty", core);
  const auto demanding = registry.find("be", broken);

  // Then
  ASSERT_FALSE(unmade.has_value());
  EXPECT_EQ(unmade.error().code, ErrorCode::not_supported);
  EXPECT_EQ(unmade.error().message, "the look \"empty\" cannot be made");
  ASSERT_FALSE(demanding.has_value());
  EXPECT_EQ(demanding.error().code, ErrorCode::not_supported);
  EXPECT_EQ(demanding.error().message,
            "the look \"be\" needs capabilities the backend does not have");
}

TEST(LookCompatibilityTest, PluginDirectoriesWithoutPluginsLoadNothing) {
  // What is tested: load_plugins() of a directory that does not exist, and
  // of one that holds only a directory named like a library and a file
  // with a library's extension that is no library.
  // Success criteria: The missing directory gives one warning naming it
  // and no look; in the other the directory is not tried, the false
  // library gives a warning that it cannot be loaded, and no look is
  // registered.
  // Why it matters: The plugin directories come from the environment
  // (NGUI_LOOK_PLUGINS); a wrong or untidy directory must be reported and
  // must not stop the program (specification 18.6).
  //
  // Given
  const std::filesystem::path root = std::filesystem::temp_directory_path() /
                                     "ngui-look-compatibility-test-plugins";
  std::error_code ignored;
  std::filesystem::remove_all(root, ignored);
  std::filesystem::create_directories(root / "folder.so");
  std::filesystem::create_directories(root / "folder.dll");
  std::filesystem::create_directories(root / "folder.dylib");
  for (const char* name : {"false.so", "false.dll", "false.dylib"}) {
    std::ofstream(root / name) << "no library";
  }
  look::LookRegistry registry;

  // When
  const look::LookPluginReport missing =
      registry.load_plugins(root / "does-not-exist");
  const look::LookPluginReport untidy = registry.load_plugins(root);
  std::filesystem::remove_all(root, ignored);

  // Then
  EXPECT_TRUE(missing.ids.empty());
  ASSERT_EQ(missing.warnings.size(), 1U);
  EXPECT_NE(missing.warnings[0].find("does-not-exist"), std::string::npos)
      << missing.warnings[0];
  EXPECT_TRUE(untidy.ids.empty());
  ASSERT_FALSE(untidy.warnings.empty());
  for (const std::string& warning : untidy.warnings) {
    EXPECT_NE(warning.find("cannot load"), std::string::npos) << warning;
    EXPECT_NE(warning.find("false."), std::string::npos) << warning;
  }
  EXPECT_TRUE(registry.ids().empty());
}

}  // namespace
