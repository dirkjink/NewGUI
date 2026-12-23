/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/platform/sdl3/linux/private/linux_input_shape.hpp>

#include <libngui/gfx/rect.hpp>
#include <libngui/platform/sdl3/private/window_input_shape.hpp>
#include <libngui/private/foundation/library_symbols.hpp>

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <map>
#include <string_view>
#include <vector>

#include <dlfcn.h>

#ifdef LIBNGUI_WITH_WAYLAND_INPUT_SHAPE
#  include <wayland-client-core.h>
#  include <wayland-util.h>
#endif

// after NewGUI's headers: Xlib defines Bool, Status, None and others as
// macros
#ifdef LIBNGUI_WITH_X11_INPUT_SHAPE
#  include <X11/X.h>
#  include <X11/Xlib.h>
#  include <X11/extensions/shapeconst.h>
#endif

namespace ngui::platform::details {

#if defined(LIBNGUI_WITH_WAYLAND_INPUT_SHAPE) || \
    defined(LIBNGUI_WITH_X11_INPUT_SHAPE)
namespace {

using ngui::details::bind_symbol;

// A rectangle in whole units.
struct WholeRect {
  int x;
  int y;
  int width;
  int height;
};

// \a rect grown to whole units.
WholeRect to_whole(const gfx::Rect& rect) {
  const int x0 = static_cast<int>(std::floor(rect.x0));
  const int y0 = static_cast<int>(std::floor(rect.y0));
  const int x1 = static_cast<int>(std::ceil(rect.x1));
  const int y1 = static_cast<int>(std::ceil(rect.y1));
  return {.x = x0,
          .y = y0,
          .width = std::max(0, x1 - x0),
          .height = std::max(0, y1 - y0)};
}

}  // namespace
#endif

#ifdef LIBNGUI_WITH_WAYLAND_INPUT_SHAPE

namespace {

// The requests used here, by their opcodes in wayland.xml: the protocol's
// inline functions name the interfaces' symbols, which come with dlopen().
constexpr std::uint32_t display_get_registry = 1;
constexpr std::uint32_t registry_bind = 0;
constexpr std::uint32_t compositor_create_region = 1;
constexpr std::uint32_t region_destroy = 0;
constexpr std::uint32_t region_add = 1;
constexpr std::uint32_t surface_set_input_region = 5;

// The functions of libwayland-client used here, from the library SDL loaded
// too (libwayland-client.so.0).
struct WaylandClient {
  void* library = nullptr;
  wl_proxy* (*marshal_flags)(wl_proxy*, std::uint32_t, const wl_interface*,
                             std::uint32_t, std::uint32_t, ...) = nullptr;
  int (*add_listener)(wl_proxy*, void (**)(void), void*) = nullptr;
  std::uint32_t (*get_version)(wl_proxy*) = nullptr;
  void* (*create_wrapper)(void*) = nullptr;
  void (*wrapper_destroy)(void*) = nullptr;
  void (*proxy_destroy)(wl_proxy*) = nullptr;
  void (*set_queue)(wl_proxy*, wl_event_queue*) = nullptr;
  wl_event_queue* (*create_queue)(wl_display*) = nullptr;
  void (*queue_destroy)(wl_event_queue*) = nullptr;
  int (*roundtrip_queue)(wl_display*, wl_event_queue*) = nullptr;
  int (*flush)(wl_display*) = nullptr;
  const wl_interface* registry_interface = nullptr;
  const wl_interface* compositor_interface = nullptr;
  const wl_interface* region_interface = nullptr;

