/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/platform/sdl3/windows/private/ole_drag_drop.hpp>

#include <libngui/app_defs.hpp>
#include <libngui/clock.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/platform/private/drag_data.hpp>
#include <libngui/platform/private/mime_type_names.hpp>
#include <libngui/platform/sdl3/private/sdl_events.hpp>
#include <libngui/platform/sdl3/private/sdl_window_state.hpp>
#include <libngui/platform/sdl3/private/system_drag_drop.hpp>
#include <libngui/private/foundation/byte_view.hpp>
#include <libngui/private/foundation/wide_text.hpp>
#include <libngui/private/platform_event.hpp>

#include <SDL3/SDL.h>

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#ifndef NOMINMAX
#  define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#  define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>
#include <ole2.h>
#include <shellapi.h>
#include <shlobj.h>

namespace ngui::platform::details {

namespace {

using ngui::details::to_utf8;
using ngui::details::to_wide;

std::string_view as_text(const std::vector<std::byte>& bytes) {
  return {ngui::details::byte_pointer<char>(bytes.data()), bytes.size()};
}

std::vector<std::byte> to_bytes(const void* data, std::size_t size) {
  const auto* begin = static_cast<const std::byte*>(data);
  return std::vector<std::byte>(begin, begin + size);
}

CLIPFORMAT
registered(const wchar_t* name) {
  return static_cast<CLIPFORMAT>(RegisterClipboardFormatW(name));
}

// One format of a data object and its bytes as an HGLOBAL wants them.
struct Format {
  CLIPFORMAT format;
  std::vector<std::byte> bytes;
};

// The formats of \a items: each MIME type as a registered format of its
// name; text also as CF_UNICODETEXT and "text/plain;charset=utf-8" (SDL's),
// files also as CF_HDROP, PNG also as "PNG" (browsers, Office).
std::vector<Format> formats_of(const std::vector<extension::DragItem>& items) {
  std::vector<Format> formats;
  for (const extension::DragItem& item : items) {
    formats.push_back({registered(to_wide(item.type).c_str()), item.data});
    if (item.type == "text/plain") {
      std::wstring text = to_wide(as_text(item.data));
      text.push_back(L'\0');
      formats.push_back({CF_UNICODETEXT,
                         to_bytes(text.data(), text.size() * sizeof(wchar_t))});
      formats.push_back({registered(L"text/plain;charset=utf-8"), item.data});
    } else if (item.type == "text/uri-list") {
      std::wstring files;
      for (const std::string& path :
           ngui::platform::details::paths_of(as_text(item.data))) {
        std::wstring wide = to_wide(path);
        std::replace(wide.begin(), wide.end(), L'/', L'\\');
        files += wide;
        files.push_back(L'\0');
      }
      if (!files.empty()) {
        files.push_back(L'\0');
        DROPFILES header{};
        header.pFiles = sizeof(DROPFILES);
        header.fWide = TRUE;
        std::vector<std::byte> drop = to_bytes(&header, sizeof(header));
        const std::vector<std::byte> names =
            to_bytes(files.data(), files.size() * sizeof(wchar_t));
        drop.insert(drop.end(), names.begin(), names.end());
        formats.push_back({CF_HDROP, std::move(drop)});
      }
    } else if (item.type == "image/png") {
      formats.push_back({registered(L"PNG"), item.data});
    }
  }
  return formats;
}

// The IDataObject of a drag: its formats, in HGLOBALs.
class DataObject final : public IDataObject {
 public:
  explicit DataObject(std::vector<Format> formats)
      : formats_(std::move(formats)) {}

  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id,
                                           void** object) noexcept override {
    if (object == nullptr) {
      return E_POINTER;
    }
    if (IsEqualIID(id, IID_IUnknown) || IsEqualIID(id, IID_IDataObject)) {
      *object = static_cast<IDataObject*>(this);
      AddRef();
      return S_OK;
    }
    *object = nullptr;
    return E_NOINTERFACE;
  }

  ULONG STDMETHODCALLTYPE AddRef() noexcept override { return ++references_; }

