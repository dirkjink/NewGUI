/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// Drag & drop with other programs on Windows: the OLE objects
// of the SDL platform, driven directly (a real drag needs a user's mouse).

#include <libngui/platform/sdl3/windows/private/ole_drag_drop.hpp>

#include <libngui/app_defs.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/private/foundation/byte_view.hpp>

#include <gtest/gtest.h>

#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

#ifndef NOMINMAX
#  define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#  define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>
#include <ole2.h>
#include <shellapi.h>

namespace {

using namespace ngui;
using namespace ngui::platform;
using namespace ngui::platform::details;
using namespace std::chrono_literals;

std::vector<std::byte> to_bytes(std::string_view text) {
  const auto* bytes = ngui::details::byte_pointer<std::byte>(text.data());
  return std::vector<std::byte>(bytes, bytes + text.size());
}

std::string to_text(const std::vector<std::byte>& bytes) {
  return {ngui::details::byte_pointer<char>(bytes.data()), bytes.size()};
}

// OLE on the test's thread while it lives.
class ScopedOle {
 public:
  ScopedOle() : initialized_(SUCCEEDED(OleInitialize(nullptr))) {}

  ~ScopedOle() {
    if (initialized_) {
      OleUninitialize();
    }
  }

 private:
  bool initialized_;
};

// A looper that keeps the messages it gets.
class Collector : public Looper {
 public:
  struct Received {
    std::mutex lock;
    std::condition_variable changed;
    std::vector<Message> messages;
  };

  explicit Collector(std::shared_ptr<Received> received)
      : Looper("collector"), received_(std::move(received)) {}

  void message_received(Message* message) override {
    {
      const std::scoped_lock lock(received_->lock);
      received_->messages.push_back(*message);
    }
    received_->changed.notify_all();
  }