  bool load() {
    library = dlopen("libwayland-client.so.0", RTLD_NOW | RTLD_LOCAL);
    if (library == nullptr) {
      return false;
    }
    bool complete =
        bind_symbol(library, marshal_flags, "wl_proxy_marshal_flags");
    complete =
        bind_symbol(library, add_listener, "wl_proxy_add_listener") && complete;
    complete =
        bind_symbol(library, get_version, "wl_proxy_get_version") && complete;
    complete =
        bind_symbol(library, create_wrapper, "wl_proxy_create_wrapper") &&
        complete;
    complete =
        bind_symbol(library, wrapper_destroy, "wl_proxy_wrapper_destroy") &&
        complete;
    complete =
        bind_symbol(library, proxy_destroy, "wl_proxy_destroy") && complete;
    complete =
        bind_symbol(library, set_queue, "wl_proxy_set_queue") && complete;
    complete = bind_symbol(library, create_queue, "wl_display_create_queue") &&
               complete;
    complete = bind_symbol(library, queue_destroy, "wl_event_queue_destroy") &&
               complete;
    complete =
        bind_symbol(library, roundtrip_queue, "wl_display_roundtrip_queue") &&
        complete;
    complete = bind_symbol(library, flush, "wl_display_flush") && complete;
    registry_interface = static_cast<const wl_interface*>(
        dlsym(library, "wl_registry_interface"));
    compositor_interface = static_cast<const wl_interface*>(
        dlsym(library, "wl_compositor_interface"));
    region_interface =
        static_cast<const wl_interface*>(dlsym(library, "wl_region_interface"));
    return complete && registry_interface != nullptr &&
           compositor_interface != nullptr && region_interface != nullptr;
  }
};

// libwayland-client, loaded once; null if it is not there.
const WaylandClient* load_wayland() {
  static const WaylandClient* const client = [] {
    static WaylandClient loaded;
    return loaded.load() ? &loaded : nullptr;
  }();
  return client;
}

// What the registry's announcements find: the wl_compositor.
struct Globals {
  const WaylandClient* client{};
  wl_proxy* registry{};
  wl_proxy* compositor = nullptr;
};

void global_added(void* data, wl_proxy* /* registry*/, std::uint32_t name,
                  const char* interface, std::uint32_t version) {
  auto* globals = static_cast<Globals*>(data);
  if (globals->compositor != nullptr ||
      std::strcmp(interface, "wl_compositor") != 0) {
    return;
  }
  // version 1 has create_region already
  const std::uint32_t bound = std::min<std::uint32_t>(version, 4);
  const WaylandClient& client = *globals->client;
  globals->compositor = client.marshal_flags(
      globals->registry, registry_bind, client.compositor_interface, bound, 0,
      name, client.compositor_interface->name, bound, nullptr);
}

void global_removed(void* /* data*/, wl_proxy* /* registry*/,
                    std::uint32_t /* name*/) {}

// wl_registry_listener: its functions in the protocol's order.
struct RegistryListener {
  void (*global)(void*, wl_proxy*, std::uint32_t, const char*, std::uint32_t);
  void (*global_remove)(void*, wl_proxy*, std::uint32_t);
};

const RegistryListener registry_listener{.global = global_added,
                                         .global_remove = global_removed};

// The wl_compositor bound for a display and the event queue it is on; null
// when the display has none.
struct BoundCompositor {
  wl_proxy* compositor = nullptr;
  wl_event_queue* queue = nullptr;
};

// The compositors bound so far, by display, until
// release_wayland_compositors().
std::map<wl_display*, BoundCompositor>& bound_compositors() {
  static std::map<wl_display*, BoundCompositor> compositors;
  return compositors;
}

// The wl_compositor of \a display, bound once on a queue of its own (SDL's
// events stay on SDL's queue); null if there is none.
wl_proxy* bind_compositor(const WaylandClient& client, wl_display* display) {
  std::map<wl_display*, BoundCompositor>& compositors = bound_compositors();
  if (const auto found = compositors.find(display);
      found != compositors.end()) {
    return found->second.compositor;
  }
  wl_event_queue* const queue = client.create_queue(display);
  if (queue == nullptr) {
    return nullptr;
  }
  void* const wrapper = client.create_wrapper(display);
  if (wrapper == nullptr) {
    client.queue_destroy(queue);
    return nullptr;
  }
  client.set_queue(static_cast<wl_proxy*>(wrapper), queue);
  wl_proxy* const registry = client.marshal_flags(
      static_cast<wl_proxy*>(wrapper), display_get_registry,
      client.registry_interface,
      client.get_version(static_cast<wl_proxy*>(wrapper)), 0, nullptr);
  client.wrapper_destroy(wrapper);
  if (registry == nullptr) {
    client.queue_destroy(queue);
    return nullptr;
  }
  Globals globals{.client = &client, .registry = registry};
  // A listener is a table of functions, as the protocol's code casts it;
  // libwayland only reads it.
  // NOLINTBEGIN(cppcoreguidelines-pro-type-const-cast,cppcoreguidelines-pro-type-reinterpret-cast)
  (void)client.add_listener(
      registry,
      reinterpret_cast<void (**)(void)>(
          const_cast<RegistryListener*>(&registry_listener)),
      &globals);
  // NOLINTEND(cppcoreguidelines-pro-type-const-cast,cppcoreguidelines-pro-type-reinterpret-cast)
  (void)client.roundtrip_queue(display, queue);
  client.proxy_destroy(registry);
  if (globals.compositor == nullptr) {
    // nothing is left on the queue; the display is not asked again
    client.queue_destroy(queue);
    compositors.emplace(display, BoundCompositor{});
    return nullptr;
  }
  // the queue stays with the compositor, which sends no events
  compositors.emplace(display, BoundCompositor{.compositor = globals.compositor,
                                               .queue = queue});
  return globals.compositor;
}

}  // namespace

bool set_input_shape_wayland(void* display, void* surface,
                             const std::vector<gfx::Rect>& input) {
  const WaylandClient* const client = load_wayland();
  if (client == nullptr || display == nullptr || surface == nullptr) {
    return false;
  }
  auto* const wl_surface = static_cast<wl_proxy*>(surface);
  if (input.empty()) {
    // no region: the whole surface takes the mouse
    (void)client->marshal_flags(wl_surface, surface_set_input_region, nullptr,
                                client->get_version(wl_surface), 0, nullptr);
    (void)client->flush(static_cast<wl_display*>(display));
    return true;
  }
  wl_proxy* const compositor =
      bind_compositor(*client, static_cast<wl_display*>(display));
  if (compositor == nullptr) {
    return false;
  }
  wl_proxy* const region = client->marshal_flags(
      compositor, compositor_create_region, client->region_interface,
      client->get_version(compositor), 0, nullptr);
  if (region == nullptr) {
    return false;
  }
  for (const gfx::Rect& rect : input) {
    const WholeRect area = to_whole(rect);
    (void)client->marshal_flags(region, region_add, nullptr,
                                client->get_version(region), 0, area.x, area.y,
                                area.width, area.height);
  }
  (void)client->marshal_flags(wl_surface, surface_set_input_region, nullptr,
                              client->get_version(wl_surface), 0, region);
  (void)client->marshal_flags(region, region_destroy, nullptr,
                              client->get_version(region),
                              WL_MARSHAL_FLAG_DESTROY);
  (void)client->flush(static_cast<wl_display*>(display));
  return true;
}

void release_wayland_compositors() {
  const WaylandClient* const client = load_wayland();
  std::map<wl_display*, BoundCompositor>& compositors = bound_compositors();
  if (client != nullptr) {
    for (const auto& [display, bound] : compositors) {
      if (bound.compositor != nullptr) {
        client->proxy_destroy(bound.compositor);
      }
      if (bound.queue != nullptr) {
        client->queue_destroy(bound.queue);
      }
    }
  }
  compositors.clear();
}

#endif  // LIBNGUI_WITH_WAYLAND_INPUT_SHAPE

#ifdef LIBNGUI_WITH_X11_INPUT_SHAPE

namespace {

// The functions of libXext and Xlib used here, from the libraries SDL
// loaded too.
struct XShape {
  void* library = nullptr;
  void* xlib = nullptr;
  Bool (*query_extension)(Display*, int*, int*) = nullptr;
  void (*combine_rectangles)(Display*, ::Window, int, int, int, XRectangle*,
                             int, int, int) = nullptr;
  void (*combine_mask)(Display*, ::Window, int, int, int, Pixmap,
                       int) = nullptr;
  int (*flush)(Display*) = nullptr;

