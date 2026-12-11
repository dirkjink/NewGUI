/*
 * Copyright 2004 DarkWyrm <darkwyrm@earthlink.net>
 * Copyright 2013 FeemanLou
 * Copyright 2014-2015 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/AbstractSpinner.cpp (commit
 * b1d497bb69), without archiving. NewGUI: half-open rectangles and pixel
 * counts (Haiku's sizes plus 1); the buttons and the text field are owned
 * children; drawing through the look of the view; strings measured with
 * the plain font of the text system; the scripting properties Haiku lists
 * are answered (Haiku answered only BControl's), "Message" left out.
 *
 * Authors (Haiku):
 *      DarkWyrm, darkwyrm@earthlink.net
 *      FeemanLou
 *      John Scipione, jscipione@gmail.com
 */

#include <libngui/widgets/abstract_spinner.hpp>

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/abstract_layout_item.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/message_runner.hpp>
#include <libngui/messenger.hpp>
#include <libngui/property_info.hpp>
#include <libngui/text/font.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/widgets/text_view.hpp>
#include <libngui/window.hpp>

#include <libngui/compat/private/interface_defs.hpp>
#include <libngui/private/scripting_support.hpp>
#include <libngui/private/view_text.hpp>

namespace ngui {

namespace {

// Haiku's margin of the text field's frame around its text view, which
// the buttons keep from the spinner's edges and sizes them by.
constexpr float kFrameMargin = 2.0f;

// NewGUI: how far the text view lies inside the frame the look draws
// around it, as in a text control (ControlLook::text_control_insets(), 18.13;
// Haiku's kFrameMargin by default).
look::Insets MarginOf(const look::ControlLook& look) {
  return look.text_control_insets(text::TextSystem::get_default());
}

// Where a layout item has not been placed yet.
constexpr gfx::Rect kNoFrame = {0, 0, -1, -1};

// A button's repetition while it stays pressed (Haiku: 'rept' every 200 ms).
constexpr std::uint32_t kMsgRepeat = FourCharCode("rept");
constexpr Clock::Time kRepeatRate = std::chrono::milliseconds(200);

bool IsValidFrame(const gfx::Rect& frame) {
  return frame.x1 >= frame.x0 && frame.y1 >= frame.y0;
}

// Ported from Haiku's sProperties ("Message" left out, see the header).
const std::vector<BPropertyInfoEntry> kSpinnerProperties = {
    {"Align",
     {kGetProperty, kSetProperty},
     {kDirectSpecifier},
     "The alignment of the spinner label.",
     0,
     {BTypeCode::Int32}},
    {"ButtonStyle",
     {kGetProperty, kSetProperty},
     {kDirectSpecifier},
     "The style of the spinner buttons.",
     0,
     {BTypeCode::Int32}},
    {"Divider",
     {kGetProperty, kSetProperty},
     {kDirectSpecifier},
     "The divider position of the spinner.",
     0,
     {BTypeCode::Float}},
};

enum class SpinnerDirection : std::uint8_t { Increment, Decrement };

}  // namespace

// #pragma mark - Button

// Haiku's SpinnerButton.
class BAbstractSpinner::Button : public BView {
 public:
  Button(gfx::Rect frame, std::string_view name, SpinnerDirection direction)
      : BView(frame, name,
              BResizingMode{BHorizontalFollow::Right, BVerticalFollow::Top},
              BViewFlag::WillDraw),
        fSpinnerDirection(direction) {}

  void AttachedToWindow() override {
    fParent = static_cast<BAbstractSpinner*>(Parent());
    AdoptSystemColors();
    BView::AttachedToWindow();
  }

  void DetachedFromWindow() override {
    fParent = nullptr;
    fRepeater.reset();
    BView::DetachedFromWindow();
  }

