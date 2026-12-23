/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// Where a transparent window takes the mouse under Wayland (18.16): the
// test is the compositor, a Wayland server in the test's own process,
// connected to its client over a socket pair; no desktop is needed.

#include <libngui/gfx/rect.hpp>
#include <libngui/platform/sdl3/linux/private/linux_input_shape.hpp>

#include <gtest/gtest.h>
#include <wayland-client-core.h>
#include <wayland-client-protocol.h>
#include <wayland-server-core.h>
#include <wayland-server-protocol.h>

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <deque>
#include <mutex>
#include <optional>
#include <thread>
#include <vector>

#include <sys/socket.h>

namespace {

using namespace ngui;

// A rectangle a client added to a region.
struct Area {
  std::int32_t x;
  std::int32_t y;
  std::int32_t width;
  std::int32_t height;

  bool operator==(const Area&) const = default;
};

// The rectangles of a region, its resource's user data, kept by the
// compositor.
struct Region {
  std::vector<Area> areas;
};

// What a compositor heard: the input regions its surfaces were given in
// order; nullopt for "no region", the whole surface.
struct Heard {
  std::mutex lock;
  std::vector<std::optional<std::vector<Area>>> input_regions;
  // the regions made, on the server's thread only
  std::deque<Region> regions;
  // how often a client bound a wl_compositor
  std::atomic<int> compositor_binds = 0;
};

void resource_destroy(wl_client* /*client*/, wl_resource* resource) {
  wl_resource_destroy(resource);
}

void region_add(wl_client* /*client*/, wl_resource* resource, std::int32_t x,
                std::int32_t y, std::int32_t width, std::int32_t height) {
  static_cast<Region*>(wl_resource_get_user_data(resource))
      ->areas.push_back({.x = x, .y = y, .width = width, .height = height});
}

const struct wl_region_interface region_implementation{
    .destroy = resource_destroy, .add = region_add, .subtract = nullptr};

void surface_set_input_region(wl_client* /*client*/, wl_resource* resource,
                              wl_resource* region) {
  auto* heard = static_cast<Heard*>(wl_resource_get_user_data(resource));
  const std::scoped_lock lock(heard->lock);
  if (region == nullptr) {
    heard->input_regions.emplace_back(std::nullopt);
  } else {
    heard->input_regions.emplace_back(
        static_cast<Region*>(wl_resource_get_user_data(region))->areas);
  }
}

const struct wl_surface_interface surface_implementation{
    .destroy = resource_destroy,
    .attach = nullptr,
    .damage = nullptr,
    .frame = nullptr,
    .set_opaque_region = nullptr,
    .set_input_region = surface_set_input_region,
    .commit = nullptr,
    .set_buffer_transform = nullptr,
    .set_buffer_scale = nullptr,
    .damage_buffer = nullptr,
    .offset = nullptr};

void compositor_create_surface(wl_client* client, wl_resource* resource,
                               std::uint32_t id) {
  wl_resource* surface = wl_resource_create(
      client, &wl_surface_interface, wl_resource_get_version(resource), id);
  wl_resource_set_implementation(surface, &surface_implementation,
                                 wl_resource_get_user_data(resource), nullptr);
}

void compositor_create_region(wl_client* client, wl_resource* resource,
                              std::uint32_t id) {
  wl_resource* region = wl_resource_create(
      client, &wl_region_interface, wl_resource_get_version(resource), id);
  auto* heard = static_cast<Heard*>(wl_resource_get_user_data(resource));
  wl_resource_set_implementation(region, &region_implementation,
                                 &heard->regions.emplace_back(), nullptr);
}

const struct wl_compositor_interface compositor_implementation{
    .create_surface = compositor_create_surface,
    .create_region = compositor_create_region};

void bind_compositor(wl_client* client, void* data, std::uint32_t version,
                     std::uint32_t id) {
  wl_resource* compositor = wl_resource_create(client, &wl_compositor_interface,
                                               static_cast<int>(version), id);
  wl_resource_set_implementation(compositor, &compositor_implementation, data,
                                 nullptr);
  ++static_cast<Heard*>(data)->compositor_binds;
}

void bind_nothing(wl_client* /*client*/, void* /*data*/,
                  std::uint32_t /*version*/, std::uint32_t /*id*/) {}

// A Wayland server on a thread of its own with one client, whose display
// and a surface the test has.
class FakeCompositor {
 public:
  // \a compositors wl_compositor globals, after a wl_output that is no
  // compositor.
  explicit FakeCompositor(int compositors) : server_(wl_display_create()) {
    (void)wl_global_create(server_, &wl_output_interface, 1, nullptr,
                           bind_nothing);
    for (int i = 0; i < compositors; i++) {
      (void)wl_global_create(server_, &wl_compositor_interface, 4, &heard_,
                             bind_compositor);
    }
    std::array<int, 2> fds = {-1, -1};
    if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, fds.data()) != 0) {
      return;
    }
    (void)wl_client_create(server_, fds[0]);
    thread_ = std::thread([this] { serve(); });
    display_ = wl_display_connect_to_fd(fds[1]);
    if (display_ == nullptr) {
      return;
    }
    wl_registry* registry = wl_display_get_registry(display_);
    (void)wl_registry_add_listener(registry, &registry_listener, this);
    (void)wl_display_roundtrip(display_);
    if (compositor_ != nullptr) {
      surface_ = wl_compositor_create_surface(compositor_);
      (void)wl_display_roundtrip(display_);
    }
    wl_registry_destroy(registry);
  }

  ~FakeCompositor() {
    if (surface_ != nullptr) {
      wl_surface_destroy(surface_);
    }
    if (compositor_ != nullptr) {
      wl_compositor_destroy(compositor_);
    }
    if (display_ != nullptr) {
      wl_display_disconnect(display_);
    }
    stop_ = true;
    if (thread_.joinable()) {
      thread_.join();
    }
    wl_display_destroy_clients(server_);
    wl_display_destroy(server_);
  }

  FakeCompositor(const FakeCompositor&) = delete;
  FakeCompositor& operator=(const FakeCompositor&) = delete;
  FakeCompositor(FakeCompositor&&) = delete;
  FakeCompositor& operator=(FakeCompositor&&) = delete;

  [[nodiscard]] wl_display* display() const { return display_; }
  [[nodiscard]] wl_surface* surface() const { return surface_; }

  // The input regions heard once the server handled all requests sent.
  std::vector<std::optional<std::vector<Area>>> input_regions() {
    (void)wl_display_roundtrip(display_);
    const std::scoped_lock lock(heard_.lock);
    return heard_.input_regions;
  }

  // How often a client bound a wl_compositor, once the server handled all
  // requests sent; the fake's own client binds one.
  int compositor_binds() {
    (void)wl_display_roundtrip(display_);
    return heard_.compositor_binds;
  }

 private:
  static void global(void* data, wl_registry* registry, std::uint32_t name,
                     const char* interface, std::uint32_t /*version*/) {
    auto* self = static_cast<FakeCompositor*>(data);
    if (self->compositor_ == nullptr &&
        std::strcmp(interface, "wl_compositor") == 0) {
      self->compositor_ = static_cast<wl_compositor*>(
          wl_registry_bind(registry, name, &wl_compositor_interface, 4));
    }
  }

  static void global_remove(void* /*data*/, wl_registry* /*registry*/,
                            std::uint32_t /*name*/) {}

  static constexpr wl_registry_listener registry_listener{
      .global = global, .global_remove = global_remove};

  void serve() {
    wl_event_loop* loop = wl_display_get_event_loop(server_);
    while (!stop_) {
      wl_display_flush_clients(server_);
      (void)wl_event_loop_dispatch(loop, 10);
    }
  }

  wl_display* server_ = nullptr;
  wl_display* display_ = nullptr;
  wl_compositor* compositor_ = nullptr;
  wl_surface* surface_ = nullptr;
  Heard heard_;
  std::atomic<bool> stop_ = false;
  std::thread thread_;
};

