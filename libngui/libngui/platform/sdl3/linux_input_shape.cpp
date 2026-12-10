/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/platform/sdl3/private/linux_input_shape.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>

#include <dlfcn.h>

#ifdef NGUI_WITH_WAYLAND_INPUT_SHAPE
#include <wayland-client-core.h>
#endif

// after NewGUI's headers: Xlib defines Bool, Status, None and others as
// macros
#ifdef NGUI_WITH_X11_INPUT_SHAPE
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/extensions/shape.h>
#endif

namespace ngui::platform::sdl3 {

namespace {

// \a function bound to \a name in \a library; false if it is not there.
template <typename Function>
bool Bind(void* library, Function& function, const char* name) {
  // POSIX: a function's address passes through dlsym()'s void*.
  void* symbol = dlsym(library, name);
  function = reinterpret_cast<Function>(symbol);
  return symbol != nullptr;
}

// A rectangle in whole units.
struct WholeRect {
  int x;
  int y;
  int width;
  int height;
};

// \a rect grown to whole units.
WholeRect Whole(const gfx::Rect& rect) {
  const int x0 = static_cast<int>(std::floor(rect.x0));
  const int y0 = static_cast<int>(std::floor(rect.y0));
  const int x1 = static_cast<int>(std::ceil(rect.x1));
  const int y1 = static_cast<int>(std::ceil(rect.y1));
  return {x0, y0, std::max(0, x1 - x0), std::max(0, y1 - y0)};
}

}  // namespace

#ifdef NGUI_WITH_WAYLAND_INPUT_SHAPE

namespace {

// The requests used here, by their opcodes in wayland.xml: the protocol's
// inline functions name the interfaces' symbols, which come with dlopen().
constexpr std::uint32_t kDisplayGetRegistry = 1;
constexpr std::uint32_t kRegistryBind = 0;
constexpr std::uint32_t kCompositorCreateRegion = 1;
constexpr std::uint32_t kRegionDestroy = 0;
constexpr std::uint32_t kRegionAdd = 1;
constexpr std::uint32_t kSurfaceSetInputRegion = 5;

// The functions of libwayland-client used here, from the library SDL loaded
// too (libwayland-client.so.0).
struct WaylandClient {
  void* library = nullptr;
  wl_proxy* (*MarshalFlags)(wl_proxy*, std::uint32_t, const wl_interface*,
                            std::uint32_t, std::uint32_t, ...) = nullptr;
  int (*AddListener)(wl_proxy*, void (**)(void), void*) = nullptr;
  std::uint32_t (*GetVersion)(wl_proxy*) = nullptr;
  void* (*CreateWrapper)(void*) = nullptr;
  void (*WrapperDestroy)(void*) = nullptr;
  void (*ProxyDestroy)(wl_proxy*) = nullptr;
  void (*SetQueue)(wl_proxy*, wl_event_queue*) = nullptr;
  wl_event_queue* (*CreateQueue)(wl_display*) = nullptr;
  int (*RoundtripQueue)(wl_display*, wl_event_queue*) = nullptr;
  int (*Flush)(wl_display*) = nullptr;
  const wl_interface* registryInterface = nullptr;
  const wl_interface* compositorInterface = nullptr;
  const wl_interface* regionInterface = nullptr;