  ULONG STDMETHODCALLTYPE Release() noexcept override {
    const ULONG left = --references_;
    if (left == 0) {
      delete this;
    }
    return left;
  }

  HRESULT STDMETHODCALLTYPE GetData(FORMATETC* format,
                                    STGMEDIUM* medium) noexcept override {
    if (format == nullptr || medium == nullptr) {
      return E_INVALIDARG;
    }
    const Format* found = find(*format);
    if (found == nullptr) {
      return DV_E_FORMATETC;
    }
    HGLOBAL global = GlobalAlloc(GMEM_MOVEABLE,
                                 std::max<std::size_t>(found->bytes.size(), 1));
    if (global == nullptr) {
      return E_OUTOFMEMORY;
    }
    void* bytes = GlobalLock(global);
    if (!found->bytes.empty()) {
      std::memcpy(bytes, found->bytes.data(), found->bytes.size());
    }
    GlobalUnlock(global);
    medium->tymed = TYMED_HGLOBAL;
    medium->hGlobal = global;
    medium->pUnkForRelease = nullptr;
    return S_OK;
  }

  HRESULT STDMETHODCALLTYPE GetDataHere(FORMATETC*,
                                        STGMEDIUM*) noexcept override {
    return E_NOTIMPL;
  }

  HRESULT STDMETHODCALLTYPE QueryGetData(FORMATETC* format) noexcept override {
    return format != nullptr && find(*format) != nullptr ? S_OK
                                                         : DV_E_FORMATETC;
  }

  HRESULT STDMETHODCALLTYPE
  GetCanonicalFormatEtc(FORMATETC*, FORMATETC* out) noexcept override {
    if (out != nullptr) {
      out->ptd = nullptr;
    }
    return E_NOTIMPL;
  }

  HRESULT STDMETHODCALLTYPE SetData(FORMATETC*, STGMEDIUM*,
                                    BOOL) noexcept override {
    return E_NOTIMPL;
  }

  HRESULT STDMETHODCALLTYPE
  EnumFormatEtc(DWORD direction, IEnumFORMATETC** formats) noexcept override {
    if (formats == nullptr) {
      return E_POINTER;
    }
    if (direction != DATADIR_GET) {
      return E_NOTIMPL;
    }
    std::vector<FORMATETC> list;
    for (const Format& format : formats_) {
      list.push_back(
          {format.format, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL});
    }
    return SHCreateStdEnumFmtEtc(static_cast<UINT>(list.size()), list.data(),
                                 formats);
  }

  HRESULT STDMETHODCALLTYPE DAdvise(FORMATETC*, DWORD, IAdviseSink*,
                                    DWORD*) noexcept override {
    return OLE_E_ADVISENOTSUPPORTED;
  }

  HRESULT STDMETHODCALLTYPE DUnadvise(DWORD) noexcept override {
    return OLE_E_ADVISENOTSUPPORTED;
  }

  HRESULT STDMETHODCALLTYPE EnumDAdvise(IEnumSTATDATA**) noexcept override {
    return OLE_E_ADVISENOTSUPPORTED;
  }

 private:
  const Format* find(const FORMATETC& format) const {
    if ((format.tymed & TYMED_HGLOBAL) == 0 ||
        format.dwAspect != DVASPECT_CONTENT) {
      return nullptr;
    }
    for (const Format& candidate : formats_) {
      if (candidate.format == format.cfFormat) {
        return &candidate;
      }
    }
    return nullptr;
  }

  std::atomic<ULONG> references_ = 1;
  std::vector<Format> formats_;
};

// The IDropSource of a drag: dropped when the buttons are up, canceled by
// Escape; Windows' cursors.
class DropSource final : public IDropSource {
 public:
  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id,
                                           void** object) noexcept override {
    if (object == nullptr) {
      return E_POINTER;
    }
    if (IsEqualIID(id, IID_IUnknown) || IsEqualIID(id, IID_IDropSource)) {
      *object = static_cast<IDropSource*>(this);
      AddRef();
      return S_OK;
    }
    *object = nullptr;
    return E_NOINTERFACE;
  }

  ULONG STDMETHODCALLTYPE AddRef() noexcept override { return ++references_; }

