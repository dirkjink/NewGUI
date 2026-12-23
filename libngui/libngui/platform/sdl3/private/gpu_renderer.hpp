/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// Phase G: what renders the windows on the GPU, one for all of them.

#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/glyph_run.hpp>

#include <atomic>
#include <memory>
#include <string_view>
#include <unordered_set>

namespace ngui::platform::details {

class GpuRenderer {
 public:
  // Whether new windows render on the GPU (NGUI_RENDERER=gpu,
  // SdlPlatform::set_gpu_rendering()); from any thread.
  bool wanted() const { return wanted_; }
  void set_wanted(bool wanted) { wanted_ = wanted; }

  // The backend with GPU surfaces, made on first use, or nullptr; on the main
  // thread, as the two below.
  gfx::extension::Backend* backend();
  // Hands the fonts of the text system to the backend, those it does not
  // have yet; with a backend.
  void add_fonts();
  // Says once on stderr that windows are drawn on the CPU, and \a reason.
  void warn_once(std::string_view reason);

 private:
  std::atomic<bool> wanted_ = false;
  // the main thread's
  std::unique_ptr<gfx::extension::Backend> backend_;
  bool tried_ = false;
  std::unordered_set<gfx::FontId> fonts_;
  bool warned_ = false;
};

}  // namespace ngui::platform::details