  void Draw(look::DrawContext& context) override {
    gfx::Rect rect(Bounds());
    if (rect.is_empty()) {
      return;
    }

    // NewGUI: a look's stepper, up above down (18.14)
    const look::ControlLook& stepperLook = Look();
    if (stepperLook.has_stepper()) {
      look::ControlStateFlags flags = look::ControlState::is_control;
      if (fIsMouseDown) {
        flags |= look::ControlState::activated;
      }
      if (!fIsEnabled) {
        flags |= look::ControlState::disabled;
      }
      const gfx::Color base = ViewColor().value_or(
          context.palette.get(look::ColorRole::control_background));
      stepperLook.draw_stepper_button(
          context, rect, base, flags,
          fSpinnerDirection == SpinnerDirection::Increment
              ? look::ArrowDirection::up
              : look::ArrowDirection::down);
      return;
    }

    float frameTint = fIsEnabled ? look::darken1_tint : look::no_tint;

    float fgTint;
    if (!fIsEnabled) {
      fgTint = look::darken1_tint;
    } else if (fIsMouseDown) {
      fgTint = look::darken_max_tint;
    } else {
      fgTint = 1.777f;  // 216 --> 48.2 (48)
    }

    float bgTint;
    if (fIsEnabled && fIsMouseOver) {
      bgTint = look::darken1_tint;
    } else {
      bgTint = look::no_tint;
    }

    const gfx::Color bgColor = ViewColor().value_or(
        context.palette.get(look::ColorRole::control_background));
    if (bgColor.r + bgColor.g + bgColor.b <= 128.0f / 255 * 3) {
      // if dark background make the tint lighter
      frameTint = 2.0f - frameTint;
      fgTint = 2.0f - fgTint;
      bgTint = 2.0f - bgTint;
    }

    look::BorderFlags borders = look::Border::top | look::Border::bottom;
    if (fSpinnerDirection == SpinnerDirection::Increment) {
      borders |= look::Border::right;
    } else {
      borders |= look::Border::left;
    }

    look::ControlStateFlags flags;
    if (fIsMouseDown) {
      flags |= look::ControlState::activated;
    }
    if (!fIsEnabled) {
      flags |= look::ControlState::disabled;
    }

    // set buttons flags for control look
    flags |= look::ControlState::is_control;

    // draw the button
    const look::ControlLook& look = Look();
    look.draw_button_frame(context, rect, look::tint_color(bgColor, frameTint),
                           bgColor, flags, borders);
    look.draw_button_background(
        context, rect, look::tint_color(bgColor, bgTint), flags, borders);

    const BSpinnerButtonStyle style = fParent != nullptr
                                          ? fParent->ButtonStyle()
                                          : BSpinnerButtonStyle::PlusMinus;
    switch (style) {
      case BSpinnerButtonStyle::HorizontalArrows: {
        const look::ArrowDirection arrowDirection =
            fSpinnerDirection == SpinnerDirection::Increment
                ? look::ArrowDirection::right
                : look::ArrowDirection::left;

        rect.inset_by(0.0f, 1.0f);
        look.draw_arrow_shape(context, rect, bgColor, arrowDirection, {},
                              fgTint);
        break;
      }

      case BSpinnerButtonStyle::VerticalArrows: {
        const look::ArrowDirection arrowDirection =
            fSpinnerDirection == SpinnerDirection::Increment
                ? look::ArrowDirection::up
                : look::ArrowDirection::down;

        rect.inset_by(0.0f, 1.0f);
        look.draw_arrow_shape(context, rect, bgColor, arrowDirection, {},
                              fgTint);
        break;
      }

      default:
      case BSpinnerButtonStyle::PlusMinus: {
        // NewGUI: the plain font's size; the lines in the control
        // text color (Haiku's high color)
        const float inset = std::floor(text::Font::plain().size() / 4);
        rect.inset_by(inset, inset);
        // Haiku's inclusive width and height: one less
        if (static_cast<int>(rect.width() - 1) % 2 != 0) {
          rect.x1 -= 1;
        }
        if (static_cast<int>(rect.height() - 1) % 2 != 0) {
          rect.y1 -= 1;
        }

        // draw the +/-
        const gfx::Paint paint{
            .color = context.palette.get(look::ColorRole::control_text)};
        const float halfHeight = std::floor((rect.height() - 1) / 2);
        context.canvas.fill_rect(
            {rect.x0, rect.y0 + halfHeight, rect.x1, rect.y0 + halfHeight + 1},
            paint);
        if (fSpinnerDirection == SpinnerDirection::Increment) {
          const float halfWidth = std::floor((rect.width() - 1) / 2);
          context.canvas.fill_rect({rect.x0 + halfWidth, rect.y0 + 1,
                                    rect.x0 + halfWidth + 1, rect.y1 - 1},
                                   paint);
        }
      }
    }
  }

  void AdoptSystemColors() {
    SetViewUIColor(look::ColorRole::control_background);
  }

  void MouseDown(gfx::Point where) override {
    if (fIsEnabled && fParent != nullptr) {
      fIsMouseDown = true;
      fSpinnerDirection == SpinnerDirection::Increment ? fParent->Increment()
                                                       : fParent->Decrement();
      Invalidate();
      SetMouseEventMask(BEventMask::Pointer);
      fRepeater = std::make_unique<BMessageRunner>(
          BMessenger(this), BMessage(kMsgRepeat), kRepeatRate);
    }

    BView::MouseDown(where);
  }

  void MouseMoved(gfx::Point where, BMouseTransit transit,
                  const BMessage* message) override {
    switch (transit) {
      case BMouseTransit::Entered:
      case BMouseTransit::Inside: {
        // NewGUI: the buttons of the message being handled (Haiku:
        // GetMouse())
        int32 buttons = 0;
        if (Window() != nullptr && Window()->CurrentMessage() != nullptr) {
          buttons = Window()->CurrentMessage()->GetInt32("buttons", 0);
        }
        const bool over = Bounds().contains(where) && buttons == 0;
        if (over != fIsMouseOver) {
          fIsMouseOver = over;
          Invalidate();
        }
        break;
      }

      case BMouseTransit::Exited:
      case BMouseTransit::Outside:
        fIsMouseOver = false;
        MouseUp({Bounds().x0, Bounds().y0});
        break;
    }

    BView::MouseMoved(where, transit, message);
  }

  void MouseUp(gfx::Point where) override {
    fIsMouseDown = false;
    fRepeater.reset();
    Invalidate();

    BView::MouseUp(where);
  }

  void MessageReceived(BMessage* message) override {
    switch (message->what) {
      case kMsgRepeat: {
        if (fIsMouseDown && fRepeater != nullptr && fParent != nullptr) {
          fSpinnerDirection == SpinnerDirection::Increment
              ? fParent->Increment()
              : fParent->Decrement();
        }

        break;
      }

      default:
        BView::MessageReceived(message);
    }
  }