  bool Load() {
    library = dlopen("libwayland-client.so.0", RTLD_NOW | RTLD_LOCAL);
    if (library == nullptr) {
      return false;
    }
    bool complete = Bind(library, MarshalFlags, "wl_proxy_marshal_flags");
    complete = Bind(library, AddListener, "wl_proxy_add_listener") && complete;
    complete = Bind(library, GetVersion, "wl_proxy_get_version") && complete;
    complete =
        Bind(library, CreateWrapper, "wl_proxy_create_wrapper") && complete;
    complete =
        Bind(library, WrapperDestroy, "wl_proxy_wrapper_destroy") && complete;
    complete = Bind(library, ProxyDestroy, "wl_proxy_destroy") && complete;
    complete = Bind(library, SetQueue, "wl_proxy_set_queue") && complete;
    complete =
        Bind(library, CreateQueue, "wl_display_create_queue") && complete;
    complete =
        Bind(library, RoundtripQueue, "wl_display_roundtrip_queue") && complete;
    complete = Bind(library, Flush, "wl_display_flush") && complete;
    registryInterface = static_cast<const wl_interface*>(
        dlsym(library, "wl_registry_interface"));
    compositorInterface = static_cast<const wl_interface*>(
        dlsym(library, "wl_compositor_interface"));
    regionInterface =
        static_cast<const wl_interface*>(dlsym(library, "wl_region_interface"));
    return complete && registryInterface != nullptr &&
           compositorInterface != nullptr && regionInterface != nullptr;
  }
};

// libwayland-client, loaded once; null if it is not there.
const WaylandClient* Wayland() {
  static const WaylandClient* const client = [] {
    static WaylandClient loaded;
    return loaded.Load() ? &loaded : nullptr;
  }();
  return client;
}

// What the registry's announcements find: the wl_compositor.
struct Globals {
  const WaylandClient* client;
  wl_proxy* registry;
  wl_proxy* compositor = nullptr;
};

void Global(void* data, wl_proxy* /* registry*/, std::uint32_t name,
            const char* interface, std::uint32_t version) {
  auto* globals = static_cast<Globals*>(data);
  if (globals->compositor != nullptr ||
      std::strcmp(interface, "wl_compositor") != 0) {
    return;
  }
  // version 1 has create_region already
  const std::uint32_t bound = std::min<std::uint32_t>(version, 4);
  const WaylandClient& client = *globals->client;
  globals->compositor = client.MarshalFlags(
      globals->registry, kRegistryBind, client.compositorInterface, bound, 0,
      name, client.compositorInterface->name, bound, nullptr);
}

void GlobalRemove(void* /* data*/, wl_proxy* /* registry*/,
                  std::uint32_t /* name*/) {}

// wl_registry_listener: its functions in the protocol's order.
struct RegistryListener {
  void (*global)(void*, wl_proxy*, std::uint32_t, const char*, std::uint32_t);
  void (*globalRemove)(void*, wl_proxy*, std::uint32_t);
};

const RegistryListener kRegistryListener{Global, GlobalRemove};

// The wl_compositor of \a display, bound once on a queue of its own (SDL's
// events stay on SDL's queue); null if there is none.
wl_proxy* Compositor(const WaylandClient& client, wl_display* display) {
  static std::map<wl_display*, wl_proxy*> compositors;
  if (const auto found = compositors.find(display);
      found != compositors.end()) {
    return found->second;
  }
  wl_event_queue* const queue = client.CreateQueue(display);
  if (queue == nullptr) {
    return nullptr;
  }
  void* const wrapper = client.CreateWrapper(display);
  if (wrapper == nullptr) {
    return nullptr;
  }
  client.SetQueue(static_cast<wl_proxy*>(wrapper), queue);
  wl_proxy* const registry = client.MarshalFlags(
      static_cast<wl_proxy*>(wrapper), kDisplayGetRegistry,
      client.registryInterface,
      client.GetVersion(static_cast<wl_proxy*>(wrapper)), 0, nullptr);
  client.WrapperDestroy(wrapper);
  if (registry == nullptr) {
    return nullptr;
  }
  Globals globals{&client, registry};
  // a listener is a table of functions, as the protocol's code casts it
  (void)client.AddListener(
      registry,
      reinterpret_cast<void (**)(void)>(
          const_cast<RegistryListener*>(&kRegistryListener)),
      &globals);
  (void)client.RoundtripQueue(display, queue);
  client.ProxyDestroy(registry);
  // the queue stays with the compositor, which sends no events
  compositors.emplace(display, globals.compositor);
  return globals.compositor;
}

}  // namespace

bool SetInputShapeWayland(void* display, void* surface,
                          const std::vector<gfx::Rect>& input) {
  const WaylandClient* const client = Wayland();
  if (client == nullptr || display == nullptr || surface == nullptr) {
    return false;
  }
  auto* const wlSurface = static_cast<wl_proxy*>(surface);
  if (input.empty()) {
    // no region: the whole surface takes the mouse
    (void)client->MarshalFlags(wlSurface, kSurfaceSetInputRegion, nullptr,
                               client->GetVersion(wlSurface), 0, nullptr);
    (void)client->Flush(static_cast<wl_display*>(display));
    return true;
  }
  wl_proxy* const compositor =
      Compositor(*client, static_cast<wl_display*>(display));
  if (compositor == nullptr) {
    return false;
  }
  wl_proxy* const region = client->MarshalFlags(
      compositor, kCompositorCreateRegion, client->regionInterface,
      client->GetVersion(compositor), 0, nullptr);
  if (region == nullptr) {
    return false;
  }
  for (const gfx::Rect& rect : input) {
    const WholeRect area = Whole(rect);
    (void)client->MarshalFlags(region, kRegionAdd, nullptr,
                               client->GetVersion(region), 0, area.x, area.y,
                               area.width, area.height);
  }
  (void)client->MarshalFlags(wlSurface, kSurfaceSetInputRegion, nullptr,
                             client->GetVersion(wlSurface), 0, region);
  (void)client->MarshalFlags(region, kRegionDestroy, nullptr,
                             client->GetVersion(region),
                             WL_MARSHAL_FLAG_DESTROY);
  (void)client->Flush(static_cast<wl_display*>(display));
  return true;
}

#endif  // NGUI_WITH_WAYLAND_INPUT_SHAPE

#ifdef NGUI_WITH_X11_INPUT_SHAPE

namespace {

// The functions of libXext and Xlib used here, from the libraries SDL
// loaded too.
struct XShape {
  void* library = nullptr;
  void* xlib = nullptr;
  Bool (*QueryExtension)(Display*, int*, int*) = nullptr;
  void (*CombineRectangles)(Display*, Window, int, int, int, XRectangle*, int,
                            int, int) = nullptr;
  void (*CombineMask)(Display*, Window, int, int, int, Pixmap, int) = nullptr;
  int (*Flush)(Display*) = nullptr;

