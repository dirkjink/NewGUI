# ADR-052: Look plugins

**Status:** Accepted  
**Date:** 2026-11-26  
**Last updated:** 2026-12-02  
**Deciders:** Maintainer  
**Related:** ADR-050 (the interface and registry a plugin plugs into), ADR-016 (no global objects, which a plugin
could not share anyway)

## Context

Specification 18.6 planned looks as optional plugins (phase 4c), analogous to Haiku's `instantiate_control_look`.
The `ControlLook` interface consists of C++ vtables, so plugin and toolkit only fit together when built with the
same compiler, standard library and toolkit major version. A plugin is foreign code running with the application's
rights.

Alternative recorded: a stable C ABI for looks, "expressly not a goal" (specification 18.6). The sources record no
other alternative ("implemented as decided").

## Decision

**A plugin is a C++ shared library** that exports three C functions, defined by the macro `NGUI_LOOK_PLUGIN()` in
`<ngui/LookPlugin.h>`:

```cpp
extern "C" ngui::ControlLook* ngui_create_control_look(uint32_t interfaceVersion);
extern "C" void               ngui_destroy_control_look(ngui::ControlLook*);
extern "C" const char*        ngui_look_plugin_build_key();
```

- **Build key:** `LookPluginBuildKey()` forms the same key on both sides from toolkit version, compiler and major
  version, standard library, and with MSVC the runtime library and iterator-debug level. The loader rejects a
  plugin "whose vtables would not fit, instead of crashing". `ngui_create_control_look()` returns `nullptr` for
  another interface version (L12) or when the factory throws.
- **Linking:** `libngui` is static and position-independent; a plugin links it in and has its own copy of the
  toolkit code, so it may draw only through its `DrawContext`, not through globals such as `TextSystem::Default()`.
- **Loading only on explicit request:** `LookRegistry::LoadPlugin(file)` / `LoadPlugins(directory)` (`.so`, `.dll`,
  `.dylib`, sorted by name), or the directories in `NGUI_LOOK_PATH` at application start; never a default folder.
  POSIX uses `dlopen(RTLD_NOW | RTLD_LOCAL)`; Windows uses `LoadLibraryExW` with an absolute path, so dependencies
  are searched only in the plugin's directory and the system directories, not in the current directory or `PATH`.
- **Lifetime:** the look's deleter holds the library, which is unloaded only after the last look object dies.
  At program exit the plugin's static objects are destroyed before the registry destroys the look, so a look's
  destructor must not use them.
- **Errors:** `NotFound`, `InvalidArgument` (no plugin, id taken), `NotSupported` (other build or version).

## Consequences

**Positive:**

- New looks without rebuilding NewGUI; an unsuitable plugin is rejected instead of crashing the program.
- Nothing foreign is loaded unless the application or the user asks for it.

**Negative:**

- Plugins must be built with the same toolchain as the application; there is no binary compatibility across
  compilers or toolkit versions.
- A plugin carries its own copy of the toolkit code and cannot use its globals or its own bitmaps.

**Neutral:**

- Under macOS the loader accepts `.so` as well, because CMake gives `MODULE` libraries that suffix there (PR #126).
- A plugin's look may supply a window frame (`CreateWindowDecorator()`, interface version 3,
  [ADR-106](106-window-frames-from-the-look.md)); without one the window keeps the system frame (ADR-053).
- Recorded in PR #118, PR #126, specification section 18.6, the overview section 11.4 and `SECURITY.md`.