  bool IsEnabled() const { return fIsEnabled; }

  void SetEnabled(bool enable) { fIsEnabled = enable; }

  void GetAccessibleInfo(accessibility::AccessibleInfo* info) const override {
    // NewGUI: the spinner offers the steps; its buttons are not exposed
    BView::GetAccessibleInfo(info);
    if (info != nullptr) {
      info->role = accessibility::AccessibleRole::none;
    }
  }

 private:
  SpinnerDirection fSpinnerDirection;
  BAbstractSpinner* fParent = nullptr;
  bool fIsEnabled = true;
  bool fIsMouseDown = false;
  bool fIsMouseOver = false;
  std::unique_ptr<BMessageRunner> fRepeater;
};

// #pragma mark - Field

// Haiku's SpinnerTextView.
class BAbstractSpinner::Field : public BTextView {
 public:
  Field(gfx::Rect rect, gfx::Rect textRect)
      : BTextView(rect, "textview", textRect, kFollowAll,
                  BViewFlag::WillDraw | BViewFlag::Navigable) {
    MakeResizable(true);
  }

  void AttachedToWindow() override {
    fParent = static_cast<BAbstractSpinner*>(Parent());
    BTextView::AttachedToWindow();
  }

  void DetachedFromWindow() override {
    fParent = nullptr;
    BTextView::DetachedFromWindow();
  }

  void KeyDown(std::string_view bytes) override {
    if (fParent == nullptr || bytes.empty()) {
      BTextView::KeyDown(bytes);
      return;
    }

    // NewGUI: the modifiers of the message being handled (Haiku:
    // modifiers())
    int32 modifiers = 0;
    if (Window() != nullptr && Window()->CurrentMessage() != nullptr) {
      modifiers = Window()->CurrentMessage()->GetInt32("modifiers", 0);
    }
    const bool control = BModifierFlags::FromRaw(static_cast<uint32>(modifiers))
                             .Has(BModifier::Control);

    switch (bytes[0]) {
      case keys::kEnter:
      case keys::kSpace:
        fParent->SetValueFromText();
        break;

      case keys::kTab:
        fParent->KeyDown(bytes);
        break;

      case keys::kLeftArrow:
        if (fParent->ButtonStyle() == BSpinnerButtonStyle::HorizontalArrows &&
            control) {
          // need to hold down control, otherwise can't move cursor
          fParent->Decrement();
        } else {
          BTextView::KeyDown(bytes);
        }
        break;

      case keys::kUpArrow:
        if (fParent->ButtonStyle() != BSpinnerButtonStyle::HorizontalArrows) {
          fParent->Increment();
        } else {
          BTextView::KeyDown(bytes);
        }
        break;

      case keys::kRightArrow:
        if (fParent->ButtonStyle() == BSpinnerButtonStyle::HorizontalArrows &&
            control) {
          // need to hold down control, otherwise can't move cursor
          fParent->Increment();
        } else {
          BTextView::KeyDown(bytes);
        }
        break;

      case keys::kDownArrow:
        if (fParent->ButtonStyle() != BSpinnerButtonStyle::HorizontalArrows) {
          fParent->Decrement();
        } else {
          BTextView::KeyDown(bytes);
        }
        break;

      default:
        BTextView::KeyDown(bytes);
        break;
    }
  }

  void MakeFocus(bool focus = true) override {
    BTextView::MakeFocus(focus);

    if (fParent == nullptr) {
      return;
    }

    if (focus) {
      SelectAll();
    } else {
      fParent->SetValueFromText();
    }

    // NewGUI: the frame with the focus is the spinner's
    fParent->Invalidate();
  }

  void GetAccessibleInfo(accessibility::AccessibleInfo* info) const override {
    // NewGUI: the spinner is the node, with the text as its value
    BTextView::GetAccessibleInfo(info);
    if (info != nullptr) {
      info->role = accessibility::AccessibleRole::none;
    }
  }

 private:
  BAbstractSpinner* fParent = nullptr;
};

// #pragma mark - LabelLayoutItem

class BAbstractSpinner::LabelLayoutItem : public layout::AbstractLayoutItem {
 public:
  explicit LabelLayoutItem(BAbstractSpinner* parent)
      : fParent(parent), fView(parent) {}

  ~LabelLayoutItem() override {
    if (fParent != nullptr) {
      fParent->fLayoutData.labelLayoutItem = nullptr;
    }
  }

  gfx::Rect FrameInParent() const {
    const gfx::Rect parent = fParent->Frame();
    return {fFrame.x0 - parent.x0, fFrame.y0 - parent.y0, fFrame.x1 - parent.x0,
            fFrame.y1 - parent.y0};
  }

  bool is_visible() override {
    return fParent != nullptr && !fParent->IsHidden();
  }

  void set_visible(bool /* visible*/) override {}

  gfx::Rect frame() override { return fFrame; }

  void set_frame(gfx::Rect frame) override {
    fFrame = frame;
    if (fParent != nullptr) {
      fParent->_UpdateFrame();
    }
  }

  BView* view() override { return fView; }

  gfx::Size base_min_size() override {
    if (fParent == nullptr) {
      return {0, 0};
    }

    fParent->_ValidateLayoutData();

    if (fParent->Label().empty()) {
      return {0, 0};
    }

    // NewGUI: a pixel count
    return {fParent->fLayoutData.labelWidth +
                fParent->Look().default_label_spacing(
                    text::TextSystem::get_default()) +
                1,
            fParent->fLayoutData.labelHeight};
  }

