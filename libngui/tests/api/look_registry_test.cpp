/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "look/stub_look.hpp"
#include "support/pixel_backend.hpp"
#include "support/scoped_environment.hpp"
#include <libngui/error.hpp>
#include <libngui/gfx/backend_registry.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/look/be_look.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/look_registry.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <atomic>
#include <expected>
#include <memory>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace {

using namespace ngui;

// A stub look with an id and level of its own.
class TestLook : public test::StubLook {
 public:
  TestLook(std::string_view id, look::ConformanceLevel level,
           gfx::extension::Caps needs = {})
      : id_(id), level_(level), needs_(needs) {}

  look::LookInfo info() const override {
    return {.id = id_,
            .display_name = "Test",
            .version = 1,
            .required = level_,
            .extended_caps = needs_};
  }

 private:
  std::string_view id_;
  look::ConformanceLevel level_;
  gfx::extension::Caps needs_;
};

gfx::extension::Caps with_concave_polygons() {
  gfx::extension::Caps caps;
  caps.concave_polygons = true;
  return caps;
}

// A registry with "be", "plain" (C2) and "fancy" (Extended, concave
// polygons), on a backend with the core profile only.
void fill(look::LookRegistry& registry) {
  registry.set_backend_caps({});
  (void)registry.add("be", look::create_be_look);
  (void)registry.add("plain", [] {
    return std::make_shared<const TestLook>("plain",
                                            look::ConformanceLevel::c2);
  });
  (void)registry.add("fancy", [] {
    return std::make_shared<const TestLook>(
        "fancy", look::ConformanceLevel::extended, with_concave_polygons());
  });
}

TEST(LookRegistryTest, CompatibilityFollowsRuleL9) {
  // What is tested: is_compatible() for looks of levels C1, C2 and Extended
  // on backends with and without the capability the Extended look needs.
  // Success criteria: C1 and C2 run on every backend with the core
  // profile; Extended only where every needed capability is reported;
  // nothing runs on a backend that does not claim the core profile.
  // Why it matters: Rule L9 (specification 18.4): a look must not be
  // activated on a backend that cannot draw it.
  //
  // Given
  const gfx::extension::Caps core;
  const gfx::extension::Caps concave = with_concave_polygons();
  gfx::extension::Caps broken;
  broken.core = false;
  const look::LookInfo c1 = {.id = "a",
                             .display_name = "A",
                             .version = 1,
                             .required = look::ConformanceLevel::c1,
                             .extended_caps = {}};
  const look::LookInfo c2 = {.id = "b",
                             .display_name = "B",
                             .version = 1,
                             .required = look::ConformanceLevel::c2,
                             .extended_caps = {}};
  const look::LookInfo extended = {.id = "c",
                                   .display_name = "C",
                                   .version = 1,
                                   .required = look::ConformanceLevel::extended,
                                   .extended_caps = concave};

  // When / Then
  EXPECT_TRUE(look::is_compatible(c1, core));
  EXPECT_TRUE(look::is_compatible(c2, core));
  EXPECT_FALSE(look::is_compatible(extended, core));
  EXPECT_TRUE(look::is_compatible(extended, concave));
  EXPECT_FALSE(look::is_compatible(c1, broken));
}

TEST(LookRegistryTest, RegistrationKeepsOrderAndRejectsDuplicates) {
  // What is tested: add() with new, duplicate and empty ids and an
  // empty factory; ids().
  // Success criteria: Only the new ids are accepted, in their order; a
  // duplicate is already_exists, an empty id or factory invalid_argument
  // (ADR-138).
  // Why it matters: The id is the stable key of the setting
  // ngui.controlLook; two looks with one id would make it ambiguous.
  //
  // Given
  look::LookRegistry registry;

  // When / Then
  EXPECT_TRUE(registry.add("be", look::create_be_look).has_value());
  EXPECT_TRUE(
      registry
          .add("stub", [] { return std::make_shared<const test::StubLook>(); })
          .has_value());
  EXPECT_EQ(registry.add("be", look::create_be_look).error().code,
            ErrorCode::already_exists);
  EXPECT_EQ(registry.add("", look::create_be_look).error().code,
            ErrorCode::invalid_argument);
  EXPECT_EQ(registry.add("none", nullptr).error().code,
            ErrorCode::invalid_argument);
  EXPECT_EQ(registry.ids(), (std::vector<std::string>{"be", "stub"}));
  EXPECT_EQ(registry.current(), nullptr);
}

