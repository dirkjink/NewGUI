/*
 * Copyright 2006-2013, Ingo Weinhold, ingo_weinhold@gmx.de.
 * Copyright 2014 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/LayoutUtils.cpp and Alignment.cpp
 * (commit b1d497bb69). NewGUI counts sizes in pixels (see LayoutUtils.h), so
 * the "+ 1" and "- 1" of AddDistances() and SubtractDistances() are gone;
 * the rectangle functions use the half-open gfx::Rect, whose width is the
 * pixel count, with Haiku's formulas. The layout tree dump is not ported.
 *
 * Authors (Haiku):
 *      John Scipione, jscipione@gmail.com
 *      Ingo Weinhold, ingo_weinhold@gmx.de
 */

#include <libngui/layout/layout_utils.hpp>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <format>
#include <string>
#include <string_view>
#include <typeinfo>
#if __has_include(<cxxabi.h>)
#include <cxxabi.h>
#endif

#include <libngui/layout/layout.hpp>
#include <libngui/layout/layout_item.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>

#include <libngui/layout/private/view_layout_item.hpp>

namespace ngui {

// AddSizesInt32
int32 BLayoutUtils::AddSizesInt32(int32 a, int32 b) {
  if (a >= (int32)kSizeUnlimited - b) {
    return (int32)kSizeUnlimited;
  }
  return a + b;
}

// AddSizesInt32
int32 BLayoutUtils::AddSizesInt32(int32 a, int32 b, int32 c) {
  return AddSizesInt32(AddSizesInt32(a, b), c);
}

// AddDistances
float BLayoutUtils::AddDistances(float a, float b) {
  float sum = a + b;
  if (sum >= kSizeUnlimited) {
    return kSizeUnlimited;
  }

  return sum;
}

// AddDistances
float BLayoutUtils::AddDistances(float a, float b, float c) {
  return AddDistances(AddDistances(a, b), c);
}

// SubtractSizesInt32
int32 BLayoutUtils::SubtractSizesInt32(int32 a, int32 b) {
  if (a < b) {
    return 0;
  }
  return a - b;
}

// SubtractDistances
float BLayoutUtils::SubtractDistances(float a, float b) {
  if (a < b) {
    return 0;
  }
  return a - b;
}

// FixSizeConstraints
void BLayoutUtils::FixSizeConstraints(float& min, float& max,
                                      float& preferred) {
  if (max < min) {
    max = min;
  }
  if (preferred < min) {
    preferred = min;
  } else if (preferred > max) {
    preferred = max;
  }
}

// FixSizeConstraints
void BLayoutUtils::FixSizeConstraints(gfx::Size& min, gfx::Size& max,
                                      gfx::Size& preferred) {
  FixSizeConstraints(min.w, max.w, preferred.w);
  FixSizeConstraints(min.h, max.h, preferred.h);
}

// IsSet
bool BLayoutUtils::IsSet(float size) { return size != kSizeUnset; }

// ComposeSize
gfx::Size BLayoutUtils::ComposeSize(gfx::Size size, gfx::Size layoutSize) {
  if (!IsSet(size.w)) {
    size.w = layoutSize.w;
  }
  if (!IsSet(size.h)) {
    size.h = layoutSize.h;
  }

  return size;
}

// ComposeAlignment
BAlignment BLayoutUtils::ComposeAlignment(BAlignment alignment,
                                          BAlignment layoutAlignment) {
  if (alignment.horizontal == BHorizontalAlignment::Unset) {
    alignment.horizontal = layoutAlignment.horizontal;
  }
  if (alignment.vertical == BVerticalAlignment::Unset) {
    alignment.vertical = layoutAlignment.vertical;
  }

  return alignment;
}

// RelativeHorizontal
float BLayoutUtils::RelativeHorizontal(BAlignment alignment) {
  return alignment.RelativeHorizontal();
}

// RelativeVertical
float BLayoutUtils::RelativeVertical(BAlignment alignment) {
  return alignment.RelativeVertical();
}

// Ported from Haiku: src/kits/interface/Alignment.cpp (commit b1d497bb69),
// which returned the enum's value for unset and full width.
float BAlignment::RelativeHorizontal() const {
  switch (horizontal) {
    case BHorizontalAlignment::Left:
      return 0;
    case BHorizontalAlignment::Right:
      return 1;
    case BHorizontalAlignment::Center:
      return 0.5f;
    case BHorizontalAlignment::Unset:
      return -1;
    case BHorizontalAlignment::UseFullWidth:
      return -2;
  }
  return 0;
}

float BAlignment::RelativeVertical() const {
  switch (vertical) {
    case BVerticalAlignment::Top:
      return 0;
    case BVerticalAlignment::Bottom:
      return 1;
    case BVerticalAlignment::Middle:
      return 0.5f;
    case BVerticalAlignment::Unset:
      return -1;
    case BVerticalAlignment::UseFullHeight:
      return -2;
  }
  return 0;
}

// AlignInFrame
// This method restricts the dimensions of the resulting rectangle according
// to the available size specified by maxSize.
gfx::Rect BLayoutUtils::AlignInFrame(gfx::Rect frame, gfx::Size maxSize,
                                     BAlignment alignment) {
  // align according to the given alignment
  if (maxSize.w < frame.Width() &&
      alignment.horizontal != BHorizontalAlignment::UseFullWidth) {
    frame.x0 +=
        std::trunc((frame.Width() - maxSize.w) * RelativeHorizontal(alignment));
    frame.x1 = frame.x0 + maxSize.w;
  }
  if (maxSize.h < frame.Height() &&
      alignment.vertical != BVerticalAlignment::UseFullHeight) {
    frame.y0 +=
        std::trunc((frame.Height() - maxSize.h) * RelativeVertical(alignment));
    frame.y1 = frame.y0 + maxSize.h;
  }

  return frame;
}

// AlignInFrame
void BLayoutUtils::AlignInFrame(BView* view, gfx::Rect frame) {
  gfx::Size maxSize = view->MaxSize();
  BAlignment alignment = view->LayoutAlignment();
  if (view->HasHeightForWidth()) {
    // The view has height for width, so we do the horizontal alignment
    // ourselves and restrict the height max constraint respectively.
    if (maxSize.w < frame.Width() &&
        alignment.horizontal != BHorizontalAlignment::UseFullWidth) {
      const float offset = std::floor((frame.Width() - maxSize.w) *
                                      RelativeHorizontal(alignment));
      frame.x0 += offset;
      frame.x1 = frame.x0 + maxSize.w;
    }
    alignment.horizontal = BHorizontalAlignment::UseFullWidth;
    float minHeight;
    float maxHeight;
    float preferredHeight;
    view->GetHeightForWidth(frame.Width(), &minHeight, &maxHeight,
                            &preferredHeight);
    frame.y1 = frame.y0 + std::max(frame.Height(), minHeight);
    maxSize.h = minHeight;
  }
  frame = AlignInFrame(frame, maxSize, alignment);
  view->MoveTo(frame.LeftTop());
  view->ResizeTo(frame.Width(), frame.Height());
}

// AlignOnRect
// This method, unlike AlignInFrame(), provides the possibility to return
// a rectangle with dimensions greater than the available size.
gfx::Rect BLayoutUtils::AlignOnRect(gfx::Rect rect, gfx::Size size,
                                    BAlignment alignment) {
  rect.x0 +=
      std::trunc((rect.Width() - size.w) * RelativeHorizontal(alignment));
  rect.y0 += std::trunc((rect.Height() - size.h) * RelativeVertical(alignment));
  rect.x1 = rect.x0 + size.w;
  rect.y1 = rect.y0 + size.h;

  return rect;
}

/*! Offsets a rectangle's location so that it lies fully in a given rectangular
    frame.

    If the rectangle is too wide/high to fully fit in the frame, its left/top
    edge is offset to 0. The rect's size always remains unchanged.
*/
gfx::Rect BLayoutUtils::MoveIntoFrame(gfx::Rect rect, gfx::Size frameSize) {
  gfx::Point leftTop = rect.LeftTop();

  // enforce horizontal limits; favor left edge
  if (rect.x1 > frameSize.w) {
    leftTop.x -= rect.x1 - frameSize.w;
  }
  if (leftTop.x < 0) {
    leftTop.x = 0;
  }

  // enforce vertical limits; favor top edge
  if (rect.y1 > frameSize.h) {
    leftTop.y -= rect.y1 - frameSize.h;
  }
  if (leftTop.y < 0) {
    leftTop.y = 0;
  }

  return {leftTop.x, leftTop.y, leftTop.x + rect.Width(),
          leftTop.y + rect.Height()};
}

// ComposeSpacing
// Haiku's BControlLook::ComposeSpacing() (src/kits/interface/ControlLook.cpp),
// with the look and the font given instead of be_control_look.
float BLayoutUtils::ComposeSpacing(float spacing, const ControlLook& look,
                                   const text::TextSystem& text) {
  // NewGUI: only the constants are converted to int; NaN and huge values
  // stay as they are (the conversion is undefined for them)
  if (!(spacing >= kUseBorderSpacing && spacing <= kUseDefaultSpacing)) {
    return spacing;
  }

  switch ((int)spacing) {
    case (int)kUseDefaultSpacing:
    case (int)kUseItemSpacing:
      return look.DefaultItemSpacing(text);
    case (int)kUseHalfItemSpacing:
      return std::ceil(look.DefaultItemSpacing(text) * 0.5f);
    case (int)kUseWindowSpacing:
      return look.DefaultItemSpacing(text);
    case (int)kUseSmallSpacing:
      return std::ceil(look.DefaultItemSpacing(text) * 0.7f);
    case (int)kUseCornerSpacing:
      return std::ceil(look.DefaultItemSpacing(text) * 1.272f);
    case (int)kUseBigSpacing:
      return std::ceil(look.DefaultItemSpacing(text) * 1.8f);

    case (int)kUseBorderSpacing:
      return std::max(1.0f, std::floor(look.DefaultItemSpacing(text) / 11.0f));

    default:
      break;
  }

  return spacing;
}

// ComposeSpacing
float BLayoutUtils::ComposeSpacing(float spacing) {
  // only the constants need a look (NewGUI: NaN neither)
  if (!(spacing >= kUseBorderSpacing && spacing <= kUseDefaultSpacing)) {
    return spacing;
  }

  return ComposeSpacing(spacing, *LookRegistry::DefaultLook(),
                        text::TextSystem::get_default());
}

// #pragma mark - debugging

namespace {

// The class of \a object, readable where the compiler allows (Haiku's
// class_name()).
template <typename T>
std::string ClassName(const T& object) {
  const char* name = typeid(object).name();
#if __has_include(<cxxabi.h>)
  int status = 0;
  char* demangled = abi::__cxa_demangle(name, nullptr, nullptr, &status);
  if (status == 0 && demangled != nullptr) {
    std::string result = demangled;
    std::free(demangled);
    return result;
  }
#endif
  // MSVC: "class ngui::BView"
  std::string result = name;
  for (const std::string_view prefix : {"class ", "struct "}) {
    if (result.starts_with(prefix)) {
      return result.substr(prefix.size());
    }
  }
  return result;
}

std::string Sizes(const std::string& indent, gfx::Rect frame, gfx::Size min,
                  gfx::Size max, gfx::Size preferred) {
  return std::format(
      "{0}  frame: ({1:f}, {2:f}, {3:f}, {4:f})\n"
      "{0}  min:   ({5:f}, {6:f})\n"
      "{0}  max:   ({7:f}, {8:f})\n"
      "{0}  pref:  ({9:f}, {10:f})\n",
      indent, frame.x0, frame.y0, frame.x1, frame.y1, min.w, min.h, max.w,
      max.h, preferred.w, preferred.h);
}

void DumpItem(BLayoutItem* item, int level, bool isViewLayout,
              std::string& output);

void DumpView(BView* view, int level, std::string& output) {
  const std::string indent(static_cast<std::size_t>(level) * 4, ' ');
  if (view == nullptr) {
    output += indent + "<null view>\n";
    return;
  }

  output += std::format("{}view {} ({} {}):\n", indent,
                        static_cast<const void*>(view), ClassName(*view),
                        view->Name());
  output += Sizes(indent, view->Frame(), view->MinSize(), view->MaxSize(),
                  view->PreferredSize());

  if (BLayout* layout = view->GetLayout()) {
    DumpItem(layout, level, true, output);
    return;
  }

  for (int32 i = 0; i < view->CountChildren(); i++) {
    output += indent + "    ---\n";
    DumpView(view->ChildAt(i), level + 1, output);
  }
}

void DumpItem(BLayoutItem* item, int level, bool isViewLayout,
              std::string& output) {
  if (auto* viewItem = dynamic_cast<BViewLayoutItem*>(item)) {
    DumpView(viewItem->View(), level, output);
    return;
  }

  const std::string indent(static_cast<std::size_t>(level) * 4, ' ');
  if (item == nullptr) {
    output += indent + "<null item>\n";
    return;
  }

  auto* layout = dynamic_cast<BLayout*>(item);
  if (isViewLayout) {
    output += std::format("{}  [layout {} ({})]\n", indent,
                          static_cast<const void*>(layout), ClassName(*layout));
  } else {
    output += std::format("{}item {} ({}):\n", indent,
                          static_cast<const void*>(item), ClassName(*item));
  }
  output += Sizes(indent, item->Frame(), item->MinSize(), item->MaxSize(),
                  item->PreferredSize());

  if (layout == nullptr) {
    return;
  }

  for (int32 i = 0; i < layout->CountItems(); i++) {
    output += indent + "    ---\n";
    DumpItem(layout->ItemAt(i), level + 1, false, output);
  }
}

}  // namespace

/* static*/ std::string BLayoutUtils::GetLayoutTreeDump(BView* view) {
  std::string result;
  DumpView(view, 0, result);
  return result;
}

/* static*/ std::string BLayoutUtils::GetLayoutTreeDump(BLayoutItem* item) {
  std::string result;
  DumpItem(item, 0, false, result);
  return result;
}

}  // namespace ngui