  gfx::Size base_max_size() override { return base_min_size(); }

  gfx::Size base_preferred_size() override { return base_min_size(); }

  BAlignment base_alignment() override {
    return {BHorizontalAlignment::UseFullWidth,
            BVerticalAlignment::UseFullHeight};
  }

  void ParentGone() { fParent = nullptr; }

 private:
  BAbstractSpinner* fParent;
  BView* fView;
  gfx::Rect fFrame = kNoFrame;
};

// #pragma mark - TextViewLayoutItem

class BAbstractSpinner::TextViewLayoutItem : public layout::AbstractLayoutItem {
 public:
  explicit TextViewLayoutItem(BAbstractSpinner* parent)
      : fParent(parent), fView(parent) {
    set_explicit_max_size({layout::size_unlimited, layout::size_unset});
  }

  ~TextViewLayoutItem() override {
    if (fParent != nullptr) {
      fParent->fLayoutData.textViewLayoutItem = nullptr;
    }
  }

  gfx::Rect FrameInParent() const {
    const gfx::Rect parent = fParent->Frame();
    return {fFrame.x0 - parent.x0, fFrame.y0 - parent.y0, fFrame.x1 - parent.x0,
            fFrame.y1 - parent.y0};
  }

  bool is_visible() override {
    return fParent != nullptr && !fParent->IsHidden();
  }

  void set_visible(bool /* visible*/) override {}

  gfx::Rect frame() override { return fFrame; }

  void set_frame(gfx::Rect frame) override {
    fFrame = frame;
    if (fParent != nullptr) {
      fParent->_UpdateFrame();
    }
  }

  BView* view() override { return fView; }

  gfx::Size base_min_size() override {
    if (fParent == nullptr) {
      return {0, 0};
    }

    fParent->_ValidateLayoutData();

    return {fParent->fLayoutData.textViewWidth,
            fParent->fLayoutData.textViewHeight};
  }

  gfx::Size base_max_size() override { return base_min_size(); }

  gfx::Size base_preferred_size() override { return base_min_size(); }

  BAlignment base_alignment() override {
    return {BHorizontalAlignment::UseFullWidth,
            BVerticalAlignment::UseFullHeight};
  }

  void ParentGone() { fParent = nullptr; }

