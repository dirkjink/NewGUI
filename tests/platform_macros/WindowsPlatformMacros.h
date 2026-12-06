/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once


// windows.h as a program includes it before NewGUI, without
// WIN32_LEAN_AND_MEAN and NOMINMAX: min() and max() are macros then, and so
// are the names with an A and a W variant (CreateWindow, SendMessage ...).
#include <windows.h>