TEST(LookRegistryTest, SetCurrentRefusesIncompatibleLooks) {
  // What is tested: set_current() and available() on a backend with the
  // core profile only, then with concave polygons; an unknown id; looks
  // whose factory fails or reports another id.
  // Success criteria: "fancy" is refused with not_supported and missing
  // from available() until the backend reports concave gradients; an
  // unknown id gives not_found; a failing factory and a wrong id give
  // not_supported; on every failure the current look stays; each factory
  // runs once, its look is kept.
  // Why it matters: Rule L9 and the test it asks for (18.7: a backend with
  // deliberately reduced Caps); a look is shared by all windows (L4), so
  // it is made once.
  //
  // Given
  look::LookRegistry registry;
  fill(registry);
  int made = 0;
  (void)registry.add("counted", [&made] {
    made++;
    return std::make_shared<const TestLook>("counted",
                                            look::ConformanceLevel::c1);
  });
  (void)registry.add("failing",
                     [] { return std::shared_ptr<const look::ControlLook>(); });
  (void)registry.add("liar", [] {
    return std::make_shared<const TestLook>("other",
                                            look::ConformanceLevel::c1);
  });
  ASSERT_TRUE(registry.set_current("plain").has_value());

  // When / Then: core profile only.
  EXPECT_EQ(registry.set_current("fancy").error().code,
            ErrorCode::not_supported);
  EXPECT_EQ(registry.set_current("missing").error().code, ErrorCode::not_found);
  EXPECT_EQ(registry.set_current("failing").error().code,
            ErrorCode::not_supported);
  EXPECT_EQ(registry.set_current("liar").error().code,
            ErrorCode::not_supported);
  EXPECT_EQ(registry.current()->info().id, "plain");
  std::vector<std::string> ids;
  for (const look::LookInfo& info : registry.available()) {
    ids.emplace_back(info.id);
  }
  EXPECT_EQ(ids, (std::vector<std::string>{"be", "plain", "counted"}));

  // When / Then: with concave polygons.
  registry.set_backend_caps(with_concave_polygons());
  EXPECT_TRUE(registry.set_current("fancy").has_value());
  EXPECT_EQ(registry.current()->info().id, "fancy");
  EXPECT_EQ(registry.available().size(), 4U);

  ASSERT_TRUE(registry.set_current("counted").has_value());
  const std::shared_ptr<const look::ControlLook> first = registry.current();
  ASSERT_TRUE(registry.set_current("be").has_value());
  ASSERT_TRUE(registry.set_current("counted").has_value());
  EXPECT_EQ(registry.current(), first);
  EXPECT_EQ(made, 1);
}

TEST(LookRegistryTest, TheCapabilitiesAreThoseOfThePreferredBackend) {
  // What is tested: A registry with the look "fancy", which needs concave
  //   polygons, told nothing about a backend: backend_caps() and
  //   set_current(), with a preferred backend that has concave polygons;
  //   then after set_backend_caps() with the core profile.
  // Success criteria: The preferred backend's capabilities count: "fancy"
  //   becomes current. Those set count more: "fancy" is refused.
  // Why it matters: Rule L9 checks against the active backend. The registry
  //   never learned about it, so a look one window could use was refused for
  //   the application.
  //
  // Given
  class ConcaveBackend : public test::PixelBackend {
   public:
    [[nodiscard]] gfx::extension::Caps capabilities() const override {
      return with_concave_polygons();
    }
  };
  ASSERT_TRUE(
      gfx::BackendRegistry::get_default()
          .add("concave", -1, [] { return std::make_unique<ConcaveBackend>(); })
          .has_value());
  const test::ScopedEnvironment preferred("NGUI_BACKEND", "concave");
  look::LookRegistry registry;
  (void)registry.add("fancy", [] {
    return std::make_shared<const TestLook>(
        "fancy", look::ConformanceLevel::extended, with_concave_polygons());
  });

  // When
  const bool concave = registry.backend_caps().concave_polygons;
  const bool selected = registry.set_current("fancy").has_value();
  registry.set_backend_caps({});
  const std::expected<void, Error> refused = registry.set_current("fancy");

  // Then
  EXPECT_TRUE(concave);
  EXPECT_TRUE(selected);
  ASSERT_FALSE(refused.has_value());
  EXPECT_EQ(refused.error().code, ErrorCode::not_supported);
}