  ULONG STDMETHODCALLTYPE Release() noexcept override {
    const ULONG left = --references_;
    if (left == 0) {
      delete this;
    }
    return left;
  }

  HRESULT STDMETHODCALLTYPE QueryContinueDrag(BOOL escape,
                                              DWORD keys) noexcept override {
    if (escape) {
      return DRAGDROP_S_CANCEL;
    }
    if ((keys & (MK_LBUTTON | MK_RBUTTON | MK_MBUTTON)) == 0) {
      return DRAGDROP_S_DROP;
    }
    return S_OK;
  }

  HRESULT STDMETHODCALLTYPE GiveFeedback(DWORD) noexcept override {
    return DRAGDROP_S_USEDEFAULTCURSORS;
  }

 private:
  std::atomic<ULONG> references_ = 1;
};

// The bytes of \a format in \a data, if it has them in an HGLOBAL: all that
// GlobalSize() gives. OLE names no other size, so a source whose block is
// larger than its data leaves the rest at the end of a binary type; text is
// cut at its zero (up_to_zero()).
std::optional<std::vector<std::byte>> read_format(IDataObject* data,
                                                  CLIPFORMAT format) {
  FORMATETC wanted{format, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};
  STGMEDIUM medium{};
  if (data->GetData(&wanted, &medium) != S_OK) {
    return std::nullopt;
  }
  std::optional<std::vector<std::byte>> bytes;
  if (medium.tymed == TYMED_HGLOBAL && medium.hGlobal != nullptr) {
    if (const void* locked = GlobalLock(medium.hGlobal)) {
      bytes = to_bytes(locked, GlobalSize(medium.hGlobal));
      GlobalUnlock(medium.hGlobal);
    }
  }
  ReleaseStgMedium(&medium);
  return bytes;
}

// \a bytes up to the first terminating zero of \a unit bytes.
std::vector<std::byte> up_to_zero(std::vector<std::byte> bytes,
                                  std::size_t unit) {
  for (std::size_t i = 0; i + unit <= bytes.size(); i += unit) {
    bool zero = true;
    for (std::size_t j = 0; j < unit; j++) {
      zero = zero && bytes[i + j] == std::byte{0};
    }
    if (zero) {
      bytes.resize(i);
      break;
    }
  }
  return bytes;
}

// The name of a registered format, empty for a standard one.
std::string name_of(CLIPFORMAT format) {
  wchar_t name[256];
  const int length = GetClipboardFormatNameW(format, name, 256);
  return length > 0 ? to_utf8({name, static_cast<std::size_t>(length)})
                    : std::string();
}