 private:
  std::shared_ptr<Received> received_;
};

TEST(OleDragDropTest, DragsOfferTheirDataInWindowsFormats) {
  // What is tested: The data object of a drag (make_data_object()) with
  // text/plain "héllo", a text/uri-list of the file C:\x y.txt and a PNG;
  // its formats asked for as other programs ask; and read back by MIME
  // type (items_of()).
  // Success criteria: CF_UNICODETEXT is L"héllo", CF_HDROP names
  // "C:\x y.txt", the registered formats "image/png" and "PNG" give the
  // PNG's bytes; read back, the items are text/plain "héllo", the
  // text/uri-list with file:///C:/x%20y.txt and image/png.
  // Why it matters: Other programs on Windows read text, files and images
  // in their clipboard formats; what NewGUI drags must arrive
  // in the formats they know, and what they drag in must come back as
  // MIME data.
  //
  // Given
  const ScopedOle ole;
  const std::vector<std::byte> png = {std::byte{0x89}, std::byte{'P'},
                                      std::byte{'N'}, std::byte{'G'}};
  auto* data = static_cast<IDataObject*>(
      make_data_object({{"text/plain", to_bytes("h\xC3\xA9llo")},
                        {"text/uri-list", to_bytes("file:///C:/x%20y.txt\r\n")},
                        {"image/png", png}}));
  const auto read = [data](CLIPFORMAT format) -> std::vector<std::byte> {
    FORMATETC wanted{format, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};
    STGMEDIUM medium{};
    if (data->GetData(&wanted, &medium) != S_OK) {
      return {};
    }
    const auto* bytes =
        static_cast<const std::byte*>(GlobalLock(medium.hGlobal));
    std::vector<std::byte> copy(bytes, bytes + GlobalSize(medium.hGlobal));
    GlobalUnlock(medium.hGlobal);
    ReleaseStgMedium(&medium);
    return copy;
  };

  // When
  const std::vector<std::byte> unicode = read(CF_UNICODETEXT);
  std::wstring file;
  {
    FORMATETC wanted{CF_HDROP, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};
    STGMEDIUM medium{};
    if (data->GetData(&wanted, &medium) == S_OK) {
      auto* drop = static_cast<HDROP>(medium.hGlobal);
      file.resize(DragQueryFileW(drop, 0, nullptr, 0));
      (void)DragQueryFileW(drop, 0, file.data(),
                           static_cast<UINT>(file.size() + 1));
      ReleaseStgMedium(&medium);
    }
  }
  const std::vector<std::byte> mime =
      read(static_cast<CLIPFORMAT>(RegisterClipboardFormatW(L"image/png")));
  const std::vector<std::byte> named =
      read(static_cast<CLIPFORMAT>(RegisterClipboardFormatW(L"PNG")));
  const std::vector<extension::DragItem> items = items_of(data);
  data->Release();

  // Then
  ASSERT_GE(unicode.size(), 12u);
  // the clipboard's UTF-16 text comes in a byte buffer
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  EXPECT_EQ(std::wstring(reinterpret_cast<const wchar_t*>(unicode.data())),
            L"h\u00e9llo");
  EXPECT_EQ(file, L"C:\\x y.txt");
  EXPECT_EQ(mime, png);
  EXPECT_EQ(named, png);
  ASSERT_EQ(items.size(), 3u);
  EXPECT_EQ(items[0].type, "text/plain");
  EXPECT_EQ(to_text(items[0].data), "h\xC3\xA9llo");
  EXPECT_EQ(items[1].type, "text/uri-list");
  EXPECT_EQ(to_text(items[1].data), "file:///C:/x%20y.txt\r\n");
  EXPECT_EQ(items[2].type, "image/png");
  EXPECT_EQ(items[2].data, png);
}

TEST(OleDragDropTest, TheDropTargetReportsDropsWithTheirData) {
  // What is tested: The drop target of a window (make_drop_target()) with a
  // mapping that moves screen points by (-100, -50): a data object with
  // text and a PNG entering at (110, 60), moving to (130, 70) and dropped
  // there; then one that enters and leaves.
  // Success criteria: The window gets msg_drop_begin, msg_drop_position at
  // (10, 10), msg_drop_position at (30, 20), and at the drop msg_drop_position,
  // drop_data with text/plain and image/png, msg_drop_complete, all at
  // (30, 20); the effect is a copy. The drag that leaves ends with
  // msg_drop_complete and no data. Every message has its time ("when").
  // Why it matters: Windows hands drops to the window's IDropTarget; the
  // window's views must get the drag's position and all its data by MIME
  // type, as from SDL on the other systems.
  //
  // Given
  const ScopedOle ole;
  auto received = std::make_shared<Collector::Received>();
  const Messenger window = *Looper::run(std::make_unique<Collector>(received));
  auto* target =
      static_cast<IDropTarget*>(make_drop_target(window, [](long x, long y) {
        return gfx::Point{static_cast<float>(x - 100),
                          static_cast<float>(y - 50)};
      }));
  auto* data = static_cast<IDataObject*>(make_data_object(
      {{"text/plain", to_bytes("hi")}, {"image/png", to_bytes("PNG!")}}));
  DWORD effect = DROPEFFECT_COPY | DROPEFFECT_MOVE;

  // When
  (void)target->DragEnter(data, MK_LBUTTON, POINTL{110, 60}, &effect);
  (void)target->DragOver(MK_LBUTTON, POINTL{130, 70}, &effect);
  (void)target->Drop(data, 0, POINTL{130, 70}, &effect);
  const DWORD drop_effect = effect;
  (void)target->DragEnter(data, MK_LBUTTON, POINTL{110, 60}, &effect);
  (void)target->DragLeave();
  target->Release();
  data->Release();
  std::vector<Message> messages;
  {
    std::unique_lock lock(received->lock);
    (void)received->changed.wait_for(
        lock, 5s, [&] { return received->messages.size() >= 9; });
    messages = received->messages;
  }
  (void)window.send_message(msg_quit_requested);
  EXPECT_TRUE(window.wait_for_looper_quit(5s).has_value());

  // Then
  ASSERT_EQ(messages.size(), 9u);
  EXPECT_EQ(messages[0].what, msg_drop_begin);
  EXPECT_EQ(messages[1].what, msg_drop_position);
  EXPECT_EQ(messages[1].get_point("where", {}), (gfx::Point{10, 10}));
  EXPECT_EQ(messages[2].what, msg_drop_position);
  EXPECT_EQ(messages[2].get_point("where", {}), (gfx::Point{30, 20}));
  EXPECT_EQ(messages[3].what, msg_drop_position);
  EXPECT_EQ(messages[4].what, extension::drop_data);
  EXPECT_EQ(messages[4].get_point("where", {}), (gfx::Point{30, 20}));
  const auto text = messages[4].find_data("text/plain", TypeCode::mime);
  ASSERT_TRUE(text.has_value());
  EXPECT_EQ(std::string_view(ngui::details::byte_pointer<char>(text->data()),
                             text->size()),
            "hi");
  EXPECT_TRUE(messages[4].has_data("image/png", TypeCode::mime));
  EXPECT_EQ(messages[5].what, msg_drop_complete);
  EXPECT_EQ(drop_effect, static_cast<DWORD>(DROPEFFECT_COPY));
  EXPECT_EQ(messages[6].what, msg_drop_begin);
  EXPECT_EQ(messages[7].what, msg_drop_position);
  EXPECT_EQ(messages[8].what, msg_drop_complete);
  EXPECT_FALSE(messages[8].has_data("text/plain"));
  for (const Message& message : messages) {
    EXPECT_TRUE(message.has_int64("when"));
  }
}

}  // namespace
