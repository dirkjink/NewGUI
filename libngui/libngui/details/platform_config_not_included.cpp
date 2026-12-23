/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// Part of no library: the input of the test
// libngui.details.platform_config.not-included, which passes only if this
// file does not compile. It reads a flag without the header, the mistake that
// an #ifdef or a flag defined as 0 or 1 would let pass.
#if LIBNGUI_IS(OS_LINUX)
int main() { return 0; }
#endif