// The IDropTarget of a window: msg_drop_begin, msg_drop_position, then at the
// drop drop_data with every item, and msg_drop_complete (also when the drag
// leaves). It sends them to the window itself, not through SDL's queue as the
// other systems' drop targets do (DropPayload): DoDragDrop() keeps the main
// thread until a drag of our own ends, and SDL's queue waits that long, so a
// window under the drag would see it only afterwards (ADR-078).
class DropTarget final : public IDropTarget {
 public:
  DropTarget(Messenger target, ScreenToContent to_content)
      : target_(std::move(target)), to_content_(std::move(to_content)) {}

  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id,
                                           void** object) noexcept override {
    if (object == nullptr) {
      return E_POINTER;
    }
    if (IsEqualIID(id, IID_IUnknown) || IsEqualIID(id, IID_IDropTarget)) {
      *object = static_cast<IDropTarget*>(this);
      AddRef();
      return S_OK;
    }
    *object = nullptr;
    return E_NOINTERFACE;
  }

  ULONG STDMETHODCALLTYPE AddRef() noexcept override { return ++references_; }

  ULONG STDMETHODCALLTYPE Release() noexcept override {
    const ULONG left = --references_;
    if (left == 0) {
      delete this;
    }
    return left;
  }

  HRESULT STDMETHODCALLTYPE DragEnter(IDataObject*, DWORD, POINTL point,
                                      DWORD* effect) noexcept override {
    send(msg_drop_begin, point);
    send(msg_drop_position, point);
    choose_effect(effect);
    return S_OK;
  }

  HRESULT STDMETHODCALLTYPE DragOver(DWORD, POINTL point,
                                     DWORD* effect) noexcept override {
    send(msg_drop_position, point);
    choose_effect(effect);
    return S_OK;
  }

  HRESULT STDMETHODCALLTYPE DragLeave() noexcept override {
    send(msg_drop_complete, last_);
    return S_OK;
  }

  HRESULT STDMETHODCALLTYPE Drop(IDataObject* data, DWORD, POINTL point,
                                 DWORD* effect) noexcept override {
    send(msg_drop_position, point);
    send(drop_data_message(items_of(data), to_content_(point.x, point.y),
                           Clock::get_default().now()));
    send(msg_drop_complete, point);
    choose_effect(effect);
    return S_OK;
  }

 private:
  void send(std::uint32_t what, POINTL point) {
    last_ = point;
    send(drop_message(what, to_content_(point.x, point.y),
                      Clock::get_default().now()));
  }

  void send(Message message) {
    ngui::details::PlatformEventMark::set(message);
    (void)target_.send_message(message);
  }

  // A copy where the source allows it.
  static void choose_effect(DWORD* effect) {
    if (effect == nullptr) {
      return;
    }
    *effect = (*effect & DROPEFFECT_COPY) != 0   ? DROPEFFECT_COPY
              : (*effect & DROPEFFECT_MOVE) != 0 ? DROPEFFECT_MOVE
                                                 : DROPEFFECT_NONE;
  }

  std::atomic<ULONG> references_ = 1;
  Messenger target_;
  ScreenToContent to_content_;
  POINTL last_{0, 0};
};

}  // namespace

void* register_drop_target(void* hwnd, Messenger target,
                           std::function<float()> density) {
  auto* window = static_cast<HWND>(hwnd);
  ScreenToContent to_content = [window, density = std::move(density)](long x,
                                                                      long y) {
    POINT point{x, y};
    (void)ScreenToClient(window, &point);
    const float scale = density();
    const float divisor = scale > 0 ? scale : 1;
    return gfx::Point{static_cast<float>(point.x) / divisor,
                      static_cast<float>(point.y) / divisor};
  };
  // SDL's target goes; SDL revokes again when the window is destroyed,
  // which is harmless then
  (void)RevokeDragDrop(window);
  auto* drop = new DropTarget(std::move(target), std::move(to_content));
  if (RegisterDragDrop(window, drop) != S_OK) {
    drop->Release();
    return nullptr;
  }
  return drop;
}

void revoke_drop_target(void* hwnd, void* handle) {
  if (handle == nullptr) {
    return;
  }
  (void)RevokeDragDrop(static_cast<HWND>(hwnd));
  static_cast<IDropTarget*>(handle)->Release();
}

void run_system_drag(const std::vector<extension::DragItem>& items) {
  auto* data = static_cast<IDataObject*>(make_data_object(items));
  auto* source = new DropSource();
  DWORD effect = DROPEFFECT_NONE;
  (void)DoDragDrop(data, source,
                   DROPEFFECT_COPY | DROPEFFECT_MOVE | DROPEFFECT_LINK,
                   &effect);
  source->Release();
  data->Release();
}

void* make_data_object(const std::vector<extension::DragItem>& items) {
  return static_cast<IDataObject*>(new DataObject(formats_of(items)));
}

