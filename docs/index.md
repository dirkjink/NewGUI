# NewGUI

A cross-platform UI toolkit in C++23. Its architecture follows the Interface Kit of [Haiku](https://www.haiku-os.org/): one looper per window, messages, a persistent view tree, constraint layout and interchangeable looks. Drawing goes through an interchangeable canvas layer; the target renderer is Skia.

![A file browser made of NewGUI's controls in the look Haiku](gallery/gallery-haiku-light.png#only-light)
![A file browser made of NewGUI's controls in the look Haiku, dark](gallery/gallery-haiku-dark.png#only-dark)

**Status:** early design and port phase. There is no stable API yet.

## Contents of this site

| Page | Contents |
|---|---|
| [Feature overview](feature-overview.md) | what the library can do, explained for readers without prior knowledge |
| [Canvas layer specification](canvas-core-profile-specification.md) | canvas layer, backends, looks, export, screenshots and test kit |
| [Rendering guide](rendering-guide.md) | what SDL3, Skia and Blend2D each do, how to choose a renderer, and why SDL3 does not draw |
| [Error handling](error-handling.md) | how NewGUI reports errors, and what a program does with each kind |
| [When an error ends the program](fatal-errors.md) | what ends a program at once, and how it can report that itself, with the window and a backtrace |
| [Concept: browser platform](concepts/browser-platform-concept.md) | draft: using an application from a browser on the LAN through pixel streaming |
| [Concept: help system](concepts/help-system-concept.md) | draft: context-sensitive in-application help, modeled on JavaHelp 2.0 |
| [Concept: remote control outside the core](concepts/remote-control-and-core-boundaries.md) | decided and done: why the message loop pulled in the whole toolkit, and what to do about it, the compatibility layer and the dependencies between the areas |
| [Concept: typed message fields as templates](concepts/typed-message-fields-concept.md) | decided for 0.2.0, not implemented: `add<T>()` instead of one function per item type in `Message`, options and measurements |
| [Concept: coroutines](concepts/coroutines-concept.md) | draft: how flows of several steps are written today, and three stages of using coroutines, with their advantages and disadvantages |
| [Concept: glass surfaces](concepts/liquid-glass-concept.md) | draft: surfaces that blur and bend what lies behind them, as macOS 26 has them (Liquid Glass): what is feasible, what it costs, measurements |
| [Concept: light that follows the mouse](concepts/light-cone-poc-concept.md) | draft: a proof of concept in which the mouse carries a lamp and raised buttons cast shadows, without a change to the core |
| [Project structure at a glance](project-structure.md) | layout of the packages and their rules on one page |
| [Feature toggles](feature-toggles.md) | every build option and environment variable that turns a part on or off, and where it is implemented |
| [Conventions](project/CONVENTION.md) | the code: the template's conventions with NewGUI's deviations and API rules |
| [Test evidence](tests/test-evidence.md) | every test of the last run on `main`, with rationale |
| [CPU path performance](benchmarks/cpu-path.md) | what a frame costs on the CPU per window size and scale (benchmarks of the last run) |
| [Coverage report](https://dirkjink.github.io/NewGUI/coverage/) | line and branch coverage of the library, with Skia backend and SDL3 platform |
| [API reference](https://dirkjink.github.io/NewGUI/api/) | generated with Doxygen from the public headers |

The docs workflow generates the test evidence, coverage report and API reference from a real run on every change on `main`. None of these numbers is entered by hand.

## The looks

The window above is [`ngui-gallery`](https://github.com/dirkjink/NewGUI/tree/main/ngui_gallery): a file browser made only of NewGUI's controls. The docs workflow draws it in every look the library brings, light and dark, from the commit this site was built from (`ngui-gallery --snapshot`); the colors follow the switch of this site.

| BeOS | Haiku | Flat |
|---|---|---|
| ![The look BeOS](gallery/gallery-be-light.png#only-light)![The look BeOS, dark](gallery/gallery-be-dark.png#only-dark) | ![The look Haiku](gallery/gallery-haiku-light.png#only-light)![The look Haiku, dark](gallery/gallery-haiku-dark.png#only-dark) | ![The look Flat](gallery/gallery-flat-light.png#only-light)![The look Flat, dark](gallery/gallery-flat-dark.png#only-dark) |

Source code, build instructions and license: [github.com/dirkjink/NewGUI](https://github.com/dirkjink/NewGUI)
