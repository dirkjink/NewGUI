# NewGUI – What the library can do

| | |
|---|---|
| **As of** | 2026-11-30 (`main` after PR #217) |
| **Sources** | Source code (`include/ngui/`, `src/`, `examples/`), project documents, descriptions of the merged pull requests #1–#217 |
| **Further reading** | [`canvas-core-profile-specification.md`](canvas-core-profile-specification.md), [`CONVENTION.md`](https://github.com/dirkjink/NewGUI/blob/main/CONVENTION.md), [API reference](https://dirkjink.github.io/NewGUI/api/) |

## About this document

This document explains what NewGUI is and what it can do. It is written for readers who know neither NewGUI nor its model, Haiku: for developers who want to check whether the library is an option for them, for contributors who are getting started, and for interested readers without deep knowledge of user interfaces. Basic programming knowledge helps; the code examples are in C++.

Each chapter begins with the question of what it is about and why that matters. Then follows how NewGUI solves the task, often with a short example. Technical terms are explained where they first appear and are also listed in the [Glossary](#glossary) at the end. At the end of each chapter, small print names the pull requests in which the features were created. Readers who want to go deeper will find the detailed description there.

---

## Contents

1. [What is NewGUI?](#1-what-is-newgui)
2. [The basic idea: how an application is built](#2-the-basic-idea-how-an-application-is-built)
3. [How drawing works](#3-how-drawing-works)
4. [Windows](#4-windows)
5. [Views: the building blocks in a window](#5-views-the-building-blocks-in-a-window)
6. [Layout: arranging without fixed coordinates](#6-layout-arranging-without-fixed-coordinates)
7. [Controls](#7-controls)
8. [Menus](#8-menus)
9. [Lists and tables](#9-lists-and-tables)
10. [Text](#10-text)
11. [The appearance: looks and window frames](#11-the-appearance-looks-and-window-frames)
12. [Colors, light and dark](#12-colors-light-and-dark)
13. [Images, icons, file types and mouse cursors](#13-images-icons-file-types-and-mouse-cursors)
14. [Operating systems: the platform layer](#14-operating-systems-the-platform-layer)
15. [Exchanging data: clipboard and drag & drop](#15-exchanging-data-clipboard-and-drag--drop)
16. [Notifications](#16-notifications)
17. [Accessibility](#17-accessibility)
18. [Localization](#18-localization)
19. [Exporting, screenshots and printing](#19-exporting-screenshots-and-printing)
20. [Automating: scripting, remote control, recording](#20-automating-scripting-remote-control-recording)
21. [Testing applications](#21-testing-applications)
22. [Performance](#22-performance)
23. [How the project checks quality and security](#23-how-the-project-checks-quality-and-security)
24. [Building, dependencies and settings](#24-building-dependencies-and-settings)
25. [Limits and deliberate decisions](#25-limits-and-deliberate-decisions)
- [Glossary](#glossary)

---

## 1. What is NewGUI?

### 1.1 A UI toolkit

Almost every program with a graphical interface needs the same things: windows, buttons, input fields, lists and menus. It must display text in many languages, respond to mouse and keyboard and look sharp on different screens. Nobody writes this work anew for each program. That is what **UI toolkits** are for: libraries that come with the building blocks of an interface ready-made. Well-known examples are Qt, GTK and wxWidgets.

NewGUI is such a toolkit. It is written in C++23, is available under the free MIT license and runs on Linux, Windows and macOS.

### 1.2 The model: BeOS and Haiku

In the 1990s, the company Be Inc. developed the operating system **BeOS**. It was known for its fluid interface that never stuttered. The reason lay in its design: each window ran in its own thread, and the parts of a program talked to each other through messages instead of changing each other directly. Since 2001, a community has been developing the free operating system **Haiku** as the successor of BeOS. The part of Haiku that provides windows and controls is called the **Interface Kit**.

NewGUI takes over this Interface Kit and brings it to the widespread operating systems. Those who know Haiku will find the familiar classes again: `Application`, `Window`, `View`, `Button`, `Message`, without the "B" that BeOS put in front of their names. Those who do not know Haiku get a well-thought-out model for interfaces, proven over decades.

Large parts of the code are carried over directly from Haiku, line by line where that was possible. This applies, for example, to the layout engine, the controls and the appearance of the interface. That way, bug fixes from Haiku can be taken over, and the behavior is known and proven. Like NewGUI, Haiku's code is under the MIT license.

### 1.3 What NewGUI does differently from its model

NewGUI takes over Haiku's ideas, but not all of its peculiarities:

- **Modern C++:** Who owns an object is stated in the signature of a function. Errors come as return values instead of numeric codes, and types from the standard library are used. Section 2.5 explains this.
- **Its own canvas layer:** Haiku draws through a central service of the operating system, the app_server. It does not exist on Linux, Windows and macOS. NewGUI therefore draws through its own layer and has the pixels produced by the graphics library **Skia**, which Chrome and Android also use (chapter 3).
- **New capabilities** that Haiku does not have: switching the appearance at runtime, right-to-left text, support for screen readers, export as PDF and SVG, a test kit for applications and more. Chapter 25 summarizes where NewGUI goes beyond Haiku and where it deliberately does less.

### 1.4 Status of the project

NewGUI is in the **port phase**: code from Haiku is carried over and adapted to the new environment. The API is not yet stable and may change until the first public version. From version 1.0 on, Semantic Versioning is to apply: an incompatible change then increases the major version number.

### 1.5 A first example

A complete program with a window, a label and a button looks roughly like this in NewGUI. It is a shortened form of the included demo.

```cpp
// A message that the button sends when clicked
constexpr std::uint32_t msg_clicked = four_char_code("clck");

class CounterWindow : public Window {
public:
    CounterWindow()
        : Window(gfx::Rect{100, 100, 400, 250}, "Counter", WindowLook::titled,
                  WindowFlag::quit_on_window_close | WindowFlag::auto_update_size_limits)
    {
        auto label = std::make_unique<Label>("label", "Not clicked yet");
        label_ = label.get();
        auto button = std::make_unique<Button>("Click me",
                                                std::make_unique<Message>(msg_clicked));

        // Arrangement: one below the other, with the window margin that the look specifies
        layout::builder::Group<>(this, Orientation::vertical)
            .set_insets(layout::use_window_insets)
            .add(std::move(label))
            .add(std::move(button))
            .end();
    }

    void message_received(Message* message) override
    {
        if (message->what == msg_clicked) {
            label_->set_text("Clicked: " + std::to_string(++count_));
            return;
        }
        Window::message_received(message);
    }

private:
    Label* label_ = nullptr;
    int count_ = 0;
};

class CounterApp : public Application {
public:
    CounterApp(int argc, char** argv)
        : Application("application/x-vnd.example-counter", argc, argv) {}

    void ready_to_run() override
    {
        auto window = std::make_unique<CounterWindow>();
        window->show();
        (void)Looper::run(std::move(window));   // from now on the window runs in its thread
    }
};

int main(int argc, char** argv)
{
    // One-time setup: backend, fonts, platform
    (void)gfx::SkiaBackend::add_to_registry(gfx::BackendRegistry::get_default());
    auto fonts = text::FontTextSystem::create(text::system_font_source());
    text::TextSystem::set_default(fonts->get());
    (void)platform::SdlPlatform::add_to_registry(platform::PlatformRegistry::get_default());

    CounterApp app(argc, argv);
    (void)app.use_platform(std::string_view());
    return app.run();                            // blocks until the application ends
}
```

Even this small example shows the most important ideas, which the next chapter explains. The button does not call a function, it sends a **message**. The window receives it in `message_received()` and responds to it. Where the label and the button are placed is computed by a **layout**, not by the programmer. And the window runs in its **own thread** with `Looper::run()`.

---

## 2. The basic idea: how an application is built

### 2.1 Application, windows, views

A NewGUI application consists of three levels:

- The **application** (`Application`) exists exactly once per program. It runs in the program's main thread, knows all windows and decides when the program ends.
- **Windows** (`Window`) are the rectangles on the screen that the user can move, resize and close.
- **Views** (`View`) are the building blocks in a window: a button, a text field, a list, but also invisible containers that group other views. Views form a tree: a window has a root view, which has children, which in turn can have children. A settings dialog, for example, is a window with a frame "Options", in it two check boxes, below them two buttons.

The tree persists as long as the window lives. A button is a persistent object that remembers its state and redraws itself when something changes. This is called **retained mode**, in contrast to toolkits in which the program describes the whole interface anew in every frame.

### 2.2 Each window has its own thread

A **thread** is a part of a program that runs independently of the others. Several threads run at the same time, on computers with several processor cores truly in parallel.

In many toolkits, all windows run in a single thread. If one window computes for a long time, for instance while loading a large file, the whole interface stands still. In NewGUI, as in Haiku, each window has its own thread. A busy window does not hold up the others.

In return, a strict rule applies: **No thread touches the views of another window.** Whoever wants something from another window sends it a message. The window processes it when its turn comes, in its own thread. That way there are no simultaneous accesses to the same data and no hard-to-find bugs that occur only sometimes.

An object that processes messages one after the other in its own thread is called a **looper** (`Looper`). Windows and the application are loopers. For its own background tasks, a program can create further loopers.

NewGUI makes ownership explicit: `Looper::run(std::move(window))` hands the window over to its thread and returns an address (`Messenger`) through which others reach it. When the loop ends, the thread cleans up the window itself. Haiku allowed locking a foreign looper from outside and changing it directly; NewGUI does not have that.

### 2.3 Messages

A **message** (`Message`) is like an envelope with a code and any number of labeled fields. The code (`what`) says what it is about, the fields carry the data:

```cpp
Message message(msg_save_document);
message.add_string("path", "/home/anna/brief.txt");
message.add_int32("encoding", 1);
```

A field can contain text, numbers, booleans, points, rectangles, colors, raw data or other messages, and several values under the same name. Messages can be converted to bytes and back (`flatten()`/`unflatten()`). That is why they can also travel between programs (chapter 20) or be stored in files (section 20.4).

The address of a looper is a **messenger** (`Messenger`). Through it, messages are sent in two ways:

- **asynchronously**: send and keep working (`window.send_message(msg_refresh)`);
- **synchronously**: send and wait for the reply, at most until a deadline (`window.send_message(request, &reply, 1s)`).

Within a looper, messages arrive at a **handler** (`Handler`), usually a view or the window itself. It processes them in `message_received()`. **Filters** (`MessageFilter`) can check, change or discard messages beforehand. A **message runner** (`MessageRunner`) sends a message at fixed intervals, for instance for a timer.

Controls work this way too: a button receives a message when it is created and, when clicked, sends off a copy of it, with the sender and the new value as additional fields. The program does not have to register callbacks. It responds in one place, in `message_received()`, to all events of a window.

### 2.4 Time that can be controlled

Much in an interface depends on time: the text cursor blinks, a tooltip appears after half a second, a key held down repeats. In NewGUI, all of this asks the toolkit's **clock**, never the operating system's clock directly. In normal operation the clock runs in real time. In tests it stands still until the test advances it. That way, time-dependent sequences can also be checked exactly and repeatably, without a test having to wait for a second (chapter 21).

### 2.5 Errors and ownership

Two rules run through the whole API and make it safer than its model:

- **Errors are return values.** A function that can fail returns `std::expected<Result, Error>`: either the result or a description of the error. The compiler reminds you to evaluate it. NewGUI's functions do not throw exceptions.
- **Errors without a caller are reported.** If a window cannot be drawn or an environment variable has an unknown value, there is no function call that could return the error. NewGUI then writes one line to stderr. A program that has no console passes `set_diagnostic_handler()` a function that writes these messages to its log.
- **Some errors end the program:** running out of memory, or an exception that leaves the program's own code in a window's thread. The program can report that itself; `current_activity()` tells it which window it was and what it was doing. See [When an error ends the program](fatal-errors.md).
- **Ownership is visible.** If a function hands an object over to someone else's ownership, it takes a `std::unique_ptr`. `add_child(std::make_unique<Button>(…))` therefore means: the parent view owns the button from now on and cleans it up. `remove_child()` gives it back. Who has to release which object is thus always clear.

NewGUI replaces Haiku's own types for strings and lists with those of the C++ standard library (`std::string`, `std::vector`, `std::function`). Geometry and colors come from its own namespace `ngui::gfx`. There is an important difference from Haiku here: rectangles are **half-open**. `Rect{0, 0, 10, 10}` is exactly 10 × 10 pixels in size. With Haiku's `BRect`, the right and bottom edges are included; there, `BRect(0, 0, 9, 9)` is 10 × 10 pixels. The half-open form avoids the typical "off by one" errors.

### 2.6 Example: the path of a button click

How the parts of this chapter work together is best shown by a simple click on a button. It passes through five stations and changes threads once along the way.

**1. From the operating system to the window.** The operating system reports the mouse click through SDL to the program's main thread (chapter 14). The platform layer turns it into a `msg_mouse_down` message and, on release, a `msg_mouse_up` message, each with position, pressed buttons and time. These messages go to the window's looper. From here on, everything runs in the **window's thread**; the main thread can accept the next event immediately.

**2. Which view gets the click.** The window looks for the view under the mouse pointer and calls its `mouse_down()`, with the position in the coordinates of that view. If a view has currently "captured" the mouse, it receives the events even if the pointer has left it. Views with an event mask (section 5.2) also listen in.

**3. Press, track, release.** The button responds in three steps:

- `mouse_down()`: It sets its value to "on" so that it is drawn pressed, and captures the mouse for the duration of the press.
- `mouse_moved()`: If the pointer leaves the button, it visually springs back; if the pointer returns, it is pressed again.
- `mouse_up()`: Only if the mouse button is released **over the button** does it fire. Releasing next to the button cancels the click, as one is used to from interfaces.

**4. The message is sent.** Firing means `invoke()`. The button takes the message it received when it was created, makes a copy and adds three fields:

| Field | Content |
|---|---|
| `"when"` | the time of firing, from the toolkit's clock (section 2.4) |
| `"source"` | a pointer to the button that fired |
| `"be:value"` | its value, for a toggle button for instance on or off |

The copy goes through a messenger to the button's target. This happens **asynchronously**: `invoke()` returns immediately and does not wait for the response. A normal button then springs back to "off".

**5. The target responds.** Unless specified otherwise, the target is the **window** in which the button lies. With `set_target()` another one can be chosen: another view, another window, the application or a looper of its own for work in the background. If the target lies in another window, the message changes threads in the process. The target's looper takes the message from its queue and passes it to `message_received()`, where the program responds:

```cpp
void MyWindow::message_received(Message* message)
{
    if (message->what == msg_save) {
        // message->get_int32("be:value", 0), message->get_int64("when", 0) …
        return;
    }
    Window::message_received(message);
}
```

**Other paths to the same target.** A click is not the only way to fire a button. All of the following paths lead into the same `invoke()` and produce the same message:

- If the button has the focus, **Enter** and the **space bar** fire it (section 5.3).
- **Enter** in the window fires the default button (section 7.1).
- A **screen reader** fires it through the action "click" (chapter 17).
- In a **test**, `Driver::click()` sends real mouse messages and goes through the whole path from station 2 on (chapter 21).

**What this model offers.**

- **Loose coupling:** The button knows no function of the program, only a message and an address. Both can be exchanged at any time (`set_message()`, `set_target()`).
- **No blocking:** The button does not wait for the processing. If it takes long and the target lies in a looper of its own, the window remains usable.
- **One central place:** By default, all controls of a window end up in a single `message_received()` and are distinguished by the message's code (`what`).
- **Testability:** Because everything runs through messages, a test can produce the same messages as a user and observe the response in the same place.

<sub>Created in PRs #10, #27–#31, #35, #36.</sub>

---

## 3. How drawing works

### 3.1 From the call to the pixel

When a button draws itself, pixels are not produced right away. The path has four stations:

1. **Recording:** The view draws onto a **canvas**: "fill this rectangle with gray, draw this line, write this text". The canvas does not execute these commands, it only writes them down.
2. **DisplayList:** The result is a **DisplayList**, an immutable list of drawing commands, comparable to a recipe. The children's lists are embedded in the parent's; in the end, the window has one list for its whole content.
3. **Rasterizing:** A **backend** (a graphics library such as Skia) executes the recipe and computes the pixels. This step is called rasterizing.
4. **Displaying:** The finished pixels go into the window on the screen.

### 3.2 Why record instead of drawing directly?

The detour through the list has several advantages:

- **Exchangeable renderer:** Above the list, nobody knows which graphics library makes the pixels in the end. NewGUI can draw with Skia or with Blend2D without anything changing in views or controls. Not a single line outside the backend sees a Skia type.
- **The same drawing, many targets:** A list can be brought to the screen, but also saved as an SVG or PDF file, printed, or handed to a test as an image (chapters 19 and 21).
- **Graphics card:** Some systems allow drawing through the graphics card only on the main thread. The windows therefore record their lists in their own threads, and the main thread rasterizes them on the graphics card (section 3.4).
- **Testability:** A list can be output as text and compared, entirely without pixels.

### 3.3 What the canvas can do

The canvas offers a deliberately small set of commands, the **core profile**. It is enough for all of Haiku's controls and looks:

- fill rectangles, rectangles with rounded corners, rings, ellipses, convex polygons;
- stroke rectangles, polylines and arcs, draw lines;
- draw images, and text in the form of prepared glyphs (see chapter 10);
- colors or **linear gradients** with two to four colors;
- set a region outside of which nothing is drawn (**clipping**), and move the origin.

For special cases there is an **extended profile**: arbitrary paths made of lines and Bézier curves (for `gfx::Shape`), text rotated by 90° (for side tabs) and artificially bold text (false bold).

One rule makes sure that the interface stays sharp. Horizontal and vertical edges are placed exactly on pixel boundaries and drawn **without antialiasing**. **Antialiasing** blends in intermediate shades at slanted edges so that they do not look jagged. On straight edges, however, it would blur the 1-pixel-wide lines that Haiku's buttons and frames consist of. Everything round and slanted is smoothed.

### 3.4 The renderers

| Renderer | Purpose |
|---|---|
| **Skia** | The default. Skia draws on the processor (CPU) or through OpenGL on the graphics card (GPU). |
| **Blend2D** | A second, independent renderer, CPU only. It proves that the canvas layer is truly exchangeable. `NGUI_BACKEND=blend2d` starts any application with it. What it does differently from Skia is described in section 3.5. |
| **Dump** | Outputs a list as readable text, for tests and debugging. |
| **Export** | Writes lists as SVG or PDF (chapter 19). |

NewGUI uses the graphics card on request (`NGUI_RENDERER=gpu`), with Skia as the renderer. If there is no OpenGL, drawing happens on the processor.

### 3.5 Skia and Blend2D compared

For drawing the interface, the two renderers are interchangeable without a program having to change anything: `NGUI_BACKEND=blend2d` is enough. The swap is not without loss of features, though. Some capabilities exist only with Skia, and the result is not the same in every pixel.

**What works the same.** Both implement the whole core profile of the canvas, plus the parts of the extended profile that NewGUI uses: Bézier paths and concave polygons for `gfx::Shape` and `Polygon`, rotated text and false bold. All three looks, text from the same font files, icons, window frames, PNG files for screenshots and rasterizing only the changed regions (section 3.6) work with both. Straight edges, that is rectangles, frames and horizontal or vertical lines, are drawn by both **pixel for pixel the same** at the scales 1, 1.5 and 2. A test checks this for every drawing call of the BeOS and the Haiku look in every state.

**What only works with Skia.** A renderer reports what it can do (`capabilities()`). If a renderer lacks a capability, NewGUI silently falls back to what it can do:

| Capability | with Blend2D |
|---|---|
| Drawing on the GPU (`NGUI_RENDERER=gpu`) | not possible; drawing happens on the CPU |
| Linear blending (`NGUI_BLENDING=linear`, section 3.8) | no effect; Blend2D always blends in the stored values. Icons still blend linearly, because lunasvg does that independently of the renderer |
| Turning off antialiasing (`Paint::antialias = false`) | is ignored; Blend2D always smooths round and slanted shapes. Straight edges are not affected, they are unsmoothed anyway |
| PDF export and printing (chapter 19) | remain possible, but need the Skia library: `export_pdf()`, `PdfDocument` and the print service belong to `ngui_skia` and always render with Skia, even if the windows draw with Blend2D. A program entirely without Skia can neither produce PDF nor print |

**Small visible differences.** Two different rasterizers do not cover the pixels at smoothed edges in exactly the same way:

- Round and slanted shapes (arrows, check marks, radio buttons, the gradients of the Haiku look) and text look the same but are not pixel-identical. As measured, a pixel deviates on average by at most 2 of 255 brightness levels; larger deviations affect at most 10 of 4000 pixels.
- Skia places glyphs at one of four intermediate positions per pixel and axis, Blend2D at the exact position.
- Blend2D computes gradients internally with premultiplied alpha. So that gradients between colors of different opacity still look as they do with Skia, the backend subdivides them into 16 steps.
- Image snapshots (chapter 21) therefore have their own reference images per renderer.

**Performance.** Blend2D knows only a single rectangle as a clip. If the clip consists of several rectangles, for instance because an overlapping window cuts a gap into it, Blend2D draws each operation once per rectangle. Skia, in contrast, clips in a single pass. Measured on a region with 448 drawing operations on 512 × 512 pixels:

| Rectangles in the clip | Skia | Blend2D |
|---:|---:|---:|
| 1 | 1.82 ms | 0.58 ms |
| 16 | 1.78 ms | 3.32 ms |
| 256 | 2.21 ms | 48.3 ms |

With simple clips, Blend2D is therefore faster, from about ten rectangles on slower. In real windows, almost every clip is a single rectangle: in the window of the performance measurements, this held for 1848 of 1849 operations.

**Conclusion.** Blend2D is a full replacement for drawing the interface on the CPU, and the proof that the canvas layer is truly exchangeable. GPU, linear blending and switchable antialiasing, however, exist only with Skia, and PDF and printing need Skia as a library. Skia therefore remains the default.

### 3.6 Only redraw what has changed

A window does not redraw its whole content on every change. If something changes, for instance the label of a button or the value of a slider, the view calls `invalidate()`. With that, it declares itself **invalid**: its content is no longer correct and must be redrawn. This does not happen immediately but in the window's next frame cycle (section 4.1). Savings happen at three levels:

1. **Collecting:** The window remembers the rectangle of each invalid view as a **dirty rectangle**. If a program calls `invalidate()` several times in a row, still only a single frame results. A rectangle that lies within one already noted is not added; a larger one replaces the smaller ones it covers.
2. **Recording:** Only the invalid views call their `draw()` again and record a new DisplayList. All other views keep their DisplayList from the previous frame. When the window's list is assembled, only references to them are copied, not the drawing commands themselves.
3. **Rasterizing and displaying:** On the CPU, the backend rasterizes only the dirty rectangles anew (`begin_partial_frame()`). The surface keeps all other pixels from the previous frame. Only these regions go to the window on the screen, too.

If, for example, the text cursor blinks in a large window, only the narrow rectangle around it is recomputed and transferred, not the whole window. How much this matters is shown by the measurements in chapter 22.

Two restrictions apply:

- The smallest invalid region is a whole view. Haiku's `Invalidate(rect)` for a part of a view does not exist, because a view's DisplayList is only re-recorded as a whole. Those with large views that change only in places do better to split them into several smaller views.
- On the GPU, the main thread renders the window's whole list anew in every frame. For the graphics card that is cheap. Recording, however, is limited to the invalid views there as well.

A whole window is only redrawn when it changes as a whole: when it is first shown, after a resize, when the look, the colors or the kind of color blending (section 3.8) change, and when the frame that NewGUI draws itself changes.

### 3.7 Sharp display on high-resolution screens

Modern screens often have twice as many pixels per centimeter as before. So that the interface does not appear tiny there, NewGUI computes in **logical pixels** and multiplies by the screen's factor (1, 1.5, 2 …) only when rasterizing. The same DisplayList yields a sharp image on a normal screen and one twice as detailed on a high-resolution screen.

### 3.8 Blending colors

Where something is drawn semi-transparently, for instance a shadow, two colors must be blended. Screen colors are not stored linearly: the numeric value 128 is not half as bright to the eye as 255. If one simply blends the stored numbers (**gamma-naive**), transitions become somewhat too dark. Blending in physically correct, linear light looks more natural. Haiku blends the interface gamma-naively, but its icons linearly. NewGUI does the same and additionally allows blending the whole interface linearly with Skia (chapter 12).

<sub>Created in PRs #10–#16, #19, #20, #79, #100, #101, #119, #120, #155, #159, #177, #193.</sub>

---

## 4. Windows

### 4.1 What a window does

A window (`Window`) is a looper with its own thread and a tree of views. It receives the user's input from the operating system and passes it on to the right view: mouse clicks to the view under the pointer, key presses to the view with the **focus**, that is, to the currently active input field.

If something changes, the window goes through a **frame cycle**: it collects the regions that must be redrawn, recomputes the layout if needed, has the affected views draw, assembles the DisplayList and brings the result to the screen.

### 4.2 Kinds of windows

Not every window is an ordinary document window. As in Haiku, two properties describe what kind of window it is.

The **window look** (`WindowLook`) determines the outward appearance:

| Look | Appearance |
|---|---|
| `titled` | normal window with title bar |
| `document` | like `titled`, with the resize knob in the corner where the scroll bars meet |
| `modal` | frame without title bar, for dialogs |
| `floating` | narrower frame and smaller title bar, for tool palettes |
| `bordered` | only a frame |
| `no_border` | no frame at all |

The **window feel** (`WindowFeel`) determines the behavior toward other windows:

- **Normal:** an ordinary window.
- **Modal:** As long as a modal window is open, other windows accept no input, not even their popups (menus, color pickers). A click on them brings the dialog to the front. A modal window blocks, as chosen, the other windows of the application (`modal_app`), only a selected group (`modal_subset`) or all of them (`modal_all`).
- **Floating:** The window always lies above the others, like a tool palette in a painting program. `floating_app` disappears while another program is active, `floating_all` stays above all windows of all programs, `floating_subset` only above a group.

The groups (**subsets**) are put together with `add_to_subset()`. That way, a dialog can block only the document it belongs to, and the other documents remain usable. Look and feel can also be changed while the window is open.

### 4.3 Position, size and state

A window can be moved and resized, absolutely or by an amount, within minimum and maximum sizes. It can also take the limits automatically from the layout of its content (`auto_update_size_limits`). Further functions:

- `center_on_screen()` centers it on the screen without ending up under taskbars.
- `move_on_screen()` brings back a window that lies entirely or partly outside the screen. This helps when a second screen has been unplugged.
- `zoom()` enlarges to the sensible size for the content.
- `minimize()`, `activate()`, `send_behind()` and `is_front()` control the state and the z-order of the windows.
- `disable_updates()` and `begin_view_transaction()` hold back redrawing while the program makes many changes at once. Afterward, all changes appear together, without flicker.
- **Shortcuts:** Every window knows the standard shortcuts (Close, Cut, Copy, Paste, Select All, Quit), and programs add their own with `add_shortcut()`. Haiku uses the Command key for this. On PC keyboards, that is the Alt key by default, as in Haiku; with `Application::set_command_key(CommandKey::control)` or `NGUI_COMMAND_KEY=ctrl` it becomes the Ctrl key on Windows and Linux, as is customary there (Ctrl+C copies, Alt then takes over the role of Control). Menus show the symbol of the chosen key next to their shortcuts.

### 4.4 Popups belong to the window

Menus, tooltips and the image that hangs on the mouse pointer while dragging are technically small windows of their own without a frame. In NewGUI, they belong to the window that opened them and run in its thread. A menu can therefore use the views of its window directly, without messages across thread boundaries.

### 4.5 Dialogs with Alert

For questions such as "Save changes?" there is `Alert`: a small window with text, up to three buttons and an icon for the kind of message (information, idea, warning, stop). Size, arrangement and spacing follow Haiku's rules, Enter fires the default button, and every button can have its own shortcut.

An important difference from Haiku: **`Go()` does not wait.** In Haiku, `Go()` halts the calling window until the user has chosen. That contradicts the rule that no window waits for another, and can lead to deadlocks. In NewGUI, `Go()` opens the dialog and returns immediately. The user's choice comes later as a message or through a callback. The same applies to popup menus.

<sub>Created in PRs #36, #37, #52, #54, #70, #146, #147, #197, #198, #200, #201, #207–#209, #217.</sub>

---

## 5. Views: the building blocks in a window

### 5.1 Writing your own view

Every visible element is a view. Those who want to display something of their own, for instance a graphic or a game board, derive from `View` and override a few methods:

- `draw(canvas, area)` draws the content;
- `mouse_down()`, `mouse_moved()`, `mouse_up()` respond to the mouse;
- `key_down()`, `key_up()` respond to the keyboard;
- `frame_resized()` reports a new size;
- `message_received()` receives messages.

If the state changes, the view calls `invalidate()`. The window then redraws it in the next cycle.

### 5.2 Input

Besides the basic mouse and keyboard events, a view offers:

- **Event masks** (`set_event_mask()`): A view receives all mouse movements, even when the pointer leaves it. This is useful when dragging something with a button held down.
- **`mouse()`** gives the current position and the pressed buttons.
- **Rubber band** (`begin_rect_tracking()`): the dashed selection rectangle that one drags open with the mouse.
- **Mouse cursor per view** (`set_view_cursor()`): for instance the I-beam pointer over an input field.
- **Context menu from the keyboard:** The Menu key of the PC keyboard and Shift+F10 open the context menu of the active view, as is customary on Windows and the Linux desktops.
- **Pulse** (`pulse()`): a regular call for views that change by themselves, for instance a clock. It runs only as long as a view needs it, so that an idle window does not consume power.

### 5.3 Focus and keyboard operation

The view with the **focus** receives the keyboard input. With **Tab** the focus jumps to the next operable view, with **Shift+Tab** back; at the end it starts over from the beginning. Fields in which Tab itself has a meaning, for instance a text editor, are left with **Option+Tab**. On PC keyboards, the Option key is on the Windows or Super key. Disabled controls are skipped. That way, every window can be operated without a mouse.

### 5.4 Tooltips

If the mouse rests briefly over a view, a **tooltip** can appear: a small window with a hint, light yellow in the light appearance. `set_tool_tip("Saves the document")` is enough for a text. A tooltip can, however, also contain arbitrary views. How long it takes to appear and when the tooltip disappears again follow Haiku's defaults.

### 5.5 A view's font and colors

Every view has a **font**. Unless specified otherwise, it takes the font that the current appearance provides (chapter 11). With `set_font()` it gets its own. All controls, list and menu items, tables and text fields measure and draw in the font of their view.

Colors are best set not as a fixed value but as a **role**: `set_view_color(ColorRole::panel_background)` means "the background color for panels". If the user switches to the dark appearance, the view automatically takes the dark variant (chapter 12). Background images, tiled as well, are set by `set_view_bitmap()`.

<sub>Created in PRs #35, #37, #48, #76, #81, #179, #199, #204, #206, #210–#213, #216.</sub>

---

## 6. Layout: arranging without fixed coordinates

### 6.1 The problem

One could give each button a fixed position: 10 pixels from the left, 40 from the top, 80 wide. But that breaks quickly. If the label is longer in German than in English, it no longer fits into the button. If the user sets a larger font, the elements overlap. And when the window is enlarged, everything stays stuck at the top left.

### 6.2 The solution: layouts

A **layout** computes the positions. For this, each element states its **minimum, preferred and maximum size**. A button, for instance, wants to be as wide as its label plus margin, but may become wider. The layout distributes the available space so that all conditions are met. If a label, the font or the window size changes, it recomputes. For intricate cases in which elements span several columns, NewGUI, like Haiku, solves a small mathematical optimization problem.

There are several kinds of layouts:

| Layout | Arrangement |
|---|---|
| **Group** (`GroupLayout`) | in a row or column, with weights: an element with weight 2 gets twice as much additional space as one with weight 1 |
| **Grid** (`GridLayout`) | in rows and columns like a table; elements can span several cells |
| **Cards** (`CardLayout`) | several pages on top of each other, only one is visible, as with tabs |
| **Split** (`SplitLayout`) | side by side with draggable splitters; regions can be collapsed |

In addition there are **glue**, a stretchable empty space that takes up surplus space, and **struts**, fixed spacings. Layouts of different regions can be aligned with each other, so that, for example, the labels of two separate form parts form a common column.

### 6.3 The layout builder

To build layouts conveniently, there is, as in Haiku, the **layout builder**. The structure in the code mirrors the structure in the window:

```cpp
layout::builder::Group<>(window, Orientation::vertical)
    .set_insets(layout::use_window_insets)      // margin of the window
    .add(std::move(message))                    // the text at the top
    .add_group(Orientation::horizontal)        // below it a row …
        .add_glue()                             // … with glue on the left,
        .add(std::move(cancel))                 // then "Cancel"
        .add(std::move(ok))                     // and "OK" at the far right
    .end();
```

The spacings between the elements and to the window margin are not given in pixels but as constants such as `use_window_insets` or `use_default_spacing`. Their value is determined by the current appearance together with the font size. With a larger font, the spacings grow as well.

<sub>Created in PRs #40–#43, #49, #57, #191.</sub>

---

## 7. Controls

Controls (also called widgets) are the ready-made building blocks with which the user operates something. All of them in NewGUI are carried over from Haiku and behave as they do there. They share common properties:

- **Label, value and enabled state.** Every control (`Control`) has a label, a value (for instance on/off or a number) and is enabled or disabled. Disabled controls are drawn paler and are skipped by the keyboard.
- **Message on operation.** If the user changes the value, the control sends its message, by default to its window. Some additionally send a second message continuously during operation, for instance a slider while dragging.
- **Keyboard.** With the focus, all controls can be operated without a mouse: the space bar and Enter toggle, arrow keys change values.
- **Appearance.** Drawing happens through the current appearance (chapter 11), not in the control itself. If the appearance changes, all controls immediately look different.
- **Icons.** Buttons and other controls can show an image next to or instead of the label (`set_icon()`). On request, NewGUI produces variants for pressed or disabled itself.

### 7.1 Buttons, check boxes and radio buttons

- **`Button`**: It triggers an action or latches as a toggle. One button per window can be the default button, which Enter fires; it has a highlighted frame.
- **`CheckBox`**: on, off or "partially on". The third state is needed, for instance, when a higher-level box stands for a group in which only some entries are checked.
- **`RadioButton`**: Of several options, exactly one is chosen. Choosing one turns off the others of the same group.
- **`PictureButton`**: a button that shows arbitrary drawings instead of a label, one for each state.
- **`Switch`** (NewGUI, not in Haiku): a switch for on and off, with a label next to it, like the switches of macOS. Like a check box, it toggles by click, Enter or space bar; how it looks is determined by the look, Haiku's looks draw it as a small slider.
- **`ColorWell`** (NewGUI, not in Haiku): a color well like that of macOS. It shows a color; a click opens a picker below it with Haiku's `BColorControl`, and every color chosen there immediately becomes the well's color. There are three styles (with frame, only the color, with a knob next to it); how they look is determined by the look, Haiku's looks draw it as a button with the color.

### 7.2 Setting values

- **`Slider`**: horizontal or vertical, with tick marks, labels at the ends and a fill bar up to the thumb. It can be dragged with the mouse or adjusted with the arrow keys.
- **`Spinner`** and **`DecimalSpinner`**: a number field with two small buttons for counting up and down. If a button is held down, it keeps counting. The number can also be typed in. A look can draw the buttons as a stepper on top of each other, like macOS.
- **`ChannelSlider`**: several sliders in one control, for instance the channels of a mixing console.
- **`ColorControl`**: choose a color, through four gradients (gray, red, green, blue) with input fields for the numeric values, or, as a NewGUI extension, through a grid with Haiku's system colors.

### 7.3 Choosing

- **`MenuField`**: a field with a label that opens a menu when clicked and shows the chosen option; in other toolkits this is called a dropdown or combo box (chapter 8).
- **`OptionPopUp`**: a simplified form of it that works directly with named options and numeric values.

### 7.4 Entering and displaying text

- **`TextField`**: a single-line input field with a label, for instance for a name or password. It sends its message when the user presses Enter or leaves the field with changed content (chapter 10).
- **`Label`**: a simple label. If it does not fit, it shortens itself with "…" on request (section 10.3).
- **`StatusBar`**: a progress bar with a label, for instance "Copying … 42 %".

### 7.5 Structuring and organizing

- **`GroupBox`**: a frame around a group of elements, with a heading. The heading can also be a control, for instance a check box that turns the whole group on and off.
- **`Separator`**: a separator line, optionally with a label.
- **`TabView`**: tabs as on index cards. The tabs can be at the top, bottom, left or right; side labels are rotated.
- **`ScrollView`** with **`ScrollBar`**: scroll bars for content that is larger than the visible region. There is a proportional thumb, arrows at both ends and, on request, double arrows, plus the mouse wheel. A look can lay the scroll bars over the content like macOS, where they appear only while scrolling or under the mouse and then fade out; the application can also choose the style itself.
- **`SplitView`**: two or more regions with a draggable splitter between them, for instance a folder list on the left and a file list on the right.

A look can draw boxes and the content of tab views as a **filled area**, like macOS (`ControlLook::group_background()`). The controls inside then lie on this area, and the heading of a box stands above it instead of on the frame. Haiku's looks draw only the frame, as usual.

A look can also center the **tabs of a tab view** and let the frame of the content run through their middle, like the segmented control above the tab view of macOS (`ControlLook::tab_bar()`). It is told that the label of the selected tab is activated.

A look can also have **rounded corners**: on open menus and, with its window frame, on the content of the window, plus a shadow around the frame and around open menus through which clicks go to the window below (where the windowing system can do that). It can draw the selected rows of lists itself, across the whole row and depending on whether the list has the focus, and draw the disclosure chevrons of outlines, make rows taller and indent their text, and draw the column headers of tables. A list that the application marks as a sidebar (`ListView::set_sidebar()`) it can draw differently, like the source list of macOS. In menus, it determines the margins of the items and draws the check mark of a marked item. Its window frame can let the window be resized at all edges, as on macOS. It can highlight the selection in text fields with a color instead of inverting it, and leave the label of a menu field unchanged while the menu is open. Where the windowing system can do it (macOS), it lets open menus be made of a material through which what lies behind shows blurred, like the glass of macOS menus; it then draws its shadow only next to the menu.

A look can also determine the **dimensions and parts** of some controls where Haiku has fixed values: the height of buttons, menu fields, text fields and tabs, the text inset in the text field, scroll bars without arrows and a frame of its own for the pages of a tab view. Haiku's looks keep Haiku's dimensions.

<sub>Created in PRs #44–#50, #61, #170–#173, #176, #180.</sub>

---

## 8. Menus

A menu is a list of commands that opens when needed. NewGUI has all the forms that Haiku knows.

- **Menu bar** (`MenuBar`): the bar at the top of the window with "File", "Edit" and so on. A click opens a menu, and as long as the mouse button stays pressed, one can move through the menus. Menus can have submenus, separator lines, check marks (for options that are on or off) and disabled items.
- **Context menu** (`PopUpMenu`): the menu that appears at the mouse position, usually after a click with the right mouse button. On the keyboard, the Menu key and Shift+F10 open it.
- **Dropdown** (`MenuField`): see section 7.3.

Every menu item can have a **shortcut** that fires it without the menu being open (for instance Alt+S for "Save"). With an underlined letter, the **trigger**, it is chosen by keyboard in the open menu. The arrow keys move through the menus, Escape closes them.

Beyond that:

- **Long menus** that do not fit on the screen get small arrows at the top and bottom for scrolling on.
- **Menu bars that are too narrow:** If not all menus fit into the bar, an item "»" appears at the right end that offers the remaining ones. Haiku simply cuts off the surplus menus.
- **Dynamic menus** create their items only when they open, for instance the list of recently opened files.
- **Menu builder:** Like the layout, menus can be described clearly in code:

  ```cpp
  layout::builder::Menu<>(menu_bar)
      .add_menu("File")
          .add_item("Open…", msg_open, 'O')
          .add_separator()
          .add_item("Quit", msg_quit_requested, 'Q')
      .end();
  ```

- **macOS:** On the Mac, menus are not in the window but in the bar at the top edge of the screen. NewGUI automatically transfers the menu bar of the active window there, with submenus, check marks and Cmd shortcuts, and adds the application menu customary on the Mac with "About", "Services", "Hide" and "Quit".

<sub>Created in PRs #51–#57, #66, #129, #178, #179, #190.</sub>

---

## 9. Lists and tables

### 9.1 Simple lists and trees

**`ListView`** shows items one below the other, for instance a list of names. The user chooses an item by click or arrow key. If multiple selection is allowed, the user extends the selection with Shift or adds or removes individual items with the Command key. A double click or Enter invokes the item. Items are objects of their own (`ListItem`, for text `StringItem`); custom item kinds draw arbitrary content. Items can be dragged out with the mouse, for instance to move them into another list.

**`OutlineListView`** shows a tree structure like the folders in a file manager. Items with sub-items have a small triangle for expanding and collapsing. With the keyboard, Right Arrow expands and Left Arrow collapses.

### 9.2 Tables with columns

**`ColumnListView`** shows data in columns with headings, like the detail view of a file manager or an e-mail inbox:

- **Sorting:** A click on a heading sorts by that column, a second one in the reverse direction. With Shift, a further column is added as a secondary sort criterion.
- **Adjusting columns:** Columns can be rearranged with the mouse, dragged wider or narrower, and hidden. A double click on the edge fits the width to the content. A right click on the headings opens a menu for showing and hiding.
- **Remembering the state:** The arrangement can be saved and restored at the next start (`save_state()`, `load_state()`).
- **Hierarchy:** Rows can have sub-rows that can be expanded and collapsed.
- **Field types** for text, date, file size, number, progress bar and image. Custom types are possible.
- **Row colors:** A subclass can draw the background of each row itself (`draw_row_background()`), for instance to let rows alternate or to mark rows by their content, such as reconciled entries in a ledger.
- **Drag and drop:** If the user drags a row, the list calls `InitiateDrag()`; there the application can start the drag, for instance of the files of an archive into the file manager. What is dropped on the rows (rows, files from other programs) it receives through `message_dropped()` together with the location. A selection of several rows is preserved while dragging.

The API follows Haiku's, but the code is a new development. Haiku's version is under a different license than the rest of Haiku (Open Tracker License), and NewGUI is to remain entirely under the MIT license.

<sub>Created in PRs #63, #64, #113–#115, #174, #190, #212, #213.</sub>

---

## 10. Text

### 10.1 Why text is difficult

Getting text onto the screen sounds simple, but it is not. A toolkit must solve these tasks, among others:

- **Shaping:** A sequence of characters becomes **glyphs**, the little pictures of a font. This is often not a 1:1 mapping. In Arabic, each letter has a different form depending on its position in the word, many fonts join "f" and "i" into a ligature "ﬁ", and letter pairs such as "AV" move closer together (kerning). In NewGUI, this work is done by the library **HarfBuzz**, which Firefox, Chrome and Android also use.
- **Line breaking:** Where may a line end? In German usually after a space, in Chinese almost between any two characters, after a hyphen under certain circumstances. The rules are in the Unicode standard (UAX #14). NewGUI applies them through the library **libunibreak**.
- **What is a character?** An "é" can consist of two parts in memory, an "e" and an accent, a family emoji of seven. For the user it is still one character: the text cursor must not jump into the middle of it, and deleting removes it entirely. Such perceived characters are called **graphemes** (Unicode UAX #29, also through libunibreak).
- **Writing direction:** Arabic and Hebrew are written from right to left, but numbers within them from left to right, and often both appear with Latin text in one line. The algorithm that determines the correct order on the screen (Unicode UAX #9) is carried out by the library **SheenBidi**. NewGUI detects the direction of a paragraph automatically. Text cursor, arrow keys, mouse clicks and selection also behave in mixed text the way one expects on the screen.
- **Missing characters:** No font contains all the characters of the world. If one is missing, NewGUI takes it from another font, without a box appearing. First the bundled fonts are searched, then those of the system: on Linux through **fontconfig**, on Windows through **DirectWrite**, on macOS through **CoreText**. That way, Chinese, Japanese or Korean characters appear in the font that the user has set for their language.

### 10.2 Fonts

NewGUI brings its most important fonts along itself, so that an application looks the same on every system: **Noto Sans** (regular and bold), **Noto Sans Mono** as well as **Liberation Sans** and **Liberation Mono**, all under the free SIL Open Font License. Liberation resembles the fonts of the old BeOS and is therefore used in the BeOS appearance (chapter 11).

The class **`Font`** describes a font with family, face (regular, bold, italic) and size. It measures texts (width, height, outlines of individual characters) and shortens texts that are too long with "…" at the desired place. Further capabilities:

- **Spacing** and **false bold:** how densely the text is set and how heavily it is drawn (section 10.3).
- **Custom font files:** With `load_font()` a program loads fonts from a file or from memory; with `unload_font()` it releases them again.
- **Coverage:** `blocks()` and `includes_block()` tell which Unicode ranges a font covers, for instance "contains Cyrillic".

### 10.3 Special ways of displaying text

Besides font, size and color, NewGUI knows some ways of displaying text that Haiku's controls and looks need. They take effect everywhere text is drawn: on the screen, in screenshots and in the SVG and PDF export.

**Truncating with an ellipsis.** If a text does not fit into the available space, `Font::truncate_string()` shortens it with "…". Where it is shortened is determined by the caller: at the end ("Long te…"), at the beginning ("…ng text") or in the middle ("Long…text"). The middle suits file paths, where the beginning and the file name are important. Menu items, status bars and the text columns of `ColumnListView` truncate this way by themselves, `Label` on request (`set_truncation()`). The layout lint reports truncated texts so that a layout that is too tight does not go unnoticed (chapter 21).

**Spacing.** `Font::set_spacing()` determines how densely the characters are set:

| Spacing | Effect |
|---|---|
| `string` (default) | normal typesetting with kerning and ligatures: "AV" moves together, "fi" becomes one glyph |
| `character` | each character with its own width, without kerning and ligatures |
| `bitmap`, `fixed` | like `character`, but each width rounded to whole pixels; good for columns that are meant to line up exactly |

Haiku's default is `bitmap`. NewGUI stays with `string` so that existing texts and reference images stay the same.

**False bold.** Some fonts have no bold face, and sometimes text should only appear a little heavier than normal. For this there is **false bold** ("fake bold"): `Font::set_false_bold_width(0.5)` thickens each glyph on each side by half a pixel. Technically, the backend draws the glyph filled and additionally with a stroke of double the width. Skia, Blend2D and the SVG export (as `stroke`) implement this the same way. The spacing between the characters stays as it is. A text therefore does not become wider and the layout does not shift. That distinguishes false bold from a real bold face, whose characters are wider.

**Halo around labels.** A label on a busy background, for instance on a photo or a desktop background image, is hard to read. Haiku solves this for the icon labels on its desktop with a **halo**, a glow around the text. NewGUI takes this over as the state `ControlState::label_halo`, which a program sets through the look when drawing a label. The color of the background is passed along with it. Depending on the background, the look draws:

- on a **light** background, black text over a white glow. The glow consists of two semi-transparent copies of the text, thickened with false bold;
- on a **dark** background, white text with a thin black outline and a black shadow that is offset by one pixel to the lower right.

The numeric values (widths and opacity) come from Haiku's `DrawLabel()`. The BeOS, the Haiku and the Flat look draw the halo the same way. With `ControlState::ignore_outline` it can be turned off. NewGUI's controls never set `label_halo`, because they sit on calm surfaces. The state is intended for custom views that lay text over images.

**Rotated text.** Glyph runs can be rotated in quarter turns, that is by 90°, 180° or 270° (`Canvas::set_text_turn()`). `TabView` uses this for tabs on the left and right edge: on the left, the label reads from bottom to top, on the right from top to bottom, as in Haiku. Arbitrary angles do not exist (chapter 25).

**Passwords.** In password mode, the text layout measures and draws each character as "•"; internally, the real text is preserved (section 10.4).

### 10.4 Text fields and editors

**`TextView`** is a complete text editor as a building block. It offers everything one expects from a text field:

- typing, deleting, selecting with mouse and keyboard; a double click selects a word, a triple click a line;
- automatic line wrapping, alignment left, right or centered, tabs, indents;
- cut, copy and paste through the clipboard;
- **undo and redo**;
- a **context menu** with these commands, in which only what currently makes sense is available;
- **styled text** with different fonts, sizes and colors in one document;
- **drag & drop** of selected text passages, within the field (move) and to other programs (copy);
- automatic **scrolling** when one drags beyond the edge while selecting;
- **input methods** (IME): through them, users enter Chinese, Japanese or Korean script by typing syllables and then choosing from suggestions. The still unfinished text appears underlined in the field;
- a **password mode** that shows each character as "•" and prevents copying. The plain text also never appears in recordings (chapter 20) or to screen readers (chapter 17);
- a field that **grows** with its text, as when renaming a file in the file manager.

**`TextField`** is the single-line form with a label, the typical form field (see section 7.4).

<sub>Created in PRs #38, #39, #58–#62, #67, #68, #85–#89, #106, #156, #167–#169, #192, #193, #204, #213–#215.</sub>

---

## 11. The appearance: looks and window frames

### 11.1 What a look is

In NewGUI, a button does not decide what it looks like. It instructs a **look** (class `ControlLook`): "Draw a button frame in this rectangle, pressed, with focus". The look decides colors, gradients, rounding and spacing. Other toolkits call this a theme or skin. Because all controls draw through the same look, the user interface looks uniform, and switching the look changes everything at once.

### 11.2 The three built-in looks

| Look | Appearance | Font |
|---|---|---|
| **`be`** (default) | classic BeOS: flat, with light and dark edges that give a slight 3D effect | Liberation Sans and Mono |
| **`haiku`** | Haiku's current standard: soft gradients, rounded corners | Noto Sans |
| **`flat`** | Haiku's flat variant: no gradients, plain | Noto Sans |

All three are **ported from Haiku**. They were first carried over line by line, on an internal layer with Haiku's rectangles, color types and drawing commands; since then they are converted to the canvas and draw like every other look, with the same result. Where NewGUI deliberately deviates, the spot in the code is marked and documented.

### 11.3 Switching looks

- **At startup:** `NGUI_CONTROL_LOOK=haiku` starts an application in the Haiku look.
- **At run time:** `LookRegistry::get_default().set_current("flat")` switches the look of all windows immediately. Haiku cannot do this, because other threads there might still be using the old look object. In NewGUI, every window takes the look anew at the start of every drawing pass, so the switch is safe.
- **Per window:** `Window::set_control_look()` gives a single window its own look, for example for a preview in a settings dialog.

### 11.4 Custom looks as plugins

More looks can be added as **plugins** without rebuilding NewGUI. A plugin is a shared library (`.so`, `.dll`) that provides a look, optionally with its own window frame (section 11.5). NewGUI loads plugins when the program explicitly asks for it, or from the directories named in the environment variable `NGUI_LOOK_PATH`. Because C++ libraries only fit together if they were built with the same compiler and the same version, NewGUI checks a version number and a **build key** when loading. A mismatched plugin is rejected instead of crashing the program.

### 11.5 Window frames in the style of the look

Normally the operating system draws the window frames, that is, the title bar and the buttons for closing and maximizing. On request, NewGUI does this itself, in the style of the look (`Application::set_window_frames(WindowFrames::look)` or `NGUI_WINDOW_FRAMES=look`). In the BeOS look you then see the famous **yellow tab**, which is only as wide as the window title. For each look, the matching frame is ported from Haiku. As on Haiku, the frame can also be chosen separately from the look of the controls, for example Haiku's controls in a window with a macOS title bar: `Application::set_window_frames(WindowFrames::look, "mac-liquid-glass")` or `NGUI_WINDOW_FRAMES=look:mac-liquid-glass`.

The look provides the frame (`ControlLook::create_window_decorator()`), including a look outside NewGUI or from a plugin. It implements the public interface `WindowDecorator`: title bar, borders and buttons for closing, zooming and minimizing, which it can show only when the mouse is over them, as on macOS. A look without its own frame keeps the operating system's frame.

The tab and the borders move the window, the bottom-right corner resizes it; the window system does this itself. Haiku's sliding of the tab with Shift and resizing at any border with the right mouse button exist only headless, where the window receives the clicks itself. For the area next to the narrow tab to be transparent, the window system needs transparent windows. This works on Wayland, Windows and macOS, and on X11 when a compositor is running there, as it always is under Xwayland. Where it does not work, the operating system's frame stays.

<sub>Created in PRs #17, #22–#26, #96, #98, #99, #116–#118, #143–#145, #156, #194.</sub>

---

## 12. Colors, light and dark

### 12.1 Colors by role

Instead of fixed colors, NewGUI, like Haiku, uses **UI colors**: named roles such as "panel background", "menu text", "background of selected list items" or "focus frame". A **palette** assigns a color to each role. Views and looks ask for the role, not the color. When the palette changes, every window and every view receives a message and redraws itself in the new colors.

### 12.2 Light and dark

NewGUI ships Haiku's light and dark palettes and by default follows the operating system's setting. When the user switches the system to dark mode, the application switches along immediately. A program can also fix the scheme (`Application::set_color_scheme()`, `NGUI_COLOR_SCHEME=light|dark|system`).

Instead of Haiku's palettes, a look can bring **its own colors** (`ControlLook::colors()`), light and dark, just as it names its fonts. If it is the application's look, its colors apply; if the application switches the look, the colors switch along. Light and dark and the system's accent color still follow the operating system; the look factors in the accent color by its own rules. If the application should keep the look's accent color instead of the system's, for example so that the macOS look shows its blue on Linux and Windows too, it turns this off (`Application::set_accent_color(AccentColor::look)`, `NGUI_ACCENT_COLOR=look`). It sets its own accent color, which applies in every color scheme and survives every change in the system, with `Application::set_accent_color(color)` or `NGUI_ACCENT_COLOR=#rrggbb`.

The dark colors are made by hand by default (`DarkColors::designed`). A program can have them computed from the light ones instead, in every look (`Application::set_dark_colors(DarkColors::inverted)`, `NGUI_DARK_COLORS=inverted`): each color gets the opposite perceived brightness and keeps its hue (`Palette::with_inverted_brightness()`). Shine and shadow, the desktop, success and failure and the accent's colors stay as they are.

### 12.3 Accent color

Many systems let the user choose an **accent color** that is used for highlights. NewGUI takes it over: on Linux from the desktop settings, on Windows and macOS from the system settings. From it, using the formulas from Haiku's Appearance preferences, it derives the colors for progress bars, selections and the focus frame. Changes to the accent color also arrive immediately.

A look can ask for the desktop's **interface font** instead of its own (`LookInfo::system_fonts`): on Linux the interface and the fixed-width font from the desktop settings, on Windows the font of message boxes. Haiku's looks do not. The program decides for every look with `Application::set_system_fonts(SystemFonts::on)` or `off`, the user with `NGUI_SYSTEM_FONTS=look|on|off`. Only the family is taken, not the size; a font that is not installed leaves the look's in place. macOS keeps the look's fonts.

### 12.4 Linear blending

As described in section 3.8, NewGUI by default blends semi-transparent colors like Haiku, in the stored values. With `Application::set_blending(gfx::extension::Blending::linear)` or `NGUI_BLENDING=linear`, the whole user interface blends in linear light, provided Skia draws (section 3.5). Shadows and antialiasing then look more even. Icons are always blended linearly, so that they appear exactly as bright as on Haiku.

<sub>Created in PRs #148–#150, #154, #155.</sub>

---

## 13. Images, icons, file types and mouse cursors

### 13.1 Bitmaps

A **`gfx::Bitmap`** is a raster image in memory, that is, a rectangle of pixels. NewGUI supports most of Haiku's pixel formats, from 32 bits with alpha channel through 24, 16 and 15 bits down to 8-bit grayscale and 1-bit black and white, and converts between them. Formats with a color table (CMAP8), with 48 or 64 bits, and YUV are not available. Bitmaps serve as icons, backgrounds and drag images. Screenshots of windows also end up in bitmaps (chapter 19).

### 13.2 Vector icons

NewGUI stores icons as **SVG**, a vector format: shapes instead of pixels, scalable to any size. Haiku has its own, very compact vector format (HVIF). Instead of porting it, NewGUI holds **Haiku's 708 icons** as SVG. They are drawn by the library **lunasvg**.

A special feature of Haiku's icons is the **level of detail** (LOD): a folder icon shows fine lines and shadows at a large size, and only the basic shape at 16 × 16 pixels, so that it does not blur. NewGUI evaluates the level of detail for the size actually drawn.

The icons that NewGUI shows itself, for example in dialogs and notifications, are built into the library. A program gets the others from an icon directory with `IconUtils::get_system_icon("Folder_generic")`. `IconUtils::get_vector_icon()` draws any SVG file of your own.

### 13.3 File types and their icons

Haiku knows the type of every file as a **MIME type**, for example `text/plain` or `image/png`. NewGUI ships Haiku's type database, 177 types with a description and the usual file extensions. `MimeType::guess_mime_type()` recognizes the type from the file name. `IconUtils::get_file_icon()` returns for each file the icon that Haiku's file manager would show: folder, drive, program, link, the icon of its type, or as a fallback that of its type family. This lets an application show its own file lists with matching icons.

### 13.4 Shapes and drawings

- **`gfx::Shape`** describes arbitrary outlines made of lines, arcs and curves, **`Polygon`** polygons. Both can be filled or stroked.
- **`Picture`** is a recorded drawing that can be replayed any number of times, for example for the states of a `PictureButton`. In NewGUI it is simply a DisplayList.

### 13.5 Mouse cursors

The mouse cursor (class **`Cursor`**) shows where the mouse is and what a click there does: an arrow for selecting, a hand over a link, a double arrow at the edge of a splitter. A `Cursor` is created in one of four ways, in four formats.

**1. System cursor by ID.** `Cursor(StandardCursor::i_beam)` selects one of the 29 standard cursors that Haiku knows (`StandardCursor`, with Haiku's numeric values). NewGUI ships no images for them. The platform layer takes the matching cursor of the operating system, under SDL3 via `SDL_CreateSystemCursor()`. The cursors therefore look the way the user knows them from their system: on Windows like on Windows, on macOS like on macOS, on Linux like in the desktop's configured cursor theme. Haiku's own cursor images do not appear; anyone who wants to show them draws them from SVG (item 4).

SDL does not have a counterpart for every Haiku cursor. In that case NewGUI shows the closest one:

| Haiku cursor (`StandardCursor`) | shown as |
|---|---|
| `system_default` | arrow |
| `i_beam`, `i_beam_horizontal` | text cursor (I-beam) |
| `cross_hair` | crosshair |
| `follow_link` | pointing hand |
| `Move`, `Grab`, `Grabbing` | move cursor |
| `not_allowed` | "not allowed" |
| `Progress` | arrow with busy symbol |
| the twelve `Resize…` cursors | the matching double arrows for borders and corners |
| `no_cursor` | no visible cursor (one transparent pixel) |
| `context_menu`, `Copy`, `Help`, `zoom_in`, `zoom_out`, `create_link` | arrow, because SDL has no cursor for them |

**2. Custom image from a `gfx::Bitmap`.** `Cursor(bitmap, hotspot)` turns any image into a cursor, for example a brush in a paint program. The **hotspot** is the pixel that "points", for a brush the tip. The bitmap may have any color space that `gfx::Bitmap` knows (on Haiku only 32-bit RGBA or 8 bits with a color table). NewGUI converts it on creation into an RGBA image, with 8 bits per channel, alpha channel and not premultiplied. This image goes to the operating system, under SDL3 via `SDL_CreateColorCursor()`. The size is free; semi-transparent edges and shadows are preserved. Later changes to the bitmap do not affect the cursor, because it holds a copy of the pixels.

**3. BeOS cursor data.** `Cursor(data)` takes the old format of BeOS R5, so that code from BeOS and Haiku programs works unchanged. It consists of exactly 68 bytes: the size 16, the color depth 1, the position of the hotspot, 32 bytes of color (one bit per pixel, 1 for black) and 32 bytes of mask (1 for visible). This gives a black-and-white cursor of 16 × 16 pixels. NewGUI also converts it into an RGBA image. `InitCheck()` rejects data in any other form.

**4. From SVG, with the hotspot in the file.** `Cursor::from_svg(svg, scale)` draws a cursor from an SVG file. This keeps it sharp on every screen, because it can be redrawn for every pixel density. The hotspot is in the SVG file itself, as a circle with radius 0 that draws nothing:

```xml
<svg xmlns="http://www.w3.org/2000/svg" width="22" height="22" viewBox="0 0 44 44">
  <path d="M2 2L2 34L24 24Z"/>
  <circle id="ngui.hotspot" cx="3" cy="3" r="0"/>
</svg>
```

- **Size:** the width and height of the SVG file times `scale`, rounded up to whole pixels; `scale` is 1 on a normal screen and 2 on one with double pixel density. A cursor never gets larger than 512 pixels in either direction.
- **Hotspot:** the center of the circle `ngui.hotspot` (`Cursor::svg_hotspot_id`), given in the units of the SVG file. Transformations of groups and the `viewBox` are taken into account, so that the hotspot lies on the same point of the drawing at every size. If the circle is missing, it is the top-left pixel. If you place the circle in the center of the intended pixel, as in the example, it also hits the right one when scaled up.
- **Circle with a radius:** an SVG editor such as Inkscape can hardly pick a circle of radius 0. The marker may therefore also have a radius, as long as it draws nothing: `<circle id="ngui.hotspot" cx="3" cy="3" r="1" fill="none"/>`, without a stroke. Then its center is taken from the shape itself, and `cx` and `cy` may have any unit, percentages included. The circle must not be clipped or masked itself; `from_svg()` rejects that, and an ellipse, as an error.
- **Drawing:** drawing uses the icon renderer (section 13.2); without it there is no cursor. For a circle of radius 0, `cx` and `cy` are numbers, optionally with `px`; `from_svg()` rejects percentages and other units there as an error, as well as a file that cannot be read.

**Haiku's cursors as SVG.** The directory `data/cursors/haiku/` holds Haiku's 29 cursors as SVG, cropped in `cursor-22px/` the way Haiku's app_server shows them (22 × 22 pixels). 28 of them carry the circle `ngui.hotspot` with Haiku's hotspot; only `VerticalText` has none, because it is not an app_server cursor. The circles are set by `tools/set_hotspots.py` from `hotspots.json`. A program that should look like Haiku can thus show Haiku's own cursors instead of those of the operating system:

```cpp
const std::expected<Cursor, Error> crossHair = Cursor::from_svg(crossSvg, 2);
if (crossHair.has_value())
    canvasView->set_view_cursor(*crossHair);
```

**Which cursor applies where.** `View::set_view_cursor()` sets the cursor that appears while the mouse is over a view. As on Haiku, it does not apply over the view's children: a child view without its own cursor shows the application's cursor. `Application::set_cursor()` sets the application's cursor. `hide_cursor()` and `show_cursor()` hide and show it again (counted, as on Haiku), and `obscure_cursor()` hides it until the mouse moves again, for example while the user is typing.

**Cursors during drag & drop.** When the user drags something to another program on X11, the cursor shows whether the target accepts the data ("copy") or not ("drop not possible"). These two cursors come from the desktop's cursor theme, via libXcursor, which is loaded only at run time. Without a theme, NewGUI takes the cursors of the X cursor font.

**Tests.** The headless platform shows no cursor, but remembers the last one set. A test can thus check which cursor would appear over a view.

<sub>Created in PRs #77–#81, #151–#153, #176, #180, #220, #223.</sub>

---

## 14. Operating systems: the platform layer

### 14.1 A layer between toolkit and operating system

Every operating system has its own way of opening windows, reporting key presses and managing the clipboard. So that not every control has to know this, NewGUI has a **platform layer**. It translates between the toolkit and the window system: events of the system become messages to the windows, and requests of the windows ("open yourself", "show this mouse cursor") become calls to the system. A program chooses the platform at startup with `Application::use_platform()`. Without a choice, it takes the best one available.

### 14.2 SDL3: real windows on Linux, Windows and macOS

The platform for everyday use is built on **SDL3**, a widely used library for cross-platform windows and input, best known from game development. With it, NewGUI runs on:

- **Linux** with X11 and with Wayland, the two window systems of Linux desktops;
- **Windows**;
- **macOS** on Apple silicon machines.

SDL provides windows, mouse, keyboard and text input, input methods, display information with pixel density, mouse cursors, the clipboard and OpenGL access to the graphics card. Where SDL does not reach far enough, NewGUI accesses the respective system directly: for drag & drop (chapter 15), notifications (chapter 16), screen readers (chapter 17), the menu bar on macOS (chapter 8), the z-order of windows, the accent color and the system fonts.

**Size of the interface:** Windows appear in the size the user set for the display. Where SDL counts device pixels (Windows, X11), NewGUI converts between them and its logical pixels by the display's scaling; under macOS and Wayland the pixel density already does this. A window that moves to a screen of another scaling adapts. On the desktop, a screen keeps its origin and only the distance from it is divided, so screens never overlap; with a scaling above 100 % there are gaps between them (ADR-165).

On top of that, the user can enlarge or shrink the whole interface: `Application::set_ui_scale(1.25F)` or `NGUI_UI_SCALE=1.25`, from 0.5 to 4. Text, icons, borders and distances grow alike and stay sharp, because they are drawn at the final resolution. The change applies at once; windows keep their logical size and so grow on the screen, at most to its usable area. A program that wants shortcuts for it adds them itself, as `ngui_gallery` does.

**App ID:** On Linux, the desktop recognizes a program's windows by an identifier, the app ID (`app_id` under Wayland, `WM_CLASS` under X11). If it matches the name of the program's `.desktop` file, the desktop shows the windows with that file's name and icon and associates them with the launcher the user clicked. A program names it with `Application::set_app_metadata("Example", "1.0", "org.example.Example")` at the start of `main()`, together with its name and version. NewGUI passes it on to SDL and sends it along with notifications (ADR-119). Without it, SDL takes the name of the executable.

**File dialogs:** For opening and saving files there is `FilePanel`. It shows the familiar dialog of the operating system: on Windows and macOS their own, on Linux the desktop's (via the so-called xdg-desktop-portal, so on GNOME the GNOME dialog). The chosen files arrive at the application as a message, as on Haiku. Files that the user opens with the program in the file manager or drags onto the program icon also reach the application this way (`refs_received()`).

### 14.3 Headless: without a screen

The second platform is called **headless** and needs no window system at all. Windows draw into memory on a **virtual screen** whose size and pixel density can be configured. Clipboard, file dialogs and notifications are simulated. With `NGUI_PLATFORM=headless`, every NewGUI application runs this way.

This is intended above all for **automated tests**. Test servers have no screen, and tests should not depend on which desktop happens to be running. On the headless platform, an application nevertheless behaves exactly as on a real screen, and its windows can be checked as images (chapter 21).

<sub>Created in PRs #32, #33, #69, #73, #83, #84, #92, #120, #125–#130, #146, #147, #205.</sub>

---

## 15. Exchanging data: clipboard and drag & drop

### 15.1 The clipboard

Through the **clipboard** (`Clipboard`), programs exchange data by copy and paste. As on Haiku, its content is a message in which the same data can be stored in several formats, each under the name of its MIME type, for example as plain text and as formatted text. The pasting program takes the best format it understands. The toolkit's clipboard is connected to the operating system's.

### 15.2 Drag & drop within the application

With **drag & drop**, the user drags something with the mouse from one place to another. In NewGUI, as on Haiku, this is a message carried with the mouse. A view starts the operation with `drag_message()`, usually when the user presses on something and moves the mouse. An image hangs below the mouse cursor, either a custom one or a section of the view. Views the cursor passes over are informed and can show whether they would accept the data. On release, the view under the cursor receives the message together with the drop position. This works between all windows of an application.

### 15.3 Drag & drop with other programs

So that other programs understand the dragged data too, you put it into the message as MIME fields, for example text as `text/plain` or files as a list of paths. NewGUI translates them into the formats of the respective system:

| System | Dragging in | Dragging out |
|---|---|---|
| **Windows** | text, files, images and all MIME types (via OLE) | yes |
| **macOS** | text, files, images and all MIME types (via NSPasteboard) | yes |
| **Linux with X11** | all offered types (via the XDND protocol) | yes; the mouse cursor shows whether the target accepts, and large amounts of data are transferred in chunks |
| **Linux with Wayland** | only files and text | no |

The limitation on Wayland is due to SDL: there SDL occupies the only channel for drag & drop and knows only files and text. A second channel of our own would disturb the clipboard on GNOME. This stays as it is until SDL can do more.

Text fields and lists already use this: in a `TextView`, selected text can be dragged, and a `ListView` reports when an item is dragged out.

<sub>Created in PRs #60, #82, #131, #132, #135–#137, #166, #168, #174, #175.</sub>

---

## 16. Notifications

Programs can show the user a system **notification**: the small messages that appear at the edge of the screen, for example "Download complete". In NewGUI this works, as on Haiku, through **`Notification`**. A notification has a kind (information, important, error or progress), a title, a text, an icon and, as a progress notification, a bar. With the same ID, a new notification replaces the old one; this way a progress display can be updated continuously. When the user clicks on it, the program receives a message. Without its own icon, it shows Haiku's symbol for its kind.

| System | How |
|---|---|
| Linux | via the desktop's notification service (D-Bus) |
| Windows | as a balloon of an icon in the system tray of the taskbar; Windows 10 and 11 show it as a toast |
| macOS | via the Notification Center; macOS allows this only for programs packaged as an app bundle |
| Headless | recorded, so that tests can check and click them |

**Interface sounds** (ADR-163) belong to messages, not to widgets: `sound::assign(msg_save, sound::Cue::done)` gives a command a sound, which is heard when the user sends it, whether from a button, a menu or a shortcut. There are six cues: `notice`, `warning`, `error`, `done`, `removed` and `limit`. Alerts play the one of their type, and a `TextView` plays `limit` where a key has no effect. A program is silent until it installs a player, `platform::SdlSoundPlayer`; `sound::set_enabled(false)` silences it again, as do `NGUI_SOUND=0`, the system's own setting for interface sounds, and a library built with `LIBNGUI_WITH_SOUND=OFF`. Under Linux the sounds go to PulseAudio or PipeWire; without either, for example with ALSA only, the program stays silent.

<sub>Created in PRs #139, #141, #142, #153.</sub>

---

## 17. Accessibility

### 17.1 What this is about

Blind and visually impaired people use computers with a **screen reader**: a program that reads out what is on the screen and allows operation via the keyboard or a braille display. For this, every program has to tell the screen reader what it shows: "Here is a button 'Save', it has the focus", "This check box 'Save automatically' is checked". A toolkit that cannot do this excludes these people.

### 17.2 What NewGUI does for this

Every view describes itself: its **role** (button, check box, list …), its **name** (usually the label), its **value**, its **states** (checked, disabled, expanded …) and the **actions** that can be triggered. From this information, every window builds a tree, which can also be output as text:

```
window "Settings"
  group "Options"
    checkbox "Save automatically" [focusable, checked] {click, focus}
    radiobutton "Small" [focusable] {click, focus}
```

It also contains:

- the individual **items** of lists, trees, tabs and open menus, although technically they are not views of their own;
- **tables** with header row, rows and cells including their position, so that a screen reader can read out "Row 3, column Size: 12 KB";
- **text** with character, word and line boundaries, text cursor and selection. The screen reader can read text word by word or line by line and set the selection itself.

**Passwords** never appear in plain text.

Programs can also make **announcements** (`Window::announce("Saved")`), politely when the user pauses, or immediately. A view with `set_live_region()`, for example a status bar, is announced automatically on every change. Controls without a visible label, for example a button with only an icon, get their name with `set_accessible_name()`.

### 17.3 Connection to the system's screen readers

NewGUI passes the tree on to the operating system through the library **AccessKit**: on Linux via AT-SPI (for Orca), on Windows via UI Automation (for NVDA, JAWS, Narrator) and on macOS via NSAccessibility (for VoiceOver). Screen readers can also operate the controls through it, that is, click, set values, and expand and collapse. On Linux this is verified against a real AT-SPI service.

So that accessibility is not lost unnoticed, the tree can be compared with a reference in tests, and the automatic layout check warns about controls without names (chapter 21).

<sub>Created in PRs #108–#112, #115, #128.</sub>

---

## 18. Localization

### 18.1 Translating

A program that should appear in several languages marks every visible text with **`LIBNGUI_TRANSLATE()`**:

```cpp
auto button = std::make_unique<Button>(LIBNGUI_TRANSLATE("Save"), …);
```

At run time, NewGUI replaces the text with the translation in the user's language. The translations are stored in **gettext catalogs**, the widespread format of free software. There are many tools and translation platforms for it. The standard tool `xgettext` collects the texts from the source code, translators edit them in `.po` files, and from these the `.mo` catalogs that NewGUI reads are created. **Plural forms** are also supported ("1 file", "2 files", in some languages with more than two forms), as well as **contexts** for words with several meanings. NewGUI determines the user's language from the system settings.

A practical aid is **pseudo-localization** (`NGUI_LANGUAGE=x-pseudo`): all texts appear lengthened by about a third, with accents and in brackets; "Save", for example, becomes "[Šávé~~]". This shows, without a real translation, where the layout is too tight for longer languages and which texts were forgotten.

### 18.2 Numbers, dates and times

Numbers and dates are also written differently depending on the country: "1.234,5" in Germany, "1,234.5" in the USA; "30.11.2026" or "11/30/2026". `NumberFormat`, `DateFormat` and `TimeFormat` write them the way the operating system provides for the user's setting.

<sub>Created in PRs #90, #91.</sub>

---

## 19. Exporting, screenshots and printing

Because everything NewGUI draws first exists as a DisplayList (chapter 3), the same drawing can be output in many ways.

### 19.1 Screenshots

`Window::snapshot()` and `View::snapshot()` redraw a window or a single view into an image, optionally only a section, at a different pixel density or with open menus. The result is bit-exact what can be seen on the screen. `encode_png()` turns it into a PNG file. This is useful for documentation, bug reports and tests.

### 19.2 SVG and PDF

- **SVG** is the vector format of the web. `gfx::export_svg()` writes a drawing so that it can be scaled losslessly in any browser. Text is stored either as outlines or as selectable text.
- **PDF** is the format for documents and printing. `gfx::export_pdf()` writes one page, `gfx::PdfDocument` multi-page documents. Text stays searchable, and the fonts are embedded. A PDF file with the same content is always byte-identical, because no creation date is written into it.

`Window::record()` and `View::record()` provide the drawing of a window or a view for such an export.

### 19.3 Printing

Printing works as on Haiku, with **`PrintJob`**:

1. `config_page()` shows a dialog for paper size, orientation and scale.
2. `config_job()` shows the print dialog with printer selection, copies and page range.
3. The program draws its pages with `draw_view()`, finishes each with `spool_page()` and sends the job with `commit_job()`.

Output is a **PDF file**, on Linux and macOS via **CUPS**, the usual printing system there, and on Windows via its printing interface. While printing, `is_printing()` tells a view to leave out things that belong only on the screen, for example the focus frame.

<sub>Created in PRs #94, #100, #121, #122, #124, #216.</sub>

---

## 20. Automating: scripting, remote control, recording

### 20.1 What "scripting" means here

NewGUI contains **no built-in scripting language** such as Lua or Python. What is meant is Haiku's **scripting protocol**: every running application can be queried and remote-controlled via messages, as if it had built-in automation interfaces. You can ask "What value does the slider 'Volume' in the window 'Settings' have?" or order "Set it to 30", without the program containing any code of its own for this.

### 20.2 What a request looks like

A scripting message contains a **command** (get, set, count, create, delete, execute) and a chain of **specifiers** that describes the path to the target, like an address: *property "Value" of the view "slider" of the window "Settings"*. The application passes the message on step by step, to the window, then to the view, and sends back a reply with the result.

All standard classes know Haiku's standard properties: applications their windows, windows their title, their size and their views, controls their value, their label and whether they are enabled, text fields their text, lists their selection. Custom classes add properties of their own.

### 20.3 Remote control from another program

Remote control is in a library of its own, `ngui::remote`, which a program links and makes available with `remote::install()`. On explicit request (`Application::enable_remote_control()` or `NGUI_REMOTE_CONTROL=1`), such an application also accepts such messages from other programs of the same user, via a local socket. For security, every connection must identify itself with a random key that only the user can read. Without this opt-in, remote control is completely off.

For this there is the command-line tool **`ngui-hey`**, modeled on Haiku's tool `hey`:

```
$ ngui-hey -l                                                   # which programs allow it?
$ ngui-hey myprogram get Title of Window 0                      # title of the first window
$ ngui-hey myprogram set Value of View slider of Window Settings to 30
```

This lets programs be controlled from shell scripts, for example for automated workflows, demonstrations or tests from outside.

### 20.4 Recording and replaying input

A bug that occurs only for the user is hard to reproduce. NewGUI can therefore **record** all of a user's input: every mouse movement, every click, every key press, with exact timestamps. This happens only when the user has consented (`Application::start_recording()`) or the program was explicitly started with `NGUI_RECORD=file`, and only in a program with the library `ngui::remote` (20.3). Input into password fields and into views that the program marks as private appears in the file only in unrecognizable form.

The developer later replays the recording in an automated test (`Driver::replay()`, chapter 21), without a screen and with a virtual clock. The bug report thus becomes a test that proves the bug is fixed and does not come back. `ngui-replay --dump` shows the content of a recording in readable form.

<sub>Created in PRs #102–#107, #164, #216.</sub>

---

## 21. Testing applications

### 21.1 The problem

Testing user interfaces automatically is notoriously tedious. Tests need a screen, depend on fonts and the desktop, have to wait for animations with fixed pauses, and still sometimes fail at random. NewGUI therefore ships a **test kit** that does not only test the toolkit itself, but is explicitly intended for applications built with NewGUI.

### 21.2 The test driver

A test starts the application on the headless platform (section 14.3) and controls it with a **driver**:

```cpp
TestEnvironment environment;            // stopped clock, English, light colors
MyApplication app;
Driver driver(app);                     // the application runs in its own thread

WindowRef window = driver.window("Sign in");
ASSERT_TRUE(driver.type(window.find<TextField>("name"), "Anna"));
ASSERT_TRUE(driver.click(window.find<Button>("ok")));
ASSERT_TRUE(driver.wait_for_idle());
EXPECT_EQ(window.find("status").text(), "Welcome, Anna");
```

- **Finding:** windows by title, views by name, label or path in the view tree.
- **Operating:** clicking, typing, pressing keys, dragging and scrolling. This input takes the same path as real input; the application notices no difference.
- **Waiting without guessing:** `wait_for_idle()` waits exactly until the application has finished everything: no message in transit, no window busy, no timer due. Fixed pauses are not needed. If something hangs, the error report says which window is working on what.
- **Stopped clock:** because time stands still in the test, tooltips, blinking and repetitions behave the same every time. The test advances the clock deliberately.

### 21.3 Comparisons with references (snapshots)

A **snapshot test** compares a result with a stored reference:

- **Images:** `LIBNGUI_EXPECT_IMAGE_SNAPSHOT(window, "Sign in")` compares the window with a reference image. Small deviations caused by antialiasing can be tolerated. When there is a difference, a difference image and a report in the browser are produced.
- **Structure:** `LIBNGUI_EXPECT_LAYOUT_SNAPSHOT` compares the view tree with positions as text. Such tests are insensitive to pixel differences.
- **Accessibility:** `LIBNGUI_EXPECT_ACCESSIBILITY_SNAPSHOT` compares what a screen reader would see.
- **Vector output:** `LIBNGUI_EXPECT_SVG_SNAPSHOT` compares an SVG export.

If the appearance changes on purpose, you renew the references with `NGUI_UPDATE_SNAPSHOTS`.

### 21.4 Automatic layout check

The **layout lint** searches a window for typical errors:

- views that overlap;
- texts that are cut off;
- views that are too small for their content or stick out of their parent;
- a tab order that does not follow the reading order;
- controls without names for screen readers.

`lint_matrix()` automatically repeats this check under harder conditions: at several pixel densities, with pseudo-localization, with a larger font and in all looks. A layout that only fits in English is thus caught already in the test.

<sub>Created in PRs #25, #92–#95, #97.</sub>

---

## 22. Performance

A user interface has to feel smooth. NewGUI therefore regularly measures what a frame costs: recording, rasterizing with Skia and Blend2D, and presenting, for typical windows from 640 × 480 to 3840 × 2160 pixels (4K). The measurements run with **Google Benchmark** on every change; the results are on the docs site under "CPU path performance".

The most important optimization resulting from this: a window redraws and rerasterizes only the areas that have changed (section 3.6). It keeps the rest from the previous frame. When the text cursor blinks in a large window, this costs only a tiny fraction of a whole frame. For large windows on high-resolution screens, the graphics card is available in addition (section 3.4).

<sub>Created in PRs #158, #159, #162.</sub>

---

## 23. How the project checks quality and security

A UI library later ends up in many programs. Bugs and security holes in it hit all of them. The project therefore checks itself in several ways on every change. Everything runs automatically on GitHub.

- **Tests:** around 740 automated tests check the core, renderers, platforms, text, looks, printing and test kit. There are reference images for every look. A page of the documentation lists every test of the last run with its rationale (**test evidence**), and a **coverage report** shows which lines of the code the tests run through.
- **Many compilers and systems:** every change is built with GCC 13 and 14, Clang 19 and 20, Microsoft's compiler (MSVC 2022) and Apple's Clang, on Linux, Windows and macOS. Warnings count as errors. An overall result ("Build") must be green before a change may go onto the `main` branch.
- **Finding memory errors:** additional runs with so-called sanitizers and with Valgrind track down memory errors, for example accesses outside a buffer or reads of uninitialized values.
- **Fuzzing:** a fuzzer feeds parts of the program with millions of randomly mutated inputs and watches whether anything crashes. This finds bugs that no human thinks of when writing tests. NewGUI has 38 such fuzz targets: for everything that reads data from outside (images, fonts, translation catalogs, messages, recordings, remote control), but also for layout, lists and menus. They run every night. Failing cases that are found are kept permanently as tests.
- **Static analysis:** GitHub's **CodeQL** searches the source code for typical security patterns. The **OpenSSF Scorecard** rates how well the project follows common security practices.
- **Monitoring dependencies:** an **SBOM** (Software Bill of Materials), that is, a list of all bundled third-party libraries, is checked against the vulnerability database **OSV** on every change and additionally every week. Known vulnerabilities are thus noticed even when nothing has changed in the project's own code. **Dependabot** proposes updates automatically.
- **Reproducible builds:** anyone who builds the source code should get a bit-identical result to the project's. This makes it possible to verify that a published file really comes from the published source code. For this, the library is built in two places, and the checksums must match.
- **Verifiable provenance:** published versions carry a signed **SLSA provenance**. This is tamper-proof evidence of which build produced the files from which source code.
- **Documentation:** a website (<https://dirkjink.github.io/NewGUI/>) contains the project documents, the test evidence, the coverage report, the performance measurements and an API reference generated from the code. Everything except the documents themselves is regenerated on every run; no number is entered by hand.

<sub>Created in PRs #2–#9, #19, #21, #34, #71, #125, #130, #133, #134, #138, #140, #187, #189.</sub>

---

## 24. Building, dependencies and settings

### 24.1 Building

NewGUI is built with **CMake**, the most widely used build system for C++. The package manager **vcpkg** fetches the third-party libraries automatically on the first configure, in exactly pinned versions. Required are CMake 3.27 or newer, Ninja, a C++23 compiler (GCC 13+, Clang 19+, MSVC 2022 or Apple's Clang) and vcpkg.

For the usual purposes there are ready-made **presets**:

| Preset | Purpose |
|---|---|
| `debug`, `release` | development or optimized build |
| `ci` | as in the automated checks, warnings count as errors |
| `skia` | with Skia, SDL3, Blend2D and screen reader connection, plus the demo application |
| `docs` | with coverage measurement and API reference |
| `fuzz` | fuzzing programs (needs Clang) |
| `bench` | performance measurements |

```sh
cmake --workflow --preset skia                # build and test
build/skia/ngui_demo/ngui-demo                # start the demo
```

The **demo** shows most features on several tabs: controls, lists, a file table, icons, colors, the looks to switch between, and notifications. It has a German translation.

### 24.2 Dependencies

NewGUI is split into several libraries, so that a program only takes what it needs. The core has not a single third-party dependency. Everything else is added through vcpkg **features**, each of which builds a sub-library with its dependencies:

| Feature | Sub-library | What for |
|---|---|---|
| – | `ngui` | the core: canvas layer, messages, windows, views, controls, layout, looks, headless platform |
| – | `ngui_remote` | remote control and recording (20.3, 20.4) |
| `text` | `ngui_text` | text with HarfBuzz, libunibreak, SheenBidi and the bundled fonts |
| `svg` | `ngui_svg` | vector icons with lunasvg |
| `skia` | `ngui_skia` | the Skia renderer, PDF export and printing |
| `blend2d` | `ngui_blend2d` | the second renderer |
| `sdl3` | `ngui_sdl3` | real windows on Linux, Windows and macOS |
| `accessibility` | in `ngui_sdl3` | connection to screen readers through AccessKit |
| `tests` | `ngui::testkit` | tests and test kit |
| `bench` | `ngui_bench` | performance measurements |

A program with real windows therefore needs at least `text`, `svg`, `skia` and `sdl3`.

#### Tree of direct and transitive dependencies

The core `ngui` has no dependencies (`"dependencies": []` in `vcpkg.json`). Everything else comes through the vcpkg features. The tree shows the **direct** dependencies per feature on the first level and the **transitive** ones below, each with version and license. It was determined with `vcpkg depend-info` against the baseline `277978ad`, for all features and the triplet x64-linux.

```
newgui 0.1.0
│
├── [tests]
│   ├── gtest 1.18.0                         (BSD-3-Clause)
│   └── libpng 1.6.59#1                      (libpng-2.0)
│       └── zlib 1.4                         (Zlib)
│
├── [text]
│   ├── harfbuzz 15.1.0#1  (no default features)     (MIT)
│   ├── libunibreak 7.0#1  (overlay port)    (zlib-acknowledgement)
│   └── sheenbidi 3.0.0                      (Apache-2.0)
│
├── [svg]
│   └── lunasvg 3.5.0#1  (overlay port)      (MIT)
│       └── plutovg 1.3.3#1  (overlay port)  (MIT)
│
├── [skia]
│   ├── skia[png, freetype, gl, pdf] 148#2  (overlay port, without expat)  (BSD-3-Clause)
│   │   ├── abseil 20260107.1#3              (Apache-2.0)
│   │   ├── freetype 2.15.0                  (FTL OR GPL-2.0+)
│   │   ├── libpng 1.6.59#1                  (libpng-2.0)
│   │   │   └── zlib 1.4                     (Zlib)
│   │   ├── opengl-registry 2026-08-03       (Khronos headers)
│   │   │   └── egl-registry 2026-11-06      (Apache-2.0)
│   │   └── zlib 1.4                         (Zlib)
│   └── freetype 2.15.0  (direct, no default features)
│
├── [sdl3]
│   ├── sdl3[x11, wayland, dbus] 3.4.20      (Apache-2.0/BSD-3/MIT/Zlib)
│   │   └── dbus 1.16.4#1  (overlay port, without dbus-daemon and expat)  (AFL-2.1 OR GPL-2.0+)
│   └── dbus 1.16.4#1  (direct, without systemd; Linux only)
│
├── [blend2d]
│   └── blend2d[jit] 2025-03-08#1            (Zlib)
│       └── asmjit 2025-10-13                (Zlib)
│
├── [accessibility]
│   └── accesskit-c 0.23.2#1  (overlay port, prebuilt)    (MIT OR Apache-2.0)
│
└── [bench]
    ├── benchmark 1.10.0                     (Apache-2.0)
    └── libpng 1.6.59#1 → zlib 1.4
```

**Build tools only.** These packages run only during the build. They are not linked and are not part of the shipped library:

```
vcpkg-cmake, vcpkg-cmake-config            ← almost all ports
vcpkg-tool-meson → vcpkg-cmake-get-vars    ← harfbuzz
skia: vcpkg-gn → vcpkg-tool-gn
      vcpkg-pkgconfig-get-modules → pkgconf → vcpkg-tool-meson
      vcpkg-cmake-get-vars → vcpkg-cmake
```

**Deviations per platform:**

- **Windows (x64-windows):** skia additionally brings `dlfcn-win32` and `opengl`. `sdl3` has no dependencies there, `dbus` is dropped.
- **macOS (arm64-osx):** like Linux, but without `dbus`. `sdl3` has no dependencies.

**Loaded at run time, not through vcpkg:** some system libraries are loaded only at run time via `dlopen`. They are not needed for building:

- fontconfig for system fonts on Linux
- libdbus, which SDL loads for the portal and NewGUI itself for notifications and the accent color
- CUPS for printing
- libX11 for drag & drop on X11 (XDND)
- libXcursor for the drag mouse cursors on X11

On Windows, DirectWrite, OLE, GDI and `Shell_NotifyIcon` come from the system, on macOS CoreText and AppKit.

#### Versions, release dates and licenses

The state is the vcpkg baseline `277978ad`. The release date is the date of the GitHub or GitLab release. Where there is none, the date of the commit that the port builds is given (marked with ¹).

**Direct dependencies**

| Package | Feature | Contribution | Version | Release date | License | URL |
|---|---|---|---|---|---|---|
| accesskit-c | accessibility | Connects screen readers (in `ngui_sdl3`): the accessibility tree goes to the operating system via AT-SPI (Linux), UI Automation (Windows) and NSAccessibility (macOS), and screen readers can operate the controls. Without the feature, the model with snapshots and lint remains, only without a connection to the system. | 0.23.2 (port #1, overlay) | 2026-11-01 | MIT OR Apache-2.0 | <https://github.com/AccessKit/accesskit-c> |
| benchmark | bench | Google Benchmark for `ngui_bench`: measures the frame costs of the CPU path per window size and scale, rasterizing with Skia and Blend2D, and the clip fan-out. The values are on the docs site. | 1.10.0 | 2026-10-14 | Apache-2.0 | <https://github.com/google/benchmark> |
| blend2d [jit] | blend2d | The second, independent backend (`ngui_blend2d`). It proves the interchangeability of the canvas layer (C1×: axis-aligned primitives pixel-identical to Skia) and can be selected with `NGUI_BACKEND=blend2d`; the JIT pipelines run through AsmJit. | 2025-03-08 (port #1) | 2025-03-08 ¹ | Zlib | <https://github.com/blend2d/blend2d> |
| dbus | sdl3 (Linux only) | Only the headers; libdbus is loaded at run time via `dlopen`. SDL needs it for the portal (file dialogs, color scheme), NewGUI for notifications (`org.freedesktop.Notifications`) and the accent color. The direct entry turns off systemd. | 1.16.4 (port #1, overlay without dbus-daemon) | 2026-11-12 | AFL-2.1 OR GPL-2.0-or-later | <https://gitlab.freedesktop.org/dbus/dbus> |
| freetype | skia | Rasterizes in Skia the glyphs of the typefaces that are created from the font files of the text subsystem. The direct entry only turns off the default features (brotli, bzip2); NewGUI does not call FreeType itself. | 2.15.0 | 2026-10-11 | FTL OR GPL-2.0-or-later | <https://www.freetype.org/> |
| gtest | tests | Test framework of the roughly 740 tests and basis of the test kit's macros (`LIBNGUI_EXPECT_IMAGE_SNAPSHOT`, `LIBNGUI_EXPECT_LAYOUT_SNAPSHOT`, `LIBNGUI_EXPECT_SVG_SNAPSHOT`, `LIBNGUI_EXPECT_ACCESSIBILITY_SNAPSHOT`). | 1.18.0 | 2026-08-10 | BSD-3-Clause | <https://github.com/google/googletest> |
| harfbuzz | text | Shapes text into glyph runs, with kerning and ligatures, and provides the font metrics: height, bounding box, Unicode coverage for `Font::blocks()`, spacing, false bold. Basis of `Font`, `TextLayout`, `TextView` and all labels; without FreeType or ICU. | 15.1.0 (port #1) | 2026-11-04 | MIT AND MIT-Modern-Variant | <https://github.com/harfbuzz/harfbuzz> |
| libpng | tests, bench | Reads and writes PNG in the test kit (`decode_png`/`encode_png`): reference images of the snapshots, difference images, HTML report. Limits on side length and pixel count protect against manipulated headers. | 1.6.59 (port #1) | 2026-09-28 ¹ | libpng-2.0 | <https://github.com/pnggroup/libpng> |
| libunibreak | text | Provides the Unicode boundaries: UAX #14 for lines, UAX #29 for graphemes and words. Line breaking, cursor movement per grapheme, word selection, fallback fonts per cluster and the word boundaries for screen readers are based on it. | 7.0 (port #1, overlay) | 2026-04-10 | zlib-acknowledgement | <https://github.com/adah1972/libunibreak> |
| lunasvg | svg | Renders SVG icons into a `gfx::Bitmap` (`ngui_svg`): Haiku's 708 icons, the type symbols of `Alert`, the icons of notifications, `IconUtils`. The level of detail comes as CSS media queries; rendering is independent of the backend. | 3.5.0 (port #1, overlay) | 2025-09-14 | MIT | <https://github.com/sammycage/lunasvg> |
| sdl3 [x11, wayland, dbus] | sdl3 | The platform layer for real windows on Linux (X11, Wayland), Windows and macOS (`ngui_sdl3`). SDL provides events, IME, high DPI, displays, cursors, clipboard, the OpenGL context for the GPU, transparent windows with hit test, light/dark, file dialogs and drops. NewGUI additionally hooks into SDL's native windows: OLE, NSPasteboard and XDND for drag & drop, the macOS menu bar, `send_behind()`. | 3.4.20 | 2026-11-03 | Apache-2.0 AND BSD-3-Clause AND MIT AND Zlib | <https://www.libsdl.org> |
| sheenbidi | text | Bidirectional text (UAX #9): mixed Arabic, Hebrew and Latin in visual order, with automatic paragraph direction; cursor, clicks and selection follow the screen. | 3.0.0 | 2026-01-24 | Apache-2.0 | <https://github.com/Tehreer/SheenBidi> |
| skia [png, freetype, gl, pdf] | skia | The target backend (`ngui_skia`). Rasterizes on the CPU and via OpenGL (`gl`), also linearly and only in changed areas. `pdf` provides `export_pdf()`, `PdfDocument` and `SkiaPrintService` (PDF, CUPS, GDI), `png` provides `encode_png()` for screenshots. Fonts come as files from the text subsystem, not from the system. | 148 (port #2, overlay without expat, milestone m148) | 2026-04-14 ¹ | BSD-3-Clause | <https://skia.org> |

**Transitive dependencies (linked or headers)**

| Package | Comes through | Version | Release date | License | URL |
|---|---|---|---|---|---|
| abseil | skia | 20260107.1 (port #3) | 2026-02-11 | Apache-2.0 | <https://github.com/abseil/abseil-cpp> |
| asmjit | blend2d | 2025-10-13 | 2025-05-08 ¹ ² | Zlib | <https://asmjit.com/> |
| egl-registry | skia → opengl-registry | 2026-11-06 | 2026-11-06 ¹ | Apache-2.0 | <https://github.com/KhronosGroup/EGL-Registry> |
| opengl-registry | skia | 2026-08-03 | 2026-08-03 ¹ | MIT ³ | <https://github.com/KhronosGroup/OpenGL-Registry> |
| plutovg | lunasvg | 1.3.3 (port #1, overlay) | 2026-05-18 | MIT | <https://github.com/sammycage/plutovg> |
| zlib | libpng, skia | 1.4 | 2026-11-05 | Zlib | <https://www.zlib.net/> |

Only on Windows do `dlfcn-win32` and `opengl` additionally come in through skia.

**Build tools only (not linked)**

| Package | Version | Release date | License | URL |
|---|---|---|---|---|
| pkgconf | 3.0.3 (port #1) | 2026-07-14 | ISC-like ³ | <https://github.com/pkgconf/pkgconf> |
| vcpkg-tool-meson (Meson) | 1.12.1 (port #2) | 2026-09-22 | Apache-2.0 AND MIT | <https://github.com/mesonbuild/meson> |
| vcpkg-tool-gn (GN) | 2025-08-05 (port #1) | 2025-08-05 ¹ | BSD-3-Clause ⁴ | <https://gn.googlesource.com/gn/> |
| vcpkg-cmake | 2026-11-09 | 2026-11-09 ⁵ | MIT | <https://github.com/microsoft/vcpkg/tree/master/ports/vcpkg-cmake> |
| vcpkg-cmake-config | 2026-07-21 | 2026-07-21 ⁵ | MIT | <https://github.com/microsoft/vcpkg/tree/master/ports/vcpkg-cmake-config> |
| vcpkg-cmake-get-vars | 2025-05-29 | 2025-05-29 ⁵ | MIT | <https://github.com/microsoft/vcpkg/tree/master/ports/vcpkg-cmake-get-vars> |
| vcpkg-gn | 2025-08-05 | 2025-08-05 ⁵ | MIT | <https://github.com/microsoft/vcpkg/tree/master/ports/vcpkg-gn> |
| vcpkg-pkgconfig-get-modules | 2024-04-03 | 2024-04-03 ⁵ | MIT | <https://github.com/microsoft/vcpkg/tree/master/ports/vcpkg-pkgconfig-get-modules> |

**Notes**

1. **No release:** the port builds a specific commit or a tag without a release. The date is that of the commit; for GN it is that of the CIPD version.
2. **asmjit:** vcpkg lists the version as 2025-10-13, but the built commit `9eb6edb` is from 2025-05-08.
3. **License not in the port manifest:** for opengl-registry and pkgconf, vcpkg has no license entered; it was determined from the sources.
   - opengl-registry: the installed headers (`glext.h`, `gl3.h`) carry `SPDX-License-Identifier: MIT`.
   - pkgconf: `COPYING` is an ISC-like permission.
4. **GN:** Chromium's upstream license, not checked in the port.
5. **vcpkg helper ports:** they belong to the vcpkg repository; their version is a date.

**License notes:**

- **dbus and freetype** are dual-licensed and are used under the free alternative: AFL-2.1 and FTL respectively.
- **dbus** is needed only for the headers. SDL loads the system's libdbus at run time.
- **FTL** requires an acknowledgment in the documentation.

The tree for the current state is generated by:

```sh
vcpkg depend-info --x-feature=tests --x-feature=text --x-feature=svg --x-feature=skia \
  --x-feature=sdl3 --x-feature=blend2d --x-feature=accessibility --x-feature=bench --format=tree
```

#### Functional overlaps

Each library is complete in itself. That is why some bring capabilities that another one also has. Some of these overlaps are intended, some are dead weight, and the project deliberately excluded the most expensive ones when setting up the packages. This overview is based on the package descriptions of the baseline, the sources of lunasvg and plutovg, and the upstream sources of Blend2D and AccessKit.

**Present twice at run time**

| Function | Who brings it | Assessment |
|---|---|---|
| **D-Bus client** (Linux) | The system's **libdbus**: SDL and NewGUI load it via `dlopen` for portal, notifications and accent color. In addition, **zbus**, a separate D-Bus implementation in Rust with its own async executor, built firmly into the static AccessKit library | A real duplication: with accessibility, a program holds two independent D-Bus stacks and two connections to the session bus. This cannot be avoided, because AccessKit comes prebuilt |
| **Vector rasterizer** | **Skia**, **Blend2D** and **plutovg**, with which lunasvg draws the icons (a scanline rasterizer derived from FreeType with its own stroker) | Intended: this way icons look the same regardless of the backend and are always blended linearly (chapter 12). The price is a third rasterizer |
| **Reading font files and rasterizing glyphs** | **HarfBuzz** (metrics, outlines for the SVG export), **FreeType** (in Skia), **Blend2D**'s own font engine, **stb_truetype** in plutovg (for text in SVG files) | Unavoidable per backend. stb_truetype is dead weight, because Haiku's icons contain no text |
| **Writing PNG** | **libpng** (test kit and Skia's `encode_png()`, the same library), **Blend2D's own PNG codec** (`encode_png()` of the Blend2D backend), **stb_image_write** in plutovg, **SDL 3.4's own PNG loader and saver** | Only libpng and Blend2D's codec are used; the others are built in but unused |
| **Deflate/inflate** (compression) | **zlib** (for libpng and Skia's PDF compression), **Blend2D's own deflate implementation**, **stb_image** in plutovg | A consequence of the multiple PNG implementations |

**Built or linked, but hardly or not at all needed**

| Package | Why it is there | Use for NewGUI |
|---|---|---|
| **dbus** (vcpkg package) | SDL's feature `dbus` and NewGUI's own D-Bus code need the headers | vcpkg builds libdbus without `dbus-daemon` (overlay port, ADR-136); only the D-Bus tests link it. At run time, the system's libdbus is used |
| **abseil** | a mandatory dependency of Skia 148 | NewGUI does not use abseil directly |
| **opengl-registry**, **egl-registry** | Skia's feature `gl` | headers only; needed for the GPU path |

**Deliberately avoided**

Without these decisions there would be considerably more duplication:

- **Skia without HarfBuzz, ICU and fontconfig:** shaping, Unicode and finding fonts are handled by the text subsystem alone. Otherwise there would be two ways to shape and two ways to find fonts.
- **Packages without default features:** FreeType without brotli and bzip2, dbus without systemd, SDL3 without audio and joysticks.
- **No expat:** Skia (GN option `skia_use_expat=false`) and libdbus (without `dbus-daemon`) are built without it, from overlay ports (ADR-136). Until 2026-12-16 expat was in the SBOM as a mandatory dependency of both registry ports, unused, and its advisories had to be assessed (PRs #138, #140, #230, #422).
- **Own small implementations instead of large libraries:** an own reader for `.mo` catalogs instead of gettext, number and date formats through the C library or Windows instead of ICU, fontconfig loaded at run time with self-declared functions instead of as a vcpkg package.

**Assessment**

- The most expensive real duplication is the two D-Bus stacks on Linux with accessibility. This could only be changed on AccessKit's side.
- The largest dead weight without use was expat. It cost mainly effort in assessing vulnerabilities, not performance. Skia's own build option `skia_use_expat` and a dbus build without the daemon drop it (ADR-136); the vcpkg ports offer neither, so two overlay ports carry them.
- The multiple implementations for PNG, deflate and fonts follow from every backend and lunasvg being complete in itself. That is the price of interchangeability (section 3.5).
- Rasterizing the icons through the active backend instead of through plutovg would save one rasterizer. But it would cost the independence from the backend and the linear blending of the icons, so it is not planned.

The dependencies of AccessKit (zbus) were checked against the current upstream state, not against the archive of release 0.23.2. The purpose of expat in Skia was checked in Skia's sources (`BUILD.gn`, `gn/skia.gni`) on 2026-12-16.

### 24.3 Settings via environment variables

Many settings can be set via environment variables when a program starts, without changing the code. This is handy for trying things out and for tests: `NGUI_CONTROL_LOOK=haiku ./myprogram` starts a program in the Haiku look.

| Variable | Effect |
|---|---|
| `NGUI_PLATFORM` | window system, for example `headless` for running without a screen |
| `NGUI_BACKEND` | renderer, for example `blend2d` |
| `NGUI_RENDERER` | `gpu`: draw via the graphics card |
| `NGUI_CONTROL_LOOK` | look at startup (`be`, `haiku`, `flat` or a plugin) |
| `NGUI_LOOK_PATH` | directories with look plugins, separated as in `PATH` |
| `NGUI_WINDOW_FRAMES` | `look`: window frames in the style of the look; `look:id`: in the style of the look `id` |
| `NGUI_COLOR_SCHEME` | `light`, `dark` or `system` |
| `NGUI_DARK_COLORS` | `inverted`: dark colors computed from the light ones instead of the `designed` ones |
| `NGUI_ACCENT_COLOR` | `look`: the look's accent color instead of the system's; `#rrggbb`: a custom one |
| `NGUI_SYSTEM_FONTS` | `off`: never the desktop's interface font; `on`: in every look; `look`: where the look asks for it |
| `NGUI_BLENDING` | `linear`: blend colors in linear light |
| `NGUI_UI_SCALE` | size of the interface on top of the display's scaling, from `0.5` to `4` |
| `NGUI_COMMAND_KEY` | `ctrl`: Ctrl instead of Alt as the command key for shortcuts (Windows, Linux) |
| `NGUI_ICON_DIR` | directory with Haiku's icons for `get_system_icon()` |
| `NGUI_SOUND` | `0`: no interface sounds, whatever the program sets |
| `NGUI_LANGUAGE` | language of the user interface, `x-pseudo` for pseudo-localization |
| `NGUI_REMOTE_CONTROL` | `1`: allow remote control |
| `NGUI_RECORD` | file into which the input is recorded |
| `NGUI_TRACE_FRAME` | `1`: log clicks on window frames that NewGUI draws to stderr (what the window system and the window make of them) and the part of the frame under the mouse, for debugging |
| `NGUI_MATERIAL` | macOS only: which view draws the material behind menus, for comparison: `glass` (default), `glass-clear` (`NSGlassEffectView` of macOS 26 where available, otherwise `menu`), `menu`, `popover`, `hud`, `sheet` (`NSVisualEffectView` with this material) |
| `NGUI_UPDATE_SNAPSHOTS`, `NGUI_SNAPSHOT_DIR`, `NGUI_SNAPSHOT_REPORT_DIR` | snapshot tests: renew references, storage location, report |

---

## 25. Limits and deliberate decisions

### 25.1 Deviations from Haiku

Not everything from Haiku has been taken over, and NewGUI does some things differently on purpose. The most important decisions with their reasons:

| Topic | Decision and reason |
|---|---|
| **Pixel accuracy** | The looks are ported line by line, but comparisons are made against our own reference images, not against screenshots of Haiku. Haiku's app_server rasterizes differently from Skia; a pixel comparison would mainly measure these differences. |
| **Storing objects** | Haiku can store views as a message and restore them ("archiving"); from this came the "replicants": parts of a program that can be inserted into another. Both are dropped, together with the means for binary compatibility with BeOS. |
| **Icon format** | Haiku's compact vector format HVIF is not supported; all icons exist as SVG. The converter in `data/icons/haiku/tools/` turns an application's HVIF icon (from its resource file) into an SVG when porting. |
| **File system API** | Haiku's Storage Kit is missing. Files appear as paths (UTF-8) instead of as Haiku's file references. |
| **Haiku's applications** | The file manager (Tracker), the taskbar (Deskbar) and Haiku's own file dialog are not ported. The file dialog comes from the operating system; the print dialogs are windows of our own. |
| **Waiting for dialogs** | `Go()` of `Alert` and pop-up menus does not block, but reports the result later (section 4.5). This prevents deadlocks between window threads. |
| **Global objects** | Haiku's global pointers such as `be_app` or `be_plain_font` do not exist. Instead there are `app_messenger()`, `Font::plain()` and so on. |
| **Tables** | `ColumnListView` is rewritten instead of ported, so that everything stays under the MIT license. |
| **Rotating and mirroring** | Drawing is done without arbitrary rotation or skew; text can only be rotated in quarter turns. Haiku's controls need no more. |
| **Inverting** | In some places, Haiku inverts colors to highlight something. NewGUI instead darkens the pressed button of the BeOS look semi-transparently; it shows the selection in `TextView` in inverted colors, as Haiku does, and `ColumnListView` highlights with system colors, as on Haiku. |
| **Drag & drop on Wayland** | only files and text, and only inward, until SDL can do more (section 15.3). |
| **Notifications on macOS** | only for programs in an app bundle, a requirement of macOS. |
| **Disabled submenus** | A disabled menu item with a submenu is not highlighted and does not open its submenu, like every other disabled item. Haiku opens it with disabled items, so that the item looked usable (ADR-117). |
| **Menu key** | Haiku's menu key as a modifier for shortcuts does not exist. Instead, the menu key of the PC keyboard opens the context menu. |

**Where NewGUI goes beyond Haiku:** switching looks at run time and per window, look plugins with a compatibility check, the overflow menu "»" in the menu bar, right-to-left text, connection to screen readers, the system's light/dark and accent color with immediate adoption, secured remote control, recording and replaying input, a test kit with automatic layout check, export as SVG and PDF, and drawing via the graphics card.

### 25.2 What only helps when porting Haiku programs

NewGUI reproduces Haiku's API so completely that Haiku programs can be ported with few changes. For this there are some parts that are only of use for such ports. Anyone writing a new program does not need them. Measured against the whole code, they are small.

**Placeholders without effect.** These functions exist only so that Haiku source code compiles unchanged. Each placeholder is only a few lines long:

| API | Behavior in NewGUI |
|---|---|
| `menu_bar::set_border()` / `Border()`, `MenuBarBorder` | stored, changes nothing (not on Haiku either) |
| `ViewFlag::full_update_on_resize` | without effect, a view is always recorded in full (section 3.6) |
| `Slider::set_snooze_amount()` | stored; NewGUI follows the mouse through events instead of a wait loop |
| `FontMetricMode` (screen or print) | both return the same, as on Haiku |
| `FontMode` flags other than family, style, size, spacing and false bold | accepted and ignored |
| `Window::flush()`, `sync()` | do nothing, because there is no app_server |
| `Window::is_offscreen_window()` | always `false` |
| `Window::activate(false)` | does nothing |
| `Window::set_window_alignment()` / `get_window_alignment()` | check and store the values, but do not move the window (Haiku's app_server does not either) |
| `FilePanel::set_hide_when_done()` | without effect, the system's dialogs always close |
| `Menu::is_redraw_after_sticky()` | always `false`, as on Haiku |
| `TextView::set_color_space()` | only stored, because there is no offscreen bitmap |
| `Messenger::is_target_local()`, `Invoker::is_target_local()` | always `true`, there are only targets in the own process |
| `Locker::lock()` | always returns `true` |

**Legacy formats from the BeOS era.** Some data formats date from the 1990s and today matter only for old code:

| What | What for | Size |
|---|---|---|
| **Cursor data in BeOS R5 format** (`Cursor` from 68 bytes, 16 × 16 pixels with 1 bit, section 13.5) | old BeOS and Haiku code | small, part of `cursor.cpp` (277 lines) |
| **Pixel formats with 15 and 16 bits, big-endian variants, `gray1`, `rgba15`** in `gfx::Bitmap` including Haiku's color conversions | image data from Haiku programs; today's code uses 32-bit RGBA | `gfx/color_conversion.cpp`, 517 lines |
| **`UnicodeBlock`** with Haiku's 71 constants, which end at U+FFFF | Haiku code; `includes_block()` with arbitrary character ranges is today's form | small |
| **`FontSpacing::bitmap` and `fixed`** | date from the era of bitmap fonts | small |
| **Grid of the Haiku system palette** in `ColorControl` (`color_for_index()`, `index_for_color()`, Haiku's table with 256 colors) | a Haiku heirloom, as a NewGUI option | small |

**Haiku's API breadth alongside more modern ways.** Some functions are fully functional, but not the best choice for new code:

- The **per-character measuring functions of `Font`** (`get_escapements()` with `EscapementDelta`, `get_edges()`, `get_bounding_boxes_as_…()`, `get_glyph_shapes()`, `get_truncated_strings()`) measure every character individually, like Haiku's app_server, without kerning. New code is better off measuring with `string_width()` or `TextLayout`, which shape the text correctly (section 10.1).
- **`WindowType` with `set_type()`** combines pairs of window look and feel. New code sets both directly with `set_look()` and `set_feel()` (section 4.2).

**What is not dispensable despite its Haiku origin.**

- **Messages, loopers, layout, controls and `LIBNGUI_TRANSLATE()`** are the foundation of the library.
- **Scripting with `ngui-hey`** is useful for automation and tests, quite independently of Haiku (chapter 20).
- **Haiku's icons, the MIME database, the file icons as in Tracker, the window frames of the looks and the halo** are not porting aids, but Haiku's appearance. They are optional, but intended.
- **Improvements from Haiku** to the looks, the window frames and the controls are taken over by hand: the ported code is converted to NewGUI's canvas and names, so a diff against Haiku's original does not line up.

**A Haiku convention that affects all users.** As on Haiku, the command key on PC keyboards is by default on **Alt**. Copy is therefore Alt+C, not Ctrl+C as usual on Windows and Linux. This is not dispensable code, but a habit from Haiku that can surprise users of other systems. That is why it can be switched: `Application::set_command_key(CommandKey::control)` or `NGUI_COMMAND_KEY=ctrl` swaps Alt and Ctrl, just as Haiku's keyboard preferences offer it for Windows and Linux habits (section 4.3).

---

## Glossary

| Term | Explanation |
|---|---|
| **Antialiasing** | Blends in intermediate tones at slanted and round edges so that they do not look jagged. |
| **API** | Application Programming Interface: the classes and functions that a program uses. |
| **Backend** (renderer) | The graphics library that turns a DisplayList into pixels, for example Skia or Blend2D. |
| **BeOS / Haiku** | BeOS: operating system of the company Be Inc. from the 1990s. Haiku: its free successor, the model for NewGUI. |
| **Canvas** | The surface on which views record their drawing commands. |
| **Clipping** | Restricts drawing to an area; whatever lies outside is not drawn. |
| **Control** | A building block of the user interface that the user operates and that has a value, for example a button, check box or slider. |
| **DisplayList** | The recorded, immutable sequence of drawing commands of a view or a window. |
| **Feel** | How a window behaves relative to others: normal, modal or floating. |
| **Focus** | The view that is currently receiving keyboard input. |
| **Fuzzing** | Automated testing with millions of randomly mutated inputs, to find crashes. |
| **Glyph** | The little picture of a character in a particular font. |
| **Grapheme** | A character as the reader perceives it, even if it consists of several parts in memory. |
| **Handler** | An object that receives and processes messages, for example a view. |
| **Headless** | Operation without a screen and window system, for tests. |
| **IME** (Input Method Editor) | A helper program for entering scripts such as Chinese or Japanese via the keyboard. |
| **Layout** | The automatic arrangement of views based on their minimum, preferred and maximum sizes. |
| **Look** | The appearance of the controls; interchangeable (`be`, `haiku`, `flat`, plugins). For windows, window look additionally denotes the kind of frame. |
| **Looper** | An object with its own thread that processes messages one after another; windows and the application are loopers. |
| **Messenger** | The address of a looper or handler, through which you send it messages. |
| **MIME type** | A standardized name for data formats, for example `text/plain` or `image/png`. |
| **Modal** | A window that blocks other windows until it is closed, for example a dialog. |
| **Message** (`Message`) | A data package with a code and named fields, through which all parts of an application communicate. |
| **Platform layer** | The part of NewGUI that translates between the toolkit and the operating system. |
| **Rasterize** | Compute the individual pixels from drawing commands. |
| **Reproducible build** | A build that always produces bit-identical files from the same source code. |
| **SBOM** | Software Bill of Materials: a parts list of all third-party libraries of a program. |
| **Screen reader** | A program that reads out the screen content to blind and visually impaired people. |
| **Scripting** | Here: querying and controlling a running application via messages (Haiku's protocol), not an embedded scripting language. |
| **Shaping** | Converting a character sequence into the matching glyphs of a font, with ligatures and kerning. |
| **SLSA provenance** | A signed record of the source code and the build a file was created from. |
| **Snapshot test** | A test that compares a result (image, text) with a stored reference. |
| **Specifier** | A link in the address of a scripting request, for example "view named slider". |
| **Thread** | An independently running part of a program; several threads run at the same time. |
| **Toolkit** | A library with the building blocks for graphical user interfaces. |
| **View** | A building block in the window, visible (button, list) or as a container for other views. |
| **vcpkg** | A package manager for C++ libraries; it fetches NewGUI's dependencies. |