std::vector<extension::DragItem> items_of(void* data_object) {
  auto* data = static_cast<IDataObject*>(data_object);
  std::vector<extension::DragItem> items;
  const auto add = [&items](std::string type, std::vector<std::byte> bytes) {
    const bool known = std::ranges::any_of(
        items,
        [&type](const extension::DragItem& item) { return item.type == type; });
    if (!known) {
      items.push_back({std::move(type), std::move(bytes)});
    }
  };
  // the formats the source offers, in its order
  IEnumFORMATETC* formats = nullptr;
  if (data->EnumFormatEtc(DATADIR_GET, &formats) != S_OK ||
      formats == nullptr) {
    return items;
  }
  FORMATETC format{};
  while (formats->Next(1, &format, nullptr) == S_OK) {
    if (format.ptd != nullptr) {
      CoTaskMemFree(format.ptd);
    }
    if (format.cfFormat == CF_UNICODETEXT) {
      if (auto bytes = read_format(data, CF_UNICODETEXT)) {
        const std::vector<std::byte> text =
            up_to_zero(std::move(*bytes), sizeof(wchar_t));
        const std::string utf8 =
            // the clipboard's UTF-16 text comes in a byte buffer
            // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
            to_utf8({reinterpret_cast<const wchar_t*>(text.data()),
                     text.size() / sizeof(wchar_t)});
        add("text/plain", to_bytes(utf8.data(), utf8.size()));
      }
      continue;
    }
    if (format.cfFormat == CF_HDROP) {
      FORMATETC wanted{CF_HDROP, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};
      STGMEDIUM medium{};
      if (data->GetData(&wanted, &medium) != S_OK) {
        continue;
      }
      auto* drop = static_cast<HDROP>(medium.hGlobal);
      std::string uris;
      const UINT count = DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0);
      for (UINT i = 0; i < count; i++) {
        std::wstring path(DragQueryFileW(drop, i, nullptr, 0), L'\0');
        (void)DragQueryFileW(drop, i, path.data(),
                             static_cast<UINT>(path.size() + 1));
        uris += ngui::platform::details::file_uri(to_utf8(path)) + "\r\n";
      }
      ReleaseStgMedium(&medium);
      if (!uris.empty()) {
        add("text/uri-list", to_bytes(uris.data(), uris.size()));
      }
      continue;
    }
    // "PNG" is what Windows programs register for PNG files
    const std::string format_name = name_of(format.cfFormat);
    std::string name =
        format_name == "PNG" ? "image/png" : mime_of(format_name);
    if (name.empty()) {
      continue;
    }
    if (auto bytes = read_format(data, format.cfFormat)) {
      if (name.starts_with("text/")) {
        *bytes = up_to_zero(std::move(*bytes), 1);
      }
      add(std::move(name), std::move(*bytes));
    }
  }
  formats->Release();
  return items;
}

void* make_drop_target(Messenger target, ScreenToContent to_content) {
  return static_cast<IDropTarget*>(
      new DropTarget(std::move(target), std::move(to_content)));
}

void accept_system_drops(WindowState& state, std::uint32_t /*event_type*/) {
  state.guarded.system_drops = nullptr;
  if (state.guarded.native.window == 0) {
    return;
  }
  SDL_Window* const window = state.guarded.window;
  state.guarded.system_drops = register_drop_target(
      // the platform layer keeps the HWND as an integer
      // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
      reinterpret_cast<void*>(state.guarded.native.window),
      state.guarded.target,
      [window] { return SDL_GetWindowPixelDensity(window); });
}

void forget_system_drops(WindowState& state) {
  if (state.guarded.system_drops == nullptr) {
    return;
  }
  revoke_drop_target(
      // the platform layer keeps the HWND as an integer
      // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
      reinterpret_cast<void*>(state.guarded.native.window),
      state.guarded.system_drops);
  state.guarded.system_drops = nullptr;
}

void start_system_drag(const std::shared_ptr<WindowState>& state,
                       const std::vector<extension::DragItem>& items) {
  // OLE's modal drag; the release it takes comes to the window afterwards
  run_system_drag(items);
  float x = 0;
  float y = 0;
  (void)SDL_GetGlobalMouseState(&x, &y);
  Message up(msg_mouse_up);
  (void)up.add_int64("when", Clock::get_default().now().count());
  Messenger target;
  {
    const std::scoped_lock lock(state->lock);
    const float scale = state->guarded.scale > 0 ? state->guarded.scale : 1;
    (void)up.add_point("where", {x / scale - state->guarded.frame.x0,
                                 y / scale - state->guarded.frame.y0});
    target = state->guarded.target;
  }
  (void)up.add_int32("buttons", 0);
  ngui::details::PlatformEventMark::set(up);
  (void)target.send_message(up);
}

void show_system_drag_cursor() {}

}  // namespace ngui::platform::details
