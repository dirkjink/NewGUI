/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once


#include <cstdint>
#include <filesystem>


namespace ngui::detail {


/*!	The running executable, empty if unknown. */
std::filesystem::path ExecutablePath();

/*!	The id of this process. */
std::int64_t ProcessId();


} // namespace ngui::detail