 private:
  BAbstractSpinner* fParent;
  BView* fView;
  gfx::Rect fFrame = kNoFrame;
};

// #pragma mark - BAbstractSpinner

BAbstractSpinner::BAbstractSpinner(gfx::Rect frame, std::string_view name,
                                   std::string_view label,
                                   std::unique_ptr<BMessage> message,
                                   BResizingMode resizingMode, BViewFlags flags)
    : BControl(frame, name, label, std::move(message), resizingMode,
               flags | BViewFlag::WillDraw | BViewFlag::FrameEvents) {
  _InitObject();
}

BAbstractSpinner::BAbstractSpinner(std::string_view name,
                                   std::string_view label,
                                   std::unique_ptr<BMessage> message,
                                   BViewFlags flags)
    : BControl(name, label, std::move(message),
               flags | BViewFlag::WillDraw | BViewFlag::FrameEvents) {
  _InitObject();
}

BAbstractSpinner::~BAbstractSpinner() {
  // NewGUI: the items stay in their layouts until BView's destructor
  // takes them out, but must not reach this spinner any more.
  if (fLayoutData.labelLayoutItem != nullptr) {
    fLayoutData.labelLayoutItem->ParentGone();
  }
  if (fLayoutData.textViewLayoutItem != nullptr) {
    fLayoutData.textViewLayoutItem->ParentGone();
  }
}

std::expected<void, Error> BAbstractSpinner::GetSupportedSuites(
    BMessage* message) {
  if (message == nullptr) {
    return Failure(ErrorCode::InvalidArgument, "no message for the suites");
  }
  if (auto added = message->AddString("suites", "suite/vnd.Haiku-spinner");
      !added) {
    return added;
  }
  if (auto added = message->AddMessage(
          "messages", BPropertyInfo(kSpinnerProperties).ToMessage());
      !added) {
    return added;
  }
  return BControl::GetSupportedSuites(message);
}

BHandler* BAbstractSpinner::ResolveSpecifier(BMessage* message,
                                             std::int32_t index,
                                             const BMessage& specifier,
                                             std::uint32_t form,
                                             std::string_view property) {
  if (BPropertyInfo(kSpinnerProperties)
          .FindMatch(*message, 0, form, property) >= 0) {
    return this;
  }
  return BControl::ResolveSpecifier(message, index, specifier, form, property);
}

void BAbstractSpinner::AttachedToWindow() {
  // NewGUI: BControl::AttachedToWindow() targets the window
  AdoptParentColors();

  _UpdateTextViewColors(IsEnabled());
  fTextView->MakeEditable(IsEnabled());

  BControl::AttachedToWindow();

  // NewGUI: the window's look may have a stepper (18.14, L18)
  InvalidateLayout();
  _LayoutTextView();
}

void BAbstractSpinner::Draw(look::DrawContext& context) {
  _DrawLabel(context);
  _DrawTextView(context);
  // NewGUI: the buttons draw themselves
}

void BAbstractSpinner::FrameResized(float width, float height) {
  BControl::FrameResized(width, height);

  // NewGUI: views are redrawn whole (Haiku invalidated the borders)
  Invalidate();
}

void BAbstractSpinner::ValueChanged() {
  // hook method - does nothing
}

void BAbstractSpinner::MessageReceived(BMessage* message) {
  if (message->what == kColorsUpdated) {
    _UpdateTextViewColors(IsEnabled());
  }

  if ((message->what == kGetProperty || message->what == kSetProperty) &&
      message->HasSpecifiers()) {
    const auto specifier = message->GetCurrentSpecifier();
    if (specifier.has_value()) {
      const bool get = message->what == kGetProperty;
      BMessage reply(kReply);
      std::optional<std::expected<void, Error>> result;
      if (specifier->property == "Align") {
        if (get) {
          result = reply.AddInt32("result", static_cast<int32>(fAlignment));
        } else if (const auto align = message->FindInt32("data")) {
          SetAlignment(static_cast<BHorizontalAlignment>(*align));
          result = std::expected<void, Error>();
        }
      } else if (specifier->property == "ButtonStyle") {
        if (get) {
          result = reply.AddInt32("result", static_cast<int32>(fButtonStyle));
        } else if (const auto style = message->FindInt32("data")) {
          if (*style < 0 ||
              *style > static_cast<int32>(BSpinnerButtonStyle::PlusMinus)) {
            result = Failure(ErrorCode::OutOfRange, "no such button style");
          } else {
            SetButtonStyle(static_cast<BSpinnerButtonStyle>(*style));
            result = std::expected<void, Error>();
          }
        }
      } else if (specifier->property == "Divider") {
        if (get) {
          result = reply.AddFloat("result", fDivider);
        } else if (const auto divider = message->FindFloat("data")) {
          SetDivider(*divider);
          result = std::expected<void, Error>();
        }
      }
      if (result.has_value()) {
        detail::SendScriptingReply(*message, std::move(reply), *result);
        return;
      }
    }
  }

  BControl::MessageReceived(message);
}

void BAbstractSpinner::MakeFocus(bool focus) { fTextView->MakeFocus(focus); }

void BAbstractSpinner::ResizeToPreferred() {
  BControl::ResizeToPreferred();

  if (!Label().empty()) {
    const text::TextSystem& text = text::TextSystem::get_default();
    fDivider = std::ceil(detail::ViewText::Width(_OwnFont(), text, Label())) +
               Look().default_label_spacing(text);
  } else {
    fDivider = 0.0f;
  }

  _LayoutTextView();
}

void BAbstractSpinner::WindowActivated(bool active) {
  BControl::WindowActivated(active);
  // NewGUI: views are redrawn whole
  Invalidate();
}

BHorizontalAlignment BAbstractSpinner::Alignment() const { return fAlignment; }

void BAbstractSpinner::SetAlignment(BHorizontalAlignment align) {
  fAlignment = align;
  // NewGUI: drawn anew (Haiku waited for the next drawing)
  Invalidate();
}

BSpinnerButtonStyle BAbstractSpinner::ButtonStyle() const {
  return fButtonStyle;
}

void BAbstractSpinner::SetButtonStyle(BSpinnerButtonStyle buttonStyle) {
  fButtonStyle = buttonStyle;
  // NewGUI: the buttons drawn anew (Haiku waited for the next drawing)
  fIncrement->Invalidate();
  fDecrement->Invalidate();
}

float BAbstractSpinner::Divider() const { return fDivider; }

void BAbstractSpinner::SetDivider(float position) {
  position = std::round(position);

  const float delta = fDivider - position;
  if (delta == 0.0f) {
    return;
  }

  fDivider = position;

  if (Flags().Has(BViewFlag::SupportsLayout)) {
    // We should never get here, since layout support means, we also
    // layout the divider, and don't use this method at all.
    Relayout();
  } else {
    _LayoutTextView();
    Invalidate();
  }
}

void BAbstractSpinner::SetEnabled(bool enable) {
  if (IsEnabled() == enable) {
    return;
  }

  BControl::SetEnabled(enable);

  fTextView->MakeEditable(enable);
  BViewFlags flags = fTextView->Flags();
  if (enable) {
    flags |= BViewFlag::Navigable;
  } else {
    flags = BViewFlags::FromRaw(flags.Raw() &
                                ~BViewFlags(BViewFlag::Navigable).Raw());
  }
  fTextView->SetFlags(flags);

  _UpdateTextViewColors(enable);
  fTextView->Invalidate();

  _LayoutTextView();
  Invalidate();
}

void BAbstractSpinner::SetLabel(std::string_view label) {
  BControl::SetLabel(label);
  // NewGUI: no UpdateIfNeeded(); the layout data follows the label
  InvalidateLayout();
}

bool BAbstractSpinner::IsDecrementEnabled() const {
  return fDecrement->IsEnabled();
}

void BAbstractSpinner::SetDecrementEnabled(bool enable) {
  if (IsDecrementEnabled() == enable) {
    return;
  }

  fDecrement->SetEnabled(enable);
  fDecrement->Invalidate();
}

bool BAbstractSpinner::IsIncrementEnabled() const {
  return fIncrement->IsEnabled();
}

void BAbstractSpinner::SetIncrementEnabled(bool enable) {
  if (IsIncrementEnabled() == enable) {
    return;
  }

  fIncrement->SetEnabled(enable);
  fIncrement->Invalidate();
}

gfx::Size BAbstractSpinner::MinSize() {
  _ValidateLayoutData();
  return layout::LayoutUtils::compose_size(ExplicitMinSize(), fLayoutData.min);
}

gfx::Size BAbstractSpinner::MaxSize() {
  _ValidateLayoutData();

  gfx::Size max = fLayoutData.min;
  max.w = layout::size_unlimited;

  return layout::LayoutUtils::compose_size(ExplicitMaxSize(), max);
}

gfx::Size BAbstractSpinner::PreferredSize() {
  _ValidateLayoutData();
  return layout::LayoutUtils::compose_size(ExplicitPreferredSize(),
                                           fLayoutData.min);
}

BAlignment BAbstractSpinner::LayoutAlignment() {
  _ValidateLayoutData();
  return layout::LayoutUtils::compose_alignment(
      ExplicitAlignment(),
      {BHorizontalAlignment::Left, BVerticalAlignment::Middle});
}

std::unique_ptr<layout::LayoutItem> BAbstractSpinner::CreateLabelLayoutItem() {
  if (fLayoutData.labelLayoutItem != nullptr) {
    return nullptr;
  }

  auto item = std::make_unique<LabelLayoutItem>(this);
  fLayoutData.labelLayoutItem = item.get();
  return item;
}

std::unique_ptr<layout::LayoutItem>
BAbstractSpinner::CreateTextViewLayoutItem() {
  if (fLayoutData.textViewLayoutItem != nullptr) {
    return nullptr;
  }

  auto item = std::make_unique<TextViewLayoutItem>(this);
  fLayoutData.textViewLayoutItem = item.get();
  return item;
}

BTextView* BAbstractSpinner::TextView() const { return fTextView; }

// #pragma mark - accessibility

void BAbstractSpinner::GetAccessibleInfo(
    accessibility::AccessibleInfo* info) const {
  BControl::GetAccessibleInfo(info);
  if (info == nullptr) {
    return;
  }
  info->role = accessibility::AccessibleRole::spin_button;
  info->value = fTextView->Text();
  info->actions.Clear(accessibility::AccessibleAction::click);
  info->actions |= accessibility::AccessibleAction::focus;
  if (IsEnabled()) {
    info->actions |= accessibility::AccessibleAction::set_value;
  }
  if (IsEnabled() && IsIncrementEnabled()) {
    info->actions |= accessibility::AccessibleAction::increment;
  }
  if (IsEnabled() && IsDecrementEnabled()) {
    info->actions |= accessibility::AccessibleAction::decrement;
  }
}

std::expected<void, Error> BAbstractSpinner::PerformAccessibleAction(
    accessibility::AccessibleAction action, const BMessage& data) {
  switch (action) {
    case accessibility::AccessibleAction::focus:
      MakeFocus(true);
      return {};

    case accessibility::AccessibleAction::increment:
    case accessibility::AccessibleAction::decrement:
    case accessibility::AccessibleAction::set_value:
      break;

    default:
      return BControl::PerformAccessibleAction(action, data);
  }

  if (!IsEnabled()) {
    return Failure(ErrorCode::NotSupported, "the spinner is disabled");
  }

  if (action == accessibility::AccessibleAction::increment) {
    if (!IsIncrementEnabled()) {
      return Failure(ErrorCode::OutOfRange, "the spinner is at its maximum");
    }
    Increment();
  } else if (action == accessibility::AccessibleAction::decrement) {
    if (!IsDecrementEnabled()) {
      return Failure(ErrorCode::OutOfRange, "the spinner is at its minimum");
    }
    Decrement();
  } else {
    const auto value = data.FindString("value");
    if (!value.has_value()) {
      return Failure(ErrorCode::InvalidArgument, "SetValue needs a \"value\"");
    }
    fTextView->SetText(*value);
    SetValueFromText();
  }
  return {};
}

// #pragma mark - protected/private

void BAbstractSpinner::DoLayout() {
  if (!Flags().Has(BViewFlag::SupportsLayout)) {
    return;
  }

  if (GetLayout() != nullptr) {
    BControl::DoLayout();
    return;
  }

  _ValidateLayoutData();

  float divider = 0;
  if (fLayoutData.labelLayoutItem != nullptr &&
      fLayoutData.textViewLayoutItem != nullptr &&
      IsValidFrame(fLayoutData.labelLayoutItem->frame()) &&
      IsValidFrame(fLayoutData.textViewLayoutItem->frame())) {
    divider = fLayoutData.textViewLayoutItem->frame().x0 -
              fLayoutData.labelLayoutItem->frame().x0;
  } else if (fLayoutData.labelWidth > 0) {
    divider = fLayoutData.labelWidth +
              Look().default_label_spacing(text::TextSystem::get_default());
  }
  fDivider = divider;

  _LayoutTextView();

  // NewGUI: views are redrawn whole
  Invalidate();
}

void BAbstractSpinner::LayoutInvalidated(bool /* descendants*/) {
  fLayoutData.valid = false;
}

void BAbstractSpinner::_DrawLabel(look::DrawContext& context) {
  if (Label().empty()) {
    return;
  }

  _ValidateLayoutData();

  // horizontal position
  float x;
  switch (fAlignment) {
    case BHorizontalAlignment::Right:
      x = fDivider - fLayoutData.labelWidth - 3.0f;
      break;

    case BHorizontalAlignment::Center:
      x = fDivider - std::round(fLayoutData.labelWidth / 2.0f);
      break;

    default:
      x = 0.0f;
      break;
  }

  // vertical position
  const text::FontHeight fontHeight =
      detail::ViewText::Height(context.font, context.text);
  const gfx::Rect rect = Bounds();
  const float y =
      rect.y0 +
      std::round((rect.height() - fontHeight.ascent - fontHeight.descent) /
                 2.0f) +
      fontHeight.ascent;

  look::ControlStateFlags flags;
  if (!IsEnabled()) {
    flags |= look::ControlState::disabled;
  }
  const gfx::Color base = ViewColor().value_or(
      context.palette.get(look::ColorRole::panel_background));
  const gfx::Color highColor = context.palette.get(look::ColorRole::panel_text);
  Look().draw_label(context, Label(), base, flags, {x, y}, &highColor);
}

void BAbstractSpinner::_DrawTextView(look::DrawContext& context) {
  const gfx::Rect frame = fTextView->Frame();
  const look::Insets margin = MarginOf(Look());
  gfx::Rect rect = {frame.x0 - margin.left, frame.y0 - margin.top,
                    frame.x1 + margin.right, frame.y1 + margin.bottom};
  if (rect.is_empty()) {
    return;
  }

  const gfx::Color base = ViewColor().value_or(
      context.palette.get(look::ColorRole::panel_background));
  look::ControlStateFlags flags;
  if (!IsEnabled()) {
    flags |= look::ControlState::disabled;
  }

  if (fTextView->IsFocus() && Window() != nullptr && Window()->IsActive()) {
    flags |= look::ControlState::focused;
  }

  Look().draw_text_control_border(context, rect, base, flags);
}

void BAbstractSpinner::_InitObject() {
  fAlignment = BHorizontalAlignment::Left;
  fButtonStyle = BSpinnerButtonStyle::PlusMinus;

  if (!Label().empty()) {
    const text::TextSystem& text = text::TextSystem::get_default();
    fDivider = detail::ViewText::Width(_OwnFont(), text, Label()) +
               Look().default_label_spacing(text);
  } else {
    fDivider = 0.0f;
  }

  BControl::SetEnabled(true);
  BControl::SetValue(0);

  // NewGUI: the same geometry as _LayoutTextView(), in pixel counts
  gfx::Rect rect(Bounds());
  rect.x0 = fDivider;
  gfx::Rect textFrame;
  gfx::Rect decrementFrame;
  gfx::Rect incrementFrame;
  _Geometry(rect, textFrame, decrementFrame, incrementFrame);
  const gfx::Rect textRect = {0, 0, textFrame.width(),
                              std::max(textFrame.height(), 0.0f)};
  fTextView = static_cast<Field*>(
      AddChild(std::make_unique<Field>(textFrame, textRect)));

  fDecrement = static_cast<Button*>(AddChild(std::make_unique<Button>(
      decrementFrame, "decrement", SpinnerDirection::Decrement)));
  fIncrement = static_cast<Button*>(AddChild(std::make_unique<Button>(
      incrementFrame, "increment", SpinnerDirection::Increment)));

  if (Flags().Has(BViewFlag::Navigable)) {
    BControl::SetFlags(BViewFlags::FromRaw(
        Flags().Raw() & ~BViewFlags(BViewFlag::Navigable).Raw()));
  }
}

void BAbstractSpinner::_LayoutTextView() {
  gfx::Rect rect;
  if (fLayoutData.textViewLayoutItem != nullptr) {
    rect = fLayoutData.textViewLayoutItem->FrameInParent();
  } else {
    rect = Bounds();
    rect.x0 = fDivider;
  }

  gfx::Rect textFrame;
  gfx::Rect decrementFrame;
  gfx::Rect incrementFrame;
  _Geometry(rect, textFrame, decrementFrame, incrementFrame);
  const float height = std::max(textFrame.height(), 0.0f);

  fTextView->MoveTo({textFrame.x0, textFrame.y0});
  fTextView->ResizeTo(textFrame.width(), height);
  fTextView->SetTextRect({0, 0, textFrame.width(), height});

  fDecrement->MoveTo({decrementFrame.x0, decrementFrame.y0});
  fDecrement->ResizeTo(decrementFrame.width(), decrementFrame.height());

  fIncrement->MoveTo({incrementFrame.x0, incrementFrame.y0});
  fIncrement->ResizeTo(incrementFrame.width(), incrementFrame.height());
}

// The text view's and the buttons' frames in \a rect, the spinner without
// its label. NewGUI: in pixel counts; the buttons keep Haiku's frame margin
// from the right and are as wide as a text field of that margin is high
// (Haiku's inclusive height is one less), side by side after the field; a
// look's stepper (18.14) is one button wide, the increment above the
// decrement, both as high as \a rect. The field's frame ends a pixel
// before them, and the text view lies inside it by the look's margin
// (MarginOf()), so that the look's frame and focus ring fit around it as
// around a text control's.
void BAbstractSpinner::_Geometry(const gfx::Rect& rect, gfx::Rect& textFrame,
                                 gfx::Rect& decrementFrame,
                                 gfx::Rect& incrementFrame) const {
  const float width = std::max(rect.height() - 2 * kFrameMargin, 0.0f);
  const float right = rect.x1 - kFrameMargin;
  const float buttons = Look().has_stepper() ? 1.0f : 2.0f;
  const float fieldRight = std::max(rect.x0, right - buttons * width - 1);
  const look::Insets margin = MarginOf(Look());
  textFrame = {rect.x0 + margin.left, rect.y0 + margin.top,
               std::max(rect.x0 + margin.left, fieldRight - margin.right),
               std::max(rect.y0 + margin.top, rect.y1 - margin.bottom)};
  if (Look().has_stepper()) {
    const float middle = std::floor((rect.y0 + rect.y1) / 2);
    incrementFrame = {right - width, rect.y0, right, middle};
    decrementFrame = {right - width, middle, right, rect.y1};
    return;
  }
  decrementFrame = {right - 2 * width, rect.y0, right - width, rect.y1};
  incrementFrame = {right - width, rect.y0, right, rect.y1};
}

void BAbstractSpinner::_UpdateFrame() {
  if (fLayoutData.labelLayoutItem == nullptr ||
      fLayoutData.textViewLayoutItem == nullptr) {
    return;
  }

  const gfx::Rect labelFrame = fLayoutData.labelLayoutItem->frame();
  const gfx::Rect textViewFrame = fLayoutData.textViewLayoutItem->frame();

  if (!IsValidFrame(labelFrame) || !IsValidFrame(textViewFrame)) {
    return;
  }

  // update divider
  fDivider = textViewFrame.x0 - labelFrame.x0;

  const gfx::Rect frame = {std::min(textViewFrame.x0, labelFrame.x0),
                           std::min(textViewFrame.y0, labelFrame.y0),
                           std::max(textViewFrame.x1, labelFrame.x1),
                           std::max(textViewFrame.y1, labelFrame.y1)};
  MoveTo({frame.x0, frame.y0});
  const gfx::Rect oldBounds = Bounds();
  ResizeTo(frame.width(), frame.height());
  const gfx::Rect newBounds = Bounds();

  // If the size changes, ResizeTo() will trigger a relayout, otherwise
  // we need to do that explicitly.
  if (newBounds.width() == oldBounds.width() &&
      newBounds.height() == oldBounds.height()) {
    Relayout();
  }
}

void BAbstractSpinner::_UpdateTextViewColors(bool enable) {
  // Mimic BTextControl's appearance.
  const look::Palette palette = look::Palette::current();
  gfx::Color textColor = palette.get(look::ColorRole::document_text);
  gfx::Color viewColor = palette.get(look::ColorRole::document_background);

  if (!enable) {
    const gfx::Color panel =
        ViewColor().value_or(palette.get(look::ColorRole::panel_background));
    viewColor = compat::ToColor(compat::disable_color(
        compat::ToRgbColor(panel), compat::ToRgbColor(viewColor)));
    textColor = compat::ToColor(compat::disable_color(
        compat::ToRgbColor(textColor), compat::ToRgbColor(panel)));
  }

  fTextView->SetViewColor(viewColor);
  fTextView->SetTextColor(textColor);
}

void BAbstractSpinner::_ValidateLayoutData() {
  if (fLayoutData.valid) {
    return;
  }

  const text::TextSystem& text = text::TextSystem::get_default();
  if (!Label().empty()) {
    const text::FontHeight fontHeight =
        detail::ViewText::Height(_OwnFont(), text);
    fLayoutData.labelWidth = detail::ViewText::Width(_OwnFont(), text, Label());
    // NewGUI: a pixel count
    fLayoutData.labelHeight =
        std::ceil(fontHeight.ascent + fontHeight.descent + fontHeight.leading) +
        1;
  } else {
    fLayoutData.labelWidth = 0;
    fLayoutData.labelHeight = 0;
  }

  float divider = 0;
  if (fLayoutData.labelWidth > 0) {
    divider =
        std::ceil(fLayoutData.labelWidth + Look().default_label_spacing(text));
  }

  if (!Flags().Has(BViewFlag::SupportsLayout)) {
    divider = std::max(divider, fDivider);
  }

  const float minTextWidth = detail::ViewText::Width(_OwnFont(), text, "99999");

  // NewGUI: pixel counts, one more than Haiku's; the field's frame as a
  // text control's, with the look's margin and height (18.13)
  const look::Insets margin = MarginOf(Look());
  float textViewHeight =
      std::ceil(fTextView->LineHeight(0)) + margin.top + margin.bottom + 1;
  if (const std::optional<float> height =
          Look().control_height(look::ControlKind::text_control, text)) {
    textViewHeight = *height;
  }
  // NewGUI: a look's stepper takes one button's width (18.14)
  const float buttons = Look().has_stepper() ? 1.0f : 2.0f;
  const float textViewWidth = minTextWidth + margin.left + margin.right -
                              2 * kFrameMargin + textViewHeight * buttons + 1;

  fLayoutData.textViewWidth = textViewWidth;
  fLayoutData.textViewHeight = textViewHeight;

  gfx::Size min(textViewWidth, textViewHeight);
  if (divider > 0.0f) {
    min.w += divider;
  }

  if (fLayoutData.labelHeight > min.h) {
    min.h = fLayoutData.labelHeight;
  }

  fLayoutData.min = min;
  fLayoutData.valid = true;

  ResetLayoutInvalidation();
}

}  // namespace ngui
