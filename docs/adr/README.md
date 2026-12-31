# Architecture Decision Records — NewGUI

This directory holds the Architecture Decision Records of **NewGUI**. Every record follows the shape in
[ADR-FORMAT.md](ADR-FORMAT.md). ADRs are numbered `NNN-short-kebab-slug.md`; the number is never reused. The
**code is authoritative** — where an ADR and the code disagree, the code wins and the ADR is corrected.

ADR-001 to ADR-008 come from the defect analysis of 2026-11-30 (`docs/assessment/`): the decisions taken while
fixing its findings and answering its open questions. ADR-009 onwards record, after the fact, the decisions
documented in the specification, the feature overview, the conventions and the pull requests up to #267; each
names its sources, and where those record no reason or no alternatives, the ADR says so. New to NewGUI? Start
with [ADR-009](009-no-haiku-compatibility.md), [ADR-019](019-thread-owns-looper.md) and
[ADR-025](025-recording-canvas.md), then read the cluster you are touching.

## Contents

- [Index by topic](#index-by-topic)
  - [Foundations and porting](#foundations-and-porting)
  - [Threads, messaging and the end of the application](#threads-messaging-and-the-end-of-the-application)
  - [Rendering](#rendering)
  - [Text and fonts](#text-and-fonts)
  - [Looks, windows and UI model](#looks-windows-and-ui-model)
    - [Looks](#looks)
    - [Colors and materials](#colors-and-materials)
    - [Controls drawn and measured by the look](#controls-drawn-and-measured-by-the-look)
    - [Window frames](#window-frames)
    - [Windows and popups](#windows-and-popups)
    - [Menus](#menus)
    - [Input, layout and lists](#input-layout-and-lists)
  - [Icons and cursors](#icons-and-cursors)
  - [Platform](#platform)
  - [Automation, export and testing](#automation-export-and-testing)
  - [Build, CI, supply chain and security](#build-ci-supply-chain-and-security)
- [Obsolete (superseded)](#obsolete-superseded)
- [Notes](#notes)

## Index by topic

### Foundations and porting

- [ADR-009](009-no-haiku-compatibility.md) — No source or binary compatibility with Haiku (Accepted)
- [ADR-012](012-marked-deviations.md) — Ported code fixes Haiku's bugs and marks every deviation (Accepted)
- [ADR-013](013-provenance-and-licensing.md) — Provenance and licensing of ported and bundled material (Accepted)
- [ADR-158](158-licensing-statements-follow-reuse.md) — Copyright and license statements follow REUSE (Accepted)
- [ADR-014](014-language-and-toolchain.md) — C++23, compilers and namespace (Accepted)
- [ADR-015](015-api-style.md) — API style: std::expected errors, unique_ptr ownership, standard types (Accepted)
- [ADR-016](016-no-global-objects.md) — No global objects; process-wide replaceable defaults (Accepted)
- [ADR-017](017-haiku-api-scope.md) — Scope of the Haiku API: what is dropped and what is kept for porting (Accepted)
- [ADR-018](018-names-describe-the-effect.md) — New names describe the effect (Accepted)
- [ADR-134](134-names-of-the-template.md) — Names, files and format of the cmake-canonical template (Accepted)
- [ADR-137](137-nodiscard-on-results.md) — `[[nodiscard]]` on results that report failure or hand over ownership (Accepted)
- [ADR-138](138-failure-contract.md) — Failure contract: bad input, indices out of range, batches and ownership (Accepted)
- [ADR-160](160-errors-without-a-caller.md) — Errors that no function can return are reported (Accepted)
- [ADR-161](161-the-program-reports-its-own-end.md) — The program reports its own end (Accepted)
- [ADR-162](162-const-reaches-what-an-object-owns.md) — `const` reaches what an object owns (Accepted)
- [ADR-139](139-index-type-and-none.md) — Indices stay `std::int32_t`, -1 says "none" (Accepted)
- [ADR-140](140-notification-by-setters.md) — What setters notify (Accepted)
- [ADR-141](141-ranges.md) — One name and one rule for ranges (Accepted)
- [ADR-152](152-order-of-the-areas.md) — A fixed order of the library's areas (Accepted)
- [ADR-153](153-end-of-the-compatibility-layer.md) — The compatibility layer is dissolved (Accepted)
- [ADR-154](154-remote-control-as-a-library.md) — Remote control and recording are a library of their own (Accepted)
- [ADR-164](164-animations-as-a-library.md) — Animations are a library of their own (Accepted)
- [ADR-155](155-one-header-tests-the-build-target.md) — One header tests the build target (Accepted)
- [ADR-157](157-directories-that-sort-the-core.md) — Directories that sort the core's sources (Accepted)

### Threads, messaging and the end of the application

- [ADR-019](019-thread-owns-looper.md) — The thread owns its looper; other threads hold messengers (Accepted)
- [ADR-020](020-application-on-main-thread.md) — BApplication belongs to main (Accepted)
- [ADR-021](021-message-format.md) — BMessage: own canonical format, values not references (Accepted)
- [ADR-022](022-virtual-quit.md) — BLooper::Quit() is virtual (Accepted)
- [ADR-023](023-drops-through-filters.md) — Drops pass the message filters (Accepted)
- [ADR-024](024-pulse-on-demand.md) — Pulse only while a view needs it (Accepted)
- [ADR-002](002-locker-waits-serve-main-thread-work.md) — Waits on the main thread serve the platform's work (Accepted)
- [ADR-003](003-platform-calls-safe-at-any-time.md) — Platform calls from any thread are safe at any time (Accepted)
- [ADR-004](004-application-ends-all-looper-threads.md) — BApplication ends all looper threads before Run() returns (Accepted)
- [ADR-150](150-hooks-that-change-the-view-tree.md) — Hooks that change the view tree (Accepted)
- [ADR-151](151-allocation-failure-and-throwing-callbacks.md) — Allocation failure and exceptions of callbacks (Accepted)

### Rendering

- [ADR-025](025-recording-canvas.md) — Recording Canvas and immutable DisplayList (Accepted)
- [ADR-026](026-backend-isolation.md) — Backend isolation rules and capability profiles (Accepted)
- [ADR-027](027-displaylist-format.md) — DisplayList binary format as trust boundary (Accepted)
- [ADR-028](028-skia-target-backend.md) — Skia as target backend (Accepted)
- [ADR-029](029-blend2d-second-backend.md) — Blend2D as permanent second backend (Accepted)
- [ADR-030](030-half-open-rectangles.md) — Half-open rectangles and sizes as pixel counts (Accepted)
- [ADR-031](031-pixel-snapping-and-scaling.md) — Pixel-snapped axis-aligned primitives and fractional scaling (Accepted)
- [ADR-032](032-clip-region.md) — Clipping as an integer region in the frontend (Accepted)
- [ADR-113](113-rounded-clip.md) — A rounded clip in the canvas (Accepted)
- [ADR-033](033-blending.md) — Gamma-naive blending by default, linear for icons (Accepted)
- [ADR-034](034-cpu-default-gpu-opt-in.md) — CPU raster by default, GPU opt-in, partial frames (Accepted)
- [ADR-035](035-frame-cycle.md) — Frame cycle: one update per batch, only dirty regions presented (Accepted)
- [ADR-036](036-image-registries.md) — Image and backend registries with two-level handles (Accepted)
- [ADR-037](037-colour-model.md) — sRGB colours, not premultiplied; hard gradient stops (Accepted)
- [ADR-038](038-paths-and-transforms.md) — Paths in the Extended profile instead of general transforms (Accepted)
- [ADR-039](039-no-invert-mode.md) — No XOR drawing mode (Accepted)
- [ADR-040](040-picture-is-displaylist.md) — BPicture is a DisplayList (Accepted)
- [ADR-041](041-bitmap-without-app-server.md) — BBitmap without an app_server (Accepted)

### Text and fonts

- [ADR-042](042-text-stack.md) — Text stack: HarfBuzz, libunibreak, SheenBidi (Accepted)
- [ADR-043](043-glyph-rendering.md) — Pre-shaped glyph runs, grayscale antialiasing (Accepted)
- [ADR-044](044-font-sources.md) — Bundled fonts first, system fonts as fallback (Accepted)
- [ADR-045](045-font-facade-and-roles.md) — BFont as a name-based façade; role fonts per look (Accepted)
- [ADR-046](046-font-spacing.md) — String spacing by default; false bold in glyph-run flags (Accepted)
- [ADR-047](047-view-fonts.md) — View fonts as view state (Accepted)
- [ADR-048](048-font-loading.md) — Loading fonts by path or bytes (Accepted)
- [ADR-049](049-translations.md) — Translations and locale formats without ICU (Accepted)

### Looks, windows and UI model

#### Looks

- [ADR-050](050-control-look.md) — Immutable, exchangeable ControlLook (Accepted)
- [ADR-051](051-haiku-looks.md) — Haiku's looks ported 1:1, BeOS look first (Accepted)
- [ADR-052](052-look-plugins.md) — Look plugins (Accepted)
- [ADR-055](055-no-pixel-fidelity.md) — No Haiku pixel fidelity (Accepted)
- [ADR-056](056-label-halo.md) — The label halo stays (Accepted)

#### Colors and materials

- [ADR-054](054-system-colours.md) — System colours: Haiku palettes following the system (Accepted)
- [ADR-107](107-look-colours.md) — System colours supplied by the look (Accepted)
- [ADR-159](159-dark-colors-from-light-ones.md) — Dark colors can be computed from the light ones (Accepted)
- [ADR-128](128-materials.md) — Materials behind menus (Accepted)

#### Controls drawn and measured by the look

- [ADR-108](108-group-surfaces.md) — Groups filled by the look (Accepted)
- [ADR-109](109-tab-bar-layout.md) — Tab bar placed by the look (Accepted)
- [ADR-110](110-sizes-and-parts-from-the-look.md) — Sizes and parts of controls from the look (Accepted)
- [ADR-111](111-switch-and-stepper.md) — A switch control and the stepper (Accepted)
- [ADR-112](112-overlay-scroll-bars.md) — Scroll bars over the content (Accepted)
- [ADR-114](114-round-corners-and-shadow.md) — Round corners and shadows of frames and menus (Accepted)
- [ADR-116](116-list-rows-by-the-look.md) — List rows drawn by the look (Accepted)
- [ADR-118](118-list-metrics-and-column-titles.md) — Row heights and column titles by the look (Accepted)
- [ADR-124](124-text-selection-and-menu-field-label.md) — Text selection and menu field label by the look (Accepted)
- [ADR-125](125-sidebar-lists.md) — Sidebar lists (Accepted)
- [ADR-126](126-outline-row-layout.md) — Outline row layout by the look (Accepted)
- [ADR-127](127-color-well.md) — Color well (Accepted)

#### Window frames

- [ADR-053](053-window-frames.md) — Window frames from Haiku's decorators (Accepted)
- [ADR-106](106-window-frames-from-the-look.md) — Window frames supplied by the look (Accepted)
- [ADR-123](123-resize-areas.md) — Resizing at the edges of a look's frame (Accepted)

#### Windows and popups

- [ADR-057](057-popups-belong-to-window.md) — Popups belong to their window (Accepted)
- [ADR-061](061-modal-windows.md) — Modal windows without platform parents (Accepted)
- [ADR-007](007-window-content-size-never-negative.md) — A window's content size is never negative (Accepted)

#### Menus

- [ADR-115](115-menu-shadow.md) — A shadow around open menus (Accepted)
- [ADR-122](122-menu-item-margins-and-mark.md) — Menu item margins and mark by the look (Accepted)
- [ADR-058](058-event-driven-menus.md) — Event-driven menu tracking (Accepted)
- [ADR-059](059-go-is-asynchronous.md) — Go() never blocks (Accepted)
- [ADR-063](063-menu-bar-overflow.md) — Menu bar overflow » (Accepted)
- [ADR-065](065-menu-key.md) — The menu key opens the context menu (Accepted)
- [ADR-005](005-popup-go-with-supermenu.md) — Go() on a pop-up menu that has a supermenu (Accepted)
- [ADR-117](117-disabled-submenus-stay-closed.md) — Disabled items with a submenu stay closed (Accepted)

#### Input, layout and lists

- [ADR-060](060-asynchronous-control-tracking.md) — Controls track the mouse asynchronously (Accepted)
- [ADR-062](062-layout-engine.md) — Layout engine with exact bounds (Accepted)
- [ADR-064](064-command-key.md) — Command key mapping (Accepted)
- [ADR-066](066-column-list-view.md) — BColumnListView as own implementation (Accepted)
- [ADR-067](067-hidden-typing.md) — Hidden typing in password fields (Accepted)
- [ADR-006](006-assistive-technology-text-counts-as-typing.md) — Text from assistive technology counts as typing (Accepted)
- [ADR-146](146-ui-description-language.md) — UI description language compiled to C++ (Proposed)

### Icons and cursors

- [ADR-068](068-icons-as-svg.md) — Icons as SVG, no HVIF (Accepted)
- [ADR-069](069-lunasvg-overlay-port.md) — Overlay port for lunasvg (Accepted)
- [ADR-070](070-file-type-icons.md) — File-type icons without a type database (Accepted)
- [ADR-071](071-cursors.md) — Cursors from the system, Haiku cursors as SVG (Accepted)
- [ADR-001](001-plutovg-overlay-port.md) — Overlay port for plutovg (Accepted)

### Platform

- [ADR-072](072-sdl3-platform.md) — SDL3 as platform layer with native additions (Accepted)
- [ADR-165](165-interface-scale.md) — The interface scale and the desktop's coordinates (Accepted)
- [ADR-073](073-native-restacking.md) — Native window restacking (Accepted)
- [ADR-074](074-windows-without-app-server.md) — Windows and input without an app_server (Accepted)
- [ADR-075](075-runtime-loaded-libraries.md) — System libraries loaded at runtime (Accepted)
- [ADR-076](076-file-dialogs-and-paths.md) — Native file dialogs and paths instead of entry_ref (Accepted)
- [ADR-077](077-clipboard-and-ime.md) — Clipboard and input methods from the platform (Accepted)
- [ADR-078](078-drag-and-drop.md) — Drag and drop through MIME fields (Accepted)
- [ADR-079](079-notifications.md) — System notifications (Accepted)
- [ADR-080](080-macos-menu-bar.md) — macOS global menu bar (Accepted)
- [ADR-081](081-accessibility.md) — Accessibility through AccessKit-C (Accepted)
- [ADR-119](119-application-id.md) — The application ID for the desktop (Accepted)
- [ADR-120](120-sdl-hidden-from-applications.md) — SDL hidden from applications (Accepted)
- [ADR-129](129-public-headers-and-platform-macros.md) — Public headers and the platform's macros (Accepted)
- [ADR-163](163-sounds-for-messages.md) — Sounds are assigned to messages (Accepted)

### Automation, export and testing

- [ADR-082](082-scripting.md) — Haiku's scripting protocol in the core (Accepted)
- [ADR-083](083-remote-control.md) — Remote control over a local socket (Accepted)
- [ADR-084](084-record-and-replay.md) — Record and replay with consent (Accepted)
- [ADR-085](085-svg-export.md) — SVG export backend (Accepted)
- [ADR-086](086-pdf-and-printing.md) — PDF export and printing (Accepted)
- [ADR-087](087-test-kit.md) — Headless platform and application test kit (Accepted)
- [ADR-088](088-controllable-clock.md) — Controllable clock (Accepted)
- [ADR-089](089-snapshot-references.md) — Snapshot tests: references, tolerances, equivalence (Accepted)
- [ADR-090](090-snapshot-api.md) — Snapshot API and layout checks (Accepted)
- [ADR-091](091-fuzzing.md) — Fuzzing in the test tree (Accepted)
- [ADR-092](092-test-evidence.md) — Test rationale and generated test evidence (Accepted)
- [ADR-093](093-benchmarks.md) — Benchmarks reported, not gated (Accepted)

### Build, CI, supply chain and security

- [ADR-094](094-core-without-dependencies.md) — Core without third-party dependencies, features as libraries (Accepted)
- [ADR-095](095-vcpkg-dependencies.md) — Dependencies through the vcpkg manifest (Accepted)
- [ADR-096](096-dependency-overlaps.md) — Accepted overlaps between dependencies (Accepted)
- [ADR-097](097-warning-free-build.md) — Warning-free build and the required Build check (Accepted)
- [ADR-098](098-reproducible-builds.md) — Reproducible builds (Accepted)
- [ADR-099](099-vulnerability-scan.md) — SBOM, vulnerability scan and time-limited exceptions (Accepted)
- [ADR-100](100-ci-hardening.md) — CI hardening (Accepted)
- [ADR-101](101-release-artifacts.md) — Release artifacts: source archive, SBOM and provenance (Accepted)
- [ADR-102](102-ci-caches.md) — vcpkg caches in CI (Accepted)
- [ADR-103](103-docs-site.md) — Generated documentation site (Accepted)
- [ADR-104](104-docs-layout.md) — Project documents in docs/ (Accepted)
- [ADR-105](105-english-reports-and-adrs.md) — English reports and ADRs (Accepted)
- [ADR-121](121-release-programs-stripped.md) — Release programs are stripped (Accepted)
- [ADR-131](131-export-macros-and-hidden-visibility.md) — Export macros and hidden visibility (Accepted)
- [ADR-132](132-libunibreak-overlay-port.md) — Overlay port for libunibreak (Accepted)
- [ADR-133](133-documents-in-us-english.md) — All project documents in US English (Accepted)
- [ADR-136](136-dependencies-without-expat.md) — Skia and libdbus without expat (Accepted)
- [ADR-142](142-versions-in-0x.md) — Versions in 0.x break compatibility with the minor version (Accepted)
- [ADR-143](143-include-order-by-clang-format.md) — clang-format enforces the include order (Accepted)
- [ADR-144](144-layout-check-of-the-template.md) — The template's layout check (Accepted)
- [ADR-145](145-template-scripts-kept-in-step.md) — The template's scripts, kept in step (Accepted)
- [ADR-147](147-conventions-from-the-template.md) — The conventions page of the template (Accepted)
- [ADR-148](148-comments-and-their-carriers.md) — Comments, their terms, references and carriers (Accepted)
- [ADR-149](149-file-size-limit.md) — A limit of 1,000 lines of code per C++ file (Accepted)
- [ADR-008](008-same-user-peers-are-bounded.md) — Bounded allocations for same-user peers (Accepted)
- [ADR-156](156-zensical-builds-the-site.md) — Zensical builds the documentation site (Accepted)

## Obsolete (superseded)

- [ADR-010](010-port-phase-haiku-names.md) — Haiku names during the port phase, renamed before release (Superseded by ADR-134)
- [ADR-011](011-compatibility-layer.md) — Internal compatibility layer for 1:1 ports of Haiku code (Superseded by ADR-153)
- [ADR-130](130-target-names-and-namespaces.md) — Target names and namespaces (Superseded by ADR-134)
- [ADR-135](135-compatibility-layer-under-the-same-rules.md) — The compatibility layer under the project's rules (Superseded by ADR-153)

## Notes

ADRs are written in English, as the format guide asks; since [ADR-133](133-documents-in-us-english.md) all other
project documents are in US English too (`CONVENTIONS.md`).

Records written before ADR-134 name `CONVENTIONS.md` and its sections: the conventions of the port phase, replaced
by `CONVENTION.md` on 2026-12-10. That file, with the section numbers these records cite, is at the tag
[`v0.1.0-rc.2`](https://github.com/dirkjink/NewGUI/blob/v0.1.0-rc.2/CONVENTIONS.md).
