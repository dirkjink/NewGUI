/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/*! The smaller of \a a and \a b, as in Haiku; port phase only. */
#define min_c(a, b) ((a) > (b) ? (b) : (a))

/*! The larger of \a a and \a b, as in Haiku; port phase only. */
#define max_c(a, b) ((a) > (b) ? (a) : (b))