TEST(WaylandInputShapeTest, WithoutDisplayOrSurfaceNothingIsShaped) {
  // What is tested: set_input_shape_wayland() without a display, and
  // with a display but without a surface.
  // Success criteria: Both return false.
  // Why it matters: A window whose Wayland objects SDL did not give out
  // keeps its shape instead of the toolkit crashing.
  //
  // Given
  const FakeCompositor compositor(1);
  ASSERT_NE(compositor.display(), nullptr);
  const std::vector<gfx::Rect> input = {{0, 0, 10, 10}};

  // When
  const bool without_display = platform::details::set_input_shape_wayland(
      nullptr, compositor.surface(), input);
  const bool without_surface = platform::details::set_input_shape_wayland(
      compositor.display(), nullptr, input);

  // Then
  EXPECT_FALSE(without_display);
  EXPECT_FALSE(without_surface);
}

TEST(WaylandInputShapeTest, ACompositorIsBoundOncePerDisplayUntilReleased) {
  // What is tested: set_input_shape_wayland() twice on a surface of a
  // compositor with one wl_compositor, then release_wayland_compositors()
  // and set_input_shape_wayland() again; released before the display is
  // disconnected.
  // Success criteria: All three return true; the first binds the
  // wl_compositor, the second uses it, the third binds it again.
  // Why it matters: The bound compositors were kept by the display's
  // address for good: a display opened later at the same address got the
  // proxy of the closed one, and the proxy and its event queue were never
  // freed.
  //
  // Given
  FakeCompositor compositor(1);
  ASSERT_NE(compositor.surface(), nullptr);
  void* const surface = compositor.surface();
  const std::vector<gfx::Rect> input = {{0, 0, 10, 10}};
  const int before = compositor.compositor_binds();

  // When
  const bool first = platform::details::set_input_shape_wayland(
      compositor.display(), surface, input);
  const bool second = platform::details::set_input_shape_wayland(
      compositor.display(), surface, input);
  const int binds_before_release = compositor.compositor_binds();
  platform::details::release_wayland_compositors();
  const bool after_release = platform::details::set_input_shape_wayland(
      compositor.display(), surface, input);
  const int binds_after_release = compositor.compositor_binds();
  platform::details::release_wayland_compositors();

  // Then
  EXPECT_TRUE(first);
  EXPECT_TRUE(second);
  EXPECT_TRUE(after_release);
  EXPECT_EQ(binds_before_release, before + 1);
  EXPECT_EQ(binds_after_release, before + 2);
}