  bool load() {
    library = dlopen("libXext.so.6", RTLD_NOW | RTLD_LOCAL);
    xlib = dlopen("libX11.so.6", RTLD_NOW | RTLD_LOCAL);
    if (library == nullptr || xlib == nullptr) {
      return false;
    }
    bool complete =
        bind_symbol(library, query_extension, "XShapeQueryExtension");
    complete =
        bind_symbol(library, combine_rectangles, "XShapeCombineRectangles") &&
        complete;
    complete =
        bind_symbol(library, combine_mask, "XShapeCombineMask") && complete;
    complete = bind_symbol(xlib, flush, "XFlush") && complete;
    return complete;
  }
};

// libXext, loaded once; null if it is not there.
const XShape* load_xshape() {
  static const XShape* const shape = [] {
    static XShape loaded;
    return loaded.load() ? &loaded : nullptr;
  }();
  return shape;
}

}  // namespace

bool set_input_shape_x11(void* display, std::uint64_t window,
                         const std::vector<gfx::Rect>& input) {
  const XShape* const shape = load_xshape();
  auto* const x_display = static_cast<Display*>(display);
  if (shape == nullptr || x_display == nullptr || window == 0) {
    return false;
  }
  int event_base = 0;
  int error_base = 0;
  if (shape->query_extension(x_display, &event_base, &error_base) == 0) {
    return false;
  }
  const auto x_window = static_cast<::Window>(window);
  if (input.empty()) {
    // no mask: the whole window takes the mouse
    shape->combine_mask(x_display, x_window, ShapeInput, 0, 0, None, ShapeSet);
  } else {
    std::vector<XRectangle> rectangles;
    rectangles.reserve(input.size());
    for (const gfx::Rect& rect : input) {
      const WholeRect area = to_whole(rect);
      rectangles.push_back({static_cast<short>(area.x),
                            static_cast<short>(area.y),
                            static_cast<unsigned short>(area.width),
                            static_cast<unsigned short>(area.height)});
    }
    shape->combine_rectangles(
        x_display, x_window, ShapeInput, 0, 0, rectangles.data(),
        static_cast<int>(rectangles.size()), ShapeSet, Unsorted);
  }
  (void)shape->flush(x_display);
  return true;
}

#endif  // LIBNGUI_WITH_X11_INPUT_SHAPE

// Under Wayland and X11 natively, also without the headers: SDL's renderer,
// which shows the window there, would also mask it with SDL's shape and so
// erase its shadow. Other drivers (KMS/DRM, say) take SDL's shape.
bool set_native_input_shape(
    SDL_Window* window, [[maybe_unused]] const std::vector<gfx::Rect>& input) {
  const char* const current = SDL_GetCurrentVideoDriver();
  const std::string_view driver = current != nullptr ? current : "";
  // unused where NewGUI was built without the headers
  [[maybe_unused]] const SDL_PropertiesID properties =
      SDL_GetWindowProperties(window);
  if (driver == "wayland") {
#ifdef LIBNGUI_WITH_WAYLAND_INPUT_SHAPE
    (void)set_input_shape_wayland(
        SDL_GetPointerProperty(
            properties, SDL_PROP_WINDOW_WAYLAND_DISPLAY_POINTER, nullptr),
        SDL_GetPointerProperty(
            properties, SDL_PROP_WINDOW_WAYLAND_SURFACE_POINTER, nullptr),
        input);
#endif
    return true;
  }
  if (driver == "x11") {
#ifdef LIBNGUI_WITH_X11_INPUT_SHAPE
    // in pixels
    const float density = SDL_GetWindowPixelDensity(window);
    std::vector<gfx::Rect> pixels;
    pixels.reserve(input.size());
    for (const gfx::Rect& rect : input) {
      pixels.emplace_back(rect.x0 * density, rect.y0 * density,
                          rect.x1 * density, rect.y1 * density);
    }
    (void)set_input_shape_x11(
        SDL_GetPointerProperty(properties, SDL_PROP_WINDOW_X11_DISPLAY_POINTER,
                               nullptr),
        static_cast<std::uint64_t>(SDL_GetNumberProperty(
            properties, SDL_PROP_WINDOW_X11_WINDOW_NUMBER, 0)),
        pixels);
#endif
    return true;
  }
  return false;
}

void release_native_input_shapes() {
#ifdef LIBNGUI_WITH_WAYLAND_INPUT_SHAPE
  release_wayland_compositors();
#endif
}

}  // namespace ngui::platform::details