  bool Load() {
    library = dlopen("libXext.so.6", RTLD_NOW | RTLD_LOCAL);
    xlib = dlopen("libX11.so.6", RTLD_NOW | RTLD_LOCAL);
    if (library == nullptr || xlib == nullptr) {
      return false;
    }
    bool complete = Bind(library, QueryExtension, "XShapeQueryExtension");
    complete =
        Bind(library, CombineRectangles, "XShapeCombineRectangles") && complete;
    complete = Bind(library, CombineMask, "XShapeCombineMask") && complete;
    complete = Bind(xlib, Flush, "XFlush") && complete;
    return complete;
  }
};

// libXext, loaded once; null if it is not there.
const XShape* Shape() {
  static const XShape* const shape = [] {
    static XShape loaded;
    return loaded.Load() ? &loaded : nullptr;
  }();
  return shape;
}

}  // namespace

bool SetInputShapeX11(void* display, std::uint64_t window,
                      const std::vector<gfx::Rect>& input) {
  const XShape* const shape = Shape();
  auto* const xDisplay = static_cast<Display*>(display);
  if (shape == nullptr || xDisplay == nullptr || window == 0) {
    return false;
  }
  int eventBase = 0;
  int errorBase = 0;
  if (!shape->QueryExtension(xDisplay, &eventBase, &errorBase)) {
    return false;
  }
  const auto xWindow = static_cast<Window>(window);
  if (input.empty()) {
    // no mask: the whole window takes the mouse
    shape->CombineMask(xDisplay, xWindow, ShapeInput, 0, 0, None, ShapeSet);
  } else {
    std::vector<XRectangle> rectangles;
    rectangles.reserve(input.size());
    for (const gfx::Rect& rect : input) {
      const WholeRect area = Whole(rect);
      rectangles.push_back({static_cast<short>(area.x),
                            static_cast<short>(area.y),
                            static_cast<unsigned short>(area.width),
                            static_cast<unsigned short>(area.height)});
    }
    shape->CombineRectangles(
        xDisplay, xWindow, ShapeInput, 0, 0, rectangles.data(),
        static_cast<int>(rectangles.size()), ShapeSet, Unsorted);
  }
  (void)shape->Flush(xDisplay);
  return true;
}

#endif  // NGUI_WITH_X11_INPUT_SHAPE

}  // namespace ngui::platform::sdl3
