# ADR-119: The application ID for the desktop

**Status:** Accepted  
**Date:** 2026-12-04  
**Deciders:** Maintainer  
**Related:** ADR-072 (SDL3 as the platform layer), ADR-079 (system notifications), ADR-087 (the headless platform)

## Context

A Linux desktop matches the windows of an application to its desktop file by an ID: Wayland's `app_id` of a
toplevel, X11's `WM_CLASS`. It shows the windows with the desktop file's name and icon, groups them with the launcher
the user clicked, and keeps per-application settings, such as those for notifications, under the same ID. The
Desktop Entry Specification asks for that ID in reverse DNS (`org.example.App`); it is also the name of the AppStream
metadata, of the icon, and of a Flatpak.

Without one, SDL names the windows after the executable (`SDL_GetAppID()` falls back to `SDL_GetExeName()`). A
program installed as `org.example.App.desktop` then shows with a generic icon, apart from its launcher. Haiku's
`BApplication` has a MIME signature (`application/x-vnd.Example-App`) but nothing of the kind.

Reported from Beezer, which called `SDL_SetAppMetadata()` itself in `main()` and therefore linked SDL directly, only
for this.

SDL takes an application's name, version and ID together (`SDL_SetAppMetadata()`); its documentation asks for the call
before `SDL_Init()`. Its sources (3.4.20) read the ID when they create a window: `X11_CreateWindow()` sets
`WM_CLASS`, `Wayland_CreateWindow()` caches the `app_id`. The notification specification has the hint
`desktop-entry` for the same ID.

Options:

1. **Derive the ID from the signature.** Haiku's signatures are not reverse DNS
   (`application/x-vnd.Ram-Beezer`), and the desktop file of an application is named by its packager, not by its
   source.
2. **An environment variable** (SDL's `SDL_APP_ID`). It works without code, but the ID belongs to the program and
   its installation, not to the user's environment.
3. **An explicit call on the application**, handed to the platform.

## Decision

Option 3.

- `BApplication::SetAppMetadata(name, version, id)` takes the application's name for people, its version and its ID.
  It is called before `Run()`, best before `UsePlatform()`; `UsePlatform()` hands what was set to the platform, a
  later call hands it on at once. An ID that is not reverse DNS is refused with `InvalidArgument`: at least two parts
  of letters, digits, `_` and `-` joined by `.`, none starting with a digit, at most 255 characters (the Desktop
  Entry Specification's rule for the names of desktop files). An empty ID leaves the platform's default.
  `AppMetadata()` returns what was set.
- `platform::Platform::SetAppMetadata()` takes `platform::AppMetadata`; by default it does nothing.
  - The SDL platform calls `SDL_SetAppMetadata()`, so windows opened afterwards carry the ID (`app_id`, `WM_CLASS`),
    and sends the ID with D-Bus notifications as the hint `desktop-entry`. Since SDL reads the ID when it creates a
    window, the call after `SDL_Init()` (in `SdlPlatform::Create()`) is in time for every window of NewGUI.
  - The headless platform keeps it (`HeadlessPlatform::AppMetadata()`), for tests.
- Windows and macOS do not use the ID: macOS takes an application's identity from its bundle, and NewGUI sets no
  AppUserModelID on Windows.

## Consequences

**Positive:**

- An application names itself to the desktop through NewGUI and needs no SDL of its own; windows, launcher, icon and
  notifications come together under one ID.
- A malformed ID is reported where it is set, not seen later as a generic icon.

**Negative:**

- Windows opened before the call keep the executable's name; the call belongs at the start of `main()`.
- SDL's metadata is one per process: the last call wins, also for tests that set it in turn.

**Neutral:**

- The signature stays what it is in Haiku, the application's MIME type: `GetAppInfo()`, the source of its
  notifications (`BNotification::SourceSignature()`), the head of a recording.
