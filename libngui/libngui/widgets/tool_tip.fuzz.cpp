/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/widgets/tool_tip.hpp>

#include "fuzz_target.hpp"
#include <libngui/interface_defs.hpp>
#include <libngui/view.hpp>
#include <libngui/window.hpp>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>

namespace {

using namespace ngui;

// The bytes of a fuzz input, taken one after the other; zeros at the end.
class Bytes {
 public:
  explicit Bytes(std::span<const std::uint8_t> data) : data_(data) {}

  [[nodiscard]] bool at_end() const { return next_ >= data_.size(); }

  std::uint8_t next() { return next_ < data_.size() ? data_[next_++] : 0; }

  std::uint16_t next16() {
    const std::uint16_t high = next();
    return static_cast<std::uint16_t>((high << 8) | next());
  }

 private:
  std::span<const std::uint8_t> data_;
  std::size_t next_ = 0;
};

// A tooltip whose content has a size that can change.
class SizedToolTip : public widgets::ToolTip {
 public:
  SizedToolTip()
      : widgets::ToolTip(std::make_unique<View>(
            gfx::Rect{0, 0, 10, 10}, "content", ResizingMode{}, ViewFlags{})) {}

  void resize(float width, float height) {
    view()->set_explicit_min_size({width, height});
    view()->set_explicit_preferred_size({width, height});
    view()->set_explicit_max_size({width, height});
    content_changed();
  }
};

// A size of 0 to 2999.75 pixels in quarters; a large one sometimes, wider
// than the screen.
float size_from(std::uint16_t value) {
  if (value >= 0xff00) {
    return 70000.0F + static_cast<float>(value & 0xff);
  }
  return static_cast<float>(value % 12000) / 4.0F;
}

}  // namespace

LIBNGUI_FUZZ_TARGET(ToolTip) {
  // What is tested: A tooltip of a view in a window without a platform
  // (one screen of 65536 × 65536): its content sized, aligned (every
  // horizontal and vertical alignment), at a distance from the mouse and
  // sticky or not as the bytes say; then shown at mouse positions all
  // over the screen, resized and shown again, in any order.
  // Success criteria: No crash or sanitizer report. While shown, the
  // tooltip is one popup of the window, a pixel of border around its
  // content; the content lies on the screen, at least 2 pixels inside its
  // edges (Haiku's ResetWindowFrame()), and is never of negative size.
  // Why it matters: Tooltips are placed from the mouse, the screen and
  // sizes and distances applications choose; Haiku's algorithm moves and
  // cuts them, and a tooltip off the screen cannot be read.
  //
  Bytes bytes(data);
  Window window({0, 0, 400, 300}, "fuzz");
  View* view = window.add_child(std::make_unique<View>(
      gfx::Rect{0, 0, 400, 300}, "view", ResizingMode{}, ViewFlags{}));
  // The size in two steps: the order of a call's arguments is unspecified.
  const auto resize = [&](SizedToolTip& sized) {
    const float width = size_from(bytes.next16());
    const float height = size_from(bytes.next16());
    sized.resize(width, height);
  };
  auto tip = std::make_shared<SizedToolTip>();
  resize(*tip);
  tip->set_mouse_relative_location({static_cast<float>(bytes.next() % 64),
                                    static_cast<float>(bytes.next() % 64)});
  const std::uint8_t alignment = bytes.next();
  tip->set_alignment(
      {.horizontal = static_cast<layout::HorizontalAlignment>(alignment % 5),
       .vertical =
           static_cast<layout::VerticalAlignment>((alignment / 5) % 5)});
  tip->set_sticky((bytes.next() & 1) != 0);
  view->set_tool_tip(tip);

  const auto check = [&] {
    LIBNGUI_FUZZ_CHECK(window.count_popups() <= 1);
    if (window.count_popups() == 0) {
      return;
    }
    const gfx::Rect frame = window.popup_at(0)->frame();
    LIBNGUI_FUZZ_CHECK(std::isfinite(frame.x0) && std::isfinite(frame.y0) &&
                       std::isfinite(frame.x1) && std::isfinite(frame.y1));
    // the content, inside the border
    const gfx::Rect content{frame.x0 + 1, frame.y0 + 1, frame.x1 - 1,
                            frame.y1 - 1};
    LIBNGUI_FUZZ_CHECK(content.x1 >= content.x0 && content.y1 >= content.y0);
    LIBNGUI_FUZZ_CHECK(content.x0 >= 2 && content.y0 >= 2);
    LIBNGUI_FUZZ_CHECK(content.x1 <= 65534 && content.y1 <= 65534);
  };

  while (!bytes.at_end()) {
    switch (bytes.next() % 4) {
      case 0:
      case 1: {
        // the mouse at a place on the screen: the window moves there
        const auto x = static_cast<float>(bytes.next16());
        const auto y = static_cast<float>(bytes.next16());
        window.move_to({x, y});
        view->show_tool_tip(tip);
        break;
      }
      case 2:
        resize(*tip);
        break;
      case 3:
        view->hide_tool_tip();
        break;
      default:
        break;
    }
    check();
  }
}
