# UI libraries by category: strengths, weaknesses, representatives

As of 2026-12-15. Working document for the conversation about UI libraries (ImGui, egui, Qt, wxWidgets, SVG/vector UIs).

## Table of contents

- [0. Reading guide](#0-reading-guide)
  - [0.1 What this document is](#01-what-this-document-is)
  - [0.2 Evidence levels](#02-evidence-levels)
  - [0.3 Scope](#03-scope)
  - [0.4 Changes since the first version](#04-changes-since-the-first-version)
- [1. Axis 1: Who draws the widgets? (Rendering)](#1-axis-1-who-draws-the-widgets-rendering)
  - [1.1 Native widgets](#11-native-widgets)
  - [1.2 Self-drawn](#12-self-drawn)
  - [1.3 Web-engine-based](#13-web-engine-based)
- [2. Axis 2: Update model (programming model)](#2-axis-2-update-model-programming-model)
  - [2.1 Immediate mode](#21-immediate-mode)
  - [2.2 Retained mode, object-oriented](#22-retained-mode-object-oriented)
  - [2.3 Declarative / reactive](#23-declarative--reactive)
- [3. Axis 3: How is the UI described? (Description form)](#3-axis-3-how-is-the-ui-described-description-form)
  - [3.1 Code in the application language](#31-code-in-the-application-language)
  - [3.2 Markup / DSL](#32-markup--dsl)
  - [3.3 Designer tool / asset-driven](#33-designer-tool--asset-driven)
  - [3.4 Vector-/skin-driven](#34-vector-skin-driven)
- [4. Axis 4: What is it built for? (Target domain)](#4-axis-4-what-is-it-built-for-target-domain)
  - [4.1 Desktop application toolkits](#41-desktop-application-toolkits)
  - [4.2 Tool, debug and overlay UI](#42-tool-debug-and-overlay-ui)
  - [4.3 Game UI](#43-game-ui)
  - [4.4 Embedded](#44-embedded)
  - [4.5 Mobile-first / cross-platform app frameworks](#45-mobile-first--cross-platform-app-frameworks)
  - [4.6 Special domains](#46-special-domains)
- [5. Axis 5: How do reactions reach the application? (Event delivery)](#5-axis-5-how-do-reactions-reach-the-application-event-delivery)
  - [5.1 Return value of the call](#51-return-value-of-the-call)
  - [5.2 Callback / closure](#52-callback--closure)
  - [5.3 Signals, listeners and target-action (observer pattern)](#53-signals-listeners-and-target-action-observer-pattern)
  - [5.4 Messages (message queue and Elm architecture)](#54-messages-message-queue-and-elm-architecture)
  - [5.5 Data binding and observable properties](#55-data-binding-and-observable-properties)
  - [5.6 Cross-cutting: properties of delivery](#56-cross-cutting-properties-of-delivery)
- [6. Cross-cutting: characteristics that cut across the axes](#6-cross-cutting-characteristics-that-cut-across-the-axes)
  - [6.1 Comparison by rendering approach (inference)](#61-comparison-by-rendering-approach-inference)
  - [6.2 Text stack](#62-text-stack)
  - [6.3 Accessibility](#63-accessibility)
  - [6.4 Rendering backends (not UI libraries in the strict sense)](#64-rendering-backends-not-ui-libraries-in-the-strict-sense)
  - [6.5 Maturity and activity](#65-maturity-and-activity)
  - [6.6 Architecture patterns above the axes: MVC, PAC/HMVC and MVP](#66-architecture-patterns-above-the-axes-mvc-pachmvc-and-mvp)
    - [Model-View-Controller (MVC)](#model-view-controller-mvc)
    - [Presentation-Abstraction-Control (PAC) and Hierarchical MVC (HMVC)](#presentation-abstraction-control-pac-and-hierarchical-mvc-hmvc)
    - [Model-View-Presenter (MVP)](#model-view-presenter-mvp)
    - [Summary and neighbors](#summary-and-neighbors)
- [7. Matrix: placement of important libraries on all five axes](#7-matrix-placement-of-important-libraries-on-all-five-axes)
- [8. License patterns at a glance](#8-license-patterns-at-a-glance)
- [9. Assessment for the DMS project (inference)](#9-assessment-for-the-dms-project-inference)
- [Appendix A: Repository measurements (as of 2026-12-15)](#appendix-a-repository-measurements-as-of-2026-12-15)
- [Appendix B: Sources](#appendix-b-sources)
- [Appendix C: Not verified](#appendix-c-not-verified)

## 0. Reading guide

### 0.1 What this document is

There is no recognized standard taxonomy for UI libraries. The classification here is a working order and therefore an inference. It separates five largely independent axes, because comparisons such as "ImGui versus Qt" mix several differences at once: Who draws the widgets? How does the application update the interface? How is the UI described? What is the library built for? How do the UI's reactions reach the application? Every library has a position on every axis. The matrix in section 7 shows it for about thirty libraries.

| Axis | Guiding question | Categories |
|---|---|---|
| 1 Rendering | Who draws the widgets? | Native widgets · Self-drawn · Web engine |
| 2 Update model | How does the application update the interface? | Immediate mode · Retained (object-oriented) · Declarative/reactive |
| 3 Description form | How is the UI described? | Code in the application language · Markup/DSL · Designer asset or generated code · Vector skin |
| 4 Target domain | What is it built for? | Desktop toolkit · Tool/overlay UI · Game UI · Embedded · Mobile-first/cross-platform · Special domains |
| 5 Return channel | How do reactions reach the application? | Return value · Callback · Signals/listeners · Messages · Data binding |

**Reading rule.** The classification holds per concrete API and target platform, and a library can appear more than once. Flutter, Jetpack Compose, WPF and iced are declarative at the level of the description but, to my knowledge, keep a retained tree of objects underneath [H]. egui has an immediate-mode API and internal caches, for example for text layout [F]. Axis 2 therefore answers only how the application updates the interface. What is kept between updates and where the domain data state lives are separate questions, which the same library answers differently per use case. The table at the start of section 2 separates them for a few examples, section 6.1 covers the data state.

**Terms.** *DMS* is the document management system, the project of the conversation partner (a C++ application with a tree, a list and a document view). *Skin* and *skinning* denote exchangeable design templates that change the appearance of widgets without changing their behavior. *View* means two different things in this document: in NewGUI and Haiku's `BView`, a view is a long-lived widget object in the tree, in Xilem a lightweight description object that is created anew on every change and compared with the previous one. The text therefore says "tree of view objects" for the one and "description tree" for the other.

Architecture patterns of the application (MVC, PAC/HMVC, MVP) do not form a sixth axis. They cut across the five axes and are covered in section 6.6.

### 0.2 Evidence levels

| Tag | Meaning |
|---|---|
| **[M]** | Measured in this session: license file, date and ID of the last commit in the repository (Appendix A, measurement of 2026-12-15). Also counted quantities, where the counting method is given in Appendix A (size of NewGUI). |
| **[C]** | Read in the source code or the documentation of a repository in this session (file or header named), not built and not run. The revisions read are listed at the end of Appendix A. |
| **[F]** | Result from an earlier session of this conversation (source code analysis or measurement), not rechecked here. |
| **[Q#]** | From a web source (Appendix B), not measured myself. I read Q66, Q69, Q70 and everything from Q79 on except Q103 through a fetch tool that returns summaries (note in Appendix B). |
| **[H]** | Background knowledge or inference, not verified. |

The lists of strengths and weaknesses are general trade-offs (inference). Tags appear only where a concrete factual claim is made about a specific library. License details are information and not legal advice.

### 0.3 Scope

Not covered are web frontend frameworks (React, Vue, Angular and relatives) as a world of their own, terminal UIs (ncurses, Ratatui) and game engines as a whole. Pure rendering libraries (Skia, Vello, ThorVG, Cairo) and the accessibility layer AccessKit are not UI libraries in the strict sense and are covered in section 6.

### 0.4 Changes since the first version

- **1.1:** New weakness "Duplicated state" (delayed display, divergence of the states) with evidence from wxWidgets, React Native and Win32.
- **1.2:** The statement that a self-drawn look and feel is "foreign" is corrected. Self-drawn toolkits can reproduce the appearance of the operating system. The problem is keeping up with OS updates. The section lists three strategies for this, with evidence from Qt and Flutter.
- **New axis 5** (event delivery, section 5). The former sections 5 to 8 are now 6 to 9. The matrix has the new column "5 Return channel", the sources Q40 to Q59 are added.
- **6.6:** New section on the architecture patterns MVC, PAC/HMVC and MVP. They are not a sixth axis but cut across the axes. The section places them by return channel (axis 5), update model (axis 2) and duplicated state (1.1). The sources Q60 to Q75 are added.
- **NewGUI:** The repository dirkjink/NewGUI is included as a representative in 1.2, 2.2, 4.1 and 5.4, and also in the matrix and in Appendix A. New are the evidence tag [C] (read in the source code), the echo finding in 5.6 and the sources Q76 to Q78.
- **Revision 5:** A review report of 2026-12-15 was checked point by point against the document and against primary sources (new sources Q79 to Q103). The substantiated corrections are adopted: the duplicated state in immediate mode and the layout passes (2.1), the direction of the return channel in MVC and the original MVP according to Potel (6.6), the echo finding on NewGUI and the Qt connection types (5.6), the license details for Slint, wxWidgets, OpenJFX, FLTK, GTK and egui (section 8, Appendix A) and several dates and version numbers. The recommendation in section 9 now names wxWidgets 3.4.x. Appendix A contains commit IDs from a new measurement of 2026-12-15. What could not be substantiated is listed in Appendix C.
- **Revision 6:** A second review of 2026-12-15 was again checked point by point against the document and against primary sources (new sources Q104 to Q122). Adopted are, among others: axis 2 is now called "Update model", the table row on state handling in 6.1 is replaced by a check question, `SetValue()` and `ChangeValue()` are described more precisely with regard to the insertion point, the virtual result list in section 9 has a more realistic success criterion (bulk selection, cache accesses), presenter and Passive View are defined more narrowly, and several statements on Compose, QML, Slint, Qt, UIKit, Xilem and React Native are corrected. A date I had inserted myself for the Slint license (as of 2026-11-20) was not substantiated and is removed.
- **Revision 7:** The term "view tree" had two meanings. NewGUI has a persistent tree of view objects (after Haiku's `BView`), Xilem a diffing description tree. The matrix rows are reworded accordingly, 0.1 explains the term, and the NewGUI statement now rests on `view.hpp`, `window.hpp` and `window.cpp` (new source Q123, not an independent one). Also new is the table of contents at the beginning. Measurements and the remaining statements are unchanged.
- **Revision 8 (2026-12-21):** GNUstep libs-gui (Objective-C, AppKit API) is added as a representative in 1.2, 2.2, 3.3, 4.1, 5.3, 5.5, 5.6, 6.2 and 6.3, and also in the matrix, in section 8 and in Appendix A. The findings rest on a local checkout at `b9c1b5d4ed` (2026-12-20) [C, M]. The backend libs-back I have not read (Appendix C). The remaining statements are unchanged.

---

## 1. Axis 1: Who draws the widgets? (Rendering)

In my assessment, this axis has the largest consequences for the appearance, weight, accessibility and text quality of an application. It decides how much of the "invisible" work (focus, IME, screen readers, font rendering) the library does and how much is left to the operating system.

### 1.1 Native widgets

**What it is.** The library passes its API calls through to the widgets of the operating system. A button becomes an `HWND`, an `NSButton` or the platform's counterpart. On Linux there is no uniform OS widget set, GTK is the usual "native" layer there [H]. There are two varieties:

- **The platform SDK itself:** Win32, WinForms, AppKit, UIKit, Android Views.
- **An abstraction layer on top:** wxWidgets, SWT, .NET MAUI, React Native, libui-ng.

**Strengths**

- Appearance, focus and keyboard conventions, IME, drag & drop, dialogs and accessibility services come from the operating system. Names, tab order and the integration into the OS remain the application's job [H]. Whoever builds directly against the platform SDK often picks up changes to the OS design language without doing anything. With an abstraction layer it depends on how far the layer passes new OS features through. Example: wxWidgets calls 3.4.0 (2026-12-12) the first stable version with dark mode support on Windows [Q79]. The visual styles of the Windows controls also depend on the version of the Common Controls and on the application's manifest [H].
- The text stack is that of the operating system (shaping, bidi, font fallback, high-contrast modes).
- The application feels like it "belongs". That is especially valuable for classic line-of-business applications with a tree, a list, a table and a lot of text.
- The footprint is small because the widgets already live in the OS.

**Weaknesses**

- With abstraction layers (not with the platform SDK used directly), the lowest common denominator counts. Widgets are missing on one platform or behave differently there, the abstraction "leaks" (typical for tree, list and table controls).
- **Duplicated state.** The OS widget holds state of its own (text draft, cursor, selection, check mark, scroll position), the application holds the corresponding data in the model. Only part of it has a counterpart in the model: a text draft is not yet a stored value, and cursor, selection and scroll position are usually independent UI state that the application does not have to mirror (inference [H]). Both sides must be kept in sync through setters and events, and the widget is an independent actor with its own timing logic (keyboard, IME, autocorrection, undo) [H]. Two classes of defects follow from this (inference [H]). Between the change on one side and its processing on the other, the interface does not show the state of the model (**delayed display**). That is not always a defect: a draft in the field may differ from the model until the agreed commit time (5.5). And when one side misses, rejects or alters a change (validation, formatting, echo events), the two stay different permanently (**divergence**). Evidence from toolkit practice:
  - **wxWidgets:** Text fields have two setters. `SetValue()` triggers the text change event, `ChangeValue()` does not. `ChangeValue()` was retrofitted in 2006, and a test of the project records that `SetValue()` sends the event even when the text has not changed [Q43]. Whether a programmatic change is a wanted notification or an unwanted echo is decided by the application: whoever triggered the change itself and does not need the reaction must suppress the event (for example with `ChangeValue()`). Whoever uses the notification to update other parts of the UI wants it.
  - **React Native:** The `TextInput` is uncontrolled by default and keeps its text internally. With the prop `value` it becomes controlled, then React enforces that the native field matches the prop, and the change travels through the JS thread back to the native field. The Expo documentation traces most problems of controlled input fields back to this round trip [Q44]. A newer Expo component runs `onChangeText` synchronously on the UI thread on request, to avoid cursor flicker [Q44].
  - **Win32:** For large lists the controls do not hold the data themselves. A control with the style `LVS_OWNERDATA` holds hardly any item information, asks the application for data through notifications (`LVN_GETDISPINFO`) and manages only selection and focus itself [Q45]. That is the usual remedy (leave the data in the model) and at the same time shows that a remainder of state stays in the widget.
  - **Placement:** At its core the problem belongs to retained toolkits (section 2.2) and also affects self-drawn ones. With native widgets it is aggravated because the state lives in a foreign object whose timing and notification contract are set by the platform and can differ per platform [H]. Countermeasures are immediate mode (less synchronization [Q32], though it does not disappear entirely, see 2.1), unidirectional data flow, keeping the data in the model and two-way bindings. Section 5.6 describes them.
- An appearance of one's own (corporate design, animations, skins) is difficult to impossible. Custom widgets have to be drawn by oneself or rewritten per platform.
- Automated UI testing runs through different interfaces per platform (UI Automation, NSAccessibility, AT-SPI).
- The abstraction effort of the library is high. The consequence is delays with new OS features.

**Borderline case.** WPF and WinUI 3 belong to the Windows platform but draw their controls themselves. According to Avalonia's comparison page (vendor page), this applies to WinUI 3 [Q11]. "Native" here thus means only "belongs to the platform" and not "uses OS widgets". I therefore place them in 1.2.

| Representative | Language | License | Note |
|---|---|---|---|
| wxWidgets | C++ | wxWindows Library Licence, version 3.1, with an exception for binary distribution (`docs/licence.txt`) [M] | Abstraction over Win32/Cocoa/GTK, predominantly native, depending on control and port also generic (`wxListCtrl` has used the generic implementation under wxOSX since 3.1 [C]); stable 3.4 series since 2026-12-12 [Q79]; treated as a candidate for the DMS in earlier sessions [F] |
| SWT (Eclipse) | Java | EPL-2.0 [M] | Native widgets for Java [H] |
| .NET MAUI | C# | MIT [M] | Handlers map controls to native views, for example Button to `UIButton` (iOS) or `MaterialButton` (Android) [Q12]; targets according to Avalonia's comparison page (vendor page): Windows, macOS, iOS, Android [Q8] |
| React Native | JS/TS | MIT [M] | Mapping to native views [H]; since version 0.82 the New Architecture is the only architecture [Q82] |
| libui-ng | C | MIT [M] | Small native layer; last commit 2025-03-15, so without activity for about 21 months [M] |
| WinForms | C# | MIT [M] | Wrapper around Win32 controls [H] |
| Win32 / Common Controls, AppKit/UIKit, Android Views | C, Obj-C/Swift, Java/Kotlin | Part of the operating system | Platform SDKs [H] |

### 1.2 Self-drawn

**What it is.** The library brings its own widgets and its own rendering. What remains of the operating system are windows, input events and often file dialogs. Two subtypes can be distinguished:

- **1.2a Classic toolkit with a style engine.** The widgets draw through an exchangeable layer that can reproduce the native appearance. Qt Widgets is the textbook example. According to the documentation, its widgets draw nearly everything through `QStyle`, and the platform styles (for example `windows11`, `macos`) come as plugins [Q22, Q23]. GTK, FLTK, Swing and JavaFX also count among this group [H]. NewGUI belongs here as well: its widgets draw through the exchangeable `ControlLook` (`look/control_look.hpp`), and further looks can be loaded as plugins [C, Q76, Q77]. GNUstep libs-gui belongs here too, although it implements the AppKit API: its controls use no OS widgets but draw through the exchangeable theme class `GSTheme` (for example `[[GSTheme theme] drawButton: …]` in `Source/NSButtonCell.m`), and themes are loaded as `.theme` bundles that can bring a color list of their own (`ThemeColors.clr`) [C: `Source/GSTheme.m`]. The pixels themselves come from the separate backend libs-back (Cairo, Xlib, win32) [H]. That is the mirror image of the borderline case WPF in 1.1: there the library belongs to the platform and draws itself, here the API is that of a platform SDK, but without its widgets (inference).
- **1.2b Canvas/GPU framework with its own look.** The library determines the appearance, and drawing happens onto a surface. It is mostly the same on all platforms, though individual frameworks adapt parts per platform (Flutter, for example, navigation animations and scroll behavior [H]). Examples are Flutter, Compose Multiplatform, Avalonia, Slint, iced and Kivy.

(The third variety, the immediate-mode drawers such as ImGui and egui, technically belongs here as well but is covered by update model in section 2.1.)

**Strengths**

- The appearance is consistent, and full control over theming, animations and custom widgets is possible.
- New platforms are "only" a new drawing backend. Avalonia argues this way [Q8], which is a vendor view. Per platform, windows, input, system services and the event loop are added as integration effort (inference [H]).
- GPU acceleration and elaborate effects are well within reach.
- The widgets behave largely the same across platforms, which eases testing and support.

**Weaknesses**

- The library has to deliver the entire "invisible" part itself: text stack, IME, accessibility and focus model. This part has to be connected per platform to the interfaces for windows, input and system services. Quality and scope vary widely (section 6). As examples from earlier sessions: Dear ImGui has no shaping, no bidi and no kerning [F]. egui performs shaping with harfrust but has no bidi [F].
- **A reproduced appearance lags behind the original.** A self-drawn toolkit does not have to look "foreign", it can reproduce the appearance of the operating system (strategies see below). But a reproduction is a snapshot: it matches the original at the time of its implementation. If an OS update changes the design language, spacing, animations, colors or system settings (dark mode, contrast, font size), the library has to follow. Until the next release of the library, and until the application adopts it, application and operating system differ from each other [H].
- The weight is higher: its own rendering pipeline, fonts, image decoders. A minimal egui window takes 27.6 MB as a release binary, 20.2 MB stripped [F].
- Native views can be embedded only to a limited extent. In Avalonia an embedded native view always lies above the drawn surface, without transformations, and custom controls cannot be placed on top of it [Q10]. egui 0.38.0 (2026-12-01) introduces `EmbeddedView`, which embeds native content below or above the egui surface. When placed above the surface, shadows and backgrounds of egui popups are missing in the area of the native view [C].
- Rendering backends bring their own classes of defects, for example GPU driver problems. GTK 4 therefore offers several renderers (OpenGL, Vulkan, Cairo fallback) [Q18, Q19]. The documentation of `GSK_RENDERER` names `opengl`, `gl`, `vulkan`, `cairo` and `broadway` as values [C].

| Representative | Language | License | Note |
|---|---|---|---|
| Qt Widgets / Qt Quick | C++ | GPL/LGPL/commercial, with the pitfalls discussed in earlier sessions [F] | Widgets draw through `QStyle` [Q22]; Qt Quick: its own scene graph [H] |
| GTK 4 | C | LGPL: `COPYING` contains the text of the LGPL 2 [M], `meson.build` declares `LGPL-2.1-or-later`, the file header of `gtk/gtkwidget.c` that I read says "version 2 or later" [C]. The statements do not agree in wording | GSK renderers OpenGL, Vulkan, Cairo [Q18, Q19, C] |
| FLTK | C++ | LGPL with exceptions ("FLTK License") [M]; static linking is expressly not considered a derived work, but programs must state that they use FLTK [Q90] | Small and old, draws itself [H] |
| Swing / JavaFX | Java | OpenJFX: file header GPLv2 [M]; `LICENSE` additionally contains the Classpath Exception, which applies only to files with the corresponding header [Q89] | Swing "lightweight", JavaFX with a scene graph [H] |
| WPF / WinUI 3 | C# | MIT [M] (both) | Own controls on the Windows platform [Q11 for WinUI 3] |
| Flutter | Dart | BSD-style [M] | Draws all controls itself [Q8]; Impeller is the only supported engine on iOS, on the web Skia is used [Q7] |
| Compose Multiplatform | Kotlin | Apache-2.0 [M] | Skia through Skiko, canvas-based rendering on iOS [Q17], Skia Milestone 150 in release 1.12 [Q14]; iOS stable since 1.8.0 [Q13], web in beta status [Q15]; desktop runs on the JVM from JDK 11, native distributions via `jpackage` need JDK 17 or later [Q16] |
| Avalonia | C# | MIT [M] | Draws with Skia [Q9]; the Direct2D backend was removed in Avalonia 12, Skia is the recommended backend [Q84]; XAML [Q9] |
| Uno Platform | C# | Apache-2.0 [M] | WinUI API on several platforms [H] |
| Slint | Rust, C++, JS, Python [H] | Triple: GPLv3 / Royalty-free 2.0 / commercial (Software 4.0), see section 8 [M, Q1] | Declarative language `.slint` [Q104], C++ binding in the repository (`api/cpp`) [C]; platforms according to the pricing page: embedded, desktop, mobile and web [Q88] |
| iced | Rust | MIT [M] | Elm architecture; "experimental" according to the README [Q24]; docs.rs lists 0.14.0 as the latest version [Q25] |
| Kivy | Python | MIT [M] | Draws itself, touch-oriented [H] |
| Godot (Control nodes) | GDScript/C++ | MIT [M] | UI in a game engine context (see 4.3) |
| GNUstep libs-gui | Objective-C | LGPL: `COPYING.LIB` contains the LGPL 2.1, the file header of `Source/NSButtonCell.m` says "version 2 … or (at your option) any later version" [M] | Free implementation of the OpenStep/Cocoa API (AppKit), draws through `GSTheme`. 45 of 328 files in `Source/*.m` call the theme [M, counting method in Appendix A]. The default system colors are the NeXTSTEP grey (`initSystemColors` in `Source/NSColor.m`: window and control background light grey, text black on white) [C]. Drawing backend libs-back [H]. Platform-specific code for FreeBSD, OpenBSD and NetBSD (`configure.ac`) and for Windows (`Source/win32-entry.c`) [C], build requirements for Haiku documented in `INSTALL` according to commit `4de89af` [C]. CI only on `ubuntu-latest` [C] |
| NewGUI | C++23 | MIT [M] | The conversation partner's project, hence not an independent source. README: early draft state without a stable API [Q76]. Draws through `ControlLook` (looks `be`, `haiku`, `flat`) and `DisplayList` with Skia or Blend2D, windows and input through SDL3 [C, Q76, Q77]. About 214,500 lines in 680 files of type `.cpp`, `.hpp` and `.mm` (including tests, fuzz and benchmark code, without exclusions; 2,690 versioned files in total), last commit 2026-12-15, ID `5f49ce1` [M, counting method in Appendix A] |

**Strategies for the look and feel (inference).**

| Strategy | Example | Gain | Price |
|---|---|---|---|
| Delegate to the platform's theme interface | Qt Widgets draws in the style `windowsvista` through the UxTheme interface of Windows [Q56] | Follows the OS, as far as the interface delivers current assets | The interface can lag behind the current design language: according to the Qt blog it still delivers assets in the Aero style of Windows Vista, the Fluent design of Windows 11 cannot be obtained through it [Q56] |
| Rebuild | For Windows 11, Qt added the style `windows11` as a plugin that is active only on Windows 11 and otherwise falls back to `windowsvista` [Q57], and for Qt Quick Controls the style `FluentWinUI3` since Qt 6.8 [Q58]. Flutter reproduces iOS with the Cupertino library [Q59, H] | Works even where the OS offers no theme interface, and is controllable | A snapshot, the updates come with library releases. `FluentWinUI3` uses image assets, so some elements cannot be customized [Q58]. In 2026 Flutter moved Material and Cupertino into packages of their own so that adjustments appear faster, and according to the blog it is working on official implementations of Liquid Glass and Material 3 Expressive [Q59] |
| Own, uniform appearance | Deliberately no OS look but a design language of its own (for example Material in Flutter [H]; NewGUI with ported Haiku looks, which take only light/dark and the accent color from the system [Q76]; GNUstep libs-gui with the NeXTSTEP look as the default, which theme bundles replace [C]) | No drift against the OS, the same appearance everywhere | Feels "foreign" on every platform. That is a design decision and not a defect in itself [H] |

A toolkit also has to keep up with system settings: Qt had supported the dark appearance of macOS for a long time, better support for dark themes on Windows came only with Qt 6.5 [Q56]. The blog post on dark mode support is from February 2023 [Q56], Qt 6.5 itself was released on April 3, 2023, according to the date of the release post [Q85].

### 1.3 Web-engine-based

**What it is.** The UI is HTML/CSS/JavaScript in an embedded web engine. There are three subtypes:

- **1.3a Bundled engine.** Chromium (or another engine) ships with the application. Examples are Electron, CEF and Qt WebEngine.
- **1.3b System WebView.** The application uses the engine provided by the operating system. Tauri uses WebView2 on Windows, WKWebView on macOS and webkit2gtk on Linux [Q5, Q6]. `webview/webview` and `wry` work this way too [H].
- **1.3c Lean HTML/CSS engine of its own without a browser.** It renders a part of HTML/CSS, but without a full browser. Examples are RmlUi, Sciter, Ultralight and Blitz. RmlUi follows the HTML/CSS model but is not a browser [F]. The boundary to 1.2 is blurred: RmlUi takes care of layout and styles but does not draw itself: the application implements a render interface (`Rml::RenderInterface`) to which RmlUi hands triangle geometry, textures and scissor regions for drawing [Q110]. RmlUi describes data binding (`data-for`, `data-value`) as an MVC approach [Q109]. The matrix (section 7) therefore lists it on axis 1 as "self (1.3c)".

**Strengths**

- Maximum design freedom and the entire web ecosystem (components, tools, developer pool) with 1.3a and 1.3b. With 1.3c it depends on which part of HTML/CSS the engine supports.
- With 1.3a and 1.3b, accessibility comes from the browser's accessibility tree if semantic HTML is used [H].
- Hot reload and fast iteration are the normal case with 1.3a and 1.3b [H].
- Hybrid solutions are natural: a native shell with individual web parts (for example previews or editors).

**Weaknesses**

- **Weight (bundled engine):** Electron ships Chromium, V8 and Node.js with every application [Q20]. As an order of magnitude, one analysis names 286 MB of Chromium inside a 618 MB bundle for an installed application [Q21]. That is a single example and not a minimum.
- **Version spread (system WebView):** The engine version depends on the system. On Android the selected WebView provider determines the Chromium version, on macOS and Linux the WebKit version [Q6]. On Windows, WebView2 updates itself in the Evergreen variant [Q6]. Tauri can also ship a fixed runtime there, which enlarges the installer by about 180 MB, and the application then manages the patches itself [Q101]. The "small, because system WebView" property thus has a price in testing and compatibility effort [H].
- The application does not feel native. Several processes, a JavaScript runtime and higher memory use are typical [H].
- Native integration (menus, tray, file system) runs over a bridge between JavaScript and host code, in Tauri over a core process and IPC [H].
- The engines of subtype 1.3c support only a part of HTML/CSS. Before deciding, this has to be checked against the features needed [H].

| Representative | Language | License | Note |
|---|---|---|---|
| Electron | JS/TS (+Node.js) | MIT [M] | Bundles Chromium and Node.js [Q20] |
| CEF (Chromium Embedded Framework) | C/C++ | BSD-style [M] | Chromium for embedding in native applications [H] |
| Qt WebEngine | C++ | Part of Qt [H] | Chromium-based [H] |
| Tauri | Rust + web frontend | Apache-2.0 / MIT (two license files) [M] | System WebView; very small according to the docs, because the WebView of the operating system is used [Q5] |
| webview/webview | C/C++ | MIT [M] | Minimal wrapper around system WebViews [H]; last commit 2026-10-22 [M] |
| RmlUi | C++ | MIT [M] | HTML/CSS-like language (RML/RCSS) without a browser [F]; SVG plugin through LunaSVG [F] |
| Blitz (Dioxus) | Rust | Apache-2.0 / MIT [M] | HTML/CSS renderer in Rust [H] |
| Sciter, Ultralight | C++ | commercial or own models [H], not verified | Lean engines of their own [H] |

---

## 2. Axis 2: Update model (programming model)

"Immediate" and "retained" describe above all the **API**, not necessarily the implementation. Casey Muratori coined the term "immediate-mode GUI" in the fall of 2002 and first presented it on a private mailing list, the public video about it appeared in 2005. The term borrows from the immediate-mode graphics APIs [Q30]. Wikipedia records that retained mode was historically the standard for GUIs and that both styles can coexist in one library [Q31]. A post in the issue tracker of the Rust project nannou describes an immediate API over a retained core with a lot of caching as what most reasonably efficient immediate-mode GUIs do internally anyway [Q33]. Bitsquid ran both modes in one implementation [Q34]. egui internally keeps, for example, a cache for text layout (galley cache) [F].

**Update, retention and data state.** The axis determines how the interface is updated. Two further questions cut across it (inference): what is kept between updates, and where does the domain data state live? The examples show the separation:

| Example | Description of the UI | What is kept between updates? | Domain data state |
|---|---|---|---|
| Dear ImGui | Calls in every frame (immediate) | only the bare minimum in the library, for active text fields a copy of the text [C] | in the application |
| egui | Calls in every frame (immediate) | caches and widget state in the library [F] | in the application |
| WPF | XAML or code | persistent object tree [H] | optionally through setters or bindings (`OneWay`, `TwoWay`, `OneWayToSource` [Q120]), MVVM is optional (6.6); text inputs with a draft until commit (5.5) |
| Flutter | Widget expressions in Dart (declarative) | element and render objects are kept [H] | in the application or locally in state objects of the element tree, input fields with a controller of their own [H] |
| Jetpack Compose | Composable functions (declarative) | composition tree is kept [H] | in the state of the application (5.5) |
| iced | `view` function (Elm) | widget tree is rebuilt per state, the library holds state such as focus [H] | in the state of the application, changed only in `update` [Q55] |

### 2.1 Immediate mode

**What it is.** The UI code runs again in every loop (frame) and "describes" the visible widgets. Interaction is the return value of the call (return channel, see 5.1), for example "button was clicked". The library keeps only the bare minimum (focus, scroll position, window placement) [H]. The ImGui wiki sees the advantage in the state not being held twice [Q32, the project's view]. The duplication does not disappear entirely (see strengths).

**Strengths**

- Less duplicated state: the data stays in the application model, the library holds only the bare minimum. Usually no observer layer and no data binding is needed, and explicit synchronization drops considerably. But it does not disappear entirely: `InputText()` works on a copy of the text, and as long as the field is active, according to a comment in the source code the value stored in the widget takes precedence over changes to the application's buffer. An internal flag (`WantReloadUserBuf`) forces the buffer to be reloaded [C: `imgui_widgets.cpp` and `imgui_internal.h`, local checkout 1.93.1 WIP].
- Dynamic UI (inspectors, debuggers, parameter panels) takes only a few lines.
- A good fit for the render loops of games and real-time tools. The barrier to entry is low.
- Easy to embed: Dear ImGui brings backends that render into an existing graphics context. The backends directory alone has about 15,000 lines of code [F].

**Weaknesses**

- Text quality and input: Dear ImGui knows neither shaping nor bidi nor kerning, the line height equals the font size, IME is connected only through `io.AddInputCharacter` and a position hook [F]. egui performs shaping with harfrust and applies kerning through GPOS but has no bidi [F].
- Accessibility: according to a forum post, UIs built with ImGui cannot be discovered by screen readers [Q35, community statement]. egui integrates AccessKit, in `eframe` it is the default [F, Q36].
- Some immediate-mode implementations normally compute the layout in a single pass. Sizes from the previous frame or additional passes are common. egui offers `Context::request_discard()` for this, which requests another pass in the same frame. The limit is two passes by default (`Options::max_passes`) [C].
- Either continuous rendering or targeted redraw logic is needed [H].
- Complex data widgets (large trees, tables, docking) are less mature. For egui the README itself says that many features are missing, and I found no tree or docking types in the repo [F].
- The default look is a "tool look". A product design takes effort of one's own [H].

| Representative | Language | License | Note |
|---|---|---|---|
| Dear ImGui | C++ | MIT [M] | De facto standard for tool and overlay UIs [H]; typography and drawing path examined in earlier sessions [F] |
| egui | Rust | MIT / Apache-2.0 (two license files) [M] | With `eframe` also for whole applications; wgpu as the default renderer [F] |
| Nuklear | C | MIT or public domain (alternative A MIT, B not read) [M] | Single-file library [H] |
| microui | C | MIT [M] | Very small [H]; last commit 2024-08-13 [M], assessment: finished project [H] |
| Clay | C | zlib [M] | Pure layout library without widgets, renderer-independent [H] |
| Gio | Go | not verified | Named in Wikipedia as an immediate-mode GUI in Go [Q39] |

### 2.2 Retained mode, object-oriented

**What it is.** Widget objects live in memory as a tree and hold their own state. The application wires up signals, callbacks or delegates. Changes invalidate regions, the framework draws on demand.

**Strengths**

- Maturity and tools (layout designers, inspectors).
- Large widget sets, typically with model/view and virtualization for large lists and trees [H].
- Drawing on demand: no continuous rendering, frugal when idle [H].
- IME, focus and accessibility are mostly integrated [H].
- Proven patterns and a lot of accumulated experience.

**Weaknesses**

- Duplicated state is possible when widgets copy domain data: model and widget must then stay in sync, and forgotten updates are a classic source of defects. Virtual lists and model/view interfaces avoid the copy (5.6). With native widgets this is aggravated (section 1.1). Mechanisms of the return channel and counter-patterns are in section 5.
- Callback webs and ownership (in C++, for example, parent-child ownership) make maintenance harder [H].
- UI thread rules: access from other threads is mostly forbidden [H].
- Dynamic or heavily data-driven UIs take more effort to build than in immediate mode.

| Representative | Language | License | Note |
|---|---|---|---|
| Qt Widgets | C++ | see 1.2 | Model/view, signals/slots [H] |
| wxWidgets | C++ | see 1.1 | Event tables/Bind [H] |
| GTK 4 | C | see 1.2 | GObject signals [H] |
| FLTK | C++ | see 1.2 | Callback-based [H] |
| Swing / JavaFX / SWT | Java | see 1.1, 1.2 | JavaFX with a scene graph [H] |
| WinForms | C# | MIT [M] | Event-based [H] |
| AppKit / UIKit | Obj-C/Swift | Part of the OS | Delegates, target-action [H] |
| GNUstep libs-gui | Objective-C | see 1.2 | Persistent `NSView` tree, redrawing on demand through `setNeedsDisplay:` (for example in `-[NSControl setStringValue:]`), the cells hold their value themselves [C]. According to comments in `Source/NSView.m` and `Source/NSApplication.m` the AppKit runs on the main thread [C] |
| LVGL | C | MIT [M] | Retained object tree for embedded [H] |
| libui-ng | C | MIT [M] | See 1.1 |
| NewGUI | C++23 | MIT [M] | Persistent tree of view objects modeled on Haiku's `BView`: the window owns a root view, every view owns its children (`std::unique_ptr`), and the objects live from construction until removal [C, Q123]. Every view keeps the most recently recorded `DisplayList`, `invalidate()` discards only that [C, Q123]. The state lives in the nodes: `Control` holds value, label and enabled state, lists own their items. I did not find a second description level that would be compared with the previous state when reading. In the files read (`Control`, `Slider`, `Spinner`, `Handler`, `Messenger`) there is no observer interface, a comment in `handler.hpp` announces observers for later [C, Q103] |

### 2.3 Declarative / reactive

**What it is.** The UI is a function of the state (UI = f(State)). The framework reconciles the tree or binds properties. Four varieties can be distinguished:

- **Elm architecture:** state, messages, `update` and `view` (iced [Q24]).
- **Property bindings in a DSL:** QML, Slint, XAML with MVVM (WPF, WinUI, Avalonia, Uno, MAUI, Noesis) [H, for Slint Q104, for Noesis Q26].
- **Recomposition/diff:** Compose Multiplatform, Flutter (rebuild of the widget description), SwiftUI, React and React Native, Dioxus [H].
- **Diffing description tree (Xilem) and fine-grained reactivity with signals (Floem):** According to the README, Xilem is a reactive layer over Masonry. The application returns lightweight description objects (called "views" in Xilem), which are compared with the previous value and thereby update the widgets in Masonry minimally [Q99]. According to the README, Floem is based on signals inspired by `leptos_reactive` [Q100].

**Strengths**

- The state logic can be tested without a UI and fits MVVM-like architectures.
- Hot reload is widespread [H].
- Little imperative code: one describes what the UI looks like for a state, not how to change it.
- Animations can be modeled as state transitions [H].

**Weaknesses**

- Learning curve (rules for recomposition or rebuild) and performance traps through unnecessary recomputation [H].
- The ecosystems in Rust are young. iced calls itself "experimental" in the README [Q24].
- Debugging bindings or diffs takes more effort. Depending on the framework, binding errors show up only at run time [H].
- The scaffolding (runtime, compiler plugins) is larger than with simple toolkits [H].

| Representative | Language | License | Note |
|---|---|---|---|
| iced | Rust | MIT [M] | Elm architecture [Q24] |
| Xilem | Rust | Apache-2.0 [M] | Reactive layer over Masonry: the returned view is compared with the previous one and updates the widgets [Q99]; builds on Vello [H] |
| Floem | Rust | MIT [M] | Fine-grained reactivity with signals [Q100] |
| Dioxus | Rust | Apache-2.0 / MIT [M] | React-like, uses a WebView or Blitz [H] |
| Makepad | Rust | MIT [M] | Own DSL [H] |
| Slint | Rust, C++, JS, Python [H] | see 1.2 and 8 | `.slint` language with property bindings [Q104, H] |
| QML / Qt Quick | C++/QML | see 1.2 | Bindings in QML [H] |
| Compose Multiplatform, Flutter | Kotlin, Dart | see 1.2 | Recomposition or rebuild, respectively [H] |
| React Native | JS/TS | MIT [M] | The renderer compares versions of the React Shadow Tree and derives changes to the native views from them [Q111] |
| WPF, WinUI 3, Avalonia, Uno, MAUI | C# | MIT or Apache-2.0 [M] | XAML with bindings [H] |
| SwiftUI | Swift | Part of the OS | Apple platforms [H] |
| Noesis | C++/C# | commercial [H] | XAML runtime for games [Q26] |

---

## 3. Axis 3: How is the UI described? (Description form)

### 3.1 Code in the application language

**What it is.** The UI is described or created in the application language: imperatively (`new QPushButton(...)`), as a call with a return value (`ImGui::Button(...)`) or as a declarative expression tree (Flutter, Compose).

**Strengths:** Type safety, IDE support and refactoring, simple debugging, no second language, dynamic creation is trivial.

**Weaknesses:** Verbose for large layouts. Collaboration with designers is poor, and with compiled languages every layout iteration costs a build [H].

**Representatives:** Dear ImGui, egui, iced, Qt Widgets (code, `.ui` optional), wxWidgets (XRC optional [H]), GTK (C API, Builder optional [H]), Flutter and Compose (widget tree in code).

### 3.2 Markup / DSL

**What it is.** The UI is written in a description language of its own, the logic in the host language.

**Strengths:** Structure and logic are separated, there are designer tools, hot reload and declarative data binding. Well suited for theming.

**Weaknesses:** A second language with its own tooling and its own class of errors, expressions and bindings often lie outside the type checking of the host language, dialect differences (XAML is not the same everywhere) and debugging across language boundaries [H].

| Representative | Format | Note |
|---|---|---|
| Qt Quick | QML | Bindings, JS expressions [H] |
| WPF, WinUI, Avalonia, Uno, MAUI | XAML | Avalonia uses XAML according to the documentation [Q9]; dialects differ [H] |
| Slint | `.slint` | Own declarative language [Q104] |
| RmlUi | RML/RCSS | HTML/CSS-like [F] |
| Noesis | XAML | With the XAML designer "Noesis Studio" [Q26] |
| OpenJFX | FXML | XML description [H] |
| GTK | Builder XML, Blueprint | [H] |
| Qt Widgets | `.ui` files | Qt Designer format [H] |
| Web engines | HTML/CSS | See 1.3 |

### 3.3 Designer tool / asset-driven

**What it is.** A designer tool produces an asset or binary format that a runtime plays back or that is included in the application, or generated source code (the TouchGFX Designer generates C++ base classes from which the application derives [Q112]).

**Strengths:** Designers work independently of the code, animations are a core feature, fast visual iteration.

**Weaknesses**

- Dependence on the tool vendor. The cautionary example is Scaleform GFx: Autodesk ended sales on 2018-07-12 [Q3, Q4], existing customers received the source code of the last version [Q4].
- Formats are rarely open. The round trip between design and code and the data connection are limited [H].
- With commercial tools, license costs and platform restrictions are added.

| Representative | Tool/format | Note |
|---|---|---|
| Rive | Editor, `.riv` files | C++ runtime with state machines and data binding [F]; runtime repository MIT [M]; editor license not verified [F] |
| Scaleform GFx | Flash/SWF | Discontinued in 2018 [Q3, Q4] |
| Noesis | Noesis Studio, XAML | Hardware-accelerated vector UI for game engines [Q26, Q27] |
| TouchGFX | TouchGFX Designer | Only for STM32 [Q28, Q29]; generates C++ code [Q112] |
| Qt Design Studio | QML projects | [H] |
| GNUstep Gorm | `.gorm` archives, also Nib and Xib | Gorm files are archived object graphs that libs-gui loads at run time (`Source/GSGormLoader.m`), beside them Nib (`GSNibLoader.m`) and Xib up to format 5 (`GSXib5KeyedUnarchiver.m`) [C]. The standard panels (search, print, spelling and others) ship as 24 `.gorm` files in `Panels/` [C]. Xib is XML and in that respect also belongs to 3.2 [H] |
| Ruffle | SWF emulator | Rust, MIT/Apache [F]; playback rather than a development tool |

### 3.4 Vector-/skin-driven

**What it is.** The appearance lives in SVG/CSS-like themes or vector descriptions. Layout and behavior stay in the code or in the toolkit logic. In an earlier session we distinguished three levels: SVG as an image, as a skin and as a scene [F].

**Strengths:** Easy to theme, resolution-independent, designers can change the appearance without programming. That is the basis for "Kaleidoscope-like" reskinning [F].

**Weaknesses**

- SVG renderers cover only subsets. LunaSVG knows no animations, filters and scripts, LVGL uses SVG Tiny 1.2 through ThorVG [F].
- SVG 2 itself describes scripts, events and automatic text wrapping [Q102]. The renderers named here implement only parts of that (LunaSVG without animations, filters and scripts [F]), and the state logic of an application does not belong in the format [H].
- Skins need a fixed vocabulary of named elements and states, which has to be maintained [H].
- Some of the niche projects are little verified (for ugui I did not examine license, maturity and activity) [F].

| Representative | Approach | Note |
|---|---|---|
| KDE Plasma (`KSvg::Svg` and `KSvg::FrameSvg` in KDE Frameworks 6, previously `Plasma::Svg`) | SVG themes with named elements and states | Level "skin". `KSvg::Svg` is documented in the API docs [Q86], the earlier Plasma class I know only from earlier sessions [F] |
| QSvgStyle | Theme SVG plus configuration | Maps elements to widgets [F] |
| Aurorae | Window decorations | [F] |
| LVGL + ThorVG | `LV_USE_SVG`, SVG Tiny 1.2 | LVGL MIT, ThorVG MIT [M] |
| RmlUi + LunaSVG | SVG plugin | RmlUi MIT [M] |
| ugui (Stylus Labs) | Scene as SVG+CSS, GUI serializable | C++, retained; used in "Write" [F] |

---

## 4. Axis 4: What is it built for? (Target domain)

### 4.1 Desktop application toolkits

**What it is.** Libraries for classic line-of-business applications with windows, menus, dialogs, trees, lists, tables, text editing, multiple languages and a long lifetime.

**Strengths:** Mature widget sets, tools, documentation, deep platform integration (dialogs, drag & drop, accessibility).

**Weaknesses:** Often heavyweight. License questions (Qt) and platform gaps (mobile or embedded only partially). Legacy baggage in the look and feel.

**Representatives:** Qt, GTK, wxWidgets, FLTK, Swing/JavaFX/SWT, WinForms/WPF/WinUI, AppKit, GNUstep libs-gui (Unix-like systems as the focus, also Windows [C]), Avalonia, Compose Multiplatform (desktop), NewGUI (Windows, Linux and macOS according to the README [Q76]), in a wider sense Electron and Tauri. Licenses see 1.1 to 1.3.

### 4.2 Tool, debug and overlay UI

**What it is.** UI inside a real-time application: editors, profilers, debug overlays, content tools.

**Strengths:** Very fast integration, little code, dynamic content is trivial.

**Weaknesses:** No end-user look. Gaps in text, IME and accessibility (section 6). A forum post calls Dear ImGui expressly not intended for end-user UIs but observes many published applications that use it [Q35].

**Representatives:** Dear ImGui, Nuklear, microui, egui (also for applications). Licenses see 2.1.

### 4.3 Game UI

**What it is.** HUDs and menus in game engines. GPU-integrated, with controller navigation, localization and animations.

**Strengths:** Tight coupling with the renderer, designer pipelines, resolution scaling, animations.

**Weaknesses:** Engine and vendor lock-in, license costs, frequently proprietary pipelines. Text stack and accessibility vary: Godot names basic screen reader support only since 4.5-dev3 [Q37].

| Representative | Language | License | Note |
|---|---|---|---|
| RmlUi | C++ | MIT [M] | HTML/CSS-like, engine-independent [F] |
| Noesis | C++/C# | commercial [H], details not verified | XAML, Unity and Unreal plugins [Q26, Q27] |
| Godot (Control nodes) | GDScript/C++ | MIT [M] | Part of the engine |
| Unreal UMG/Slate, Unity UI Toolkit/uGUI | C++ and C#, respectively | Part of the engines [H] | Engine-bound |
| Scaleform GFx | C++ | proprietary, discontinued in 2018 [Q3, Q4] | Flash-based |
| Coherent | C++ | commercial [H] | HTML-based for games [H] |

### 4.4 Embedded

**What it is.** Microcontrollers or embedded Linux with limited RAM/flash and touch displays.

**Strengths:** Small footprint, software rendering or 2D accelerators, designer tools.

**Weaknesses:** Hardware and vendor lock-in. The text stack is mostly limited for complex scripts [H]. License differences: Slint's free Royalty-free license excludes embedded systems [Q1]. According to ST support, TouchGFX is intended only for STM32 [Q29].

| Representative | Language | License | Note |
|---|---|---|---|
| LVGL | C | MIT [M] | Widespread in the embedded field [H]; SVG support (SVG Tiny 1.2 through ThorVG) [F] |
| TouchGFX | C++ | proprietary, free for STM32 [Q28] | According to ST support not portable to other MCUs [Q29]; TouchGFX Designer [Q28] |
| Slint | Rust, C++, … | see section 8 | Embedded: the Royalty-free license excludes it, possible are GPLv3 (open source) or the commercial license [Q1]. The pricing page additionally lists a free "Individual" plan with a limited number of devices [Q88] |
| Qt for MCUs, Embedded Wizard | C++ | commercial [H] | Not verified |

### 4.5 Mobile-first / cross-platform app frameworks

**What it is.** One code base for iOS and Android, often desktop and web in addition.

**Strengths:** Code reuse, hot reload, large ecosystems.

**Weaknesses:** Platform fidelity (wrapper or self-drawn, see axis 1), binary size, dependence on a language and runtime (Dart, Kotlin, C#, JavaScript). Not all targets are equally mature, with Compose Multiplatform web is in beta status [Q15].

**Representatives:** Flutter, Compose Multiplatform, React Native, .NET MAUI, Kivy, Uno Platform, Avalonia. Licenses see 1.1 and 1.2.

### 4.6 Special domains

Audio plug-ins, media production and similar niches have libraries of their own. The best-known example is **JUCE** (C++), which is built for plug-in and audio applications and is licensed under AGPLv3 or a commercial JUCE license [M]. It serves here as a cautionary example for the license patterns from section 8. Further niches (kiosk/HMI systems, scientific visualization) I have not covered systematically.

---

## 5. Axis 5: How do reactions reach the application? (Event delivery)

Every UI has two channels. In the **forward channel** the application passes state on to the UI (setter, rebuild, binding). In the **return channel** the UI reports reactions back to the application: clicks, text input, selection, window events. Axis 2 asks how the application updates the interface. This axis asks by which route and under which rules the reactions come back.

The two axes are related but not identical (inference [H]): Qt Widgets, wxWidgets and WinForms are all retained and still use different mechanisms. Compose and iced are both declarative but use callbacks and messages, respectively.

| Update model (axis 2) | Usual return channels (inference [H]) |
|---|---|
| Immediate mode | Return value (5.1) |
| Retained, object-oriented | Callback (5.2), signals and listeners (5.3), messages (5.4) |
| Declarative / reactive | Callback with hoisted state (5.2), Elm-style message (5.4), data binding (5.5) |

How the return channel is built helps decide whether the duplicated state described in 1.1 leads to delayed display and to divergence. Section 5.6 summarizes the properties that matter here.

### 5.1 Return value of the call

**What it is.** The call that describes the widget delivers the reaction as its result. The code that draws the widget is at the same time the handler. The README of Dear ImGui shows this with `if (ImGui::Button("Save")) MySaveFunction();` and with input fields that point directly to variables of the application [Q54]. The project's FAQ contrasts this with classic toolkits, where one sets an `OnClick` handler and binds the widget to a variable with `BindData` [Q54, the project's view]. In egui, `Ui::button()` returns a `Response` and `Ui::collapsing()` a `CollapsingResponse<R>` [C]. `Response` offers queries such as `clicked()` [H].

**Strengths**

- Nothing has to be registered or unregistered. There are no listeners that can outlive their target.
- The control flow reads linearly: widget and reaction stand next to each other.
- The widget holds no data state of its own (apart from active text inputs, see 2.1), the variable belongs to the application. That lowers the need for reconciliation. That fewer echo events arise as a result does not follow from the return value alone (inference [H]). Immediate widgets also remember UI state of their own: Dear ImGui stores the open state of a tree node under an ID (`TreeNodeSetOpen`, `TreeNodeUpdateNextOpen`) [C]. That is UI state and not a second copy of the domain data.

**Weaknesses**

- The reaction exists only in the pass in which the widget is called. If it is not drawn there (collapsed, another tab), there is no reaction either [H].
- The caller distributes the reaction to several receivers itself where needed. Two direct function calls suffice for synchronous processing, a queue of one's own is optional [H].
- UI description and reaction logic are tightly interwoven. That makes it harder to test the logic without a UI [H].
- Events that do not originate from a widget (timers, network, other threads) bypass this channel [H].

| Representative | Note |
|---|---|
| Dear ImGui | Return value of the call, changed values through pointers to variables of the application [Q54] |
| egui | `Response`, for containers type-specific variants such as `CollapsingResponse<R>` [C] |
| Nuklear, microui | Return values or result flags, respectively [H] |

### 5.2 Callback / closure

**What it is.** A function or closure is handed directly to the widget and is called on an event. LVGL registers it with `lv_obj_add_event_cb(obj, cb, LV_EVENT_CLICKED, user_data)` [Q48]. In Compose a value-based `TextField` receives a value and an `onValueChange` lambda [Q46]. From Compose 1.13 on, certain value-based variants count as deprecated (5.5). Slint connects callbacks in the DSL, for example with `clicked => { ... }` [Q47]. FLTK, Flutter (`onPressed`) and the props of React Native (`onChangeText` [Q44]) work the same way at their core [H].

**Strengths**

- Little machinery: no meta-object system, no interfaces to implement.
- With closures (C++ lambdas, Kotlin, Dart, Rust) the context is directly available [H].
- In Compose the callback forms the upward direction of the unidirectional data flow: state flows down, events flow up [Q46].

**Weaknesses**

- In C, callbacks with `void*` user data are not type-safe [H]. The Qt documentation considers callbacks harder to follow and prone to problems with the type safety of the arguments [Q40, the Qt vendor's view].
- Lifetime: the closure lives as long as the widget or the registration holds it, not necessarily as long as the widget. The objects it captures must live at least as long as the closure. In C++ a copy by value is part of the closure, with a captured reference the target must still be valid on every call, and with `std::weak_ptr` the callback checks availability with `lock()` [H]. In Rust this frequently leads to `Rc<RefCell<…>>` or to the message pattern from 5.4 [H].
- Often there is only one handler per event. LVGL allows several and calls them in the order in which they were added [Q48].
- Nested callbacks result in code that is hard to read (compare the "callback web" in 2.2) [H].

| Representative | Note |
|---|---|
| LVGL | `lv_obj_add_event_cb`, several callbacks per object, optional forwarding to the parent object [Q48] |
| FLTK | One callback per widget [H] |
| Flutter, Compose Multiplatform | Lambdas as parameters (`onPressed`, `onValueChange`) [H, Q46] |
| React Native | Props such as `onChangeText` [Q44] |
| Slint | `callback` in the DSL [Q47] |
| Dioxus, Floem, Xilem | Closures in Rust [H] |
| TouchGFX | Callback objects in the view class [H] |

### 5.3 Signals, listeners and target-action (observer pattern)

**What it is.** The widget keeps a list of observers, which register and unregister at run time. In most varieties several receivers are possible, and the event often carries details. There are four varieties:

- **Signals and slots (Qt), GObject signals (GTK).** According to the Qt documentation the sender does not know who receives its signal, and signals have no return value (`void`) [Q40]. In GTK, `g_signal_connect()` connects a function to a signal of an object. In addition there is a default behavior defined by the object itself, which runs in a fixed order relative to the user's handlers [Q52].
- **Listener interfaces** (Swing, SWT, JUCE, JavaFX handlers, .NET events in WinForms) [H].
- **Target-action (Cocoa).** A control sends an action message to a target object [Q53]. AppKit knows one target and one action per control (or cell), with a `nil` target the responder chain looks for the receiver [Q53]. UIKit allows several calls of `addTarget`, so a control can carry several target-action pairs [Q114].
- **Event objects with propagation in the element tree** (wxWidgets, WPF, LVGL, on the web the DOM [H]). Events rise from the source widget to the parent elements ("bubbling"). WPF additionally knows the counterpart, which descends from the root to the source element ("tunneling", preview events) [Q49]. In wxWidgets only command events rise to the parent window by default [Q42]. In LVGL a flag forwards events to the parent object [Q48].

**Strengths**

- Decoupling: sender and receiver do not know each other, with signals and slots any number of receivers is possible [Q40].
- Propagation in the tree allows central handling. In wxWidgets the event table is searched from the button through the panel up to the frame [Q42]. Parents can also intercept events (WPF preview) [Q49].
- Tool support: the wiring can be done in the designer (Interface Builder, Qt Designer) [H].

**Weaknesses**

- Lifetime and unregistering: the GObject documentation urges pairing `g_signal_connect()` with disconnecting the handler when a GObject serves as user data [Q52]. If that is forgotten, a handler can access a destroyed object [H].
- Echo on programmatic change: if the setter itself triggers an event, the application has to suppress it. wxWidgets has two setters for this (see 5.6) [Q43].
- Order: several slots of one signal run one after another in the order of the connections [Q40]. There is no global order across several event loops [H]. Whoever depends on the order has hidden coupling [H].
- The routing rules have to be known: in WPF a bubbling event already counts as handled before it reaches its handlers if the associated tunneling event was marked as handled [Q49].
- The control flow through a web of connections is hard to keep track of (compare 2.2) [H].

| Representative | Note |
|---|---|
| Qt Widgets / Qt Quick | Signals and slots [Q40] |
| GTK 4 | GObject signals [Q52] |
| wxWidgets | Event tables and `Bind`, propagation of command events to parent windows [Q42] |
| AppKit / UIKit | Target-action [Q53, Q114], plus delegates [H] |
| GNUstep libs-gui | Target-action as in Cocoa: with a `nil` target, `-[NSApplication targetForAction:]` searches starting from the key window and the main window, during a modal session from its window instead [C]. Connections from the interface file through `NSNibControlConnector` [C]. Plus delegates and notifications [H] and data sources (5.6) [C] |
| SWT, Swing, JavaFX, JUCE | Listeners or event handlers, respectively [H] |
| WinForms | .NET events [H] |
| WPF, WinUI 3, Avalonia | Routed events (bubbling, tunneling, direct) [Q49 for WPF, H for the others] |
| RmlUi | DOM-like events with listeners [H] |

### 5.4 Messages (message queue and Elm architecture)

**What it is.** The reaction is a data object that is delivered to a central place. There are two forms:

- **Win32 messages.** The system hands input to the window procedure as a message: window handle, message identifier and two parameters [Q51]. The application fetches them in a message loop (`GetMessage`, `DispatchMessage`) [Q51]. `SendMessage` returns only when the window procedure has processed the message. `PostMessage` places it in the queue and returns at once [Q51]. Controls report to the parent window through notifications. `WM_NOTIFY` goes to the parent window, `lParam` points to an `NMHDR` structure, for some notifications to a larger structure with `NMHDR` as its first member [Q95]. For virtual lists the control queries the data with `LVN_GETDISPINFO` [Q45], and the application returns them through this structure [H]. Every window class has its own window procedure, and an application registers at least one class of its own [Q119].
- **Elm architecture (iced).** Widgets produce `Message` values, for example with `button("+").on_press(Message::Increment)` [Q24]. According to an unofficial iced guide, `update` is the only place that changes the state, after that `view` runs again [Q55].

**Strengths**

- Traceable state transitions: Elm typically bundles domain state changes in `update` [Q55]. Win32 delivers messages to window procedures, every window class has its own [Q119]. `PostMessage` queues a message, `SendMessage` calls the procedure directly [Q51]. A shared domain-level `update` would have to be provided by the application itself.
- Messages are data. They can be logged, recorded and fed into tests [H]. There are limits for replay: with `WM_NOTIFY`, `lParam` can point to a structure that is valid only during processing [Q95, H], and `LVN_GETDISPINFO` expects the reply data in this structure [Q45]. For reproducible tests, a domain event with a stable document ID and copied values serves better than a recorded memory address (inference).
- The queue decouples threads: one thread queues a message, the UI thread processes it [H]. WPF internally uses User32 messages for calls across thread boundaries [Q50].
- With Elm the application remains the source of truth, the widget reads the value from the state [Q55].

**Weaknesses**

- Win32: the parameters are untyped, the procedure has to interpret from the identifier what they mean [Q51]. The documentation lists "Message Deadlocks" as a topic of its own [Q51].
- Elm: boilerplate (message type, `match`) and passing messages on through nested components [H].
- iced calls itself experimental [Q24].

| Representative | Note |
|---|---|
| Win32 (and libraries built on it) | `WM_*`, message loop, window procedure [Q51] |
| iced | Elm architecture: state, message, `update`, `view` [Q24, Q55] |
| NewGUI (modeled on Haiku) | A `Looper` with a queue per window, `Handler::message_received()` in a chain of handlers, `Invoker` as a message plus target (`Messenger`). `Messenger::send` places the message in the queue of the target [C, Q78] |

### 5.5 Data binding and observable properties

**What it is.** A binding describes which property depends on which source. With a binding from the model to the UI, changes first flow to the control. Only a write-back direction or a separate input event brings changes back into the model, so the binding is a return channel only in certain directions. The time of the commit is a setting of its own (inference). Where bindings keep the other side up to date, the application writes no handler for that.

- **Slint:** An assigned expression becomes a binding and is re-evaluated when the properties it depends on change [Q47]. The operator `<=>` links two properties so that they always contain the same value [Q47]. Bindings must be free of side effects [Q47].
- **XAML frameworks** (WPF, WinUI 3, Avalonia, Uno, MAUI, Noesis) bind to properties of a view model that reports changes [H]. **QML** links properties by binding expression, **JavaFX** has observable properties [H].
- **Compose:** When a `mutableStateOf` value changes, the composables that read it are recomposed [Q46]. The opposite direction runs through callbacks (5.2).

**Strengths**

- Little handler code. The synchronization lives in the framework and not in the application. That is the systematic answer to the duplicated-state problem of retained toolkits (inference [H]).
- The view model can be tested without a UI [H].

**Weaknesses**

- Updates are implicit. That makes debugging harder, and depending on the framework, binding errors show up only at run time [H].
- Loops and order: the Slint documentation calls it undefined behavior to change a property in a `changed` callback in such a way that the same property can be affected [Q47]. Two-way bindings can create echo loops [H].
- The model must be able to report changes (observable, `INotifyPropertyChanged`, signals) [H].

| Representative | Note |
|---|---|
| WPF, WinUI 3, Avalonia, Uno, MAUI, Noesis | XAML bindings with a view model [H] |
| QML / Qt Quick | Property bindings [H] |
| Slint | Property bindings, `<=>` [Q47] |
| JavaFX | Observable properties [H] |
| Compose Multiplatform | `mutableStateOf`, combined with callbacks [Q46] |
| GNUstep libs-gui | Cocoa Bindings: `NSKeyValueBinding.m`, `NSObjectController`, `NSArrayController`, `NSTreeController` are present [C]. Their behavior I have not checked |

**Draft, commit and loss of the binding (inference from the documentation).** Two-way binding does not mean that every input lands in the model at once and that the binding persists permanently:

| Framework | Finding |
|---|---|
| WPF | `OneWay` updates only the target, `TwoWay` updates target and source, `OneWayToSource` writes from the target to the source [Q120]. For `TextBox.Text`, `TwoWay` is the default mode, and the default value of `UpdateSourceTrigger` is `LostFocus`: the source is updated only when the field loses focus. `PropertyChanged` updates on every input, `Explicit` only on a call of `UpdateSource()` [Q92, Q120]. |
| QML | A binding is an expression that is re-evaluated when its dependencies change (`height: width * 2`). A static assignment from a JavaScript statement removes the binding. For a new binding from imperative JavaScript there is `Qt.binding()` [Q93]. The QML type `Binding` creates bindings that cannot be expressed directly in QML [Q121]. |
| Slint | `<=>` couples two properties [Q104]. A `changed <property> => { ... }` handler does not run at once but in a later iteration of the event loop, and only if the value differs from the last run. If the value changes and returns before the handler runs, the call is skipped. The runtime aborts chains of change handlers after ten passes [C: language reference in the repository, at `1c002a9`]. Changing the same property in the change callback is undefined according to the documentation [Q47]. |
| Jetpack Compose | From Compose 1.13 on, the Android documentation names the value-based `BasicTextField` (overload with `TextFieldValue`), the Material 2 `TextField` and `VisualTransformation` as deprecated in favor of `TextFieldState`-based fields. It does not list the Material 3 `TextField` as deprecated. `TextFieldState` encapsulates the input flow including the synchronization of changes from different sources [Q94]. That holds for Jetpack Compose, not unchecked for Compose Multiplatform. |

The draft in the field and the committed value in the model are thus two states with their own timing (6.1).

### 5.6 Cross-cutting: properties of delivery

Independently of the mechanism, toolkits differ in five properties. They decide on typical classes of defects (inference):

| Property | Question | Examples |
|---|---|---|
| Synchronous or deferred | Does the handler run at once in the call or later from a queue? | Qt: a direct connection runs the slot at once in the emitting thread [Q41]. That thread can differ from the thread affinity of the sender object [H]. With a queued connection the slot runs later in the thread of the receiver [Q41]. The default connection (`AutoConnection`) compares the thread from which the signal is emitted with the thread affinity of the receiver: if they match it behaves like a direct connection, otherwise like a queued one [Q41]. Win32: `SendMessage` synchronous, `PostMessage` asynchronous [Q51]. NewGUI: `Messenger::send` always delivers through the queue of the target looper, the variant with a reply is ruled out on the thread of the target because it would deadlock there [C]. |
| Thread affinity | On which thread do handlers run, and what holds for other threads? | WPF: a `DispatcherObject` may be used only by the thread that created it. Other threads go through the dispatcher (`Invoke`, `BeginInvoke`) [Q50]. Qt: signals can cross thread boundaries, every thread can have an event loop of its own [Q41]. NewGUI: every window is a looper with its own thread, the views of another window are accessed only through messages [Q78]. |
| Propagation | Does the event rise in the element tree? Can it be intercepted or stopped? | wxWidgets: only command events by default [Q42]. WPF: bubbling, tunneling, direct and the `Handled` flag [Q49]. LVGL: forwarding by flag [Q48]. |
| Lifetime | Who unregisters the handler? What happens when the target is destroyed? | GObject: pair connecting and disconnecting [Q52]. LVGL: callbacks can be removed [Q48]. To my knowledge Qt disconnects connections automatically when a `QObject` is destroyed [H]. After `disconnect()`, events already scheduled can still be delivered, the receiver is then called despite the disconnected connection [Q115]. |
| Echo and reentrancy | Does a programmatic change trigger an event again? May a handler change state that triggers further events? | wxWidgets: `SetValue()` sends the text event, `ChangeValue()` does not [Q43]. Both mark the field as not modified. `SetValue()` puts the insertion point at the beginning, except when the value does not change at all, then it is kept. For `ChangeValue()` the C++ header documentation names position 0 without this exception but otherwise calls the function identical to `SetValue()`, and the wxPython docs name no exception for `ChangeValue()` either [C, Q122]. Whether the two actually differ at the insertion point I have not tested. Qt: `QLineEdit::textChanged` also comes with `setText()`, `textEdited` only with input by the user [Q87]. Slint: changing the same property in the change callback is undefined [Q47]. Compose: events update the state from which the UI is derived [Q46]. External data sources can be turned into Compose state with `produceState` [Q118]. NewGUI is inconsistent: `Control::set_value()` and `Slider::set_value()` send nothing, `Spinner::set_value()` calls `invoke()` when the value has changed [C, Q103]. In the demo the chain slider, message, spinner, message, slider forms no loop because the setter of the slider is silent. The equality check in the spinner at most prevents duplicate messages there. A comment in the demo cites it as protection against a loop ("so no loop"). Whether the check alone would prevent a loop if the setter of the slider sent events I have not run. GNUstep libs-gui: `-[NSControl setStringValue:]` aborts a running edit (`abortEditing`), passes the value to the cell and marks the view for redrawing, it sends no action [C]. A draft in the field editor is thereby discarded. The other setters I have not read. |

**An echo is not a loop (inference).** An echo is an additional event after a programmatic change. It becomes a loop only when the handler triggers the same change again through a return path. Effective countermeasures are comparing before setting (write only if the value differs), silent setters and a flag for the duration of the setter. The flag fails when the event arrives deferred (queued, messages), because it has already been reset when the echo arrives [H]. In that case it helps to compare the event value with the current model value and to assign it to the right editing state, for example a running request or an input draft [H]. Even without a loop, a late echo can overwrite a newer value: if a slider reports first 10, then 20, and an older message with the value 10 arrives after the more recent input and is adopted blindly, the display jumps back. A comparison "10 is not equal to 20" proves nothing about currency. The check criterion is: after all messages have been processed, the last valid user value stands in all views involved. Whether this sequence can arise in NewGUI depends on queue, payload and handlers and is not verified (Appendix C).

**Patterns against duplicated state and echo (inference).** There are three widespread patterns against the problems described in 1.1:

- **Unidirectional data flow.** The state lives in one place and flows down, events flow up. In Compose a value-based `TextField` does not update itself but only when the value passed in changes. Callers can ignore or alter an event before they change the state [Q46]. The Elm architecture follows the same idea [Q55].
- **Leave the data in the model, the widget asks.** With virtual lists in Win32 (`LVS_OWNERDATA`) the control holds hardly any item data, the application supplies them on request, and the control manages only selection and focus itself [Q45]. To my knowledge comparable model/view interfaces exist in Qt and Cocoa [H], in GNUstep libs-gui `NSTableView` has a data source (I read only the accessor `dataSource`) [C], in wxWidgets for lists and trees (`wxListCtrl` with `wxLC_VIRTUAL`, `wxDataViewModel`) [C]. But an interface alone does not guarantee virtualization (section 9).
- **Two-way binding.** The framework keeps both sides in sync (Slint with `<=>` [Q47], XAML with TwoWay bindings [H]). That moves the problem into the framework but does not solve it in every case: echo and loops remain possible (see table).

---

## 6. Cross-cutting: characteristics that cut across the axes

These characteristics often distinguish libraries more strongly than the architecture does. When choosing, they should be checked separately. Architecture patterns of the application (MVC, PAC/HMVC, MVP) are covered in section 6.6.

### 6.1 Comparison by rendering approach (inference)

| Characteristic | Native widgets | Self-drawn | Web engine |
|---|---|---|---|
| Text stack (shaping, bidi, IME) | from the operating system | widely different: from minimal (Dear ImGui [F]) through shaping without bidi (egui [F]) to complete (Qt, GTK, Flutter [H]) | from the browser [H] |
| Accessibility | from the operating system [H] | the library has to deliver it to the platform APIs, quality varies | from the browser's accessibility tree [H] |
| Footprint | small [H] | medium to large (egui hello world 27.6 MB / 20.2 MB stripped [F]) | large with a bundled engine [Q20, Q21], small with a system WebView [Q5] |
| Appearance | platform-conformant, little leeway | freely designable, the OS appearance can be reproduced, but the reproduction has to keep up with the OS (1.2) | freely designable |
| Testability | platform interfaces (UI Automation, AX, AT-SPI) [H] | vendor-specific (egui has `egui_kittest` [F]) | good (browser automation) [H] |

**Check question on the data state (for all rendering approaches).** The rendering approach does not fix the data state, so this comparison has no table row for it. Tendencies: native widgets often hold state of their own beside the model (1.1), immediate mode less so (2.1), declarative frameworks mostly keep the state in one place (5.2), and virtual lists keep the domain data in the model (5.6). Counterexamples for individual text fields: an active `InputText()` in Dear ImGui works on a copy and prefers it over changes to the application's buffer (2.1) [C]. A WPF `TextBox` holds the draft until it loses focus (5.5) [Q92]. For every editable value it therefore has to be settled who may change it authoritatively, where a draft lives, when it is committed and how competing changes are handled. Focus, selection and scroll position are usually independent UI state (inference).

**On the row "Footprint".** The sizes named refer to different reference quantities and are not directly comparable: the release binary (egui), the installed bundle of an application (Electron example) and the WebView runtime provided by the system, which does not belong to the application but to the runtime environment.

**On the column "Web engine".** It describes the subtypes 1.3a and 1.3b. It does not readily apply to 1.3c (RmlUi, Blitz, Sciter, Ultralight): I have not checked text stack and accessibility there (Appendix C).

### 6.2 Text stack

For applications with a lot of text (document management, file names in many scripts) this is often the most important quality characteristic. From earlier sessions there are solid findings on two libraries [F]:

- **Dear ImGui:** one glyph per code point, advance through `AdvanceX`, the line height equals the font size, no kerning, no shaping, no bidi, grayscale antialiasing (no LCD rendering found). Simple wrapping with an English heuristic. Bold or italic exists only through separate font objects.
- **egui:** pipeline of grapheme clusters, font selection per cluster, `harfrust::shape` and GPOS kerning, its own wrapping (CJK rules, Hangul as a TODO), variable fonts, hinting through skrifa. No bidi (not implemented according to a comment in the code).

From this session there is a partial finding on **GNUstep libs-gui** [C]: layout and typesetting are implementations of its own (`GSLayoutManager`, `GSHorizontalTypesetter`). A bidi level per glyph exists as an attribute (`NSGlyphAttributeBidiLevel`), but the only assignment I found is the setter in `Source/GSLayoutManager.m`. A bidi algorithm I did not find in libs-gui. Shaping, font rendering and IME connection lie in the backend libs-back, which I have not read.

For all other libraries in this document I have not examined the text stack myself.

### 6.3 Accessibility

- Native widgets and browsers bring accessibility interfaces with them [H].
- Self-drawn UIs have to deliver an accessibility tree to UI Automation, NSAccessibility or AT-SPI. **AccessKit** (Rust, Apache-2.0/MIT [M]) is such a cross-platform layer. egui integrates it [F, Q36].
- For Dear ImGui a forum post reports that UIs built with it cannot be discovered by screen readers [Q35]. I have not examined the ImGui source code for accessibility interfaces.
- GNUstep libs-gui declares the accessibility API of AppKit, but the functions are stubs: `NSAccessibilityPostNotificationWithUserInfo` contains only a `// FIXME`, helper functions such as `NSAccessibilityUnignoredAncestor` return `nil` (`Source/NSAccessibility.m`) [C]. A reference to AT-SPI I found neither in `Source` nor in `Headers` [C]. Whether libs-back offers a bridge I have not checked.
- Godot names screen reader support since 4.5-dev3 [Q37]. Slint closed the task "screen reader support" as done (issue #32, fixed by #2865) [Q38].

### 6.4 Rendering backends (not UI libraries in the strict sense)

These libraries supply the drawing but no widgets. They are the foundation of many frameworks from axis 1.2.

| Backend | License | Used by |
|---|---|---|
| Skia | BSD-style [M] | Flutter (beside Impeller) [Q7], Compose Multiplatform through Skiko [Q14], Avalonia [Q9] |
| Impeller | Part of Flutter | Flutter; no direct relation to Skia, the only engine on iOS [Q7] |
| Vello | Apache-2.0 / MIT [M] | Xilem [H]; egui uses `vello_cpu` for glyph rasterization [F] |
| ThorVG | MIT [M] | LVGL (SVG) [F] |
| GSK (GTK) | Part of GTK | GTK 4: OpenGL (Q18 calls the new renderer "NGL"), Vulkan, Cairo fallback [Q18, Q19, C] |
| wgpu | – | Default renderer of egui [F] |

### 6.5 Maturity and activity

- The last commit is a rough indicator of activity and not a mark of quality (Appendix A).
- Most of the repositories considered had their last commit in December 2026. Exceptions: libui-ng (2025-03-15), microui (2024-08-13), Clay (2026-05-20) and webview/webview (2026-10-22) [M]. microui is a very small library, standstill does not have to mean neglect there [H].
- iced calls itself experimental [Q24].
- In 2020 Qt put LTS releases and offline installers under commercial terms [F]. That is an example of license and vendor risk, which counts when choosing.

### 6.6 Architecture patterns above the axes: MVC, PAC/HMVC and MVP

Architecture patterns form **no sixth axis** (inference) and therefore appear in this cross-cutting section. But they touch the return channel (axis 5), the update model (axis 2) and the duplicated state from 1.1. They describe how an application structures its presentation layer, and not what a UI library is. A library has no position at this level. It can suggest a pattern (Qt with model/view) or make it harder, but the same library can be used with several patterns [H].

The names are fuzzy. Fowler calls MVC one of the most misunderstood architecture patterns and lists Application Model, Model-View-Presenter, Presentation Model and MVVM as variants that go by this name or beside it [Q60]. I therefore describe each pattern in its original form and treat variants separately.

#### Model-View-Controller (MVC)

**What it is.** Reenskaug formulated the pattern in 1979 at Xerox PARC. The two original reports are dated May 12 and December 10, 1979 [Q65]. It separates the application domain (model), its presentation (view) and the interaction of the user (controller) [Q66]. In Smalltalk-80 every view belongs to one controller and exactly one model, but a model can have several view/controller pairs [Q66]. According to Fowler, MVC contains one important and one less important separation. The important one is that between model and view/controller (Separated Presentation). The one between view and controller hardly caught on in rich-client frameworks [Q64].

**Placement (inference).**

- **Axis 2:** Retained, object-oriented. In Smalltalk-80, views and controllers register as dependent objects (dependents) of the model, and the model notifies them of changes [Q66].
- **Axis 5:** The return channel (UI to the application) runs through the controller to the model, in the merged form through the handler of the widget. In MVC the observer mechanism (5.3) carries the opposite direction, from the model to the views, that is, the forward channel.
- **Duplicated state (1.1):** The model is the single source of truth, the views are derived. That is the pattern "leave the data in the model" from 5.6. A remainder of state stays in the widget, for example cursor and selection [H].

**Strengths**

- Several views of the same model are possible, and the model can be used without a GUI or ported to another UI framework [Q75].
- The separation of domain and presentation is an old and widespread structuring principle for GUIs [H].

**Weaknesses**

- The term is ambiguous [Q60]. Depending on the toolkit, "controller" denotes input handling, application logic or page flow [H].
- Logic that concerns the appearance (visibility, formatting, state of controls) ends up in the view and is hard to test there [Q62].

**Representatives.** Smalltalk-80 as the origin [Q66]. The model/view interfaces of Qt and Swing are descendants in which view and controller coincide, to my knowledge [H]. Cocoa, by contrast, has controller objects of its own [H]. GNUstep libs-gui contains them as well (`NSObjectController`, `NSArrayController`, `NSTreeController`, `NSWindowController`, `NSDocumentController`) [C: file list of `Source/`]. I have not verified the assignment of the individual toolkits. The MVC of web frameworks (request and response) is a different application of the same name [H].

#### Presentation-Abstraction-Control (PAC) and Hierarchical MVC (HMVC)

**What it is.** PAC comes from Coutaz (1987) [Q67]. The application is a tree of cooperating agents. Every agent consists of presentation, abstraction (data and functions) and control [Q67, Q68]. The agents talk to each other only through their control parts, and within an agent direct communication between presentation and abstraction is ruled out, every dependency runs through control [Q67, Q69]. According to a book on Pattern-Oriented Software Architecture, agents communicate only with agents of adjacent levels, as with Layers [Q68]. The line was continued in research models, for example PAC-Amodeus (a combination with the Arch model) and PAC* for multi-user systems [Q69].

HMVC (Cai, Kapila, Pal, JavaWorld 2000) decomposes the client tier into a hierarchy of parent-child MVC triads and wants to extend MVC from GUI interaction to the entire client tier [Q70]. It resembles PAC. A letter to the editor of JavaWorld asked "Is HMVC PAC?" even then [Q72].

**Difference.** In PAC, direct communication between presentation and abstraction of an agent is ruled out, every dependency runs through control [Q69]. In the HMVC article, by contrast, the model notifies the view directly (in the example code `ContentGUIPaneModel` calls the method `refreshView(...)` of the view). The controller coordinates the events, delegates data requests to the model and passes whatever is unhandled on to the parent controller following the Chain of Responsibility principle. Controllers talk to one another through `AppEvents` [Q70]. Common to both are the hierarchy and the mediation between levels. I therefore treat them together, but not as equal. In web frameworks "HMVC" additionally means that sub-requests are passed on to further controllers [Q72]. That is a related but different application of the name.

**Placement (inference).**

- **Axis 2:** PAC does not prescribe an update model of the toolkit. The state is distributed over agents, every agent owns its abstraction [Q67].
- **Axis 5:** Events are mediated along the tree through the control parts. That is structurally related to the routing in the element tree from 5.3 (wx command events, WPF bubbling) but lies at the application level and not at the widget level.

**Strengths**

- Subtrees can be developed and exchanged individually [H].
- Presentation and abstraction of an agent can run concurrently and separately. The interface can then appear before the abstraction is fully initialized [Q67].

**Weaknesses**

- Mediation through chains of control parts creates indirection and effort [H]. That pays off only for large, nested applications [H].
- No toolkit known to me provides the pattern directly [H].
- The naming confusion between PAC and HMVC persists [Q72].

**Representatives.** PAC-Amodeus and PAC* as research models [Q69]. HMVC as a pattern for Java Swing clients, with an example application and parent-child controllers [Q71]. I know of no toolkit that prescribes PAC as its programming model [H].

#### Model-View-Presenter (MVP)

**What it is.** MVP arose in the early 1990s at Taligent (Apple, IBM, Hewlett-Packard) and is the programming model of their C++ environment CommonPoint. According to Potel's publication of 1996, the presenter is the controller of the Smalltalk tradition, raised to the application level: it creates and wires up models, views, selections, commands and interactors and translates user input into commands on the model. The view is not passive in it. It fetches its data through the model and draws them itself, and a notification framework mediates change notifications between the abstractions [Q83]. "Passive" is only a later variant. Fowler split and retired his pattern "Model View Presenter" in 2006, two variants took its place [Q63]:

- **Passive View:** The view no longer updates itself from the model. The controller not only reacts to input but also performs all updates of the view. Between view and model there is no dependency in either direction [Q61].
- **Supervising Controller:** The view takes care of the simple mapping to the model, the controller handles input and more complex view logic [Q62]. Microsoft describes the same two variants. The choice depends above all on how testable the application is meant to be [Q74].

**Placement (inference).**

- **Axis 5:** The view reports events to the presenter through an interface (listener or callback, 5.2/5.3). The presenter calls setters of the view. With Passive View both directions run through explicit calls. With the Supervising Controller, data binding (5.5) is added for simple fields.
- **Duplicated state (1.1):** Passive View addresses the problem expressly: the controller (presenter) updates the view completely, the widgets have their state entirely under its control, and the domain data stays in the model [Q107]. The synchronization lives in one place. The echo problem (wx: `SetValue()` versus `ChangeValue()` [Q43]) then also arises in the presenter and can be solved there once. With the Supervising Controller the view takes care of simple synchronization itself by binding, and the presenter steps in only where the binding does not suffice [Q108].
- **Axis 1:** The pattern fits particularly well with toolkits with native widgets in which the application fills the widgets itself, for example wxWidgets, for which I know of no end-to-end data binding [H]. WinForms (`BindingSource` [Q96]) and Android Views (Data Binding Library [Q97]), by contrast, offer data binding as an option.

**Strengths**

- The presenter can be tested without a GUI. That is the main reason for the pattern [Q62, Q64].
- The view is exchangeable, for example for a test double [Q64].

**Weaknesses**

- Passive View demands a lot of interface code and manual passing of every change to the view [H].
- The presenter tends to grow large [H].
- With the Supervising Controller the view logic lives in two places, in the binding of the view and in the presenter. The boundary has to be drawn deliberately [Q62].

**Representatives.** Taligent CommonPoint as the origin [Q73]. In practice typical where widgets are filled by hand, to my knowledge for example in wxWidgets [H]. TouchGFX structures every screen into a view and a presenter, plus a model as a singleton. That is a documented MVP example [Q98]. NewGUI prescribes no pattern. In the demo the window with its `message_received()` takes the role of controller or presenter, and because there is no binding, Passive View suggests itself [C], an inference.

**Not covered: MVVM.** I have not researched MVVM (Model-View-ViewModel) specifically. To my knowledge it uses data binding between view and view model and is widespread with WPF, WinUI, Avalonia, Uno and MAUI, but not mandatory [H].

#### Summary and neighbors

| Pattern | Origin | Core idea | Return channel (axis 5) | State handling (1.1) | Typical basis |
|---|---|---|---|---|---|
| MVC | Reenskaug 1979 [Q65] | Separate model, view and controller | Input through the controller to the model, opposite direction from the model to the view by observer | Model as the single source, views derived | Retained toolkits with model/view [H] |
| PAC / HMVC | Coutaz 1987 [Q67] / Cai et al. 2000 [Q70] | Hierarchy of agents or MVC triads, mediation through control | Mediation along a tree | State per agent | Large, nested applications [H] |
| MVP | Taligent, early 1990s [Q73] | Presenter wires up and mediates, the view is passive only in the variant Passive View | Interfaces in both directions, with the Supervising Controller partly binding | Passive View: presenter controls the widgets, domain data in the model [Q107]. Supervising Controller: simple mapping by binding [Q108] | Widgets that are filled by hand [H] |

Fowler also counts Presentation Model and MVVM among the same family [Q60]. I assign MVVM to data binding (5.5, WPF) [H]. The Elm architecture (model, update, view, messages) belongs to 5.4 [Q55]. In immediate mode the separation as a toolkit property disappears. The widget returns the event as a return value (5.1), and the division of roles depends solely on the discipline of the application (inference).

---

## 7. Matrix: placement of important libraries on all five axes

The assignment is an inference. Where it rests on a verified source, the evidence is in sections 1 to 5. Licenses: short form, details in section 8 and Appendix A. Cells with "depending on the framework" mark cases in which the axis depends on the choice of the application.

| Library | 1 Rendering | 2 Update | 3 Description | 4 Domain | 5 Return channel | Language | License |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Win32 / WinForms | native | retained | Code | Desktop | Message / .NET events | C / C# | OS or MIT (WinForms) |
| wxWidgets | native (depending on control and port also generic) | retained | Code (XRC optional) | Desktop | Events (tables, Bind), propagation | C++ | wxWindows Library Licence |
| SWT | native | retained | Code | Desktop | Listener | Java | EPL-2.0 |
| .NET MAUI | native (handlers) | declarative | XAML | Mobile-first/cross | Binding + events | C# | MIT |
| React Native | native (views through Fabric) | declarative | Code (JSX) | Mobile-first | Callback (props) | JS/TS | MIT |
| Qt Widgets | self (style engine) | retained | Code, `.ui` | Desktop | Signal/slot | C++ | GPL/LGPL/commercial |
| Qt Quick | self (scene graph) | declarative | QML | Desktop, embedded, mobile | Signal/slot + binding | C++/QML | as Qt |
| GTK 4 | self (style engine) | retained | Code, Builder XML | Desktop | GObject signal | C | LGPL |
| FLTK | self | retained | Code | Desktop (small) | Callback | C++ | LGPL + exceptions |
| Swing / JavaFX | self | retained | Code / FXML | Desktop | Listener (JavaFX: + properties) | Java | JDK or GPLv2 + Classpath Exception |
| GNUstep libs-gui | self (style engine `GSTheme`, drawing through libs-back) | retained | Code, Gorm/Nib/Xib | Desktop | Target-action (responder chain), delegates, notifications, data source, bindings | Objective-C | LGPL 2.1 |
| NewGUI | self (style engine `ControlLook`, Skia/Blend2D) | retained | Code (layout builder) | Desktop | Messages (Invoker, Looper) | C++23 | MIT |
| WPF / WinUI 3 | self | retained, update through setters or bindings (MVVM optional) | XAML | Desktop | Routed events + binding | C# | MIT |
| Avalonia | self (GPU/canvas) | retained, update through setters or bindings (MVVM optional) | XAML | Desktop, mobile, web | Routed events + binding | C# | MIT |
| Uno Platform | self | retained, update through setters or bindings (MVVM optional) | XAML | Cross-platform | Events + binding | C# | Apache-2.0 |
| Flutter | self (GPU/canvas) | declarative | Code | Mobile-first/cross | Callback | Dart | BSD-style |
| Compose Multiplatform | self (Skia) | declarative | Code | Cross-platform | Callback + state | Kotlin | Apache-2.0 |
| Slint | self | declarative | `.slint` | Embedded + desktop | Callback + binding | Rust, C++, … | GPLv3 / Royalty-free / commercial |
| iced | self | declarative (Elm) | Code | Desktop | Message (Elm) | Rust | MIT |
| Xilem | self | declarative (diffing description tree, updates Masonry widgets) | Code | Desktop | Closure | Rust | Apache-2.0 |
| Floem | self | declarative (fine-grained signals) | Code | Desktop | Closure, signals | Rust | MIT |
| egui | self | immediate | Code | Tool + desktop | Return value (`Response`) | Rust | MIT / Apache-2.0 |
| Dear ImGui | self | immediate | Code | Tool/overlay | Return value | C++ | MIT |
| Nuklear / microui | self | immediate | Code | Tool, embedded | Return value | C | MIT (Nuklear also public domain) |
| RmlUi | self (1.3c, render interface of the host) | retained (DOM-like) | RML/RCSS | Game UI | Listener (DOM events), data binding | C++ | MIT |
| Noesis | self | declarative | XAML + designer asset | Game UI | Events + binding | C++/C# | commercial |
| LVGL | self | retained | Code (SVG optional) | Embedded | Callback (+ propagation) | C | MIT |
| TouchGFX | self | retained | Designer with C++ code generation | Embedded (STM32) | Callback (MVP: view and presenter per screen, 6.6) | C++ | proprietary, free for STM32 |
| Electron | web (bundled) | DOM (retained), depending on the framework declarative | HTML/CSS | Desktop | DOM events | JS/TS | MIT |
| Tauri | web (system WebView) | DOM (retained), depending on the framework declarative | HTML/CSS | Desktop, mobile | DOM events + IPC | Rust + web | Apache-2.0 / MIT |
| JUCE | self | retained | Code | Audio/plug-in UI | Listener / lambda | C++ | AGPLv3 / commercial |
| Rive | self (runtime) | retained (state machines in the asset) | Designer asset | App/game UI | State machine events | C++ runtime | MIT (runtime) |

Architecture patterns (MVC, PAC/HMVC, MVP) deliberately have no column. They describe the structure of the application and not the library (section 6.6).

---

## 8. License patterns at a glance

This section orders the licenses by pattern. The obligations in the individual case (in particular with static linking, derived works and attribution duties) are exactly the part on which interpretations differ. This is not legal advice.

| Pattern | Licenses | Representatives [M, unless marked otherwise] |
|---|---|---|
| **Permissive** | MIT, BSD-style, zlib, Apache-2.0, "MIT or Apache-2.0" | Dear ImGui, egui, Nuklear, microui, Clay (zlib), iced, Floem, Xilem (Apache-2.0), Avalonia, MAUI, WPF, WinForms, WinUI, React Native, Electron, Godot, LVGL, RmlUi, ThorVG, Kivy, libui-ng, webview, Makepad, Rive runtime, Flutter (BSD), CEF (BSD), Skia (BSD), Compose Multiplatform (Apache-2.0), Uno (Apache-2.0), Tauri, Dioxus, Vello, AccessKit |
| **Weak copyleft** | LGPL, FLTK License (LGPL + exceptions), EPL-2.0, wxWindows Library Licence | GTK (LGPL), FLTK, SWT (EPL-2.0), GNUstep libs-gui (`COPYING.LIB`: LGPL 2.1, file headers "version 2 or later"); wxWidgets (wxWindows Library Licence 3.1, `docs/licence.txt`) [M]; Qt under the LGPL option [F] |
| **Stronger copyleft** | GPL, AGPL | OpenJFX (GPLv2 with Classpath Exception, which by its wording applies only to files whose header names it expressly [Q89]) |
| **Multi-licensing (copyleft + commercial)** | GPL or AGPL, beside it a free special license and/or a commercial one | JUCE; Slint (GPLv3, Royalty-free, commercial [Q1]); Qt [F] |
| **Proprietary / vendor-bound** | Own terms | TouchGFX (free for STM32, runs only there [Q28, Q29]); Noesis [H]; Scaleform (discontinued) [Q3, Q4]; Sciter, Ultralight, Coherent, Qt for MCUs, Embedded Wizard [H] |

**Slint in detail.** According to the license file, Slint can be used under one of three licenses [Q1]:

- **GPLv3:** for open-source software, also on embedded systems.
- **Royalty-free license:** allows proprietary desktop, mobile and web applications at no cost if the use of Slint is disclosed (for example with the `AboutSlint` widget or the Slint badge). Embedded systems are excluded [Q1, Q2].
- **Commercial license** ("Software 4.0"): for proprietary applications including embedded. The earlier version of this document named version 3.0 and relied on a fetch of the license file through Q1. That is a moving link to whatever the current state is, which does not permanently document the content at that time. The new measurement (commit `53dee76`, 2026-12-15) finds the files `LicenseRef-Slint-Software-4.0.md` and `LicenseRef-Slint-Royalty-free-2.0.md` in the folder `LICENSES` [M]. What changed between the versions I have not checked.
- **Pricing page (separate from the license file):** The pricing page lists a free "Individual" plan for one person and their own proprietary projects, with 100 embedded devices per year. It does not require attribution of Slint, the Royalty-free license does [Q88]. How this plan relates to the license texts I have not checked.

**Further findings on individual licenses.**

- **wxWidgets:** `docs/licence.txt` contains the wxWindows Library Licence 3.1 with an exception that allows distributing binary versions of derived works under one's own terms [M]. The file is not in the root directory, the first measurement had looked only there.
- **FLTK:** According to the FLTK License, static linking is expressly not considered a derived work, the license does not have to be shipped along, but programs must state that they use FLTK [Q90].
- **Qt:** In the open-source case some modules are available only under the GPL and not under the LGPL, tools and examples have terms of their own [Q116]. The first patch releases of an LTS version are also available to open-source users, after that immediate access is restricted to commercial customers [Q117]. Module licenses and LTS access have to be assessed separately. The form of delivery comes on top (inference).
- **egui:** At `f00011a4c0` (2026-12-15) the Cargo manifest names `MIT OR Apache-2.0` [C]. The "or" relation is thereby documented for egui.
- **PDFium:** The `LICENSE` file contains two license texts (BSD-style and Apache 2.0) and does not say which applies to which part. Third-party components are not listed in it [Q91].

**Three observations (inference).**

- For commercial distribution, what counts is not only the license category but whether the license leaves room for interpretation (linking, derived works, attribution duties). Permissive licenses leave the least room for that.
- Work remains even with permissive UI libraries: bundled third-party components need maintained attributions. In earlier sessions the example was PDFium with its bundled dependencies [F].
- With multi-licensing around an open-source core, the commercial self-interest of the vendor is added as a factor. Qt is the example for this from our earlier discussion [F].

---

## 9. Assessment for the DMS project (inference)

Starting point from the conversation [F]: modern C++, a layout with a tree on the left, a list at the top and a document view at the bottom, commercial distribution is to remain open, Qt is ruled out because of the license situation and the commercial self-interest of the vendor.

- **Axis 1:** Native widgets, or self-drawn with a complete text stack. A bundled web engine fits poorly with a lean C++ application (order of magnitude see 1.3 [Q21]). A web component only for previews would be conceivable. Native widgets follow changes to the OS design language only as far as the abstraction layer passes them through (1.1), the reproduced appearance of self-drawn toolkits has to be kept up to date (1.2). For wxWidgets this means: the stable 3.4 series (2026-12-12) brings dark mode support on Windows [Q79], and the patch version should be fixed in the project.
- **Axis 2:** Retained (object-oriented) with model/view for large numbers of tree and list items. Immediate mode stays limited to internal tools (debug overlay, administration tools) because of the gaps in text, IME and accessibility (section 6).
- **Axis 3:** If skins in the style of Kaleidoscope are a goal, libraries with a style engine or markup/vector approaches come into question, for example RmlUi (MIT) [F]. Native widgets can hardly be reskinned [H].
- **Axis 5:** For tree, list and document view: leave the data in the model and query the widgets through virtual or model/view interfaces instead of copying items into the widgets (pattern in 5.6, example Win32 `LVS_OWNERDATA` [Q45]). In wxWidgets the header documentation names `wxDataViewCtrl` with a `wxDataViewModel` of one's own (`GetChildren()`) and `wxListCtrl` with `wxLC_VIRTUAL`, `SetItemCount()` and `OnGetItemText()` for this [C]. But a model interface does not guarantee virtualization. For `wxDataViewVirtualListModel` the documentation expressly exempts macOS: only on other platforms does a truly virtual control result, because a control without stored items is not supported on macOS [C]. `wxListCtrl` is a different control: `wxLC_VIRTUAL` has to be combined with `wxLC_REPORT`, and wxOSX has used the generic implementation for it since 3.1 [C]. The two controls have to be assessed separately. With a virtual multiple selection, according to the header documentation `wxListCtrl` sends no individual notifications when many items are selected at once [C]. The application must therefore not reconstruct the selection state from individual events alone (inference). That only visible rows are queried is not a safe assumption: the Win32 documentation names frequent accesses to item 0 and the last items, and the cache hint is not an exact prediction of the later queries [Q45, Q105]. A query to the model can be answered from memory and does not prove a database access (inference). Separate widgets and models therefore suggest themselves for the folder structure and the flat result list (inference). The return channel runs through event tables or `Bind` there, command events rise to the parent window [Q42]. For programmatic text changes there is `ChangeValue()` without a text event and `SetValue()` with an event [Q43]. Both mark the field as not modified. `SetValue()` puts the insertion point at the beginning, except with an unchanged value, for `ChangeValue()` the header documentation names no such exception [C, Q122]. The blanket rule "always `ChangeValue()`" is therefore too coarse. It is better to write only if the value differs and to use `ChangeValue()` where no event is wanted (inference). Echo and loop are different things (5.6).
- **Architecture patterns (6.6):** The layout of tree, list and document view is not automatically PAC. As a description, a PAC-like coordination between the partial views, each with an internal model/view, fits. The main window coordinates, the three partial views talk to each other only through their mediation layer, for example when the selection in the tree fills the list. Because wxWidgets, to my knowledge, brings no end-to-end data binding [H], MVP suggests itself for forms, with Passive View or Supervising Controller. The presenter then controls the update of the view in one place and can intercept echo events there, the domain data stays in the model [Q107] (inference).
- **Document view (PDFium):** The header `fpdfview.h` records that no PDFium API is thread-safe. Calls are to come from a single thread, otherwise the application itself has to make sure that two calls never run at the same time [Q81]. A mutex per document does not suffice for this, because the rule applies to all calls (inference). The obvious choice is a shared background thread for all PDFium calls, which renders pages on demand and keeps them in a bounded cache. The UI adopts a result only if document, page and request are still current. Superseded jobs that are still waiting should be sorted out before rendering, the visible page has priority over thumbnails. If individual running jobs block the preview for too long, PDFium offers progressive rendering with pause and continuation (`FPDF_RenderPageBitmap_Start`, `FPDF_RenderPage_Continue`, pause callback `NeedToPauseNow`) [Q106]. The serialization rule continues to apply (inference). Navigation, zoom, text selection and accessibility of the view are additional integration effort (inference).
- **License:** Permissive licenses and the wxWindows Library Licence with its exception for binary distribution (section 8) are the least complicated for commercial distribution (inference, not legal advice). Multi-licensing models (Slint, JUCE) demand a deliberate decision. For delivery, every component including PDFium belongs in a license audit (template below).
- **Result:** For the C++ DMS, wxWidgets 3.4.x is a plausible starting point [F, Q79, Q80]. The earlier recommendation named 3.3, the stable 3.4 series has been available since 2026-12-12, and its release notes recommend it for new applications [Q80]. Folder structure and flat result list get separate models, the document view runs with PDFium behind an interface of its own, and a shared background thread initially coordinates all PDFium calls. If freely exchangeable skins are an essential product goal, Slint (Royalty-free with attribution duty, C++ binding in the repository [C]) and RmlUi belong in the comparison on the same tasks (table below). I have not carried out this comparison.

**Prototype tasks for the comparison (inference).**

| Task | What is checked | Success criterion (proposal) |
|---|---|---|
| 1 Folder tree with very many nodes | Load children only on expanding, selection, keyboard | Expanding stays smooth, memory does not grow with the total number of nodes |
| 2 Flat result list with very many rows | Virtual list (`wxListCtrl` with `wxLC_REPORT` and `wxLC_VIRTUAL`), sorting, multiple selection, behavior on macOS. Compare two result sets of different size with the same number of visible rows and the same scroll sequence. Count model queries, cache hits, database accesses, memory and time to the first visible row separately. Then select all results, deselect two, re-sort and check the affected document IDs in a side-effect-free preview | The list loads the data needed for display and may preload to a limited extent. On opening and normal scrolling, no complete result objects are created for all rows. After multiple selection and sorting, the selection still comprises the same document IDs, and a bulk selection is processed correctly even without an individual event per row. Server-side sorting may take the entire data set into account |
| 3 Display a PDF page | Rendering on the shared PDFium thread, zoom, text selection, discarding stale requests. Open document A at a low zoom level, switch to B at once and request A on the same page with a different zoom level. Sort out waiting superseded jobs before rendering, prefer the visible page over thumbnails, check progressive rendering for long-running jobs [Q106] | The UI stays usable. First and last result have the same document ID and page number, only the current job (request ID) may change the display |
| 4 Text input with draft and echo | IME input (for example Japanese), programmatic change while typing, `SetValue()` and `ChangeValue()` with changed and with unchanged text, recording event count, insertion point and modified flag separately | The cursor does not jump, there is no event storm. After the settled commit time the model contains the accepted value, before that the field may differ as a draft. An older response does not overwrite a newer input |
| 5 Operation without a mouse and with a screen reader | Focus order, names of the elements, high contrast, dark mode | All functions are reachable by keyboard, the screen reader announces meaningful names |

**Test cases on input draft and late messages (inference).**

| Test case | Expectation |
|---|---|
| IME composition in progress, the model is updated | The draft is kept, or the application handles the conflict expressly. |
| Change is confirmed | The model contains the accepted value. The field shows the presentation intended for it. |
| User cancels | The application discards the local draft and shows the value that is valid under the conflict rule. |
| An older echo arrives after a newer change | The older notification does not overwrite the newer input. |

**License audit (template, inference).** Record per component:

| Component | Version or commit | Where the license is found | License | Chosen option or exception | Bundled third-party components |
|---|---|---|---|---|---|
| wxWidgets | 3.4.x, fix the patch level | `docs/licence.txt` | wxWindows Library Licence 3.1 [M] | Exception for binary distribution | to be determined |
| PDFium | fix the commit | `LICENSE` | BSD-style and Apache 2.0, two texts [Q91] | clarify which text applies to which part | to be determined, not in `LICENSE` |
| Every further component | | | | | |

---

## Appendix A: Repository measurements (as of 2026-12-15)

**Method.** Access through the GitHub API was not enabled in this session. Instead I created a shallow, blobless clone of the default branch per repository and read the date and ID of the last commit and the license files in the root directory. The first measurement had not recorded IDs, so I measured all repositories again on 2026-12-15 (ID: the first ten digits of the commit hash). For nine repositories only the commit dates changed in the process, because new commits had been added. The names of the license files and the first lines of the respective first file stayed the same. The date is the commit date in the time zone of the commit, for ThorVG therefore 2026-12-16. For wxWidgets the license file is not in the root directory but in `docs/`. GTK and Qt are GitHub mirrors of the originals (GNOME/gtk, qt/qtbase). "/" means that two license files are present, the relation ("or") I have not checked in the README.

| Library | Repository | License according to file | Last commit | ID |
|---|---|---|---|---|
| AccessKit | AccessKit/accesskit | Apache-2.0 / MIT (+ `LICENSE.chromium`) | 2026-12-14 | `c186b6fe24` |
| Avalonia | AvaloniaUI/Avalonia | MIT | 2026-12-15 | `609c2350ee` |
| Blitz | DioxusLabs/blitz | Apache-2.0 / MIT | 2026-12-15 | `0ffca45221` |
| CEF | chromiumembedded/cef | BSD-style | 2026-12-10 | `148aa70c7f` |
| Clay | nicbarker/clay | zlib | 2026-05-20 | `e6cc36941a` |
| Compose Multiplatform | JetBrains/compose-multiplatform | Apache-2.0 | 2026-12-15 | `9aafcf6016` |
| Dioxus | DioxusLabs/dioxus | Apache-2.0 / MIT | 2026-12-14 | `8868c61ff7` |
| egui | emilk/egui | MIT / Apache-2.0 (two license files); Cargo manifest read at the same revision: `MIT OR Apache-2.0` | 2026-12-15 | `f00011a4c0` |
| Electron | electron/electron | MIT | 2026-12-14 | `f23f68dc5b` |
| Floem | lapce/floem | MIT | 2026-12-15 | `216c2c4431` |
| FLTK | fltk/fltk | "FLTK License": LGPL with exceptions (wording of the exceptions see Q90) | 2026-12-14 | `ed281e0494` |
| Flutter | flutter/flutter | BSD-style | 2026-12-15 | `f30a415b8d` |
| GNUstep libs-gui | gnustep/libs-gui | LGPL 2.1 (`COPYING.LIB`; file header of `Source/NSButtonCell.m`: "version 2 … or any later version"), measured differently, see below | 2026-12-20 | `b9c1b5d4ed` |
| Godot | godotengine/godot | MIT | 2026-12-14 | `2940f7956a` |
| GTK | GNOME/gtk (mirror) | LGPL (`COPYING` contains the text of the LGPL 2; `meson.build` names `LGPL-2.1-or-later`, read at `beef59a`) | 2026-12-14 | `09b18c3fcb` |
| iced | iced-rs/iced | MIT | 2026-12-11 | `1778a675d3` |
| Dear ImGui | ocornut/imgui | MIT | 2026-12-14 | `75cba176bc` |
| JUCE | juce-framework/JUCE | AGPLv3 / commercial JUCE license | 2026-12-11 | `70ab2dbca5` |
| Kivy | kivy/kivy | MIT | 2026-12-15 | `ffe2172c27` |
| libui-ng | libui-ng/libui-ng | MIT | 2025-03-15 | `43ba1ef553` |
| LVGL | lvgl/lvgl | MIT | 2026-12-15 | `125900d519` |
| Makepad | makepad/makepad | MIT | 2026-12-02 | `15cf31c3a0` |
| .NET MAUI | dotnet/maui | MIT | 2026-12-15 | `467c3a1869` |
| microui | rxi/microui | MIT | 2024-08-13 | `0850aba860` |
| NewGUI | dirkjink/NewGUI | MIT (`LICENSE`, "The NewGUI Authors", 2026) | 2026-12-15 | `5f49ce1ee2` |
| Nuklear | Immediate-Mode-UI/Nuklear | MIT or second alternative (public domain, not read) | 2026-12-13 | `915127a78a` |
| OpenJFX | openjdk/jfx | GPLv2 (file header); `LICENSE` additionally contains the Classpath Exception, which applies only to files with the corresponding header (Q89) | 2026-12-14 | `ae43fee68f` |
| Qt (qtbase) | qt/qtbase (mirror) | Folder `LICENSES` (multi-licensing), root file `licenseRule.json` | 2026-12-15 | `b7dedda388` |
| React Native | facebook/react-native | MIT | 2026-12-15 | `84c01212ea` |
| Rive (runtime) | rive-app/rive-runtime | MIT | 2026-12-15 | `b463aec257` |
| RmlUi | mikke89/RmlUi | MIT | 2026-12-13 | `8f7729032e` |
| Skia | google/skia | BSD-style | 2026-12-15 | `ec9f27dbb1` |
| Slint | slint-ui/slint | GPLv3 / Royalty-free 2.0 / Software 4.0 (folder `LICENSES`); documentation and examples MIT | 2026-12-15 | `53dee762f1` |
| SWT | eclipse-platform/eclipse.platform.swt | EPL-2.0 | 2026-12-14 | `25b20b2aa6` |
| Tauri | tauri-apps/tauri | Apache-2.0 / MIT | 2026-12-15 | `11a0020358` |
| ThorVG | thorvg/thorvg | MIT | 2026-12-16 | `fe22b3b950` |
| Uno Platform | unoplatform/uno | Apache-2.0 | 2026-12-15 | `6b59ef1910` |
| Vello | linebender/vello | Apache-2.0 / MIT | 2026-12-15 | `237b71a3e0` |
| webview/webview | webview/webview | MIT | 2026-10-22 | `f244320ab0` |
| WinForms | dotnet/winforms | MIT | 2026-12-14 | `48b1155ed0` |
| WinUI | microsoft/microsoft-ui-xaml | MIT | 2026-12-15 | `fd16f629a8` |
| WPF | dotnet/wpf | MIT | 2026-12-14 | `1300aebcf8` |
| wxWidgets | wxWidgets/wxWidgets | Root directory without a license file; `docs/licence.txt`: wxWindows Library Licence, version 3.1, with an exception for binary distribution | 2026-12-13 | `083d5055dd` |
| Xilem | linebender/xilem | Apache-2.0 | 2026-12-15 | `1d3c281803` |

**Counting for NewGUI.** The numbers come from `git ls-files` in the clone (HEAD `5f49ce1`): 2,690 versioned files, 680 of them with the extension `.cpp`, `.hpp` or `.mm`, together 214,536 lines (`wc -l`). There are no exclusions, so the number includes tests, fuzz and benchmark code. Of these, 156,182 lines are in `libngui/libngui` and 56,103 in `libngui/tests`. That is a size and not a statement about quality or maintainability.

**Measurement and counting for GNUstep libs-gui (2026-12-21).** Unlike the other repositories, measured in an existing local checkout of `master` and not in a new shallow clone. I did not compare the checkout with the remote, so later commits may exist. The date is the commit date of HEAD. Counting: `grep -c "GSTheme theme"` over `Source/*.m`, 45 of 328 files contain at least one call. That says how widely the theme is used, not how much of the drawing runs through it.

**Revisions of the source code readings [C].** The tag [C] refers to the following revisions. Some of the clones come from earlier sessions of the conversation and therefore differ from the new measurement above.

| Repository | Revision | Read |
|---|---|---|
| dirkjink/NewGUI | `5f49ce1ee2` (2026-12-15) | README, `docs/feature-overview.md`, `libngui/libngui/handler.hpp`, `view.hpp`, `window.hpp`, `window.cpp`, `messenger.cpp`, `widgets/control.*`, `widgets/slider.cpp`, `widgets/spinner.cpp`, `ngui_demo/ngui_demo/ngui_demo.cpp` |
| wxWidgets/wxWidgets | `083d505` (2026-12-13) | `docs/licence.txt`, `interface/wx/dataview.h`, `listctrl.h`, `textentry.h` (the C++ header original, not the wxPython docs) |
| gnustep/libs-gui | `b9c1b5d4ed` (2026-12-20), local checkout | `COPYING.LIB`, `README.md`, `configure.ac` (BSD section), file list of commit `4de89af` (Haiku), `.github/workflows/main.yml` (`runs-on`), `Source/GSTheme.m` (theme bundles), `NSButtonCell.m`, `NSColor.m` (`initSystemColors`), `NSControl.m` (`setStringValue:`), `NSApplication.m` (`targetForAction:`, main-thread comment), `NSView.m` (main-thread comments), `NSTableView.m` (`dataSource`), `NSAccessibility.m`, `GSLayoutManager.m` (bidi attribute); file lists of `Source/`, `Images/`, `Panels/` |
| ocornut/imgui | local checkout 1.93.1 WIP, ID not recorded | `imgui_widgets.cpp` (also `TreeNodeSetOpen`), `imgui_internal.h` |
| emilk/egui | `9c20804709` (2026-11-17) for `max_passes`, `ui.rs` and `collapsing_header.rs`; `f00011a4c0` (2026-12-15) for `Cargo.toml`; tag `0.38.0` (`41b4e10`, 2026-12-01) for the CHANGELOG | `crates/egui/src/context.rs`, `ui.rs`, `containers/collapsing_header.rs`, `Cargo.toml`, `CHANGELOG.md` |
| GNOME/gtk (mirror) | `beef59a` (2026-11-18) | `meson.build`, `COPYING`, `gtk/gtkwidget.c`, `docs/reference/gtk/running.md` |
| slint-ui/slint | `1c002a9` (2026-11-18) for the language reference, `53dee76` (2026-12-15) for `LICENSES` | `two-way-bindings.mdx`, `callbacks.mdx`, `api/cpp` |

## Appendix B: Sources

I found the web sources through search and evaluated only the passages visible in the search results, not the complete pages. The sources Q66, Q69, Q70 and everything from Q79 on (except Q103, source code [C]), by contrast, I read through a fetch tool that returns summaries of the pages and mostly no full text. Exception: for Q114 the Markdown version of the page was available in full text. Statements from them are subject to the reservation of this summary. Findings with the tag [F] come from local source code checkouts of earlier sessions (Dear ImGui 1.93.1 WIP, egui 0.37.0 or `main` of 2026-11-17) and have no URL.

| No. | Source | URL |
|---|---|---|
| Q1 | Slint: license file (moving link to whatever the current state is, does not permanently document earlier states; fixed revisions see Appendix A) | https://raw.githubusercontent.com/slint-ui/slint/HEAD/LICENSE.md |
| Q2 | Slint: FAQ (licenses) | https://raw.githubusercontent.com/slint-ui/slint/HEAD/FAQ.md |
| Q3 | Wikipedia: Scaleform GFx | https://en.wikipedia.org/wiki/Scaleform_GFx |
| Q4 | AWN and PocketGamer.biz: Autodesk discontinues middleware | https://www.awn.com/print/news/autodesk-discontinues-game-engine-middleware-line · https://www.pocketgamer.biz/autodesk-kills-off-game-middleware-products |
| Q5 | Tauri: architecture | https://v2.tauri.app/concept/architecture/ |
| Q6 | Tauri: WebView versions | https://v2.tauri.app/reference/webview-versions/ |
| Q7 | Flutter: Impeller (docs and FAQ) | https://docs.flutter.dev/perf/impeller · https://docs.flutter.dev/to/impeller · https://flutter.googlesource.com/mirrors/engine/+/refs/heads/main/impeller/docs/faq.md |
| Q8 | The Register: Avalonia backend for MAUI; Avalonia: comparison with MAUI (vendor page) | https://www.theregister.com/2025/11/13/dotnet_maui_linux_avalonia/ · https://avaloniaui.net/maui-compare |
| Q9 | Avalonia: overview and "How it works" | https://docs.avaloniaui.net/docs/overview/what-is-avalonia · https://avaloniaui.net/How-It-Works |
| Q10 | Avalonia: native interop | https://docs.avaloniaui.net/docs/app-development/native-interop |
| Q11 | Avalonia: comparison with WinUI 3 (vendor page) | https://avaloniaui.net/winui-compare |
| Q12 | Microsoft: MAUI handlers | https://learn.microsoft.com/dotnet/maui/user-interface/handlers |
| Q13 | JetBrains: Compose Multiplatform 1.8.0, iOS stable | https://blog.jetbrains.com/kotlin/2025/05/compose-multiplatform-1-8-0-released-compose-multiplatform-for-ios-is-stable-and-production-ready/ |
| Q14 | Kotlin docs: what's new in Compose Multiplatform 1.12 | https://kotlinlang.org/docs/multiplatform/whats-new-compose-112.html |
| Q15 | Compose Multiplatform: overview (desktop, web beta) | https://kotlinlang.org/compose-multiplatform/ |
| Q16 | Compose Multiplatform: compatibility (JDK 11+) | https://kotlinlang.org/docs/multiplatform/compose-compatibility-and-versioning.html |
| Q17 | InfoQ: Compose Multiplatform for iOS (alpha, canvas-based) | https://www.infoq.com/news/2023/05/compose-multiplatform-ios-alpha |
| Q18 | GTK blog: new renderers | https://blog.gtk.org/2024/01/28/new-renderers-for-gtk/ |
| Q19 | GNOME Discourse: GSK renderer list | https://discourse.gnome.org/t/gtk-4-14-4-gtkglarea/23320 |
| Q20 | Electron: Why Electron | https://electronjs.org/docs/latest/why-electron |
| Q21 | Better Stack: Electron architecture (size example) | https://betterstack.com/community/guides/scaling-nodejs/electron-desktop-architecture/ |
| Q22 | Qt: widget styling (QStyle) | https://doc.qt.io/qt-6/qwidget-styling.html |
| Q23 | Qt: Styles Reference | https://doc.qt.io/qt/style-reference.html |
| Q24 | iced: README | https://github.com/iced-rs/iced |
| Q25 | iced on docs.rs | https://docs.rs/crate/iced/latest |
| Q26 | NoesisGUI | https://www.noesisengine.com/noesisgui/ |
| Q27 | Noesis: Unreal plugin | https://github.com/Noesis/UE4Plugin |
| Q28 | ST: X-CUBE-TOUCHGFX | https://st.com/en/embedded-software/x-cube-touchgfx.html |
| Q29 | ST community: TouchGFX only for STM32 | https://community.st.com/stm32-mcus-touchgfx-and-gui-33/we-would-like-to-know-how-to-charge-for-using-touchgfx-on-our-products-50875 · https://community.st.com/stm32-mcus-touchgfx-and-gui-33/porting-touchgfx-code-to-non-st-mcus-129161 |
| Q30 | Casey Muratori: Immediate-Mode Graphical User Interfaces (public video 2005, origin in the fall of 2002 by his account) | https://caseymuratori.com/blog_0001 |
| Q31 | Wikipedia: Immediate mode (computer graphics) | https://en.wikipedia.org/wiki/Immediate_mode_(computer_graphics) |
| Q32 | Dear ImGui Wiki: About the IMGUI paradigm | https://github.com/ocornut/imgui/wiki/About-the-IMGUI-paradigm |
| Q33 | nannou: issue on retained and immediate API | https://github.com/nannou-org/nannou/issues/383 |
| Q34 | Bitsquid: dual-mode GUIs | https://bitsquid.blogspot.com/2010/08/bitsquids-dual-mode-guis.html |
| Q35 | vvvv forum: screen-reader-accessible UI (ImGui statement) | https://forum.vvvv.org/t/making-screen-reader-accessible-ui/22777 |
| Q36 | Ziggit: Accessible immediate-mode GUIs (AccessKit, egui) | https://ziggit.dev/t/accessible-immediate-mode-guis/12210 |
| Q37 | Godot forum: accessibility | https://forum.godotengine.org/t/godot-engine-accessibility/113521 |
| Q38 | Slint: issue #32, screen reader support | https://github.com/slint-ui/slint/issues/32 |
| Q39 | Wikipedia: Immediate mode GUI | https://en.wikipedia.org/wiki/Immediate_mode_GUI |
| Q40 | Qt: Signals & Slots (callbacks as the contrast, return type, order of the slots) | https://doc.qt.io/qt-6.9/signalsandslots.html · https://doc.qt.io/qt-5.9/signalsandslots.html · https://doc.qt.io/qt-5.6/signalsandslots.html |
| Q41 | Qt: Threads and QObjects (connection types across thread boundaries) | https://doc.qt.io/qt-5.9/threads-qobject.html · https://doc.qt.io/qtforpython-6/overviews/qtdoc-threads-qobject.html · https://doc.qt.io/qt-6/threads-qobject.html · https://doc.qt.io/qt-6/qt.html#ConnectionType-enum |
| Q42 | wxWidgets: event handling (event tables, `Bind`, propagation of command events; partly older manual versions) | https://www.wxwidgets.org/manuals/2.6.3/wx_eventhandlingoverview.html · https://docs.wxpython.org/events_overview.html |
| Q43 | wxWidgets: `ChangeValue()` beside `SetValue()` (commit of 2006, comment in `textentry.h`, unit test; mirrors of the repository) | https://git.amebis.si/Amebis/wxWidgets/commit/f6519b40fe9f5e4706e02497fe01ff71c65079d6 · https://git.amebis.si/Amebis/wxWidgets/src/commit/aa47c15abdbd582c5a7c78d745412c15e4c41b45/include/wx/textentry.h · https://git.saurik.com/wxWidgets.git/blob/301d7a0da67f917447e4f594a85a218eea4e003b:/tests/controls/textctrltest.cpp |
| Q44 | Expo: Controlled components (React Native `TextInput`, vendor documentation); Expo UI `TextInput` with worklet | https://docs.expo.dev/guides/controlled-components/ · https://docs.expo.dev/versions/v58.0.0/sdk/ui/universal/textinput/ |
| Q45 | Microsoft: virtual list-view controls (`LVS_OWNERDATA`, `LVN_GETDISPINFO`) | https://learn.microsoft.com/windows/win32/controls/list-view-controls-overview · https://learn.microsoft.com/en-us/cpp/mfc/virtual-list-controls?view=msvc-160 · https://learn.microsoft.com/ar-sa/previous-versions/visualstudio/visual-studio-2010/ye4z8x58(v=vs.100) |
| Q46 | Android: Compose UI Architecture (unidirectional data flow) and State | https://developer.android.com/develop/ui/compose/architecture · https://developer.android.com/develop/ui/compose/state |
| Q47 | Slint: reactivity, properties, callbacks (warning on change callbacks from the 1.8.0 docs) | https://docs.slint.dev/latest/docs/slint/guide/language/concepts/reactivity/ · https://docs.slint.dev/latest/docs/slint/guide/language/coding/functions-and-callbacks/ · https://releases.slint.dev/1.8.0/docs/slint/src/language/syntax/properties |
| Q48 | LVGL: events (`lv_obj_add_event_cb`, order, bubbling) | https://docs.lvgl.io/9.0/overview/event.html · https://github.com/lvgl/lvgl/blob/2575978e66cd13d8c31187609d49eb591971d08e/docs/overview/event.rst |
| Q49 | Microsoft: WPF Routed Events; Marking Routed Events as Handled | https://learn.microsoft.com/en-us/dotnet/framework/wpf/advanced/routed-events-overview · https://learn.microsoft.com/en-us/previous-versions/dotnet/netframework-3.0/ms747183(v=vs.85) |
| Q50 | Microsoft: WPF threading model, `DispatcherObject`, WPF architecture (dispatcher uses User32 messages) | https://learn.microsoft.com/dotnet/api/system.windows.threading.dispatcherobject · https://learn.microsoft.com/dotnet/desktop/wpf/advanced/threading-model · https://msdn.microsoft.com/en-us/library/ms750441 |
| Q51 | Microsoft and winprog.org: Win32 messages, message loop, `SendMessage`/`PostMessage` | https://learn.microsoft.com/windows/win32/winmsg/about-messages-and-message-queues · https://learn.microsoft.com/en-ie/Windows/Win32/learnwin32/window-messages · https://learn.microsoft.com/en-ie/Windows/Win32/winmsg/messages-and-message-queues · https://winprog.org/tutorial/message_loop.html |
| Q52 | GNOME: GObject signals | https://docs.gtk.org/gobject/signals.html |
| Q53 | Apple: Target-Action (archived document) | https://developer.apple.com/library/mac/documentation/General/Conceptual/CocoaEncyclopedia/Target-Action/Target-Action.html |
| Q54 | Dear ImGui: README (Usage) and FAQ (comparison with classic toolkits; mirror of the FAQ) | https://github.com/ocornut/imgui · https://flutter.googlesource.com/third_party/imgui/+/refs/heads/master/docs/FAQ.md |
| Q55 | Unofficial iced guide: architecture | https://jl710.github.io/iced-guide/quickstart/2_architecture.html |
| Q56 | Qt blog: Dark Mode on Windows 11 with Qt 6.5 (February 2023; the Japanese version is a translation of the same post) | https://www.qt.io/blog/dark-mode-on-windows-11-with-qt-6.5 · https://www.qt.io/ja-jp/blog/dark-mode-on-windows-11-with-qt-6.5 |
| Q57 | Qt: source code of the plugin for the style `windows11` (only from Windows 11 on, otherwise fallback to `windowsvista`) | https://qt-project.org/doc/d7/d0b/qtbase_2src_2plugins_2styles_2modernwindows_2main_8cpp_source.html |
| Q58 | Qt: FluentWinUI3 style for Qt Quick Controls | https://doc.qt.io/qt-6.9/qtquickcontrols-fluentwinui3.html · https://doc.qt.io/qt-6.12/qtquickcontrols-fluentwinui3.html |
| Q59 | Flutter: moving Material and Cupertino into packages of their own (blog on the vendor site and migration docs) | https://flutter.dev/blog/decoupling-material-cupertino · https://docs.flutter.dev/release/breaking-changes/material-ui-and-cupertino-ui |
| Q60 | Fowler: GUI Architectures | https://www.martinfowler.com/eaaDev/uiArchs.html |
| Q61 | Fowler: Passive View (2006-07-18) | https://www.martinfowler.com/eaaDev/PassiveScreen.html |
| Q62 | Fowler: Supervising Controller (2006-06-19) | https://www.martinfowler.com/eaaDev/SupervisingPresenter.html |
| Q63 | Fowler: Retirement note for Model View Presenter Pattern (2006-07-11) | https://martinfowler.com/eaaDev/ModelViewPresenter.html |
| Q64 | Fowler: Organizing Presentation Logic | https://martinfowler.com/eaaDev/OrganizingPresentations.html |
| Q65 | Reenskaug: The original MVC reports (1979), University of Oslo | https://duo.uio.no/handle/10852/9621 |
| Q66 | Krasner, Pope: A Cookbook for Using the Model-View-Controller User Interface Paradigm in Smalltalk-80 (1988) | https://ics.uci.edu/~dfredmil/ics227-SQ04/papers/KrasnerPope88.pdf |
| Q67 | Wikipedia: Presentation–abstraction–control (secondary source) | https://en.wikipedia.org/wiki/Presentation%E2%80%93abstraction%E2%80%93control |
| Q68 | Wiley book on Pattern-Oriented Software Architecture (O'Reilly platform), chapter "Understanding PAC"; authors and edition not verified | https://www.oreilly.com/library/view/pattern-oriented-software-architecture/9781119963998/chap14-sec001.html |
| Q69 | Calvary, Coutaz, Nigay: From Single-User Architectural Design to PAC* (CHI 97) | https://chi1997.acm.org/proceedings/paper/jcc.html |
| Q70 | Cai, Kapila, Pal: HMVC: The layered pattern for developing strong client tiers (JavaWorld, 2000-07-21) | https://www.infoworld.com/article/2076128/hmvc--the-layered-pattern-for-developing-strong-client-tiers.html · https://www.infoworld.com/article/2162000/hmvc-the-layered-pattern-for-developing-strong-client-tiers.html (fetched) |
| Q71 | Cai, Kapila, Pal: HMVC, part 4 (example application with parent-child controllers) | https://www.computerworld.com/article/1389704/hmvc-the-layered-pattern-for-developing-strong-client-tiers-part-4-this-hierarchical-model-eases-t.html |
| Q72 | Wikipedia: Hierarchical model–view–controller (secondary source; also names the letter to the editor "Is HMVC PAC?") | https://en.wikipedia.org/wiki/Hierarchical_model%E2%80%93view%E2%80%93controller |
| Q73 | Wikipedia: Model–view–presenter (secondary source) | https://en.wikipedia.org/wiki/Model%E2%80%93view%E2%80%93presenter |
| Q74 | Microsoft: Model-View-Presenter variants Passive View and Supervising Controller | https://msdn.microsoft.com/en-us/library/ff709839.aspx |
| Q75 | Larman: Model-View Separation (excerpt from "Applying UML and Patterns") | https://courses.cs.duke.edu/compsci308/spring24/readings/larman_model_view_separation.pdf |
| Q76 | NewGUI: README (the conversation partner's project, at `5f49ce1`) | https://github.com/dirkjink/NewGUI/blob/5f49ce1ee2d44cdf04a7d80f1361ec5b5c2dc5f2/README.md |
| Q77 | NewGUI: specification of the canvas layer, draft 0.7 (at `5f49ce1`) | https://github.com/dirkjink/NewGUI/blob/5f49ce1ee2d44cdf04a7d80f1361ec5b5c2dc5f2/docs/canvas-core-profile-specification.md |
| Q78 | NewGUI: feature overview, section 2.2 "Each window has its own thread" (at `5f49ce1`) | https://github.com/dirkjink/NewGUI/blob/5f49ce1ee2d44cdf04a7d80f1361ec5b5c2dc5f2/docs/feature-overview.md |
| Q79 | wxWidgets: announcement of 3.4.0 of 2026-12-12 (first stable version of the new series, dark mode support in wxMSW) | https://wxwidgets.org/news/2026/12/wxwidgets-3.4.0-released/ |
| Q80 | wxWidgets: GitHub release 3.4.0 (recommendation for new applications) | https://github.com/wxwidgets/wxwidgets/releases |
| Q81 | PDFium: `fpdfview.h` (rule on thread safety) | https://pdfium.googlesource.com/pdfium/+/refs/heads/main/public/fpdfview.h |
| Q82 | React Native: release 0.82 (New Architecture as the only architecture, post of 2025-10-08) | https://reactnative.dev/blog/2025/10/08/react-native-0.82 |
| Q83 | Potel: MVP, Model-View-Presenter, The Taligent Programming Model for C++ and Java (1996); read only through the summary of the fetch tool, the host was blocked in the shell | https://wildcrest.com/Potel/Portfolio/mvp.pdf |
| Q84 | Avalonia: breaking changes in version 12 (Direct2D backend removed) | https://docs.avaloniaui.net/docs/avalonia12-breaking-changes |
| Q85 | Qt blog: Qt 6.5 LTS Released (post of 2023-04-03, names dark mode on Windows) | https://www.qt.io/blog/qt-6.5-lts-released |
| Q86 | KDE Frameworks: API documentation `KSvg::Svg` | https://api.kde.org/frameworks/ksvg/html/classKSvg_1_1Svg.html |
| Q87 | Qt: `QLineEdit` (`textChanged` and `textEdited`) | https://doc.qt.io/qt-6/qlineedit.html |
| Q88 | Slint: pricing and license models | https://slint.dev/pricing |
| Q89 | OpenJFX: `LICENSE` (GPLv2 and Classpath Exception) | https://github.com/openjdk/jfx/blob/master/LICENSE |
| Q90 | FLTK: license text with exceptions | https://www.fltk.org/COPYING.php |
| Q91 | PDFium: `LICENSE` | https://pdfium.googlesource.com/pdfium/+/refs/heads/main/LICENSE |
| Q92 | Microsoft: WPF, controlling when `TextBox.Text` updates the source (`UpdateSourceTrigger`) | https://learn.microsoft.com/en-us/dotnet/desktop/wpf/data/how-to-control-when-the-textbox-text-updates-the-source |
| Q93 | Qt: QML, property bindings (removal by assignment, `Qt.binding()`) | https://doc.qt.io/qt-6/qtqml-syntax-propertybinding.html |
| Q94 | Android: Jetpack Compose, text input (`TextFieldState`) | https://developer.android.com/develop/ui/compose/text/user-input |
| Q95 | Microsoft: `WM_NOTIFY` | https://learn.microsoft.com/en-us/windows/win32/controls/wm-notify |
| Q96 | Microsoft: `BindingSource` (Windows Forms) | https://learn.microsoft.com/en-us/dotnet/api/system.windows.forms.bindingsource |
| Q97 | Android: Data Binding Library | https://developer.android.com/topic/libraries/data-binding |
| Q98 | TouchGFX: screen definition and MVP | https://support.touchgfx.com/docs/development/ui-development/software-architecture/screen-definition-and-mvp |
| Q99 | Xilem: README | https://github.com/linebender/xilem · https://raw.githubusercontent.com/linebender/xilem/main/xilem/README.md |
| Q100 | Floem: README | https://github.com/lapce/floem |
| Q101 | Tauri: Windows installer (WebView2 installation modes, fixed runtime) | https://v2.tauri.app/distribute/windows-installer/ |
| Q102 | W3C: SVG 2 (chapters on scripts, events and text wrapping) | https://www.w3.org/TR/SVG2/ |
| Q103 | NewGUI: source code of the setters and the demo handlers (the conversation partner's project, at `5f49ce1`) | https://github.com/dirkjink/NewGUI/blob/5f49ce1ee2d44cdf04a7d80f1361ec5b5c2dc5f2/libngui/libngui/widgets/spinner.cpp#L199-L222 · https://github.com/dirkjink/NewGUI/blob/5f49ce1ee2d44cdf04a7d80f1361ec5b5c2dc5f2/libngui/libngui/widgets/slider.cpp#L343-L356 · https://github.com/dirkjink/NewGUI/blob/5f49ce1ee2d44cdf04a7d80f1361ec5b5c2dc5f2/ngui_demo/ngui_demo/ngui_demo.cpp#L684-L689 · https://github.com/dirkjink/NewGUI/blob/5f49ce1ee2d44cdf04a7d80f1361ec5b5c2dc5f2/ngui_demo/ngui_demo/ngui_demo.cpp#L707-L712 · https://github.com/dirkjink/NewGUI/blob/5f49ce1ee2d44cdf04a7d80f1361ec5b5c2dc5f2/libngui/libngui/handler.hpp#L30-L32 |
| Q104 | Slint: language reference, two-way bindings (`<=>`) | https://docs.slint.dev/latest/docs/slint/reference/language/two-way-bindings/ |
| Q105 | Microsoft: `LVN_ODCACHEHINT` (the hint is not an exact prediction of the later queries) | https://learn.microsoft.com/en-us/windows/win32/controls/lvn-odcachehint |
| Q106 | PDFium: `fpdf_progressive.h` (progressive rendering with pause callback) | https://pdfium.googlesource.com/pdfium/+/refs/heads/main/public/fpdf_progressive.h |
| Q107 | Fowler: Passive View | https://martinfowler.com/eaaDev/PassiveScreen.html |
| Q108 | Fowler: Supervising Controller | https://martinfowler.com/eaaDev/SupervisingPresenter.html |
| Q109 | RmlUi: data binding | https://mikke89.github.io/RmlUiDoc/pages/data_bindings.html |
| Q110 | RmlUi: render interface | https://mikke89.github.io/RmlUiDoc/pages/cpp_manual/interfaces/render.html |
| Q111 | React Native: render pipeline (React Shadow Tree, tree diffing) | https://reactnative.dev/architecture/render-pipeline |
| Q112 | TouchGFX: code structure (generated base classes) | https://support.touchgfx.com/docs/development/ui-development/software-architecture/code-structure |
| Q113 | SDL3 wiki: `SDL_CreateWindow` and `SDL_PollEvent` (notes on thread safety) | https://wiki.libsdl.org/SDL3/SDL_CreateWindow · https://wiki.libsdl.org/SDL3/SDL_PollEvent |
| Q114 | Apple: `UIControl.addTarget(_:action:for:)` | https://developer.apple.com/documentation/uikit/uicontrol/addtarget(_:action:for:) |
| Q115 | Qt: `QObject::disconnect` | https://doc.qt.io/qt-6/qobject.html#disconnect |
| Q116 | Qt: licensing (modules under GPL, tools, examples) | https://doc.qt.io/qt-6/licensing.html |
| Q117 | Qt: releases (LTS, access to patch releases) | https://doc.qt.io/qt-6/qt-releases.html |
| Q118 | Android: Jetpack Compose, side effects (`produceState`) | https://developer.android.com/develop/ui/compose/side-effects |
| Q119 | Microsoft: window procedures (per window class) | https://learn.microsoft.com/en-us/windows/win32/winmsg/about-window-procedures |
| Q120 | Microsoft: WPF, binding declarations (binding modes) | https://learn.microsoft.com/en-us/dotnet/desktop/wpf/data/binding-declarations-overview |
| Q121 | Qt: QML type `Binding` | https://doc.qt.io/qt-6/qml-qtqml-binding.html |
| Q122 | wxPython: `wx.TextEntry` (`SetValue` and `ChangeValue`) | https://docs.wxpython.org/wx.TextEntry.html |
| Q123 | NewGUI: tree of views (ownership of the children, root view of the window, DisplayList per view; the conversation partner's project, at `5f49ce1`) | https://github.com/dirkjink/NewGUI/blob/5f49ce1ee2d44cdf04a7d80f1361ec5b5c2dc5f2/libngui/libngui/view.hpp#L190-L204 · https://github.com/dirkjink/NewGUI/blob/5f49ce1ee2d44cdf04a7d80f1361ec5b5c2dc5f2/libngui/libngui/view.hpp#L769-L773 · https://github.com/dirkjink/NewGUI/blob/5f49ce1ee2d44cdf04a7d80f1361ec5b5c2dc5f2/libngui/libngui/window.hpp#L232-L251 · https://github.com/dirkjink/NewGUI/blob/5f49ce1ee2d44cdf04a7d80f1361ec5b5c2dc5f2/libngui/libngui/window.cpp#L508-L510 |

**Note on Q76 to Q78, Q103 and Q123.** These are files from the conversation partner's repository and therefore not independent evidence. A second review could not fetch the links. The commit itself is present in my clone, whether the repository is visible to third parties I have not checked. The links point to the commit `5f49ce1` (HEAD of 2026-12-15) so that the statements can be checked even after later changes.

## Appendix C: Not verified

- Text stack and accessibility of most libraries (I examined only Dear ImGui and egui in the source code [F], GNUstep libs-gui partially and without its backend [C]).
- I have neither built nor run GNUstep libs-gui. The backend libs-back (drawing, fonts, shaping, IME connection) and theme bundles such as WinUXTheme are not in the repository, and I have not read them. Who draws the window frames (window manager or backend) depends on the configuration [H].
- License terms of Noesis, Sciter, Ultralight, Coherent, Qt for MCUs and Embedded Wizard; whether the exception of the wxWindows Library Licence applies to all parts of wxWidgets (only `docs/licence.txt` read); the relation ("or") for the dual-licensed Rust projects other than egui; which files of OpenJFX carry the Classpath Exception in the header; which PDFium license text applies to which part and which third-party components are bundled.
- License, maturity and activity of ugui; license of the Rive editor.
- Run-time RAM and CPU load of a library; actual rendering (screenshots).
- Whether the statements from forums and vendor pages (Q8, Q11, Q35 to Q37, Q44, Q54, Q59) are current beyond the state of the search results.
- The return channel assignment in the matrix (section 7) rests for the most part on background knowledge [H]. Checked against documentation I have only Qt, GTK, wxWidgets, Cocoa, Win32, WPF, Compose, Slint, LVGL, iced and Dear ImGui (section 5).
- An echo on programmatic changes is documented for wxWidgets [Q43], Qt (`QLineEdit::textChanged` also with `setText()` [Q87]) and, in the source code, NewGUI (5.6, only `Control`, `Slider` and `Spinner` read there [C]). For GTK, Apple's Cocoa and WinForms I have not checked it, for GNUstep libs-gui only `-[NSControl setStringValue:]` (5.6).
- That the Qt style `windowsvista` draws through UxTheme is documented [Q56]. How the style `macos` draws I have not checked. The state of the official Liquid Glass implementation in Flutter is open, the blog names only ongoing work [Q59].
- The statements on React Native come from Expo documentation (vendor page) and hold only for the versions described there [Q44].
- Section 6.6 rests on search excerpts. I have not opened the originals by Reenskaug (1979) and Coutaz (1987). Potel's publication (1996) I could read only through the summary of a fetch tool (Q83), wording and page references are not verified. On PAC, HMVC and MVP several statements rely on Wikipedia as a secondary source (Q67, Q72, Q73).
- That views and controllers in Smalltalk-80 are dependents of the model is documented by Q66 (sections on dependents and the interaction cycle). For this I read the summary of a fetch tool and adopted no page numbers. Not documented is the assignment of the representatives to the patterns (Qt and Swing to MVC, wxWidgets to MVP).
- Whether PAC and HMVC are equivalent is disputed (Q72). The distinction in 6.6 relies on Q69 (PAC) and Q70 (HMVC), which I read as fetch summaries, not on a source that compares the two.
- Whether a toolkit prescribes PAC as its programming model I have not checked systematically. The statement in 6.6 that I know of none is not negative evidence.
- I have neither built nor run NewGUI. Weight, run time, the pixel equality of the backends, accessibility and the limitations of drag & drop under Wayland come from the README (Q76) and are not verified.
- That the layout of NewGUI is based on constraints is stated in the README. I read only the size queries (`min_size`, `max_size`, `preferred_size`) and the file names of the layout module, not the solver.
- Whether NewGUI has mobile or web targets I checked only through a search for android, ios, emscripten and wasm in CMake, JSON and Markdown files. Only `docs/feature-overview.md` and ADR-099 were found. I have not read the hit in ADR-099.
- The finding on NewGUI concerns the state of the shallow clone of 2026-12-15 (HEAD `5f49ce1`), the README calls the project an early draft without a stable API.
- Whether the demo chain in NewGUI forms no loop at run time I have not run but read from the setter implementations (Q103). A test could first call `Spinner::set_value()` with the same value and count the messages sent, second replace the slider setter with a variant that sends events and check whether the check in the spinner ends the chain, third record the messages during fast dragging with a simultaneous programmatic change and fourth check whether an older message with an old value is still delivered and adopted after a more recent input (see 5.6).
- The SDL3 wiki says of `SDL_CreateWindow` and `SDL_PollEvent` that they should be called only on the main thread [Q113]. A thread per window (Q78) would be compatible with this only if such calls are relayed to the main thread (inference). How NewGUI actually implements this I have not checked.
- Also not checked against primary sources are: the dependence of the Windows visual styles on Common Controls and manifest (1.1), the platform-dependent adaptations of Flutter (1.2), text stack and accessibility of RmlUi and the other engines of subtype 1.3c, the order of slots across several event loops (5.3) and the validity period of the `lParam` pointer with `WM_NOTIFY` (5.4, inferred from the semantics of `SendMessage`).
- The statement on value-based Compose fields (5.5) comes from the summary of the Android page (Q94) and holds for Jetpack Compose. For Compose Multiplatform I have not checked it.
- egui findings with [F] refer to 0.37.0 or `main` of 2026-11-17. Version 0.38.0 was released on 2026-12-01. I read only its CHANGELOG on `EmbeddedView`, the remaining findings I have not rechecked for 0.38.0.
- The GTK license statements do not agree in wording (`COPYING`, `meson.build`, file header). What is decisive for delivery is the check of the files in the revision actually used.
