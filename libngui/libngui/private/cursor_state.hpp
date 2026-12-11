/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <mutex>
#include <optional>

#include <libngui/platform/extension/platform.hpp>

namespace ngui::detail {

// The mouse cursor of the process (Haiku's ServerApp: its application
// cursor, the cursor of the view under the mouse, the hide level and the
// obscured state). Shows the result on platform::extension::current(), only
// when it changes. Thread-safe.
class CursorState {
 public:
  static CursorState& Default();

  void SetAppCursor(const platform::extension::CursorSpec& cursor);
  // The cursor of the view under the mouse; std::nullopt for none
  // (the application cursor is shown).
  void SetViewCursor(
      const std::optional<platform::extension::CursorSpec>& cursor);
  void Hide();
  void Show();
  void Obscure();
  // The mouse moved: an obscured cursor shows again.
  void MouseMoved();
  bool IsHidden() const;
  // platform::extension::current() changed: the cursor is shown on the new one
  // (a new platform may have the old one's address).
  void PlatformChanged();

  platform::extension::CursorSpec Shown() const;
  bool IsVisible() const;

 private:
  void _Apply();

  mutable std::mutex fLock;
  platform::extension::CursorSpec fApp;
  std::optional<platform::extension::CursorSpec> fView;
  int fHideLevel = 0;
  bool fObscured = false;
  // what the platform shows
  platform::extension::Platform* fShownOn = nullptr;
  std::optional<platform::extension::CursorSpec> fShown;
  std::optional<bool> fVisible;
};

}  // namespace ngui::detail