TEST(LookRegistryTest, StartFallsBackToTheBeOSLook) {
  // What is tested: select_at_start() with an empty setting, a compatible
  // look, an unknown look, an incompatible look, and in a registry without
  // "be".
  // Success criteria: Empty selects "be"; "plain" is selected without a
  // warning; "missing" and "fancy" select "be" with a warning that names
  // the setting and the reason; without "be" the start fails with
  // not_found.
  // Why it matters: At start a wrong setting must not leave a program
  // without a look: L9 prescribes the fallback "be", which runs on every
  // backend, and a logged warning.
  //
  // Given
  look::LookRegistry registry;
  fill(registry);
  look::LookRegistry empty;

  // When
  const auto by_default = registry.select_at_start("");
  const auto plain = registry.select_at_start("plain");
  const auto missing = registry.select_at_start("missing");
  const auto fancy = registry.select_at_start("fancy");
  const auto nothing = empty.select_at_start("plain");

  // Then
  EXPECT_EQ(by_default->id, "be");
  EXPECT_TRUE(by_default->warning.empty());
  EXPECT_EQ(plain->id, "plain");
  EXPECT_TRUE(plain->warning.empty());
  EXPECT_EQ(missing->id, "be");
  EXPECT_EQ(
      missing->warning,
      "ngui.controlLook = \"missing\": no look \"missing\"; using \"be\"");
  EXPECT_EQ(fancy->id, "be");
  EXPECT_NE(fancy->warning.find("capabilities"), std::string::npos)
      << fancy->warning;
  EXPECT_EQ(registry.current()->info().id, "be");
  EXPECT_EQ(nothing.error().code, ErrorCode::not_found);
}

TEST(LookRegistryTest, DefaultRegistryStartsWithTheBeOSLook) {
  // What is tested: LookRegistry::get_default() before any selection.
  // Success criteria: "be" is registered and current.
  // Why it matters: The BeOS look is built in and the default of
  // ngui.controlLook (18.4, 18.6); code that draws before the start
  // selection still has a look.
  //
  // When
  look::LookRegistry const& registry = look::LookRegistry::get_default();

  // Then
  const auto ids = registry.ids();
  EXPECT_NE(std::ranges::find(ids, "be"), ids.end());
  ASSERT_NE(registry.current(), nullptr);
  EXPECT_EQ(registry.current()->info().id, "be");
}

TEST(LookRegistryTest, CurrentIsReadSafelyWhileItChanges) {
  // What is tested: Four threads read current() while one switches between
  // two looks 2,000 times.
  // Success criteria: Every read gives one of the two looks, never
  // nullptr, and no read crashes.
  // Why it matters: Window threads take their look snapshot at the start
  // of each cycle (L10) while the settings thread may switch (18.5); the
  // atomic shared_ptr keeps the old look alive for whoever still holds it.
  //
  // Given
  look::LookRegistry registry;
  fill(registry);
  ASSERT_TRUE(registry.set_current("be").has_value());
  std::atomic<bool> done = false;
  std::atomic<int> bad = 0;

  // When
  std::vector<std::thread> readers;
  readers.reserve(4);
  for (int i = 0; i < 4; i++) {
    readers.emplace_back([&] {
      while (!done) {
        const std::shared_ptr<const look::ControlLook> look =
            registry.current();
        if (look == nullptr ||
            (look->info().id != "be" && look->info().id != "plain")) {
          bad++;
        }
      }
    });
  }
  for (int i = 0; i < 2000; i++) {
    (void)registry.set_current(i % 2 == 0 ? "plain" : "be");
  }
  done = true;
  for (std::thread& reader : readers) {
    reader.join();
  }

  // Then
  EXPECT_EQ(bad, 0);
}

}  // namespace