TEST(WaylandInputShapeTest, ADisplayWithoutCompositorKeepsNoQueue) {
  // What is tested: set_input_shape_wayland() with rectangles on a display
  // whose server announces no wl_compositor, then
  // release_wayland_compositors() before the display is disconnected.
  // Success criteria: It returns false, and nothing is left over:
  // LeakSanitizer finds no leak (in the AddressSanitizer build).
  // Why it matters: The event queue made to look for the compositor was
  // never destroyed when there was none.
  //
  // Given
  const FakeCompositor compositor(0);
  ASSERT_NE(compositor.display(), nullptr);
  // never used: without a compositor no region is made for it
  int no_surface = 0;

  // When
  const bool shaped = platform::details::set_input_shape_wayland(
      compositor.display(), &no_surface, {{0, 0, 10, 10}});
  platform::details::release_wayland_compositors();

  // Then
  EXPECT_FALSE(shaped);
}

TEST(WaylandInputShapeTest, TheCompositorGetsTheWholeRectanglesOfTheInput) {
  // What is tested: set_input_shape_wayland() on a surface of a
  // compositor that announces a wl_output and two wl_compositors: with
  // the rectangles (1.5, 2.25)-(11.5, 21.75) and (30, 30)-(40, 40), again
  // with one reversed rectangle, then without rectangles.
  // Success criteria: All three return true; the compositor hears three
  // input regions in order: the rectangles grown to whole pixels (1, 2,
  // 11, 20) and (30, 30, 10, 10); the reversed one empty (40, 40, 0, 0);
  // no region (the whole surface).
  // Why it matters: A transparent window under Wayland passes the mouse
  // through everywhere but where it draws; a pixel short and the edge of a
  // control ignores its clicks.
  //
  // Given
  FakeCompositor compositor(2);
  ASSERT_NE(compositor.surface(), nullptr);
  void* const surface = compositor.surface();
  const std::size_t before = compositor.input_regions().size();

  // When
  const bool shaped = platform::details::set_input_shape_wayland(
      compositor.display(), surface,
      {{1.5F, 2.25F, 11.5F, 21.75F}, {30, 30, 40, 40}});
  const bool reversed = platform::details::set_input_shape_wayland(
      compositor.display(), surface, {{40, 40, 30, 30}});
  const bool whole = platform::details::set_input_shape_wayland(
      compositor.display(), surface, {});
  const auto regions = compositor.input_regions();
  platform::details::release_wayland_compositors();

  // Then
  EXPECT_TRUE(shaped);
  EXPECT_TRUE(reversed);
  EXPECT_TRUE(whole);
  ASSERT_EQ(regions.size(), before + 3);
  EXPECT_EQ(regions[before],
            (std::vector<Area>{{.x = 1, .y = 2, .width = 11, .height = 20},
                               {.x = 30, .y = 30, .width = 10, .height = 10}}));
  EXPECT_EQ(regions[before + 1],
            (std::vector<Area>{{.x = 40, .y = 40, .width = 0, .height = 0}}));
  EXPECT_FALSE(regions[before + 2].has_value());
}

}  // namespace
