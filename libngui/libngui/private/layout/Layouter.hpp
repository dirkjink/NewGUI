/*
 * Copyright 2006, Haiku Inc.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/layouter/Layouter.h (commit
 * b1d497bb69). Internal to the layout engine (module G10).
 *
 * NewGUI: sizes are pixel counts (ngui/LayoutUtils.h); the layouters
 * return unique_ptr instead of raw pointers and take the layout info by
 * reference.
 */
#pragma once


#include <memory>

#include <libngui/SupportDefs.hpp>


namespace ngui::layout {


// The result of Layouter::Layout(): where each element lies along one axis.
class LayoutInfo {
public:
								LayoutInfo();
	virtual						~LayoutInfo();

	virtual	float				ElementLocation(int32 element) = 0;
	virtual	float				ElementSize(int32 element) = 0;
	virtual	float				ElementRangeSize(int32 position, int32 length);
};


// Distributes a size along one axis over elements with constraints on
// single elements or ranges of them (min, max, preferred) and weights.
class Layouter {
public:
								Layouter();
	virtual						~Layouter();

	virtual	void				AddConstraints(int32 element, int32 length,
									float min, float max, float preferred) = 0;
	virtual	void				SetWeight(int32 element, float weight) = 0;

	virtual	float				MinSize() = 0;
	virtual	float				MaxSize() = 0;
	virtual	float				PreferredSize() = 0;

	virtual	std::unique_ptr<LayoutInfo> CreateLayoutInfo() = 0;

	virtual	void				Layout(LayoutInfo& layoutInfo, float size) = 0;

	virtual	std::unique_ptr<Layouter> CloneLayouter() = 0;
};


// NewGUI: a size as the layouters count it, whole pixels from 0 to
// kSizeUnlimited. Larger sizes (FLT_MAX meant as "no limit") count as
// kSizeUnlimited, negative ones as 0, NaN as notANumber; Haiku cast to
// int32, which is undefined from 2^31 on.
int32 LayouterSize(float size, int32 notANumber = 0);

// NewGUI: a spacing as the layouters count it, whole pixels from
// -kSizeUnlimited to kSizeUnlimited (negative spacing overlaps the elements,
// as in Haiku); NaN counts as 0.
int32 LayouterSpacing(float spacing);

// NewGUI: a weight as the layouters use it, 0 or more: negative weights and
// NaN count as 0, infinity as the largest float. Haiku converted infinite
// and NaN weights to integers (undefined).
float LayouterWeight(float weight);


// NewGUI: how often a layout's DoLayout() lays out anew when frame hooks of
// its items keep adding or removing items.
inline constexpr int32 kMaxLayoutPasses = 3;


} // namespace ngui::layout
