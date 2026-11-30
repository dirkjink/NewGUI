/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once


// Messages between a view and its window that applications do not see.


#include <cstdint>

#include <ngui/Message.h>


namespace ngui::detail {


// BView::DelayedInvalidate(): the view is invalidated when it arrives; the
// window takes it before the view's MessageReceived().
inline constexpr std::uint32_t kDelayedInvalidate = FourCharCode("_DIV");


} // namespace ngui::detail
