# Help system: concept for context-sensitive in-application help

**Status:** Draft concept, not decided  
**Date:** 2026-12-17  
**Scope:** in-application help for NewGUI applications: help windows, context-sensitive help, help packages and the tool
that builds them  
**Related:** [ADR-017](../adr/017-haiku-api-scope.md) (Haiku API scope), [ADR-019](../adr/019-thread-owns-looper.md) (the thread owns the looper), [ADR-042](../adr/042-text-stack.md) (text stack), [ADR-049](../adr/049-translations.md)
(translations), [ADR-052](../adr/052-look-plugins.md) (look plugins), [ADR-057](../adr/057-popups-belong-to-window.md) (popups belong to the window), [ADR-071](../adr/071-cursors.md) (cursors), [ADR-081](../adr/081-accessibility.md)
(accessibility), [ADR-082](../adr/082-scripting.md) (scripting), [ADR-083](../adr/083-remote-control.md) (remote control), [ADR-084](../adr/084-record-and-replay.md) (record and replay), [ADR-087](../adr/087-test-kit.md) (test kit), [ADR-094](../adr/094-core-without-dependencies.md)
(core without dependencies), [ADR-099](../adr/099-vulnerability-scan.md) (vulnerability scan), [ADR-130](../adr/130-target-names-and-namespaces.md) and [ADR-134](../adr/134-names-of-the-template.md) (names), [ADR-131](../adr/131-export-macros-and-hidden-visibility.md) (export macros), [ADR-132](../adr/132-libunibreak-overlay-port.md)
(libunibreak overlay port), [ADR-133](../adr/133-documents-in-us-english.md) (documents in US English), [ADR-136](../adr/136-dependencies-without-expat.md) (dependencies without expat); the template's
[structure guide](https://dirkjink.github.io/cmake-canonical/guide/structure/); JavaHelp 2.0 as the conceptual model, compared with the
source code of JavaHelp 2.0.05 ([section 2.1](#21-compared-with-the-source-code-of-javahelp-2005))

This document describes a help system for NewGUI applications. Its feature set is modeled on JavaHelp 2.0: a help viewer
with three kinds of windows, a table of contents, a keyword index, full-text search, help content packed into one file,
help that can be embedded in application windows, context-sensitive help and the merging of help from several sources.
It builds all of it from NewGUI's own parts, so that help looks and behaves like the rest of an application: in every
look, in dark mode, at every scale, for screen readers, for scripting and in headless tests. JavaHelp serves as a
conceptual model only; compatibility with it is not a goal ([section 1.1](#11-goal)).

It is a concept: the sections below describe the intended behavior and the interfaces in enough detail to judge and
implement them, without the implementation. Where an option is clear, the document recommends it and says why; the
decisions it needs are collected in [section 21](#21-open-decisions). They would be recorded as two ADRs before the
first PR: one for addressing views (a prerequisite with uses beyond help, [section 6](#6-prerequisites-in-libngui)) and
one for the help system itself.

**Evidence.** Statements about NewGUI refer to commit `f466a2d` (2026-12-17) with file and line, so that they can be
checked; [appendix F](#appendix-f-evidence-index) lists them. Statements about JavaHelp's implementation refer to tag
`2.0_05` of its repository ([section 2.1](#21-compared-with-the-source-code-of-javahelp-2005)). Statements about
third-party software are marked *(verified)* where they were checked against the source while writing this concept, and
*(not verified)* where they rest on general knowledge only. Effort and performance figures are estimates or budgets to
be measured, never measurements, and are labeled so.

## Contents

1. [Goal and scope](#1-goal-and-scope)
2. [Conceptual model](#2-conceptual-model)
3. [Constraints from NewGUI](#3-constraints-from-newgui)
4. [Alternatives considered](#4-alternatives-considered)
5. [Architecture](#5-architecture)
6. [Prerequisites in libngui](#6-prerequisites-in-libngui)
7. [Authoring help](#7-authoring-help)
8. [The help compiler `ngui-helpc`](#8-the-help-compiler-ngui-helpc)
9. [The package format `.nguihelp`](#9-the-package-format-nguihelp)
10. [The document model](#10-the-document-model)
11. [Full-text search](#11-full-text-search)
12. [The GUI-free core `libngui_helpcore`](#12-the-gui-free-core-libngui_helpcore)
13. [The GUI binding `ngui::help`](#13-the-gui-binding-nguihelp)
14. [Threads](#14-threads)
15. [Languages](#15-languages)
16. [Security and robustness](#16-security-and-robustness)
17. [Tests and evidence](#17-tests-and-evidence)
18. [Performance budgets](#18-performance-budgets)
19. [Build, packages and repository structure](#19-build-packages-and-repository-structure)
20. [Implementation phases](#20-implementation-phases)
21. [Open decisions](#21-open-decisions)
- [Appendix A: a complete help source tree](#appendix-a-a-complete-help-source-tree)
- [Appendix B: application integration](#appendix-b-application-integration)
- [Appendix C: `ngui-helpc` reference](#appendix-c-ngui-helpc-reference)
- [Appendix D: package format reference](#appendix-d-package-format-reference)
- [Appendix E: from JavaHelp to this concept](#appendix-e-from-javahelp-to-this-concept)
- [Appendix F: evidence index](#appendix-f-evidence-index)
- [Appendix G: open-source projects](#appendix-g-open-source-projects)

## 1. Goal and scope

### 1.1 Goal

A NewGUI application gets in-application help with the features users know from desktop help systems such as JavaHelp:
pressing F1 shows help for what has the focus, a help window offers contents, index and search, and short help pops up
for a single control. The application author writes help in Markdown, a build step compiles it into one package per
language, and a few lines of code connect it to the application. No view carries help data; the help sources say which
part of the user interface a topic belongs to.

**A model, not a compatibility target.** The feature set and several of its ideas come from JavaHelp 2.0 ([section
2](#2-conceptual-model)): the three kinds of help windows, contents that follow the displayed topic, merging the help of
several sources, and context-sensitive help through stable symbolic names instead of file paths. Compatibility with
JavaHelp is not sought in any respect. NewGUI's help reads no helpset, map, contents or index files, no JAR files and no
JavaHelp search databases; it offers no API modeled on `javax.help` and no converter from JavaHelp content; and where
its behavior differs from JavaHelp's, NewGUI's conventions decide. Where this concept uses a JavaHelp term, it takes
over the idea, not the definition. The ideas were compared with the source code of JavaHelp 2.0.05, not only with its
documentation, and no code was taken over ([section 2.1](#21-compared-with-the-source-code-of-javahelp-2005)).

### 1.2 Requirements

| # | Requirement |
|---|---|
| R1 | **Context-sensitive help.** F1 (or the Help key) shows the topic for the focused element in the help window. Shift+F1 enters a "What's this?" mode in which the next click shows short help for the clicked element in a popup. Help buttons and menu items open topics by id. |
| R2 | **Three kinds of help windows**, modeled on JavaHelp's: a main window with toolbar, navigation and content that survives closing (it is hidden, not destroyed); named secondary windows that are reused while open and destroyed when closed; popups that live while they have the focus. |
| R3 | **Navigation:** a table of contents that follows the displayed topic, a keyword index, ranked full-text search that tags can narrow, back and forward. |
| R4 | **Packaging:** one file per language and help domain, read without unpacking. Authors write Markdown; the build compiles it. |
| R5 | **Merging:** an application's help and the help of its plugins form one help set with one contents tree, one index, one search and one context map. |
| R6 | **Languages:** one package per language, chosen by the user's preferred languages with fallback to the source language. |
| R7 | **Appearance:** help follows the current look, its colors (dark mode included) and the scale, like any view. |
| R8 | **Accessibility:** screen readers read help content with its structure (headings, links, lists, tables); everything works with the keyboard alone. |
| R9 | **Scripting and tests:** the help window answers scripting requests; help works on the headless platform; rendering is covered by snapshots; every parser has a fuzz target. |
| R10 | **Dependencies:** the core library `ngui` gains no third-party dependency; help is a feature of its own ([ADR-094](../adr/094-core-without-dependencies.md)). Applications that do not use help do not pay for it. |

### 1.3 Non-goals

- **HTML and CSS.** Help content is not HTML and is not rendered by a web engine ([section
  4.2](#42-rendering-litehtml-or-an-own-document-model)).
- **Scripts in content.** Help content cannot run code. Links can at most ask the application to perform an action it
  registered beforehand ([section 7.6](#76-links)).
- **Online help.** Packages are local files; nothing is fetched from the network. External links open in the user's
  browser.
- **Unpacked sources at run time.** JavaHelp reads unpacked files during development. Here the build recompiles a
  package on every change of its sources, which serves the same purpose and keeps a Markdown parser out of applications
  ([section 8](#8-the-help-compiler-ngui-helpc)).
- **Compatibility with JavaHelp** in file formats, programming interface or behavior ([section 1.1](#11-goal)).
- **Editing help inside the application**, video, animated content, printing of help topics (a possible later extension
  through `ngui::print`), search across languages, generating PDF manuals.

## 2. Conceptual model

The feature set follows JavaHelp 2.0 as a model of concepts, not of formats or interfaces ([section 1.1](#11-goal)). The
[JavaHelp 2.0 feature overview](https://docs.oracle.com/cd/E19253-01/819-0913/overview/features.html) lists the features
this concept takes over as ideas. The page names features, not mechanisms *(verified)*:

- **Help viewers.** Three windows in which a program shows topics, configured in the helpset file: a main window with
  toolbar, navigation pane and content pane that is not destroyed when closed; secondary windows with one content pane
  that reuse their content while open and are destroyed when closed; popups with one content pane that stay open only
  while they have the focus.
- **Table of contents** that expands and collapses, follows the content viewer and can merge several tables of contents;
  stored as XML.
- **Index** that can be searched, merges several indexes and highlights the displayed topic; stored as XML.
- **Full-text search** that ranks matches with "relaxation rules".
- **Compression and encapsulation:** help content in one JAR file; unpacked files work too, for development.
- **Embeddable help windows, context-sensitive help, flexible packaging, customization, merging.**

The mechanisms behind these features come from the JavaHelp developer's guide, and the source code of JavaHelp 2.0.05
confirms them ([section 2.1](#21-compared-with-the-source-code-of-javahelp-2005)): a helpset file (`.hs`) describes a
help set; a map file assigns symbolic help ids to URLs; components carry help ids (`CSH.setHelpIDString()`), and the
lookup walks up the component hierarchy to the nearest component with an id; merging follows one of four strategies
(`NoMerge`, `AppendMerge`, `SortMerge`, `UniteAppendMerge`).

This concept takes over the idea that makes JavaHelp work: **code refers to help only through stable symbolic names;
authors maintain content and its assignment to the user interface independently of the code.** The mechanisms that
implement it are NewGUI's own; four differences stand out, each explained where it occurs:

1. No XML: the sources are Markdown with a small front matter; the compiled package is binary.
2. No HTML: topics are a structured document model rendered by NewGUI's own text stack.
3. No help ids on components: the help sources assign topics to the user interface through selectors over view names
   ([section 7.5](#75-context-selectors)).
4. No unpacked sources at run time.

[Appendix E](#appendix-e-from-javahelp-to-this-concept) maps every JavaHelp element to its counterpart here, to show
where an idea came from; it is not a compatibility table.

### 2.1 Compared with the source code of JavaHelp 2.0.05

The concept was checked against JavaHelp's implementation, not only against its documentation: the source code of
JavaHelp 2.0.05, tag `2.0_05` of the official repository <https://github.com/javaee/javahelp>, the release that Maven
Central publishes as `javax.help:javahelp:2.0.05` *(that the published jar was built from this tag is not verified;
Maven Central was not reachable from the workspace)*. The comparison is conceptual: it asks which ideas, behaviors and
gaps the implementation shows, not how to reproduce it. **No code was taken over.** The source files are under
GPL-2.0-only with the Classpath Exception (their headers), and the repository's license file also contains CDDL-1.1;
neither allows a port into an MIT toolkit ([`CONVENTION.md` N4](https://github.com/dirkjink/NewGUI/blob/main/CONVENTION.md#n4-file-headers)).

Of 242 Java files with about 65,000 lines, the comparison covered context-sensitive help (`javax.help.CSH`), merging,
the navigators, presentations and the search engine with its indexer (`com.sun.java.help.search`). It left out the Swing
user interface, the HTML display in `JEditorPane`, the XML parsing of helpset files and the server-side help
(`ServletHelpBroker`, JSP tags). Paths below are relative to `jhMaster/` at the tag.

| Finding in the source | Evidence | Consequence here |
|---|---|---|
| A help id is stored on a component as the client property `HelpID`; the lookup walks up the parents to the nearest component with an id. | [`JavaHelp/src/new/javax/help/CSH.java:183-188`](https://github.com/javaee/javahelp/blob/2.0_05/jhMaster/JavaHelp/src/new/javax/help/CSH.java#L183-L188)[`,328-341`](https://github.com/javaee/javahelp/blob/2.0_05/jhMaster/JavaHelp/src/new/javax/help/CSH.java#L328-L341) | Confirms resolving from the element upwards ([section 7.5](#75-context-selectors)), done here with selectors in the help sources instead of ids on components ([D-3](#21-open-decisions)). |
| Before that, registered `CSH.Manager`s may return a help id computed from the component and the event; "What's this?" resolves a click inside a table, table header, tree, list or combo box down to the cell. | [`CSH.java:257-262`](https://github.com/javaee/javahelp/blob/2.0_05/jhMaster/JavaHelp/src/new/javax/help/CSH.java#L257-L262)[`,904-1015`](https://github.com/javaee/javahelp/blob/2.0_05/jhMaster/JavaHelp/src/new/javax/help/CSH.java#L904-L1015)[`,1017-1206`](https://github.com/javaee/javahelp/blob/2.0_05/jhMaster/JavaHelp/src/new/javax/help/CSH.java#L1017-L1206) | Help for items that are not views was missing in this concept; added as [section 6.1.9](#619-items-inside-views) ([D-17](#21-open-decisions)). |
| The keyword index is sorted with the collator of the locale. | [`JavaHelp/src/new/javax/help/SortMerge.java:222`](https://github.com/javaee/javahelp/blob/2.0_05/jhMaster/JavaHelp/src/new/javax/help/SortMerge.java#L222) | This concept sorted by case-folded bytes, which puts *Ärger* after *Zylinder*; corrected in [section 7.9](#79-keywords-and-the-index) ([D-16](#21-open-decisions)). |
| A navigator for favorites, kept in `~/.JavaHelp/Favorites.xml`, and a glossary navigator; the feature overview lists neither. | [`JavaHelp/src/new/javax/help/FavoritesView.java:162-163`](https://github.com/javaee/javahelp/blob/2.0_05/jhMaster/JavaHelp/src/new/javax/help/FavoritesView.java#L162-L163)[`,197-200`](https://github.com/javaee/javahelp/blob/2.0_05/jhMaster/JavaHelp/src/new/javax/help/FavoritesView.java#L197-L200); [`GlossaryView.java`](https://github.com/javaee/javahelp/blob/2.0_05/jhMaster/JavaHelp/src/new/javax/help/GlossaryView.java), [`JHelpGlossaryNavigator.java`](https://github.com/javaee/javahelp/blob/2.0_05/jhMaster/JavaHelp/src/new/javax/help/JHelpGlossaryNavigator.java) | Added as later features ([section 13.12](#1312-favorites-and-glossary-later), [D-18](#21-open-decisions), [D-19](#21-open-decisions)). |
| Named presentations in the helpset set size, position, title, toolbar and navigators of a window. | [`JavaHelp/src/new/javax/help/HelpSet.java:591-611`](https://github.com/javaee/javahelp/blob/2.0_05/jhMaster/JavaHelp/src/new/javax/help/HelpSet.java#L591-L611)[`,828`](https://github.com/javaee/javahelp/blob/2.0_05/jhMaster/JavaHelp/src/new/javax/help/HelpSet.java#L828) | Here the application's code decides (`show_help_in()`, `HelpPaneStyle`, [section 13](#13-the-gui-binding-nguihelp)); kept. |
| Four merge strategies: `NoMerge`, `AppendMerge`, `SortMerge`, `UniteAppendMerge`. | [`JavaHelp/src/new/javax/help/*Merge.java`](https://github.com/javaee/javahelp/tree/2.0_05/jhMaster/JavaHelp/src/new/javax/help) | As described in [section 12.7](#127-merging). |
| The search ranks passages by penalties alone: 10 per missing word, 0.25 for words out of order, 0.005 per word between them, 0.1 for a morphological variant; no term frequencies; at most 100 hits. The index stores the positions of words. | [`JSearch/client/com/sun/java/help/search/Query.java:69`](https://github.com/javaee/javahelp/blob/2.0_05/jhMaster/JSearch/client/com/sun/java/help/search/Query.java#L69)[`,99`](https://github.com/javaee/javahelp/blob/2.0_05/jhMaster/JSearch/client/com/sun/java/help/search/Query.java#L99)[`,103`](https://github.com/javaee/javahelp/blob/2.0_05/jhMaster/JSearch/client/com/sun/java/help/search/Query.java#L103); [`QueryEngine.java:94`](https://github.com/javaee/javahelp/blob/2.0_05/jhMaster/JSearch/client/com/sun/java/help/search/QueryEngine.java#L94); [`Search.java:66`](https://github.com/javaee/javahelp/blob/2.0_05/jhMaster/JSearch/client/com/sun/java/help/search/Search.java#L66) | Ranking here stays BM25F; the penalties are a tested template for the proximity bonus once positions are stored ([section 11.5](#115-queries), [D-14](#21-open-decisions)). |
| Word forms (`LiteMorph`) exist for English only, as about 1,600 lines of rules; query words are lowered with `toLowerCase()`, not case-folded. | [`JSearch/client/com/sun/java/help/search/LiteMorph_en.java`](https://github.com/javaee/javahelp/blob/2.0_05/jhMaster/JSearch/client/com/sun/java/help/search/LiteMorph_en.java); [`QueryEngine.java:82`](https://github.com/javaee/javahelp/blob/2.0_05/jhMaster/JSearch/client/com/sun/java/help/search/QueryEngine.java#L82) | Confirms no stemming in version 1 and full case folding ([section 11.3](#113-normalization)). |
| Stop words are dropped while indexing and not stored in the index. | [`JSearch/indexer/com/sun/java/help/search/DefaultIndexBuilder.java:84-104`](https://github.com/javaee/javahelp/blob/2.0_05/jhMaster/JSearch/indexer/com/sun/java/help/search/DefaultIndexBuilder.java#L84-L104) | No stop words here: BM25's idf already gives frequent words little weight, and a stop list per language would be one more list to translate. |


## 3. Constraints from NewGUI

The design follows from these properties of NewGUI. Each row names its evidence and what it means for help.

| Constraint | Evidence | Consequence for help |
|---|---|---|
| The core library has no third-party dependency; everything else is a feature that builds a library of its own. | [ADR-094](../adr/094-core-without-dependencies.md) | The GUI part of help is a component of its own (`ngui::help`). The core gets only small, dependency-free additions ([section 6](#6-prerequisites-in-libngui)). |
| "Own small implementations instead of large libraries"; the `.mo` reader checks every length and offset against the file size. | [ADR-049](../adr/049-translations.md) | An own package format with a validating reader, no SQLite, no ZIP ([section 9](#9-the-package-format-nguihelp)). |
| Shipped dependencies are listed in an SBOM and scanned against OSV; expat was removed from the shipped dependencies. | [ADR-099](../adr/099-vulnerability-scan.md), [ADR-136](../adr/136-dependencies-without-expat.md) | No XML format and no XML parser. md4c, the Markdown parser, runs only in the build tool and is not shipped. |
| Text is shaped with HarfBuzz, broken with libunibreak and ordered with SheenBidi; `TextLayout` lays out text with styled runs. | [ADR-042](../adr/042-text-stack.md); [`libngui/libngui/text/text_layout.hpp:35-40`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/text/text_layout.hpp#L35-L40)[`,119-130`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/text/text_layout.hpp#L119-L130) | Help pages are laid out with `TextLayout`, paragraph by paragraph. Line breaking and bidirectional text come for free. |
| The bundled fonts have a Regular and a Bold face only; asking for another face keeps the font as it was. | [`text/text_system.hpp:45-46`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/text/text_system.hpp#L45-L46), [`text/font.hpp:166-170`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/text/font.hpp#L166-L170) | Emphasis (italics) has no face to render with. Open decision [D-8](#21-open-decisions). |
| Colors come from color roles, among them `link_text`, `link_hover`, `link_visited` and `link_active`. | [`look/palette.hpp:57-60`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/look/palette.hpp#L57-L60) | Links and all other colors of a page follow the look and dark mode without own color settings. |
| A looper belongs to its thread; between windows only messages. | [ADR-019](../adr/019-thread-owns-looper.md); [`CONVENTION.md` N2.4](https://github.com/dirkjink/NewGUI/blob/main/CONVENTION.md#n2-api-rules) | Help windows are windows with threads of their own; the help data is immutable and shared ([section 14](#14-threads)). |
| A popup is a surface of the window that opened it; `Window::open_popup()` shows any view in one, without keyboard focus, and the window's thread draws it and feeds it mouse events. A tooltip, by contrast, hides when the mouse moves. | [ADR-057](../adr/057-popups-belong-to-window.md); [`window.hpp:701-717`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/window.hpp#L701-L717); [`widgets/tool_tip.hpp:34-37`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/widgets/tool_tip.hpp#L34-L37) | Popup help is a popup of the window that asked for it, holding a document view whose links can be clicked. A tooltip would vanish before the mouse reaches a link. |
| A looper runs its common filters before it dispatches a message to its target. | [`looper.cpp:274-289`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/looper.cpp#L274-L289) (`filtered_target()`), [`window.cpp:2016-2018`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/window.cpp#L2016-L2018) | F1 and Shift+F1 can be caught by a filter on the window without a change to the window's key handling. |
| Haiku's scripting protocol is in the core; specifier forms up to `specifiers_end` (128) belong to the toolkit. | [ADR-082](../adr/082-scripting.md); [`message.hpp:89-103`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/message.hpp#L89-L103) | The help window is scriptable; a new specifier form can address views by path ([section 6.1.7](#617-scripting)). |
| The test kit drives applications on the headless platform, finds views by name and by path, lints windows and compares snapshots per look. | [ADR-087](../adr/087-test-kit.md); [`test/driver.hpp:194-208`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/test/driver.hpp#L194-L208), [`test/lint.hpp:96-120`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/test/lint.hpp#L96-L120); [`CONVENTION.md` N6](https://github.com/dirkjink/NewGUI/blob/main/CONVENTION.md#n6-tests-evidence-and-api-documentation) | Help is tested like any other part, including a coverage check of the context map ([section 17](#17-tests-and-evidence)). |
| Code that reads outside data gets a fuzz target. | [TEST-8](https://dirkjink.github.io/cmake-canonical/spec/testing/#test-8) and [`CONVENTION.md` N6](https://github.com/dirkjink/NewGUI/blob/main/CONVENTION.md#n6-tests-evidence-and-api-documentation) | Package reader, address and selector parsers, the front matter parser and the image decoder get fuzz targets. |
| There is no stable API yet. | [`README.md:19`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/README.md#L19) | Help is developed together with libngui and stays in the workspace for now ([section 19.4](#194-when-help-could-move-to-a-repository-of-its-own)). |
| A repository developed together with this one becomes a package of the workspace, not a submodule. | The template's rule [DEP-14](https://dirkjink.github.io/cmake-canonical/spec/dependencies/#dep-14) and its guide, section ["Own repositories: `external/`"](https://dirkjink.github.io/cmake-canonical/guide/submodules/#external) | Same as above. |
| Names, namespaces and package names follow fixed rules. | [ADR-130](../adr/130-target-names-and-namespaces.md), [ADR-134](../adr/134-names-of-the-template.md); the template's rule [CMK-7](https://dirkjink.github.io/cmake-canonical/spec/cmake/#cmk-7) and its [structure guide, section "Naming"](https://dirkjink.github.io/cmake-canonical/guide/structure/#naming) | Names in this document follow them ([section 19.1](#191-packages-and-targets)). |

## 4. Alternatives considered

### 4.1 Existing help systems

No maintained open-source project offers what JavaHelp offers as a C++ library that is independent of a GUI toolkit. The
existing systems are bound to a toolkit, bound to a platform, or are a file format with a reader. None fits a toolkit
that draws its own user interface:

| Candidate | What it offers | Why not for NewGUI |
|---|---|---|
| Qt Help with Qt Assistant | The most complete package: compressed `.qch` files (SQLite databases *(not verified)*), contents, index, full-text search with the query syntax of SQLite FTS5, context lookup by identifier; Assistant can be remote-controlled through its standard input *(verified, Qt documentation)*. | Brings the Qt runtime into a toolkit whose point is not to need one; Assistant itself is GPL-3.0 or commercial *(verified, Qt documentation)*; help would be a foreign window that cannot be embedded and has no popups. |
| wxWidgets `wxHtmlHelpController` | Microsoft HTML Help Workshop projects (`.hhp`, `.hhc`, `.hhk`), also packed in a ZIP (`.htb`); context ids through `wxHelpControllerHelpProvider` *(verified, wxWidgets documentation)* | Bound to wxWidgets; its keyword search only covers pages listed in the contents file *(verified)*. |
| CHM files with CHMLib | One file with contents, index and full-text search dictionaries; CHMLib is LGPL-2.1 *(verified)*; Free Pascal's `chmcmd` compiles CHM on any platform *(verified)* | A legacy format that its vendor no longer develops; CHMLib only opens the archive, so index and search would still have to be written; an LGPL dependency in an MIT toolkit. |
| Platform help systems (GNOME Yelp with Mallard, Windows HTML Help, Apple Help Books) | Native help viewers | Three formats and three integrations for one application, and different behavior on each platform, against NewGUI's promise of the same behavior everywhere. |
| Ziphelp | An open specification of HTML, XML and ZIP with context keywords in a sitemap | Its only implementation is a Delphi component *(verified)*. |
| Dash and Zeal docsets | HTML pages plus an SQLite search index *(verified)* | Made for API references; no context-sensitive help. Shows that one file with an index works in practice. |
| Haiku | – | Haiku has no help kit; applications open their documentation as HTML in the browser *(not verified)*. There is nothing to port. |

### 4.2 Rendering: litehtml or an own document model

Help pages need more than `widgets::TextView` offers: it lays out styled runs (`TextRun` with font and color) but has no
links, no images and no block structure such as lists, tables or code blocks.

**Option A: litehtml** (vcpkg port 0.10, BSD-3-Clause, depends on gumbo *(verified, vcpkg registry)*). An implementation
of litehtml's `document_container` on NewGUI's canvas and text system would render HTML with CSS. Against it:

- Applications would parse foreign HTML and CSS at run time: a large new attack surface for the fuzzers and two more
  entries in the SBOM.
- Page CSS knows nothing of looks, color roles and dark mode; mapping them would be a project of its own.
- litehtml places lines itself and hands text to the container for drawing *(not verified in detail)*. NewGUI's
  bidirectional layout ([ADR-042](../adr/042-text-stack.md)) would then not apply across those pieces, and selection and accessibility would need
  extra work.

**Option B: an own document model (recommended).** Authors write Markdown. The build tool parses it with md4c (vcpkg
port 0.6.0, MIT *(verified)*) and stores a compact tree of blocks and inline spans in the package: headings, paragraphs
with emphasis, code and links, lists, block quotes, admonitions, code blocks, tables, images and rules. At run time a
read-only `DocumentView` lays out each text block with `TextLayout`. Shaping, line breaking and bidirectional text come
with it; colors come from color roles; images are drawn by the vector icon renderer the application already registers;
snapshots and the layout lint apply as to every other view. md4c is not linked into applications. This follows [ADR-049](../adr/049-translations.md)'s
"own small implementations instead of large libraries". The `DocumentView` is also useful outside help, for about boxes
or release notes.

### 4.3 Package container: requirements and established formats

The package format decides how much work every F1 press costs and what every application that shows help carries along.
This section first states what the format must do and why, then measures the established formats against it.

**Requirements.**

| # | Requirement | Why |
|---|---|---|
| C1 | **Read in place.** After opening, a topic, the contents, the keyword index, the context map and the search dictionary are reached by offset or by binary search, without parsing or decompressing the rest. | F1 must answer at once: the budgets are under 10 ms to open and validate 5 MB and under 50 µs to resolve a context ([section 18](#18-performance-budgets)). The data is read-only, so a layout made for reading beats one made for editing. |
| C2 | **Precomputed structures, not just files.** The document trees, the contents, the sorted keyword index, the context map sorted by last name, the search dictionary with postings and per-field statistics are stored ready to use. | Nothing is built at run time. Merging an application's and its plugins' help needs the raw search statistics of each package ([section 11.6](#116-ranking)). |
| C3 | **Complete validation in one place.** Every offset, length, index, order and string can be checked before use, with work linear in the size, and one fuzz target covers the check. | Packages are data from outside ([section 16.1](#161-threat-model)); code that reads outside data gets a fuzz target ([TEST-8](https://dirkjink.github.io/cmake-canonical/spec/testing/#test-8)). The `.mo` reader checks every length and offset against the file size ([ADR-049](../adr/049-translations.md)). |
| C4 | **No new shipped dependency**, and a reader small enough to own. | The core has no third-party dependency and features are libraries of their own ([ADR-094](../adr/094-core-without-dependencies.md)); shipped dependencies are scanned ([ADR-099](../adr/099-vulnerability-scan.md)); expat was removed for this reason ([ADR-136](../adr/136-dependencies-without-expat.md)); "own small implementations instead of large libraries" ([ADR-049](../adr/049-translations.md)). NewGUI's PNG writer stores its image data uncompressed rather than link zlib: "Deterministic and without dependencies" ([`gfx/private/png_writer.hpp:15-19`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/gfx/private/png_writer.hpp#L15-L19)). |
| C5 | **Reproducible bytes:** the same sources give the same file. | Golden tests of packages ([section 17.2](#172-ngui-helpc)), reproducible builds, reviewable `--dump` differences ([section 8.3](#83-reproducible-output)). |
| C6 | **Versioned and extensible:** a reader skips parts it does not know and refuses an incompatible version explicitly. | A plugin's package may come from a newer or older compiler than the application's ([section 12.7](#127-merging)). |
| C7 | **Defined byte order and alignment**, nothing platform-specific. | A package is compiled once and installed on every platform. |
| C8 | **Detects damage.** | A damaged file must be told apart from a bug and reported as such. |
| C9 | **Nothing active:** no includes, no external references resolved while reading, no entities, no code. | Help content is data ([section 16.3](#163-content-is-data)). |
| C10 | **One file per language and domain**, installed beside the translation catalogs. | Installation, language choice and fallback work per language ([section 15](#15-languages)). |

**Established formats against these requirements.**

| Format | Used by | Meets | Fails | Verdict |
|---|---|---|---|---|
| ZIP | JavaHelp's JAR, wxWidgets' `.htb`, EPUB | C6, C10 | **C1**: entries are deflated and must be inflated before use. **C2**: ZIP only stores files; the content inside still needs a format of its own. **C4**: inflating needs zlib or an own inflate, and NewGUI avoids even zlib ([`gfx/private/png_writer.hpp:15-19`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/gfx/private/png_writer.hpp#L15-L19)). **C3**: local headers and the central directory describe each entry twice and can disagree, a known source of parser ambiguities *(not verified)*. **C5** only if time stamps and order are normalized. | Adds a layer without solving C2. |
| SQLite | Qt Help's `.qch` *(not verified, [section 4.1](#41-existing-help-systems))*; Dash and Zeal docsets | C1, C2 (with FTS5 even the ranking), C6, C7, C8 | **C4**: a large C library in every application that shows help, in the SBOM and the scan ([ADR-099](../adr/099-vulnerability-scan.md)). **C3**: SQLite checks its own structures, not the invariants of help (sorted tables, valid links); a database file from outside needs extra precautions *(not verified)*. **C5**: the file's bytes depend on how pages were allocated *(not verified)*. | The strongest ready-made search, but a general database engine for data that never changes after the build. |
| CHM (ITSS with LZX compression) | Windows HTML Help | C10 | **C4**: CHMLib is LGPL-2.1, LZX needs a decoder. **C2**: contents and index are HTML-like sitemap files (`.hhc`, `.hhk`) that need parsing; topics are HTML. A legacy format no longer developed by its vendor. | No. |
| EPUB (ZIP with XHTML, an XML package and navigation documents) | e-books, the established package for documents | C6, C10 | **C1**, **C4** as ZIP, plus an XML parser, which [ADR-136](../adr/136-dependencies-without-expat.md) removed. **C2**: no search index, no context map. Topics are XHTML with CSS, which [section 4.2](#42-rendering-litehtml-or-an-own-document-model) rules out. | No. |
| XML files | JavaHelp's helpset, map, contents and index files | C6, C7 | **C1**: a document is parsed as a whole. **C4**: an XML parser ([ADR-136](../adr/136-dependencies-without-expat.md)). **C9**: entities and external references unless switched off. | No. |
| JSON, CBOR, MessagePack | general data exchange | C6, C7 | **C1**: no offsets; a document is decoded as a whole into memory. **C2**: the schema would be own anyway. **C4**: a library or an own parser. JSON needs base64 for images. | Fine for diagnostics or a debug dump, not for the shipped package. |
| Protocol Buffers (vcpkg 7.37.0, BSD-3-Clause *(verified, vcpkg registry)*) | general serialization | C6, C7 | **C1**: a message is decoded as a whole, no access in place. **C4**: the protobuf runtime and a schema compiler. | No. |
| FlatBuffers (vcpkg 26.12.11, Apache-2.0), Cap'n Proto (vcpkg 1.5.0, MIT) *(verified, vcpkg registry)* | serialization for reading in place | C1, C5, C6, C7; FlatBuffers has a generic verifier that bounds depth and table count *(verified, [`flatbuffers/verifier.h:27-58`](https://github.com/google/flatbuffers/blob/v26.12.11/include/flatbuffers/verifier.h#L27-L58))* | **C4**: runtime code in every application *(FlatBuffers' C++ runtime is header-only, not verified)*, a schema compiler in the build, and generated code outside NewGUI's naming and clang-tidy rules. **C3** only partly: the generic verifier checks that offsets stay inside the buffer, not the invariants of help (sorted tables, pre-order subtree sizes, valid UTF-8, links to existing anchors), so an own validation is needed anyway. | The only technically serious alternative; not recommended because of C4 and because the semantic validation would be own code in either case ([D-12](#21-open-decisions)). |
| **An own format (recommended)** modeled on gettext's `.mo` | NewGUI's translation catalogs ([ADR-049](../adr/049-translations.md)) | all | – | The cost: a reader and a writer of own code, estimated at 600 to 900 lines with the validation *(estimate)*, and the format's documentation ([appendix D](#appendix-d-package-format-reference)), which must be maintained. |

The requirements C1 to C4 together decide. The established formats either store files (ZIP, EPUB, CHM) and leave the
structures help needs to a second format inside, or bring a general engine (SQLite, XML, Protocol Buffers) whose size
and attack surface exceed what read-only, precomputed data needs. FlatBuffers comes closest but brings a dependency and
a code generator and still leaves the help-specific validation to own code. The own format is a handful of fixed-size
record arrays (16 sections, 14 kinds of records, [appendix D.1](#d1-sections)), the same kind of file NewGUI already
reads for its translations.

### 4.4 Binding help to the user interface

Three ways to say which topic belongs to which element were considered:

| Option | How | Assessment |
|---|---|---|
| Names as keys | A view's name is its help id. | Rejected: the name would have two meanings, as the key of `find_view()` and scripting and as the help id. Renaming a view for scripting would break help unnoticed. |
| A help id attribute on views | `View::set_help_id()`, analogous to `set_tool_tip()`; JavaHelp's model. | Possible and checked by the compiler through generated constants. But every view would carry help knowledge, the core would need a change for a feature, and help authors could not change the assignment without a code change. |
| **Selectors in the help sources (recommended)** | A topic's front matter lists selectors over view names, e.g. `print_dialog/copies`. F1 computes the focused view's named ancestors and finds the most specific matching selector. | Views carry no help knowledge; names keep one meaning (an address), and help is one more user of addresses, as scripting and tests are. The price: the assignment is checked by a test instead of the compiler ([section 17.3](#173-context-coverage)). |

The recommendation assumes that views can be addressed reliably by names, which today they cannot ([section
6.1](#61-addressing-views)). Addressing is therefore the first prerequisite.

### 4.5 Placement: a repository of its own or the workspace

Help has the size of a medium module of libngui. For comparison, measured at `f466a2d` without tests and fuzz targets:
`text` 7,320 lines, `layout` 12,097 lines, `widgets` 44,235 lines. The estimate for help is 8,000 to 15,000 lines
including tests *(estimate, not measured)*. Size is therefore no reason for a repository of its own. Coupling is: the
GUI part of help uses `TextLayout`, `ColorRole`, `DrawContext`, windows and filters, an API that is not stable yet. The
template's rule [DEP-14](https://dirkjink.github.io/cmake-canonical/spec/dependencies/#dep-14) covers this case: a repository developed together with this one, with changes in both at once,
becomes a package of the workspace. [Section 19.4](#194-when-help-could-move-to-a-repository-of-its-own) names
measurable criteria for moving parts of help out later.

## 5. Architecture

### 5.1 Parts

| Part | Kind | Links | Contents |
|---|---|---|---|
| Additions to `ngui::ngui` | changes in the core | – | Addresses of views, two key codes, a coordinate conversion, four accessibility roles, opening a URL ([section 6](#6-prerequisites-in-libngui)). Nothing in the core knows about help. |
| `libngui_helpcore` | library package of the workspace, no GUI | libunibreak | The package format and its reader, the document model, help sets and their merging, the context map, contents, index and search ([section 12](#12-the-gui-free-core-libngui_helpcore)). It does not link `ngui::ngui`. |
| `ngui::help` | component of libngui, like `ngui::svg` | `ngui::ngui`, `ngui_helpcore::ngui_helpcore` | `DocumentView`, `HelpWindow`, `HelpPane`, popup help, `ContextHelpFilter`, `HelpController` ([section 13](#13-the-gui-binding-nguihelp)). |
| `ngui_helpc` | program package of the workspace | `ngui_helpcore::ngui_helpcore`, md4c, utf8proc, libpng | The help compiler `ngui-helpc` and the CMake function `ngui_add_help()` ([section 8](#8-the-help-compiler-ngui-helpc)). |

The names are provisional ([D-9](#21-open-decisions)); [section 19](#19-build-packages-and-repository-structure) derives
them from the naming rules.

`ngui::help` does not link `ngui::text` or `ngui::svg`. It lays out text with `TextLayout`, which is part of the core
and works with any `text::TextSystem` ([`libngui/CMakeLists.txt:256`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/CMakeLists.txt#L256)), and it draws SVG images through
`gfx::VectorIconRenderer::get_default()` ([`gfx/icon_utils.hpp:36-86`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/gfx/icon_utils.hpp#L36-L86)), which `ngui::svg` provides when the application
registers it. An application that shows help therefore needs a text system and, for images, an SVG renderer, as it does
for its other views.

### 5.2 Dependencies

```
 build time                                      run time
 +------------------+    +-------------+    +------------------------------+
 | help sources     |--->| ngui-helpc  |--->| help/<lang>/<domain>.nguihelp |
 | (Markdown)       |    | (md4c)      |    +---------------+--------------+
 +------------------+    |             |--->  help_topics.hpp |  read by
                         +------+------+    (constexpr refs)  v
                                | links         +--------------------------------------+
                                +-------------->| libngui_helpcore   (no GUI, no ngui) |
                                                | Package, HelpSet, ContextMap,        |
                                                | Toc, KeywordIndex, Search            |
                                                +-------------------+------------------+
                                                                    ^ links
                         +------------------------------------------+-------------+
                         | ngui::help   (component of libngui)                     |
                         | HelpController, HelpWindow, HelpPane, DocumentView,    |
                         | ContextHelpFilter, popup help                          |
                         +------------------------------------------+-------------+
                                                                    | links
                         +------------------------------------------v-------------+
                         | ngui::ngui   (core): Addressable, Address, key codes,   |
                         | Window::content_point(), accessibility roles, open_url |
                         +--------------------------------------------------------+
```

### 5.3 What happens on F1

1. The window `W` gets `msg_key_down` with the key code `keys::f1_key_code` (or `keys::help_key_code`) and no modifier.
2. `Looper::filtered_target()` runs the common filters before the dispatch ([`looper.cpp:274-289`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/looper.cpp#L274-L289)).
   `ContextHelpFilter::filter()` sees the message on `W`'s thread.
3. The filter takes `W.current_focus()`, and if that view has items, its current item ([section
   6.1.9](#619-items-inside-views)). It forms the names from the window's top view down to that element (unnamed views
   and items give empty names). It asks the shared, immutable help set for the most specific context entry ([section
   7.5](#75-context-selectors)). Without a match, or without a focused view, it takes the help set's default topic.
4. The filter skips the message (`FilterResult::skip`) and sends `msg_help_show` with the topic reference to the help
   controller through its messenger.
5. The `HelpController`, a handler in the application's looper, creates the main help window if there is none
   (`Looper::run()`) or shows the hidden one, and sends it `msg_help_show`.
6. The `HelpWindow` shows the topic on its own thread, scrolls to the anchor, selects the topic in the contents and adds
   it to its history.

No step touches a view of another window: the filter reads the views of its own window on that window's thread
([`CONVENTION.md` N2.4](https://github.com/dirkjink/NewGUI/blob/main/CONVENTION.md#n2-api-rules)), and everything else travels as messages.

### 5.4 What happens on Shift+F1

1. Shift+F1 in `W` reaches the same filter, which switches `W` into "What's this?" mode: it sets the help cursor and
   remembers the mode.
2. While the mode lasts, the filter skips the next `msg_mouse_down` instead of letting it reach a view, so the click
   does not press a button or move the focus. It finds the view under the click ([section
   6.3](#63-content-coordinates-in-filters)) and, if the view has items, the item there ([section
   6.1.9](#619-items-inside-views)), resolves its context entry as in [section 5.3](#53-what-happens-on-f1) and shows
   the entry's popup help in `W`: a `DocumentView` in a popup of the window, opened with `Window::open_popup()` beside
   the clicked view (popups belong to their window, [ADR-057](../adr/057-popups-belong-to-window.md)).
3. Escape, a second Shift+F1, deactivating the window or a click outside the content area ends the mode without a popup.
   Once the popup is open, the filter closes it (`Window::close_popup()`) on Escape, on a click outside it, on F1 and
   when the window is deactivated; a click on a link inside it is handled by the document view. A popup gets no keyboard
   focus ([`window.hpp:701-706`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/window.hpp#L701-L706)), so keys keep going to the window and its filter.

### 5.5 Rules of the design

1. **Views carry no help data.** The help sources assign topics to views through their names; no view knows that help
   exists.
2. **The help set is immutable once loaded** and shared by `std::shared_ptr<const HelpSet>`. Every lookup is a `const`
   function and may run on any thread.
3. **Only `ngui::help` knows windows and views.** `libngui_helpcore` works on strings, bytes and indices and is tested
   without a platform.
4. **The core knows nothing about help.** Its additions are general: addresses, key codes, a coordinate conversion,
   accessibility roles, URLs.
5. **Help windows are ordinary windows**: addressable, scriptable, recorded and replayed like any other, with all their
   own texts translatable through `LIBNGUI_TRANSLATE()`.

## 6. Prerequisites in libngui

### 6.1 Addressing views

#### 6.1.1 The problem today

A view cannot be referred to unambiguously by text today:

- **Names are optional and not unique.** `Handler::set_name()` takes any string, the empty one included
  ([`handler.hpp:89-91`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/handler.hpp#L89-L91)); nothing checks uniqueness.
- **Lookup by name takes the first match.** `View::find_view(name)` compares its own name first and then searches its
  children depth first ([`view.cpp:201-214`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/view.cpp#L201-L214)); `Window::find_view(name)` starts at the root view ([`window.hpp:266-268`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/window.hpp#L266-L268)).
  With two views of the same name, the first in depth-first order wins without notice.
- **Scripting addresses by name or by position.** `View::resolve_specifier()` resolves a name specifier through
  `find_view()`, over the whole subtree, and an index specifier through `child_at()` among the direct children
  ([`view.cpp:1820-1824`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/view.cpp#L1820-L1824)). A chain of indices is unique at one moment but changes when a sibling is inserted.
- **Windows are found by their title** ([ADR-082](../adr/082-scripting.md)), and titles are translated (for example
  [`ngui_demo/ngui_demo/ngui_demo.cpp:1076`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/ngui_demo/ngui_demo/ngui_demo.cpp#L1076)). The name of a window is the title it was created with ([`window.cpp:493`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/window.cpp#L493),
  `Looper(title)`).
- **Composite widgets name their inner views with fixed names:** `"_input_"` in `TextInput`
  ([`widgets/text_input.cpp:38`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/widgets/text_input.cpp#L38)), `"_red"`, `"_green"` and `"_blue"` in `ColorControl`
  ([`widgets/color_control.cpp:307-311`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/widgets/color_control.cpp#L307-L311)), `"_tv_"` and `"_b0_"`, `"_b1_"` … in `Alert` ([`widgets/alert.cpp:444`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/widgets/alert.cpp#L444)[`,487`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/widgets/alert.cpp#L487)),
  `"_menu"` in `OptionPopUp` ([`widgets/option_pop_up.cpp:60`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/widgets/option_pop_up.cpp#L60)). Two text fields in one window contain two views named
  `"_input_"`, so names cannot be unique in a window. Among siblings they are.
- **The layout builder creates unnamed views:** `add_split()` a `SplitView`, `add_cards()` a `CardView`
  ([`layout/layout_builder.hpp:318`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/layout/layout_builder.hpp#L318)[`,345`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/layout/layout_builder.hpp#L345)); `GroupView` and `GridView` have constructors without a name
  ([`layout/layout_views.cpp:31`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/layout/layout_views.cpp#L31)[`,56`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/layout/layout_views.cpp#L56)).
- **Paths exist only in the test kit.** `WindowRef::find_by_path("box/ok")` walks names from the window's top views
  down, taking the first child of each name ([`test/driver.hpp:203-208`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/test/driver.hpp#L203-L208), [`test/driver.cpp:363-395`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/test/driver.cpp#L363-L395)), and the lint reports
  views by such paths ([`test/lint.hpp:51`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/test/lint.hpp#L51)). The lint builds them as `path + "/" + child->name()` ([`test/lint.cpp:117`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/test/lint.cpp#L117)),
  which gives empty steps for unnamed views (`box//ok`).

The test kit already shows what is needed: paths of names from a window's top views down. This section makes them a part
of the core, defines their syntax, fills the gaps for unnamed and same-named views, and gives scripting, tests and help
one way to address views.

#### 6.1.2 Names: generated or computed (decision D-1)

**Option A, as proposed by the maintainer on 2026-12-17:** every view has a name; a view created without one gets a
generated name, and `Handler::set_name()` rejects the empty string.

**Option B, recommended here:** names stay optional and are never generated; an unnamed view's step in an address is
computed from its position when the address is formed (`[2]`, [section 6.1.4](#614-address-syntax)).

| Question | Option A (generated, stored) | Option B (computed when needed) |
|---|---|---|
| When is the name made? | In the constructor the view has no parent, so only a process-wide counter is available. With windows on threads of their own, its value depends on the order of the threads and differs from run to run. Made in `add_child()`, it can be deterministic (type plus position among siblings of the same type) but changes when a sibling is inserted. | When an address is formed; deterministic for a given tree. |
| What does an address say? | Stored generated names look like names a developer chose. Scripts and selectors that use them break silently when the layout changes. | `[2]` shows that the step is positional and fragile; a named step shows that someone chose the name. |
| Collisions | A generated name can equal a chosen one unless a prefix is reserved (for example `@`) and `set_name()` rejects it. | None. |
| Scope of the rule | `Handler` is also the base of `Looper`, `Window` and `Application`, and its constructor's name defaults to empty ([`handler.hpp:45`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/handler.hpp#L45)). Rejecting the empty name in `Handler::set_name()` affects all handlers; the rule is probably meant for views only. | No change to `Handler`. |
| Reporting a rejected name | The API reports errors with `std::expected` ([`CONVENTION.md` N2.2](https://github.com/dirkjink/NewGUI/blob/main/CONVENTION.md#n2-api-rules)); a constructor cannot. A name type that cannot be empty would do it: a `consteval` constructor for literals makes `View("")` a compile error, and `Name::from(std::string_view) -> std::expected<Name, Error>` serves strings known only at run time. It changes every constructor that takes a name. | Not needed. |
| Change in the core | Constructors, `set_name()`, possibly a `Name` type | Only the address functions |

Option B gives every view an address without storing names that look meaningful but are not. If Option A is chosen, the
names should be generated in `add_child()`, carry a reserved prefix that `set_name()` refuses for chosen names, and be
excluded from selectors ([section 7.5](#75-context-selectors)).

#### 6.1.3 Uniqueness among siblings (decision D-2)

Unique names within a window are not reachable ([section 6.1.1](#611-the-problem-today)); unique names among siblings are, and together with the
path they give a unique address. Two options:

- **Option A:** `add_child()` refuses a child whose name a sibling already has. That changes the contract of
  `add_child()` (today it returns the view) and breaks Haiku code that relies on duplicates.
- **Option B, recommended:** duplicates stay allowed. The canonical address tells them apart by their rank among
  siblings of that name (`ok[1]`), and the lint warns about them (a new check, `duplicate_sibling_name`). Selectors in
  help sources cannot tell such views apart, which is intended: two views of the same name under the same parent get the
  same help, or one of them should be renamed.

#### 6.1.4 Address syntax

```ebnf
address  = step , { "/" , step } ;
step     = name , [ "[" , index , "]" ]      (* the index-th child named name *)
         | "[" , index , "]" ;               (* the child at position index   *)
name     = char , { char } ;
char     = escape | ? any UTF-8 character except "/", "[", "]", "\" ? ;
escape   = "\" , ( "/" | "[" | "]" | "\" ) ;
index    = digit , { digit } ;               (* 0-based, no sign, at most 9 digits *)
```

- An address starts at a window's top views: its first step selects among `Window::child_at(0 … count_children() − 1)`.
  This is what `find_by_path()` does today.
- `name` selects the first child with exactly that name; `name[k]` the child of rank `k` among the children with that
  name; `[i]` the child at position `i` (`child_at(i)`), named or not. Indices start at 0, as `child_at()` and
  scripting's index specifiers do.
- The **canonical form**, which `address_of()` produces, writes each step as `name` if the name is unique among its
  siblings, as `name[k]` if siblings share it, and as `[i]` if the view has no name.
- Names may contain spaces and any other character; `/`, `[`, `]` and `\` are escaped with `\`.

Examples, for a window whose top view `settings` contains a `GroupBox` named `print box`, which contains an unnamed
`GroupView` with two check boxes `collate` and `reverse` and a `TextField` named `copies`:

| Address | Meaning |
|---|---|
| `settings/print box/[0]/copies` | canonical address of the text field |
| `settings/print box/[0]/copies/_input_` | the text input inside the text field |
| `settings/print box/[0]/[2]` | the third child of the group view, whatever its name |
| `settings/print box/[0]/collate` | the first child named `collate` |
| `a\/b/c` | a top view named `a/b` and its child `c` |

#### 6.1.5 The `Addressable` interface

The interface separates "can be named in an address" from "is a view", because not everything one wants to address is a
view: a `widgets::MenuItem` is an `Invoker`, not a view ([`widgets/menu_item.hpp:42`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/widgets/menu_item.hpp#L42)), and rows of lists and tables are
items. The accessibility model already gives items of a view ids of their own
([`accessibility/accessibility.hpp:238-240`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/accessibility/accessibility.hpp#L238-L240)). Mixin interfaces are common in the code (`widgets::Control : public View,
public Invoker`, [`widgets/control.hpp:47`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/widgets/control.hpp#L47)).

The name `Navigable`, proposed in the discussion, is taken: `ViewFlag::navigable` is Haiku's `B_NAVIGABLE` and means
"can get the focus with Tab" ([`view.hpp:68`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/view.hpp#L68)), with `navigable_jump` and `Window::find_next_navigable()`
([`window.hpp:947`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/window.hpp#L947)). [ADR-082](../adr/082-scripting.md) describes specifiers as addressing their target; the interface is therefore called
`Addressable`.

```cpp
// libngui/libngui/addressable.hpp
#pragma once

#include <cstdint>
#include <expected>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <libngui/error.hpp>
#include <libngui/export.hpp>

namespace ngui {

class Window;

/// An element of the user interface that can be named in an address: a view
/// (View implements it), later also an item inside a view. An address is a
/// path of names from a window's top views down to the element (concept
/// section 6.1.4). On the thread of the element's window only.
class LIBNGUI_EXPORT Addressable {
 public:
  virtual ~Addressable() = default;

  /// Its name in addresses; empty if it has none. Never a translated text.
  /// \return The name; empty for none.
  [[nodiscard]] virtual std::string_view address_name() const = 0;
  /// The element it belongs to.
  /// \return The parent element; nullptr for a top view of a window.
  [[nodiscard]] virtual const Addressable* address_parent() const = 0;
  /// The elements directly below it, in order.
  /// \return Their number.
  [[nodiscard]] virtual std::int32_t count_address_children() const = 0;
  /// An element directly below it.
  /// \param index Its position, from 0.
  /// \return The element; nullptr if \a index is out of range.
  [[nodiscard]] virtual Addressable* address_child_at(
      std::int32_t index) const = 0;

 protected:
  Addressable() = default;
  Addressable(const Addressable&) = default;
  Addressable& operator=(const Addressable&) = default;
  Addressable(Addressable&&) = default;
  Addressable& operator=(Addressable&&) = default;
};

/// One step of an address.
struct AddressStep {
  /// The name; empty for a step by position.
  std::string name;
  /// For a named step its rank among the siblings of that name; for a step by
  /// position its position among all siblings. From 0.
  std::int32_t index = 0;

  /// Same name and same index.
  /// \param other The step to compare with.
  /// \return true if both are equal.
  bool operator==(const AddressStep& other) const = default;
};

/// A path from a window's top views down to an element (concept 6.1.4).
class LIBNGUI_EXPORT Address {
 public:
  /// The empty address, which names nothing.
  Address() = default;
  /// An address of the given steps.
  /// \param steps The steps, from the top view down.
  explicit Address(std::vector<AddressStep> steps);

  /// Reads the text form.
  /// \param text The address, e.g. "settings/print box/[0]/copies".
  /// \return The address; ErrorCode::invalid_argument for a syntax error,
  /// with the byte offset in the message.
  static std::expected<Address, Error> parse(std::string_view text);

  /// The canonical text form, with "/", "[", "]" and "\" escaped.
  /// \return The text; empty for the empty address.
  [[nodiscard]] std::string to_string() const;
  /// Its steps, from the top view down.
  /// \return The steps; empty for the empty address.
  [[nodiscard]] std::span<const AddressStep> steps() const;
  /// Whether it has no step.
  /// \return true for the empty address.
  [[nodiscard]] bool empty() const;

  /// Same steps.
  /// \param other The address to compare with.
  /// \return true if both are equal.
  bool operator==(const Address& other) const = default;

 private:
  std::vector<AddressStep> steps_;
};

/// The canonical address of \a element (concept 6.1.4).
/// \param element The element; must be in a window.
/// \return Its address.
[[nodiscard]] LIBNGUI_EXPORT Address address_of(const Addressable& element);

/// The element at \a address in \a window.
/// \param window The window whose top views the address starts at.
/// \param address The address.
/// \return The element, owned by its parent; ErrorCode::not_found naming the
/// first step without a match, ErrorCode::invalid_argument for the empty
/// address.
[[nodiscard]] LIBNGUI_EXPORT std::expected<Addressable*, Error>
resolve_address(const Window& window, const Address& address);

/// The names from the window's top view down to \a element, one per level,
/// an empty string for an unnamed level (concept 7.5).
/// \param element The element.
/// \return The names, the top view's first and \a element's last.
[[nodiscard]] LIBNGUI_EXPORT std::vector<std::string_view> name_path(
    const Addressable& element);

}  // namespace ngui
```

`View` implements the interface: `address_name()` returns `name()`, `address_parent()` returns `parent()` except for a
top view, whose parent is the window's root view ([`window.hpp:282-284`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/window.hpp#L282-L284)) and which therefore returns `nullptr`; the
children are `count_children()` and `child_at()`. Under option A of [D-1](#21-open-decisions), generated names would be returned like chosen
ones.

#### 6.1.6 Why `find_view()` stays

`find_view(name)` is not moved into the interface and not replaced. Its semantics differ from an address: it searches
depth first over the whole subtree, the view itself included ([`view.cpp:201-214`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/view.cpp#L201-L214)), as Haiku's `FindView()` does, and the
scripting protocol relies on exactly that for name specifiers ([`view.cpp:1821`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/view.cpp#L1821)), which [ADR-082](../adr/082-scripting.md) ported from Haiku on
purpose. An address resolves one step per level among direct children. Besides, 84 call lines at `f466a2d`, most of them
in tests, use the subtree search, for example `control.find_view("_red")` ([`tests/api/color_control_test.cpp:215`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/tests/api/color_control_test.cpp#L215)). Both
stay side by side: `find_view()` for "the first one of this name below", addresses for "exactly this one".

#### 6.1.7 Scripting

A new specifier form addresses a view by its address relative to the handler it is sent to: from a window, the address
starts at its top views; from a view, at its children.

```cpp
// libngui/libngui/message.hpp, beside the forms of message.hpp:89-101
/// A view by its address relative to the target (field "path", a string in
/// the form of concept 6.1.4). NewGUI; no Haiku counterpart.
inline constexpr std::uint32_t path_specifier = 8;
```

The value lies below `specifiers_end` (128, [`message.hpp:103`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/message.hpp#L103)), in the range of the toolkit's own forms.
`Window::resolve_specifier()` and `View::resolve_specifier()` resolve it with `resolve_address()`. `ngui-hey` gets a
matching syntax, for example `ngui-hey example get Value of View path "settings/print box/[0]/copies" of Window 0`; the
exact form is decided with the implementation.

#### 6.1.8 Test kit and lint

- `WindowRef::find_by_path()` keeps its contract for paths of names ([`test/driver.hpp:203-208`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/test/driver.hpp#L203-L208)) and accepts the full
  syntax by delegating to `Address::parse()` and `resolve_address()`.
- `LintFinding::path` is written with `address_of(view).to_string()` instead of the concatenation in
  [`test/lint.cpp:117`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/test/lint.cpp#L117), which removes the empty steps.
- A new lint warning, `duplicate_sibling_name`, names siblings that share a name ([D-2](#21-open-decisions), option B).

#### 6.1.9 Items inside views

Rows of a list, nodes of an outline and the tabs of a tab view are not views. So far context help ended at the view that
holds them: F1 on a row of a list of printers showed the help of the list. JavaHelp solves this in two ways ([section
2.1](#21-compared-with-the-source-code-of-javahelp-2005)): registered `CSH.Manager`s compute a help id from the
component and the event, and "What's this?" resolves a click inside tables, trees and lists down to the cell. The first
way moves the assignment of help back into code, which [D-3](#21-open-decisions) avoids. The second fits the model here: **items get names,
and the name path gets one more level**, so that selectors in the help sources reach them, for example
`printer_list/laser` ([D-17](#21-open-decisions)).

- **Items are `Addressable`.** An item has a stable name like a view, never a translated text, and its view as
  `address_parent()`. The `Addressable` interface already allows for that ([section
  6.1.5](#615-the-addressable-interface)).
- **A view with such items implements `ItemContainer`.** The context help asks it for the item under a point or for the
  current item and forms `name_path()` of the item instead of the view.
- **`ListItem`** gets an optional name and implements `Addressable`. `ListView` (and with it `OutlineListView`) records
  itself as the owner of an item when it is added and forgets it when it is removed. It implements `ItemContainer` with
  `index_of(Point)` ([`widgets/list_view.hpp:205`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/widgets/list_view.hpp#L205)) and the first selected item (`current_selection()`, line 287). Its
  items are its address children, before its child views, in the order accessibility uses for items
  ([`view.hpp:664-665`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/view.hpp#L664-L665)); addresses, scripting and the test kit then reach rows too. Items of an outline all have the list
  as parent, as in the list's own model.
- **`TabView`** needs no new data. The item of a tab is its page, a view that already has a name
  ([`widgets/tab_view.hpp:41-42`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/widgets/tab_view.hpp#L41-L42), `view_for_tab()`, line 305). `addressable_item_at()` tests the points against
  `tab_frame()` (line 234); the current item is the tab with the focus line (`focus_tab()`, line 209). The pages are
  already in the view tree, so `TabView` adds no address children.
- **Later:** rows of `ColumnListView` ([`widgets/column_list_view.hpp:117`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/widgets/column_list_view.hpp#L117)) and menu items ([section
  6.6](#66-names-for-menu-items-later)) follow the same pattern.
- **Unnamed items** give an empty name, like unnamed views; the list's own entry then applies ([section
  7.5](#75-context-selectors)).

Accessibility already lists the items of a view, with ids and labels, for screen readers
(`View::get_accessible_items()`, [`view.hpp:664-668`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/view.hpp#L664-L668)). The labels are translated, so neither they nor the ids can serve
as names in help sources.

```cpp
// libngui/libngui/item_container.hpp
#pragma once

#include <libngui/addressable.hpp>
#include <libngui/export.hpp>
#include <libngui/gfx/point.hpp>

namespace ngui {

/// A view whose items are not views of their own but have names: rows of
/// lists and outlines, tabs (concept 6.1.9). Context help asks it for the
/// item; name_path() and addresses continue through the item. On the thread
/// of the view's window only.
class LIBNGUI_EXPORT ItemContainer {
 public:
  virtual ~ItemContainer() = default;

  /// The item at \a point.
  /// \param point A point in the view's coordinates.
  /// \return The item, owned by the view; nullptr if there is none.
  [[nodiscard]] virtual const Addressable* addressable_item_at(
      gfx::Point point) const = 0;
  /// The item the keyboard works on: the first selected row, the focused tab.
  /// \return The item, owned by the view; nullptr if there is none.
  [[nodiscard]] virtual const Addressable* current_addressable_item() const = 0;

 protected:
  ItemContainer() = default;
  ItemContainer(const ItemContainer&) = default;
  ItemContainer& operator=(const ItemContainer&) = default;
  ItemContainer(ItemContainer&&) = default;
  ItemContainer& operator=(ItemContainer&&) = default;
};

}  // namespace ngui
```

The additions to `ListItem` and `ListView` (excerpts; [`widgets/list_item.hpp:40`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/widgets/list_item.hpp#L40), [`widgets/list_view.hpp:51`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/widgets/list_view.hpp#L51)):

```cpp
class LIBNGUI_EXPORT ListItem : public Addressable {
 public:
  // … as today …

  /// Its name in addresses and help selectors; empty for none. Never a
  /// translated text: a StringItem's text is not its name.
  [[nodiscard]] const std::string& name() const;
  /// \param name The new name, may be empty.
  void set_name(std::string_view name);

  // Addressable: address_name() is name(), address_parent() the list it is in
  // (nullptr outside a list), no address children.

 private:
  friend class ListView;  // sets owner_ in add_item(), clears it in remove_item()
  std::string name_;
  const View* owner_ = nullptr;
};

class LIBNGUI_EXPORT ListView : public View, public Invoker, public ItemContainer {
 public:
  // … as today …

  // ItemContainer: item_at(index_of(point)), item_at(current_selection()).
  [[nodiscard]] const Addressable* addressable_item_at(gfx::Point point) const override;
  [[nodiscard]] const Addressable* current_addressable_item() const override;
  // Addressable: the items, then the child views.
  [[nodiscard]] std::int32_t count_address_children() const override;
  [[nodiscard]] Addressable* address_child_at(std::int32_t index) const override;
};
```

`TabView` implements `ItemContainer` the same way and keeps `View`'s address children.

### 6.2 Key codes for help

Key events carry the key's USB HID usage id in the field `"key"`; the code names only F10 and the Menu key so far
([`interface_defs.hpp:80-86`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/interface_defs.hpp#L80-L86)). Help needs two more:

```cpp
// libngui/libngui/interface_defs.hpp, namespace keys
inline constexpr std::int32_t f1_key_code = 0x3a;    ///< F1
inline constexpr std::int32_t help_key_code = 0x75;  ///< Help (USB HID "Keyboard Help")
```

F1's value follows from F10's (`0x43`, [`interface_defs.hpp:84`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/interface_defs.hpp#L84)): the function keys F1 to F10 are consecutive usage ids.
The value of the Help key is taken from the HID usage tables *(not verified)*.

### 6.3 Content coordinates in filters

"What's this?" mode must find the view under a click inside a filter, before the click reaches a view. In a filter the
point in `"where"` has not yet been converted: `Window::on_mouse()` calls the private `Window::to_content()` after the
filters have run ([`window.cpp:1820-1828`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/window.cpp#L1820-L1828), [`window.cpp:3816-3824`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/window.cpp#L3816-L3824)), and with NewGUI's own window frame the content area
does not start at the surface's origin. A small public function closes the gap:

```cpp
// libngui/libngui/window.hpp
/// \a point of a mouse message as it reaches the window's filters, in the
/// coordinates of the content area (those of find_view(gfx::Point)).
/// \param point The message's "where", before the window converted it.
/// \return The point in content-area coordinates.
[[nodiscard]] gfx::Point content_point(gfx::Point point) const;
```

Without this addition the filter could use `Window::last_mouse_moved_view()` ([`window.hpp:278-281`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/window.hpp#L278-L281)), the view the mouse
last moved over. That works without a core change but is wrong for a click that was not preceded by a movement over the
clicked view, for example after the window was raised by keyboard.

### 6.4 Accessibility roles

`AccessibleRole` has no role for a document, a heading, a paragraph or a link ([`accessibility/accessibility.hpp:54-99`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/accessibility/accessibility.hpp#L54-L99)).
The `DocumentView` needs them to expose a page's structure (R8):

```cpp
// libngui/libngui/accessibility/accessibility.hpp, enum class AccessibleRole
document,   ///< A page of formatted text to read (DocumentView).
heading,    ///< A heading; its level in AccessibleInfo::level.
paragraph,  ///< A paragraph of text.
link,       ///< A link; its action is "click".
```

The AccessKit bridge maps them to AccessKit's roles of the same meaning *(not verified)*.

### 6.5 Opening external links

NewGUI has no function that opens a URL in the user's browser (no match for `open_url` or similar in the public headers
at `f466a2d`). External links in help need one:

```cpp
// libngui/libngui/application.hpp
/// Opens \a url with the system's handler, usually the browser (NewGUI; no
/// Haiku counterpart). Only "https", "http" and "mailto" are accepted.
/// \param url The URL, UTF-8.
/// \return Nothing on success; ErrorCode::invalid_argument for another scheme,
/// ErrorCode::not_supported if the platform cannot open URLs.
static std::expected<void, Error> open_url(std::string_view url);
```

The SDL3 platform implements it with `SDL_OpenURL()` *(not verified)*; the headless platform records the request so that
tests can check it.

### 6.6 Names for menu items (later)

F1 on a highlighted menu item needs the item to have a name: a `MenuItem` has a label, which is translated, and no name
([`widgets/menu_item.hpp:42-60`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/widgets/menu_item.hpp#L42-L60)). While menus are open, the window gives keys to the menu tracking first
([`window.cpp:3293-3297`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/window.cpp#L3293-L3297)); a common filter sees F1 earlier, but it cannot tell which item is highlighted, because the
tracking is private (`widgets::details`). Both are needed only for help on menu items, which comes in a later phase
([section 20](#20-implementation-phases)): `MenuItem` would implement `Addressable` with a name of its own, and the
window would report the highlighted item, as `ItemContainer` does for rows and tabs ([section
6.1.9](#619-items-inside-views)).

### 6.7 Summary of the core changes

| Change | Files | Size *(estimate)* | Needed from phase |
|---|---|---|---|
| `Addressable`, `Address`, `address_of()`, `resolve_address()`, `name_path()`; `View` implements `Addressable` | new `addressable.hpp/.cpp`, [`view.hpp`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/view.hpp)[`/.cpp`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/view.cpp) | 400 lines plus tests and a fuzz target for `Address::parse()` | 1 |
| `path_specifier` in scripting | [`message.hpp`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/message.hpp), [`view.cpp`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/view.cpp), [`window.cpp`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/window.cpp), `ngui_hey` | 150 lines | 1 |
| Test kit and lint on addresses, `duplicate_sibling_name` | [`test/driver.cpp`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/test/driver.cpp), [`test/lint.hpp`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/test/lint.hpp)[`/.cpp`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/test/lint.cpp) | 100 lines | 1 |
| `keys::f1_key_code`, `keys::help_key_code` | [`interface_defs.hpp`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/interface_defs.hpp) | 2 lines | 4 |
| `Window::content_point()` | [`window.hpp`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/window.hpp)[`/.cpp`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/window.cpp) | 15 lines | 4 |
| Accessibility roles `document`, `heading`, `paragraph`, `link` | [`accessibility.hpp`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/accessibility/accessibility.hpp), AccessKit bridge | 30 lines | 2 |
| `Application::open_url()` | [`application.hpp`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/application.hpp)[`/.cpp`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/application.cpp), platforms | 80 lines | 4 |
| Items inside views: `ItemContainer`; `ListItem` with a name and `Addressable`; `ListView` and `TabView` implement it | new `item_container.hpp`, [`widgets/list_item.hpp`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/widgets/list_item.hpp)[`/.cpp`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/widgets/list_item.cpp), [`widgets/list_view.hpp`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/widgets/list_view.hpp)[`/.cpp`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/widgets/list_view.cpp), [`widgets/tab_view.hpp`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/widgets/tab_view.hpp)[`/.cpp`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/widgets/tab_view.cpp) | 200 lines | 5 |
| Names for menu items, highlighted item | [`widgets/menu_item.hpp`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/widgets/menu_item.hpp), [`window.hpp`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/window.hpp) | 100 lines | 6 |

## 7. Authoring help

### 7.1 Source tree

Help for one help domain lives in one directory: a manifest, and one subdirectory per language with a contents file, the
topics and their images.

```
help/
  help.manifest            # the help set's description, language-independent
  en/                      # the source language
    toc.md                 # contents of the English help
    tags.md                # tags and their groups (optional)
    index.md               # topic "index"
    printing/
      print-dialog.md      # topic "printing.print-dialog"
      copies.md            # topic "printing.copies"
    images/
      print-dialog.svg
      print-dialog.png
  de/
    toc.md
    tags.md
    index.md
    printing/
      print-dialog.md
      copies.md
    images/
      print-dialog.png     # a German screenshot; missing images come from en/
```

A **help domain** is the help of one application or one plugin; its name is the package's file name
(`example.nguihelp`). A topic's id is unique in its domain and the same in every language.

### 7.2 The manifest

`help.manifest` uses the syntax of a topic's front matter ([section 7.3](#73-topic-files)) without the `---` lines:

```yaml
domain: example
source_language: en
languages: [en, de]
version: 3
default_topic: index
mount: none
all_when_untagged: [platform]
```

| Key | Required | Meaning |
|---|---|---|
| `domain` | yes | The domain's name: `[a-z0-9][a-z0-9_-]*`, at most 64 bytes. |
| `source_language` | yes | The language the help is written in, in gettext's form (`en`, `de`, `pt_BR`). Its topics define which topics exist. |
| `languages` | yes | All languages to compile; must contain `source_language`. |
| `version` | yes | A positive integer the authors raise when the content changes in a way a translation must follow. Stored in the package; the compiler warns when a translation's `toc.md` names an older version in its own `version` key. |
| `default_topic` | no | The topic shown when no context entry matches; default `index`. |
| `mount` | no | Where this domain's contents appear when it is merged into another help set: `none` (top level, the default), or `<domain>:<topic-id>` to attach it below that topic's entry ([section 12.7](#127-merging)). |
| `all_when_untagged` | no | Tag groups in which a topic without any of the group's tags is not restricted by a filter on the group ([section 7.10](#710-tags)). |

### 7.3 Topic files

A topic is a Markdown file with a front matter:

```markdown
---
id: printing.copies
title: Number of copies
keywords: [copies, collate, printing > number of copies]
tags: [users]
context:
  - print_dialog/copies
  - print_dialog/collate #collate
summary: Sets how many copies are printed and whether they are collated.
---

# Number of copies

Enter how many copies of the document the printer makes. The highest
number is 999.

## Collate {#collate}

With **Collate** on, each copy is printed completely before the next
one starts. Turn it off to get all copies of page 1 first.

> [!TIP]
> To print a single page several times, choose that page under
> [Page range](printing.page-range) first.
```

| Key | Default | Meaning |
|---|---|---|
| `id` | from the path: `printing/copies.md` → `printing.copies` | The topic id: `[a-z0-9][a-z0-9_-]*` steps joined by `.`, at most 128 bytes. |
| `title` | the text of the first level-1 heading | The title in the contents, search results, the window's title bar and the history. |
| `keywords` | none | Index entries ([section 7.9](#79-keywords-and-the-index)). |
| `tags` | none | Tag ids declared in `tags.md` ([section 7.10](#710-tags)); the same in every language. |
| `context` | none | Context selectors with an optional anchor ([section 7.5](#75-context-selectors)). |
| `summary` | the first paragraph | One or two sentences; shown in search results and in popups when the context entry has no anchor. |
| `toc` | `true` | `false` for topics that are reached only by links or context (for example popup-only topics); the compiler then does not warn that the topic is missing from `toc.md`. |
| `search` | `true` | `false` keeps the topic out of the full-text search. |

**Front matter grammar.** The compiler reads the front matter with a parser of its own, not with a YAML library; it
accepts this subset and nothing else:

```ebnf
front-matter = "---" , NL , { entry } , "---" , NL ;
entry        = key , ":" , ( SP , value , NL | NL , block-list ) ;
key          = lower , { lower | digit | "_" } ;
value        = scalar | inline-list ;
inline-list  = "[" , [ scalar , { "," , SP , scalar } ] , "]" ;
block-list   = item , { item } ;
item         = SP , SP , "-" , SP , scalar , NL ;
scalar       = plain | quoted ;
plain        = ? characters except NL, not starting with SP, '"', '[' or '-'; in an inline list also without ',' and ']' ? ;
quoted       = '"' , { ? any character except '"', '\' and NL ? | "\" , ( '"' | "\" ) } , '"' ;
```

Unknown keys are an error, so that a misspelled key does not disappear silently. Booleans are `true` and `false`.

### 7.4 The Markdown dialect

The compiler parses topics with md4c and these flags:

```cpp
constexpr unsigned md_flags = MD_FLAG_TABLES | MD_FLAG_STRIKETHROUGH | MD_FLAG_ADMONITIONS |
                              MD_FLAG_PERMISSIVEURLAUTOLINKS | MD_FLAG_NOHTML |
                              MD_FLAG_NOINDENTEDCODEBLOCKS;
```

All of them exist in md4c 0.6.0, the version of the vcpkg port *(verified, [`md4c.h`](https://github.com/mity/md4c/blob/v0.6.0/src/md4c.h) of tag v0.6.0)*. Raw HTML is
switched off, so `<b>` stays literal text; the compiler warns about text that looks like an HTML tag. Indented code
blocks are switched off because an indented paragraph in a list would otherwise become code by accident; code blocks are
fenced.

| Element | Markdown | md4c | Node in the package ([section 10](#10-the-document-model)) |
|---|---|---|---|
| Heading, levels 1 to 4 | `#` … `####` | `MD_BLOCK_H` | `heading` (levels 5 and 6 are an error) |
| Paragraph | text | `MD_BLOCK_P` | `paragraph` |
| Lists | `-`, `1.` | `MD_BLOCK_UL`, `MD_BLOCK_OL`, `MD_BLOCK_LI` | `bullet_list`, `ordered_list`, `list_item` |
| Block quote | `>` | `MD_BLOCK_QUOTE` | `quote` |
| Admonition | `> [!NOTE]`, `[!TIP]`, `[!IMPORTANT]`, `[!WARNING]`, `[!CAUTION]` | `MD_BLOCK_ADMONITION` with type `note`, `tip`, `important`, `warning`, `caution` *(types verified in md4c 0.6.0; the exact syntax not verified)* | `admonition` |
| Code block | fenced with ```` ``` ```` | `MD_BLOCK_CODE` | `code_block` (no highlighting in version 1) |
| Table | GitHub tables | `MD_BLOCK_TABLE` … `MD_BLOCK_TD` | `table`, `table_row`, `table_cell` with alignment |
| Rule | `---` | `MD_BLOCK_HR` | `rule` |
| Emphasis, strong, strikethrough | `*a*`, `**a**`, `~~a~~` | `MD_SPAN_EM`, `MD_SPAN_STRONG`, `MD_SPAN_DEL` | `emphasis`, `strong`, `strikethrough` |
| Code span | `` `a` `` | `MD_SPAN_CODE` | `code` |
| Link | `[text](../target)` | `MD_SPAN_A` | `link` ([section 7.6](#76-links)) |
| Image | `![alt](../path)` | `MD_SPAN_IMG` | `image` ([section 7.7](#77-images)) |
| Line break | two spaces or `\` at the end of a line | `MD_TEXT_BR` | `line_break` |

Not supported, each reported as an error where md4c recognizes it: raw HTML blocks, LaTeX math, wiki links, task lists,
footnotes, underline, superscript, subscript and spoilers.

**Anchors.** Every heading gets an anchor. An explicit one is written at the end of the heading, `## Collate
{#collate}`; the compiler removes it from the text. Without one, the compiler derives a slug: the heading's text,
case-folded ([section 11.3](#113-normalization)), every run of characters other than letters and digits replaced by one
`-`, without `-` at the start and end; a second heading with the same slug gets `-2`, `-3` …. Only explicit anchors are
stable: a slug changes when the heading is reworded. The generated header therefore contains only explicit anchors
([section 8.4](#84-the-generated-header)), and context entries should use only explicit anchors (warning H306
otherwise).

### 7.5 Context selectors

A topic's `context` list says for which parts of the user interface it is the help. Each entry is a selector over view
names, optionally followed by an anchor:

```ebnf
context-entry = selector , [ SP , "#" , anchor ] ;
selector      = name , { "/" , name } ;   (* names as in addresses, 6.1.4, without "[k]" and "[i]" *)
anchor        = ? an anchor of this topic ? ;
```

**Meaning.** Take the names from a window's top view down to an element, `n₀ … nₖ` (`name_path()`, [section
6.1.5](#615-the-addressable-interface)); unnamed views give empty names. The **named chain** of level `j` is the
sequence of the non-empty names among `n₀ … nⱼ`. A selector `s₁/…/sₘ` **matches level `j`** if `nⱼ` is not empty, `nⱼ =
sₘ`, and `s₁ … sₘ` is a suffix of the named chain of level `j`. Unnamed views are skipped, so a selector survives a
layout that wraps a control in a new unnamed group view.

**Resolution** for an element at level `k`:

1. For `j = k, k − 1, …, 0`: collect all entries whose selector matches level `j`. If there are any, take the one with
   the most names; that is the result.
2. If no level matches: the help set's default topic.

Two different selectors of the same length cannot both match the same level, since both would be suffixes of the same
chain of that length; within one package the same selector twice is an error (H302). Across the packages of a help set,
the same selector in two packages is resolved in favor of the earlier package and reported as a diagnostic of the help
set ([section 12.7](#127-merging)).

**Example.** The view tree of a print dialog and the entries of three topics:

```
print_dialog                 (top view)
  [0] (unnamed GroupView)
    copies                   (TextField)
      _input_                (TextInput inside the text field)
    collate                  (CheckBox)
  buttons
    print                    (Button)
    help                     (Button)
```

```yaml
# printing/print-dialog.md
context:
  - print_dialog
# printing/copies.md
context:
  - print_dialog/copies
  - print_dialog/collate #collate
# reference/buttons.md
context:
  - buttons/print
```

| Focused element | Names `n₀ … nₖ` | Result |
|---|---|---|
| `_input_` in `copies` | `print_dialog`, `""`, `copies`, `_input_` | level 3 (`_input_`) has no entry; level 2 matches `print_dialog/copies` → `printing.copies` |
| `collate` | `print_dialog`, `""`, `collate` | `print_dialog/collate` → `printing.copies#collate` |
| `print` | `print_dialog`, `buttons`, `print` | `buttons/print` matches (a suffix of `print_dialog/buttons/print`) → `reference.buttons` |
| `help` | `print_dialog`, `buttons`, `help` | levels 2 and 1 have no entry; level 0 matches `print_dialog` → `printing.print-dialog` |

The selector `buttons/print` matches in every window whose `print` button sits in a view named `buttons`; a selector
with more names is more specific and wins where both match.

**Items.** Named items inside views, such as rows of a list or tabs, are one level more ([section
6.1.9](#619-items-inside-views)). If the list `printer_list` has a row named `laser`, F1 on that row forms the names
`…`, `printer_list`, `laser`; the selector `printer_list/laser` matches it, and for a row without a name the entry of
`printer_list` applies.

**Popup content.** F1 opens the entry's topic in the help window, scrolled to the anchor. "What's this?" shows a popup:
for an entry with an anchor, the section of that anchor (its heading and the blocks up to the next heading of the same
or a higher level); without an anchor, the topic's summary. Each popup ends with a link "More…" that opens the topic in
the help window.

**Rules the compiler checks:** selector syntax (H301), duplicates within the package (H302), anchors that do not exist
(H303), names reserved for generated names under option A of [D-1](#21-open-decisions) (H304), slugs instead of explicit anchors (H306,
warning). Whether a selector matches any view at all can only be checked with the running application; [section
17.3](#173-context-coverage) does that in a test.

### 7.6 Links

| Target | Example | Meaning |
|---|---|---|
| Topic | `[Copies](../printing.copies)` | A topic of the same domain |
| Topic and anchor | `[Collate](../printing.copies#collate)` | A section of it |
| Anchor | `[Collate](#collate)` | A section of the same topic |
| File | `[Copies](../copies.md#collate)` | A topic by its source file, relative to the linking file; the compiler turns it into the topic id |
| Other domain | `[Export](../exporter:export.formats)` | A topic of another help domain, for example a plugin's |
| External | `<https://example.org/manual>`, `mailto:` | Opened with `Application::open_url()` ([section 6.5](#65-opening-external-links)) |
| Action | `[Open the print dialog](../action:print)` | Asks the application to do something it registered under that name ([section 13.8](#138-actions)) |

The compiler resolves every link within the domain and reports targets that do not exist (H201, H202). Links to other
domains are checked when the help set is loaded, since the other package is not known at build time; a link whose target
is missing at run time is drawn as plain text. Other schemes than `https`, `http`, `mailto` and `action` are an error
(H203).

### 7.7 Images

`![Print dialog](../images/print-dialog.svg)` places an image. An image alone in a paragraph is a block image, centered;
one inside text is an inline image on the text's baseline. The path is relative to the topic file; the compiler looks in
the topic's language directory first and then in the source language's, so screenshots can be translated and diagrams
shared.

- **SVG** is stored as it is and drawn by the application's vector icon renderer at the current scale.
- **PNG** is decoded by the compiler and stored as QOI, the "Quite OK Image Format"
  ([phoboslab/qoi](https://github.com/phoboslab/qoi), the reference implementation). The alternative is SVG only
  ([D-6](#21-open-decisions)). Why QOI:
  - **PNG cannot be read at run time without inflate**, and NewGUI has none: its own PNG writer stores image data
    uncompressed so that it stays "Deterministic and without dependencies" ([`gfx/private/png_writer.hpp:15-19`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/gfx/private/png_writer.hpp#L15-L19)). Linking
    zlib only for help images would break requirement C4 ([section
    4.3](#43-package-container-requirements-and-established-formats)).
  - **Raw pixels are too large:** 4 bytes per pixel, 3.8 MB for one screenshot of 1200 × 800 pixels, in every language.
  - **QOI is lossless with alpha, its compression is close to PNG's and its format is final.** Its authors describe the
    compression as "roughly comparable to PNG", usually a little worse than libpng, and state that the format has been
    finalized *(verified, README of phoboslab/qoi)*.
  - **Its decoder is tiny and easy to check:** one pass over the data with a table of 64 recent colors; `qoi_decode()`
    in the reference implementation is about 100 lines ([`qoi.h:488-590`](https://github.com/phoboslab/qoi/blob/ffb2d2cb74a1de60819b21b939f7209aa53e91c1/qoi.h#L488-L590)), the whole file with the specification 649
    lines, MIT-licensed *(verified)*. The repository also carries a fuzz harness, `qoifuzz.c`.
- **Ported, not linked.** The decoder (in `libngui_helpcore`) and the encoder (in `ngui-helpc`) are taken from [`qoi.h`](https://github.com/phoboslab/qoi/blob/ffb2d2cb74a1de60819b21b939f7209aa53e91c1/qoi.h)
  into NewGUI files as a port, the way code from Haiku and X11 is taken over ([`CONVENTION.md` N4](https://github.com/dirkjink/NewGUI/blob/main/CONVENTION.md#n4-file-headers)): the original MIT
  notice stays, the file header names the source and the commit, and the algorithm is kept. Only the interface is
  adapted to NewGUI's API rules ([`CONVENTION.md` N2](https://github.com/dirkjink/NewGUI/blob/main/CONVENTION.md#n2-api-rules)): `std::span<const std::byte>` instead of pointer and `int` size,
  `std::expected` with a reason instead of a null pointer, `std::vector` instead of `malloc()`, and no file functions
  ([`qoi.h`](https://github.com/phoboslab/qoi/blob/ffb2d2cb74a1de60819b21b939f7209aa53e91c1/qoi.h) can switch off its `stdio` part and replace `malloc()` by macros, [`qoi.h:52-55`](https://github.com/phoboslab/qoi/blob/ffb2d2cb74a1de60819b21b939f7209aa53e91c1/qoi.h#L52-L55)[`,305-306`](https://github.com/phoboslab/qoi/blob/ffb2d2cb74a1de60819b21b939f7209aa53e91c1/qoi.h#L305-L306), but its C interface
  would remain). Keeping [`qoi.h`](https://github.com/phoboslab/qoi/blob/ffb2d2cb74a1de60819b21b939f7209aa53e91c1/qoi.h) unchanged would mean the vcpkg port `qoi` (MIT, version 2026-09-27 *(verified, vcpkg
  registry)*), one more shipped dependency for about a hundred lines. NewGUI's port gets its own fuzz target ([section
  16.2](#162-parsers-and-their-fuzz-targets)) and a limit of 16 megapixels instead of the reference's 400 million
  ([`qoi.h:332`](https://github.com/phoboslab/qoi/blob/ffb2d2cb74a1de60819b21b939f7209aa53e91c1/qoi.h#L332)).
- Images are drawn at their intrinsic size times the window's scale and shrink to the available width, never grow. PNG
  images are taken to be drawn for scale 1; a file `name@2x.png` beside `name.png` is used at scale 1.5 and above.
- The alt text is required (warning H401 if it is empty): it is what screen readers read (R8) and what the search
  indexes.

### 7.8 The contents file

`toc.md` of each language holds the contents as a nested list:

```markdown
---
title: Example Help
version: 3
---

- [Welcome](index)
- Printing
  - [The print dialog](printing.print-dialog)
  - [Number of copies](printing.copies)
  - [Page range](printing.page-range)
- [Keyboard shortcuts](reference.shortcuts)
```

An item with a link stands for a topic (the link text is the entry's title in the contents; empty link text takes the
topic's title). An item without a link is a group. Nesting is up to 8 levels. A topic may appear more than once; the
help window selects its first entry when it shows the topic. Topics with `toc: true` that appear nowhere cause warning
H105. The front matter takes `title`, the help set's title shown in the help window's title bar, and `version` ([section
7.2](#72-the-manifest)).

### 7.9 Keywords and the index

The front matter's `keywords` become index entries. An entry may have one sub-entry, separated by ` > `: `printing >
number of copies` appears as "number of copies" below "printing". Equal entries from several topics become one entry
with several targets, and selecting it shows a list of the topics, as JavaHelp's index does. An entry's target is the
topic, or the anchor of the section in which an explicit `{#anchor}` of the same name exists.

**Order.** The index is sorted in the order of the package's language, not by bytes. Case-folded UTF-8 bytes would put
*Ärger* after *Zylinder*, because `ä` starts with the byte `0xC3`; German sorts `ä` with `a` (DIN 5007-1), Swedish puts
`å`, `ä` and `ö` after `z`. JavaHelp sorts its index with the locale's collator ([section
2.1](#21-compared-with-the-source-code-of-javahelp-2005)). NewGUI has neither collation nor ICU, so the compiler
computes a sort key for every entry and stores it, and the run time only compares bytes ([D-16](#21-open-decisions)). A
key has three levels:

1. **Letters:** the text in NFC, each letter first checked against the language's tailoring, then case-folded and
   decomposed with its combining marks removed (utf8proc with `UTF8PROC_CASEFOLD` and `UTF8PROC_STRIPMARK`,
   [`utf8proc.h:191`](https://github.com/JuliaStrings/utf8proc/blob/v2.12.0/utf8proc.h#L191)[`,211`](https://github.com/JuliaStrings/utf8proc/blob/v2.12.0/utf8proc.h#L211) at v2.12.0). Every code point becomes a 32-bit weight, its value times 16, big-endian. A
   tailoring gives a language's own letters a weight just after a base letter: Swedish and Finnish `å`, `ä`, `ö` after
   `z`; Danish and Norwegian `æ`, `ø`, `å` after `z`; Spanish `ñ` after `n`. The factor 16 leaves room for 15 such
   letters after each base letter.
2. **Accents:** the case-folded text with its marks, so that *Bar* comes before *Bär*.
3. **Case:** the text as written, so that the order is total and the same on every build.

The levels are joined by four zero bytes, which are lower than every weight, so comparing two keys byte by byte compares
them level by level. A sub-entry's key is its main entry's key, the bytes `00 00 00 01` and its own key; sub-entries
therefore follow their main entry. Languages without a tailoring get the root order, which is right for their base
letters and may be wrong for letters of their own. Keys are bytes, not text: the run time does not compute them, and the
index field finds an entry by comparing the typed text, case-folded, with the start of each entry's folded text, in
index order ([section 13.3](#133-helpwindow)).

### 7.10 Tags

Keywords ([section 7.9](#79-keywords-and-the-index)) are words by which users find a topic. Tags are categories by which
topics are selected: whom a topic is for, which platform it applies to, what kind of text it is. With tags a search can
be narrowed without guessing words ("only topics for administrators"), and a list of topics can be made without any
words ("all reference topics"). Users do that in the help window ([section 13.3](#133-helpwindow)), applications through
the API ([section 12.5](#125-help-sets)). JavaHelp has no counterpart.

| | Keywords | Tags |
|---|---|---|
| What they are | words, written freely, translated | ids from a declared vocabulary, with translated labels |
| A spelling mistake | goes unnoticed | is an error of the compiler (H7xx) |
| In the keyword index | yes | no |
| In the search | words of their own field, weight 4.0 ([section 11.6](#116-ranking)) | a filter only, no part of the score ([section 11.5](#115-queries)) |
| Found by typing | yes | no; if a tag's label is also a good search word, make it a keyword too |
| In code | – | constants in the generated header ([section 8.4](#84-the-generated-header)) |

**Declaring tags.** `tags.md` in a language directory declares the tags as a list of two levels, groups and their tags.
Each has an id in the anchor syntax of headings (`{#id}`, [section 7.4](#74-the-markdown-dialect)):

```markdown
- Audience {#audience}
  - Users {#users}
  - Administrators {#admin}
- Platform {#platform}
  - Windows {#windows}
  - Linux {#linux}
  - macOS {#macos}
- Kind of topic {#kind}
  - Tutorial {#tutorial}
  - Reference {#reference}
```

- The file is optional; without it the domain has no tags.
- Ids are `[a-z0-9][a-z0-9_-]*`, at most 64 bytes. Group ids are unique among the groups. Tag ids are unique among all
  tags of the domain, so that a topic names a tag without its group.
- Every tag belongs to exactly one group, and every group has at least one tag. The groups decide how a filter combines
  tags: alternatives within a group, all groups together ([section 11.5](#115-queries)).
- The source language's file defines the groups, the tags and their order. A translation's file has the same ids in the
  same order, with translated text (H503). A translation without the file is treated like a missing topic: an error, or
  with `--allow-missing` a warning and the source language's labels.

**Assigning tags.** A topic lists tag ids in the front matter key `tags` ([section 7.3](#73-topic-files)). It may have
several tags of one group (`tags: [windows, linux]`) and none of another. A topic's tags are the same in every language
(H503).

**Topics without a tag of a group.** What a filter on a group does with a topic that has none of the group's tags
depends on the group:

- By default the topic does not pass. Filtering *Kind of topic* for *Reference* shows the reference topics, not
  everything that is not marked as a tutorial.
- In a group listed in the manifest key `all_when_untagged` ([section 7.2](#72-the-manifest)), such a topic applies to
  all of the group's tags. Filtering *Platform* for *Linux* then shows the topics tagged for Linux and the topics that
  are the same on every platform; it hides only topics tagged for other platforms. Platform-like groups need this;
  otherwise every general topic would have to carry every platform.

**Across packages.** A plugin's help declares its own tags. Groups and tags with the same id in the packages of a help
set are one ([section 12.7](#127-merging)): a plugin whose topics should appear under the application's *Administrators*
declares a tag `admin` in a group `audience` itself. The compiler sees one domain at a time and does not check the
application's vocabulary.

## 8. The help compiler `ngui-helpc`

### 8.1 Pipeline

`ngui-helpc` turns a help source tree into one package per language and, once, the header of topic references:

1. Read and check `help.manifest`.
2. For each language: read `toc.md`, `tags.md` if present, and every other `*.md` below the language directory; read
   each front matter; normalize the text to NFC ([section 11.3](#113-normalization)).
3. Parse each topic with md4c into the document model; strip explicit anchors from headings; derive slugs.
4. Resolve links and images; convert PNG to QOI; check alt texts.
5. Compare the language with the source language: every topic of the source language must exist (otherwise H501, an
   error, or a warning with `--allow-missing`, in which case the help set falls back to the source language's topic at
   run time, [section 15](#15-languages)); topics the source language does not have are an error (H502); context
   selectors, explicit anchors, tags and the declarations of `tags.md` must be the same (H503).
6. Build the contents, the keyword index, the tag tables, the context map and the search index ([section
   11.4](#114-the-index)).
7. Write the package with all strings in one pool, sorted where the format requires it ([section
   9](#9-the-package-format-nguihelp)).
8. From the source language, write the header of topic references, explicit anchors and tags ([section
   8.4](#84-the-generated-header)).
9. Write a depfile listing every file read, so that the build reruns the compiler when any of them changes.

### 8.2 Diagnostics

Messages follow the compiler convention `file:line:column: severity code: text`, so IDEs link to the place:

```
help/en/printing/copies.md:12:14: error H201: link to unknown topic 'printing.copy'
help/en/printing/copies.md:4:5: warning H306: context entry uses the slug 'collate-pages'; give the heading an explicit anchor
help/de/toc.md:7:3: error H501: topic 'printing.page-range' of the source language is missing in 'de'
```

| Range | Subject | Examples |
|---|---|---|
| H0xx | Manifest | missing key, unknown key, invalid domain name |
| H1xx | Sources | front matter syntax, duplicate topic id, unsupported Markdown element, heading level 5 or 6, topic not in the contents (warning) |
| H2xx | Links and anchors | unknown topic, unknown anchor, scheme not allowed, duplicate explicit anchor |
| H3xx | Context | selector syntax, duplicate selector, unknown anchor, reserved name, slug anchor (warning) |
| H4xx | Images | missing file, unreadable file, empty alt text (warning), too large |
| H5xx | Languages | missing topic, extra topic, differing context, anchors or tags, older content version (warning) |
| H6xx | Limits | a limit of [appendix D.3](#d3-limits) exceeded |
| H7xx | Tags | `tags.md` not a list of two levels, a missing or invalid id, a duplicate id, a group without tags, an undeclared tag in a topic, an unknown group in `all_when_untagged`, a tag that no topic has (warning) |

`--werror` turns warnings into errors; the workspace's presets use it, as they do for compiler warnings.

### 8.3 Reproducible output

The same sources give the same bytes: no time stamps, no absolute paths, every table in a defined order, all hash-free.
The help compiler's tests check it by compiling a tree twice and comparing, and by comparing the `--dump` text of a
package with a reference ([section 17.1](#171-libngui_helpcore)).

### 8.4 The generated header

Code refers to topics for Help buttons, Help menu items and "Learn more" links. The compiler writes their references as
constants, so that a misspelled id is a compile error:

```cpp
// example/help_topics.hpp
// Generated by ngui-helpc from help/ (domain "example", version 3). Do not edit.
#pragma once

#include <string_view>

#include <libngui_helpcore/topic.hpp>

namespace example::help_topics {

inline constexpr ngui_helpcore::TopicRef index{"example", "index", ""};
inline constexpr ngui_helpcore::TopicRef printing_print_dialog{"example", "printing.print-dialog", ""};
inline constexpr ngui_helpcore::TopicRef printing_copies{"example", "printing.copies", ""};
inline constexpr ngui_helpcore::TopicRef printing_copies__collate{"example", "printing.copies", "collate"};

}  // namespace example::help_topics

namespace example::help_topics::tags {

inline constexpr std::string_view users = "users";
inline constexpr std::string_view admin = "admin";
inline constexpr std::string_view windows = "windows";
inline constexpr std::string_view linux_ = "linux";
inline constexpr std::string_view macos = "macos";
inline constexpr std::string_view tutorial = "tutorial";
inline constexpr std::string_view reference = "reference";

}  // namespace example::help_topics::tags
```

Identifiers are the topic id with `.` and `-` replaced by `_`; an explicit anchor adds `__` and its name. Only explicit
anchors appear, because only they are stable ([section 7.4](#74-the-markdown-dialect)). Tag ids become constants in the
nested namespace `tags`, their identifiers made the same way. An identifier that is a C++ keyword, or one of the
lower-case macros that GCC predefines in its GNU modes (on Linux `linux` and `unix`, *verified with g++ 13 and
`-std=gnu++23`*), gets a trailing `_`. NewGUI builds without compiler extensions ([`CMakePresets.json:20`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/CMakePresets.json#L20)), but the
header is compiled with the application's options.

### 8.5 CMake integration

The program package installs, besides the program, a configuration with one function:

```cmake
# In the application's CMakeLists.txt
if(NOT TARGET ngui_helpc::ngui_helpc)
    find_package(ngui_helpc 0.1 CONFIG REQUIRED)
endif()

ngui_add_help(example_help
    SOURCE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/help
    LANGUAGES en de
    HEADER example/help_topics.hpp
    NAMESPACE example::help_topics)

target_link_libraries(example PRIVATE example_help)
```

`ngui_add_help(<target> …)` creates

- a custom command per language that runs `ngui-helpc` with a depfile and writes `help/<lang>/<domain>.nguihelp` into
  the directory of the application's executables, beside the `locale` directory of the catalogs ([ADR-049](../adr/049-translations.md)), so that the
  application finds its help when run from the build tree;
- an `INTERFACE` library `<target>` that carries the generated header in a file set of type `HEADERS` in the binary
  directory and depends on the packages, so that linking it builds them;
- install rules that put the packages into `${CMAKE_INSTALL_DATADIR}/help/<lang>/` and the header nowhere (it is private
  to the application).

The function lives in the package's own configuration, not in a shared CMake directory, because the CMake structure
guide forbids CMake helpers shared between packages ("No shared CMake helpers between packages").

### 8.6 Structure of the compiler

| Unit | Task |
|---|---|
| `manifest`, `front_matter` | the two small parsers of [sections 7.2 and 7.3](#73-topic-files), each with a fuzz target |
| `markdown` | md4c callbacks that build the document model; anchors, slugs, admonitions |
| `resolve` | links, images, cross-language checks |
| `images` | PNG to QOI (libpng), SVG size check |
| `index_builder` | contents, keywords with their sort keys and tailorings ([section 7.9](#79-keywords-and-the-index)), tags, context map, search index |
| `writer` | the package, through the same structures the reader uses ([section 9](#9-the-package-format-nguihelp)) |
| `header` | the generated header |
| `dump` | the text form of a package for tests and debugging |

The writer and the reader share the record definitions of `libngui_helpcore`, so that a change of the format cannot
reach only one side. The compiler links `libngui_helpcore` for these definitions and for the tokenizer of the search
([section 11.2](#112-tokens)): build time and run time split words identically.

**Budget:** a help tree of 200 topics compiles in less than one second on a developer machine *(budget, to be
measured)*, so that the build rerunning the compiler on every change is no burden.

## 9. The package format `.nguihelp`

### 9.1 Principles

- **One file per language and domain**, read into memory (or mapped) as a whole and never written by the application.
- **Little-endian, fixed-width fields.** Records are read with `std::memcpy` into the structures of [section
  9.3](#93-records); on a big-endian host the reader swaps them with `std::byteswap`. All supported platforms are
  little-endian; the swap exists so that the format is defined, not because a target needs it.
- **Offsets are 32 bits** and relative to the start of the file, or of the string pool for strings. A package is at most
  256 MiB ([appendix D.3](#d3-limits)).
- **Sections.** A table after the header lists the sections by a four-character id. A reader ignores sections it does
  not know; a new minor version may add sections, never change existing records. A new major version is refused.
- **Validated once, completely, when opened.** Every offset, length, index, string and order is checked before the
  package is handed out, like the `.mo` reader of [ADR-049](../adr/049-translations.md) checks every length and offset. Afterwards the accessors rely
  on these invariants and do not check again, so that the check lives in one place, which the fuzz target exercises
  ([section 16](#16-security-and-robustness)).
- **A CRC-32 per section** detects files damaged on disk. It is not a protection against deliberate changes; the
  validation is.
- **No compression** in version 1. A help set of 200 topics with screenshots is estimated at 2 to 10 MB per language
  *(estimate)*; compression is decided once real packages can be measured ([D-7](#21-open-decisions)).

### 9.2 Layout

```
offset 0      FileHeader (48 bytes)
offset 48     SectionEntry[section_count] (16 bytes each)
              sections, each starting at a multiple of 8, in any order:
                META  Meta (one record)
                STRS  the string pool: UTF-8 bytes
                TOPC  Topic[]       sorted by id
                NODE  Node[]        the documents, pre-order, one range per topic
                ANCH  Anchor[]      one range per topic, sorted by id within it
                LINK  Link[]
                IMGS  Image[]
                IMGD  image data: SVG documents and QOI images
                TOCE  TocEntry[]    pre-order
                KEYW  Keyword[]     sorted by sort key
                KEYT  KeywordTarget[]
                CTXE  ContextEntry[] sorted by last name, then by name count (descending)
                CTXN  StrRef[]      the names of the context entries
                SDIC  Term[]        sorted by the term's bytes
                SPST  Posting[]     one range per term, sorted by topic within it
                SDOC  TopicStats[]  one per topic, in the order of TOPC
                TAGG  TagGroup[]    optional; in the order of tags.md
                TAGS  Tag[]         optional; by group, in the order of tags.md
                TAGT  uint32_t[]    optional; topic indices, one range per tag, ascending
```

### 9.3 Records

The records are defined once, in a public header of `libngui_helpcore`, and used by the compiler to write and by the
reader to read. Every structure is trivially copyable, has no padding and is checked with `static_assert`.

```cpp
// libngui_helpcore/libngui_helpcore/format.hpp
#pragma once

#include <array>
#include <cstdint>
#include <type_traits>

namespace ngui_helpcore::format {

/// The first bytes of every package.
inline constexpr std::array<char, 8> magic = {'N', 'G', 'U', 'I', 'H', 'E', 'L', 'P'};
inline constexpr std::uint16_t major_version = 1;
inline constexpr std::uint16_t minor_version = 0;
/// "No index" in every 32-bit index field.
inline constexpr std::uint32_t none = 0xffff'ffffU;

/// A section id from four characters, as four_char_code() does for messages.
constexpr std::uint32_t section_id(const char (&id)[5]) {
  return (static_cast<std::uint32_t>(static_cast<unsigned char>(id[0])) << 24U) |
         (static_cast<std::uint32_t>(static_cast<unsigned char>(id[1])) << 16U) |
         (static_cast<std::uint32_t>(static_cast<unsigned char>(id[2])) << 8U) |
         static_cast<std::uint32_t>(static_cast<unsigned char>(id[3]));
}

/// A string in the pool (section STRS): UTF-8, not terminated.
struct StrRef {
  std::uint32_t offset;  ///< From the start of the pool.
  std::uint32_t length;  ///< In bytes.
};

struct FileHeader {
  std::array<char, 8> magic;
  std::uint16_t major;
  std::uint16_t minor;
  std::uint32_t section_count;
  std::uint64_t file_size;       ///< Must equal the file's size.
  std::uint32_t section_table;   ///< Offset of the SectionEntry array.
  std::array<std::uint32_t, 5> reserved;  ///< Zero.
};

struct SectionEntry {
  std::uint32_t id;      ///< section_id("META") …
  std::uint32_t offset;  ///< A multiple of 8.
  std::uint32_t size;    ///< In bytes; a multiple of the record size.
  std::uint32_t crc32;   ///< CRC-32 (the polynomial of zlib) of the bytes.
};

struct Meta {
  StrRef domain;
  StrRef language;         ///< Of this package, gettext form.
  StrRef source_language;
  StrRef title;            ///< From toc.md.
  std::uint32_t content_version;
  std::uint32_t default_topic;  ///< Index into TOPC.
  StrRef mount_domain;     ///< Empty: top level.
  StrRef mount_topic;
  std::uint32_t flags;     ///< Bit 0: compiled with --allow-missing.
  std::uint32_t collation_version;  ///< Of KEYW's sort keys (concept 7.9); 1.
};

enum class TopicFlag : std::uint32_t { in_toc = 1U << 0U, searchable = 1U << 1U };

struct Topic {
  StrRef id;
  StrRef title;
  StrRef summary;
  std::uint32_t first_node;   ///< Its document root in NODE.
  std::uint32_t node_count;
  std::uint32_t first_anchor;
  std::uint32_t anchor_count;
  std::uint32_t flags;        ///< TopicFlag bits.
  std::uint32_t reserved;
};

enum class NodeKind : std::uint8_t {
  document = 1,     // blocks
  heading,          // param: level 1..4; a: index into ANCH
  paragraph,
  bullet_list,
  ordered_list,     // a: number of the first item
  list_item,
  quote,
  admonition,       // param: AdmonitionKind
  code_block,       // a, b: the info string (StrRef)
  table,            // param: number of columns
  table_row,        // flags bit 0: header row
  table_cell,       // param: CellAlignment
  rule,
  text = 32,        // inlines; a, b: the text (StrRef)
  emphasis,
  strong,
  strikethrough,
  code,
  link,             // a: index into LINK
  image,            // a: index into IMGS; children: the alt text
  line_break,
  soft_break,
};

enum class AdmonitionKind : std::uint16_t { note = 1, tip, important, warning, caution };
enum class CellAlignment : std::uint16_t { left = 1, center, right };

struct Node {
  NodeKind kind;
  std::uint8_t flags;
  std::uint16_t param;
  std::uint32_t subtree;  ///< Number of nodes below it, which follow it.
  std::uint32_t a;
  std::uint32_t b;
};

struct Anchor {
  StrRef id;
  std::uint32_t node;   ///< The heading's node, within the topic's range.
  std::uint32_t flags;  ///< Bit 0: explicit ({#id}), not a slug.
};

enum class LinkKind : std::uint8_t { topic = 1, other_domain, external, action };

struct Link {
  LinkKind kind;
  std::array<std::uint8_t, 3> reserved;
  std::uint32_t topic;   ///< kind topic: index into TOPC.
  std::uint32_t anchor;  ///< kind topic: index into ANCH, or none.
  std::uint32_t reserved2;
  StrRef domain;         ///< kind other_domain.
  StrRef topic_id;       ///< kind other_domain.
  StrRef anchor_id;      ///< kind other_domain.
  StrRef target;         ///< kind external: the URL; kind action: its name.
};

enum class ImageFormat : std::uint8_t { svg = 1, qoi };

struct Image {
  ImageFormat format;
  std::array<std::uint8_t, 3> reserved;
  std::uint32_t width;          ///< In logical pixels; 0 for SVG: ask the renderer.
  std::uint32_t height;
  std::uint32_t data;           ///< Offset in IMGD.
  std::uint32_t data_size;
  std::uint32_t data_2x;        ///< The @2x variant for QOI; none if there is none.
  std::uint32_t data_2x_size;
  std::uint32_t reserved2;
};

struct TocEntry {
  StrRef title;
  std::uint32_t topic;    ///< Index into TOPC; none for a group.
  std::uint32_t anchor;   ///< Index into ANCH or none.
  std::uint32_t subtree;  ///< Number of entries below it, which follow it.
  std::uint32_t reserved;
};

struct Keyword {
  StrRef text;            ///< As written.
  StrRef folded;          ///< Case-folded; what the index field compares.
  StrRef sort_key;        ///< Bytes, not text (concept 7.9); the order of KEYW.
  std::uint32_t parent;   ///< The main entry of a sub-entry, or none.
  std::uint32_t first_target;
  std::uint32_t target_count;
  std::uint32_t reserved;
};

struct KeywordTarget {
  std::uint32_t topic;
  std::uint32_t anchor;   ///< Or none.
};

struct ContextEntry {
  std::uint32_t first_name;  ///< Index into CTXN.
  std::uint16_t name_count;
  std::uint16_t reserved;
  std::uint32_t topic;
  std::uint32_t anchor;      ///< Or none.
};

struct Term {
  StrRef term;               ///< Case-folded, NFC.
  std::uint32_t first_posting;
  std::uint32_t posting_count;
};

struct Posting {
  std::uint32_t topic;
  std::uint16_t body_tf;     ///< Occurrences in the body, saturated.
  std::uint8_t title_tf;
  std::uint8_t heading_tf;
  std::uint8_t keyword_tf;
  std::uint8_t alt_tf;       ///< In alt texts of images.
  std::uint16_t section;     ///< First anchor (index within the topic) after
                             ///< which it occurs; 0xffff before the first.
};

struct TopicStats {
  std::uint32_t body_length;     ///< In tokens.
  std::uint16_t title_length;
  std::uint16_t heading_length;
  std::uint16_t keyword_length;
  std::uint16_t alt_length;
};

enum class TagGroupFlag : std::uint16_t { all_when_untagged = 1U << 0U };

struct TagGroup {
  StrRef id;
  StrRef label;               ///< In the package's language.
  std::uint32_t first_tag;    ///< Index into TAGS.
  std::uint16_t tag_count;
  std::uint16_t flags;        ///< TagGroupFlag bits.
};

struct Tag {
  StrRef id;
  StrRef label;               ///< In the package's language.
  std::uint32_t group;        ///< Index into TAGG.
  std::uint32_t first_topic;  ///< Index into TAGT, whose entries index TOPC.
  std::uint32_t topic_count;
  std::uint32_t reserved;
};

static_assert(sizeof(FileHeader) == 48 && sizeof(SectionEntry) == 16);
static_assert(sizeof(Meta) == 64 && sizeof(Topic) == 48 && sizeof(Node) == 16);
static_assert(sizeof(Anchor) == 16 && sizeof(Link) == 48 && sizeof(Image) == 32);
static_assert(sizeof(TocEntry) == 24 && sizeof(Keyword) == 40 && sizeof(KeywordTarget) == 8);
static_assert(sizeof(ContextEntry) == 16 && sizeof(Term) == 16 && sizeof(Posting) == 12);
static_assert(sizeof(TopicStats) == 12 && sizeof(TagGroup) == 24 && sizeof(Tag) == 32);
static_assert(std::is_trivially_copyable_v<Node> && std::is_trivially_copyable_v<Posting>);

}  // namespace ngui_helpcore::format
```

### 9.4 What the validation checks

When a package is opened, the reader checks, in this order, and refuses the package with `ErrorCode::bad_data` and the
first violation in the message:

1. **Header:** at least 48 bytes; magic; major version 1; `file_size` equals the size of the data; the section table and
   every section lie inside the file, start at a multiple of 8 and do not overlap; every size is a multiple of its
   record size; every required section exists exactly once; every CRC-32 matches.
2. **Strings:** every `StrRef` lies inside the pool and is valid UTF-8 (no overlong forms, no surrogates), except
   `Keyword::sort_key`, which holds bytes; `Meta::collation_version` is 1.
3. **Topics:** ids are valid topic ids and strictly sorted; each node range lies inside `NODE` and starts with a
   `document` node whose `subtree` is the range's size minus one; the anchor range lies inside `ANCH`.
4. **Documents**, node by node in pre-order with a stack: every `subtree` fits inside its parent's; the depth is at most
   32; each kind is known and may appear where it is (inline nodes only inside blocks that hold text, `list_item` only
   in lists, rows only in tables, cells only in rows and with at most `param` cells per row); `text` and `line_break`
   have no children; parameters are in range; text references are valid; `link` and `image` indices exist.
5. **Anchors:** inside the topic's range, pointing at `heading` nodes, ids strictly sorted within the topic.
6. **Links:** indices of kind `topic` exist; `other_domain` carries valid domain and topic ids; `external` targets have
   the scheme `https`, `http` or `mailto`; `action` names are valid action names.
7. **Images:** data ranges inside `IMGD`; QOI headers plausible (sizes within the limits); SVG data starts with `<`
   after optional white space. Image content is decoded later, by decoders with fuzz targets of their own.
8. **Contents, keywords, context, search:** pre-order consistency of `TOCE`; `KEYW` strictly sorted by sort key
   (compared as bytes) with valid parents, each sub-entry's key starting with its main entry's, and valid target ranges;
   `CTXE` sorted as stated with valid name ranges; `SDIC` strictly sorted with posting ranges inside `SPST` and topics
   strictly increasing within a range; one `TopicStats` per topic.
9. **Tags**, if present: `TAGG`, `TAGS` and `TAGT` exist together or not at all; ids are valid and unique among the
   groups and among the tags; the groups' tag ranges cover `TAGS` in order without gaps, every group has at least one
   tag, and each tag's `group` is the group whose range holds it; each tag's topic range lies inside `TAGT`, with topics
   strictly increasing and inside `TOPC`; only known flags are set.

Opening is linear in the size of the package. A package that passes is handed out as an immutable object; everything
after that is a read without a check.

### 9.5 Text form

`ngui-helpc --dump <package>` writes a package as stable text, one line per record, for tests and for looking into a
package:

```
package example de version 3 (format 1.0)
topic 1 printing.copies "Anzahl der Exemplare" nodes 14..33 anchors 2..2
  node 14 document +19
  node 15 heading level=1 anchor=- +1
  node 16 text "Anzahl der Exemplare"
  node 17 paragraph +1
  node 18 text "Geben Sie ein, wie viele Exemplare …"
  …
context print_dialog/copies -> printing.copies
context print_dialog/collate -> printing.copies#collate
term "exemplare" df=3 -> 1(body=2,title=1) 4(body=1) 7(body=1)
taggroup platform "Plattform" all-when-untagged
  tag linux "Linux" -> 2 5 7
```

## 10. The document model

`libngui_helpcore` exposes a topic's document as a read-only tree of lightweight handles over the package's `NODE`
records. Nothing is copied when a topic is opened; a `NodeRef` is an index and a pointer to the package.

```cpp
// libngui_helpcore/libngui_helpcore/document.hpp
#pragma once

#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include <libngui_helpcore/export.hpp>
#include <libngui_helpcore/format.hpp>
#include <libngui_helpcore/topic.hpp>

namespace ngui_helpcore {

class Package;

using NodeKind = format::NodeKind;
using AdmonitionKind = format::AdmonitionKind;
using CellAlignment = format::CellAlignment;

/// Where a link leads.
struct LinkTarget {
  format::LinkKind kind = format::LinkKind::topic;
  /// kind topic and other_domain: the topic, with its anchor if any.
  TopicRef topic;
  /// kind external: the URL; kind action: the action's name.
  std::string_view target;
};

/// An image of a document.
struct ImageData {
  format::ImageFormat format = format::ImageFormat::svg;
  std::uint32_t width = 0;   ///< Logical pixels; 0 for SVG.
  std::uint32_t height = 0;
  std::span<const std::byte> data;     ///< SVG document or QOI image.
  std::span<const std::byte> data_2x;  ///< QOI for scale 1.5 and above; may be empty.
};

/// A node of a topic's document: a block or an inline (concept section 10).
/// Valid as long as the package it comes from. Made by Package::node() and
/// by the iterators of children(), which use it.
class LIBNGUI_HELPCORE_EXPORT NodeRef {
 public:
  class Children;

  NodeRef() = default;

  [[nodiscard]] NodeKind kind() const;
  /// The nodes directly below it, in order.
  [[nodiscard]] Children children() const;
  /// kind text: the text; kind code_block: its info string; empty otherwise.
  [[nodiscard]] std::string_view text() const;
  /// kind heading: 1 to 4; 0 otherwise.
  [[nodiscard]] std::int32_t heading_level() const;
  /// kind heading: its anchor id.
  [[nodiscard]] std::string_view anchor() const;
  /// kind ordered_list: the number of its first item.
  [[nodiscard]] std::int32_t list_start() const;
  /// kind admonition.
  [[nodiscard]] AdmonitionKind admonition() const;
  /// kind table: the number of columns.
  [[nodiscard]] std::int32_t column_count() const;
  /// kind table_row: whether it is the header row.
  [[nodiscard]] bool is_header_row() const;
  /// kind table_cell.
  [[nodiscard]] CellAlignment alignment() const;
  /// kind link.
  [[nodiscard]] LinkTarget link() const;
  /// kind image.
  [[nodiscard]] ImageData image() const;
  /// The concatenated text of all text nodes below it, for alt texts,
  /// accessibility and snippets.
  [[nodiscard]] std::string plain_text() const;

  /// Its position in the package; stable while the package lives.
  [[nodiscard]] std::uint32_t index() const;
  bool operator==(const NodeRef& other) const = default;

 private:
  friend class Package;
  NodeRef(const Package* package, std::uint32_t index);
  const Package* package_ = nullptr;
  std::uint32_t index_ = 0;
};

/// The children of a node: a forward range that skips each child's subtree.
class LIBNGUI_HELPCORE_EXPORT NodeRef::Children {
 public:
  class Iterator {
   public:
    using iterator_concept = std::forward_iterator_tag;
    using value_type = NodeRef;
    using difference_type = std::ptrdiff_t;
    Iterator() = default;
    NodeRef operator*() const;
    Iterator& operator++();
    Iterator operator++(int);
    bool operator==(const Iterator& other) const = default;

   private:
    friend class Children;
    Iterator(const Package* package, std::uint32_t index);
    const Package* package_ = nullptr;
    std::uint32_t index_ = 0;
  };

  [[nodiscard]] Iterator begin() const;
  [[nodiscard]] Iterator end() const;
  [[nodiscard]] bool empty() const;

 private:
  friend class NodeRef;
  Children(const Package* package, std::uint32_t first, std::uint32_t end);
  const Package* package_ = nullptr;
  std::uint32_t first_ = 0;
  std::uint32_t end_ = 0;
};

static_assert(std::forward_iterator<NodeRef::Children::Iterator>);

/// A topic's document.
struct Document {
  TopicRef topic;
  std::string_view title;
  std::string_view summary;
  NodeRef root;  ///< kind document.
};

}  // namespace ngui_helpcore
```

A renderer walks the tree recursively. Blocks stack vertically; the inline children of a `paragraph`, `heading`,
`list_item` or `table_cell` form one text with styled runs ([section 13.2](#132-documentview)). The tree is small by
construction: depth at most 32, which the validation guarantees, so recursion is safe.

## 11. Full-text search

### 11.1 An own search or an existing engine

The rest of this section assumes that NewGUI writes the search itself. That needs a reason: full-text search is a solved
problem with mature libraries. This subsection states what the help's search must do, examines the open-source
candidates, MIT-licensed ones first and then the widely used embeddable engines under other licenses, among them
SWISH++, and gives the decision.

**What the search must do.** The requirements follow from those of the package ([section
4.3](#43-package-container-requirements-and-established-formats)) and of the help:

| # | Requirement | Why |
|---|---|---|
| S1 | The index is built by the compiler and read in place from the package, validated with it. | C1 to C3: one file, one validation, one fuzz target. |
| S2 | No new shipped dependency. | C4; [ADR-094](../adr/094-core-without-dependencies.md), [ADR-099](../adr/099-vulnerability-scan.md). |
| S3 | Compiler and run time split and fold words identically: Unicode word boundaries through libunibreak, which NewGUI already ships ([ADR-132](../adr/132-libunibreak-overlay-port.md)), and full case folding. | A query must find what the index holds, `STRASSE` must find `Straße`. |
| S4 | The packages of an application and its plugins are searched together, with common statistics. | Merging ([section 12.7](#127-merging)), comparable scores ([section 11.6](#116-ranking)). |
| S5 | German compounds: `druck` finds `druckeinstellungen`, and so does `einstellungen`. | Help is written in German as well as in English. |
| S6 | Ranking by field (title, keywords, headings, body), deterministic, with snippets and highlight ranges. | The help window's result list; tests with expected results. |
| S7 | Hundreds to a few thousand topics per language. | The size of application help. Nothing of the scale of web search is needed. |

**Candidates.** Licenses and versions were checked against the projects' pages and the vcpkg registry while writing this
concept *(verified)* unless marked otherwise.

| Candidate | Language, license | What it offers | Against it | Verdict |
|---|---|---|---|---|
| [cpp-searchlib](https://github.com/yhirose/cpp-searchlib) | C++17, one header, MIT | An inverted index that is built in memory and can be saved and loaded, BM25, queries with AND, OR and NOT, byte ranges for highlighting (README) | Its author calls it "WIP. Far from release" (README). It needs three more vendored header-only libraries, `fstlib`, `peglib` and `unicodelib` (README). Its saved index is a storage format of its own, a second format beside the package (S1). Its example normalizes by lowercasing; whether full case folding is available was not checked (S3). | The closest in spirit, but not usable as a dependency before a release. Worth reading for ideas. |
| [BitFunnel](https://github.com/BitFunnel/bitfunnel) | C++, MIT | The signature-based index Microsoft developed for Bing, published in 2016 | No release published; last push January 2022; 188 open issues (ecosyste.ms). Bit-sliced signatures are made for very large corpora *(BM25 ranking not offered, not verified)*. | Unmaintained research code for another scale (S7). |
| [Tantivy](https://github.com/quickwit-oss/tantivy) | Rust, MIT | An embeddable library inspired by Lucene, with BM25 and memory-mapped index directories | Written in Rust: a Rust toolchain in NewGUI's build; the project lists bindings for Python and Ruby, no C or C++ API. Its index is a directory of segment files (S1). | No: the language boundary, S1 and S2. |
| SQLite FTS5 | C, public domain (vcpkg port `sqlite3` 3.55.0, license "blessing") | Full-text tables with BM25 ranking, prefix queries and Unicode tokenizers *(details not verified)* | The whole SQLite engine in every application with help (S2); the index is a database file beside the package (S1); its tokenizer is not libunibreak (S3). | The strongest ready-made option; rejected for the reasons of [section 4.3](#43-package-container-requirements-and-established-formats). |
| [Xapian](https://xapian.org) | C++, GPL v2 or later (vcpkg 1.4.22, `GPL-2.0-or-later`, with libuuid and zlib) | Probabilistic ranking, phrase and proximity search, stemming, spelling correction | Copyleft: every application that links it would fall under the GPL, while NewGUI is MIT. Its own database format (S1). | Excluded by its license. |
| [SWISH++](https://github.com/paul-j-lucas/swishxx) | C++, GPL v2 or later ([`COPYING`](https://github.com/paul-j-lucas/swishxx/blob/ed17ce5ce050bc19927a910fdd18b1e840659f29/COPYING) and the source headers); version 7.0.1, maintained (last commit 2026-12-15) | Programs, not a library: the indexer `index`, the program `search`, which can also run as a search daemon, and `extract` ([`src/Makefile.am:23`](https://github.com/paul-j-lucas/swishxx/blob/ed17ce5ce050bc19927a910fdd18b1e840659f29/src/Makefile.am#L23)). The index is written so that it can be memory-mapped and binary-searched without parsing (README). A rank per word and file is stored when indexing and added up per query ([`src/word_info.h:67-69`](https://github.com/paul-j-lucas/swishxx/blob/ed17ce5ce050bc19927a910fdd18b1e840659f29/src/word_info.h#L67-L69), [`src/query_node.cpp`](https://github.com/paul-j-lucas/swishxx/blob/ed17ce5ce050bc19927a910fdd18b1e840659f29/src/query_node.cpp)); stemming is optional and applied at search time (README). | Copyleft, as Xapian. Characters are reduced to 7-bit ASCII: code points up to U+00FF through an ISO 8859-1 table, every other one becomes a space ([`src/charsets/unicode.h:51-53`](https://github.com/paul-j-lucas/swishxx/blob/ed17ce5ce050bc19927a910fdd18b1e840659f29/src/charsets/unicode.h#L51-L53), [`src/iso8859-1.h:26-46`](https://github.com/paul-j-lucas/swishxx/blob/ed17ce5ce050bc19927a910fdd18b1e840659f29/src/iso8859-1.h#L26-L46)). `Bär` and `Bar` become one word, and scripts other than Latin are not indexed at all (S3, S5). The stemmer has English suffix rules only ([`src/stem_word.cpp:250`](https://github.com/paul-j-lucas/swishxx/blob/ed17ce5ce050bc19927a910fdd18b1e840659f29/src/stem_word.cpp#L250)[`,260`](https://github.com/paul-j-lucas/swishxx/blob/ed17ce5ce050bc19927a910fdd18b1e840659f29/src/stem_word.cpp#L260)). Unix programs with sockets and `mmap()`, built with autotools and gnulib (S2); its index is a file of its own (S1). | Excluded by its license and its character handling. Its design is the precedent for this concept's: an index built once, then mapped and binary-searched without parsing. |
| [Lucene++](https://github.com/luceneplusplus/LucenePlusPlus) | C++, LGPL-3.0-or-later or Apache-2.0 | A C++ port of Java Lucene, version 3.0.9 | Needs Boost; the index is a directory of segment files (S1); no vcpkg port. | Far too heavy. |
| CLucene | C++, LGPL or Apache-2.0 | An older C++ port of Lucene; Qt Assistant once carried a copy | Mirrors of version 2.3.2 only; no vcpkg port. | No. |
| MIT engines in other languages: wink-bm25-text-search (JavaScript), Searchlite (TypeScript), zfulltext (Zig) | – | BM25, snippets, highlighting | The wrong language. | No; useful as references for the details of BM25. |

**Helpers that are used, which are not engines.**

- **[utf8proc](https://github.com/JuliaStrings/utf8proc)** (C, MIT "expat" plus the Unicode data license, Unicode
  18.0.0, vcpkg 2.12.0): normalization (NFC and the other forms) and case folding. The compiler uses it to normalize the
  sources to NFC and to fold the terms of the index ([section 11.3](#113-normalization)). It runs only at build time and
  is not shipped (S2). The run time's own folding table is generated from the Unicode data, and a test compares it with
  utf8proc for every code point, so that S3 holds by test, not by assumption.
- **libunibreak**, already shipped for the text stack: the word boundaries of S3.
- **Snowball stemmers** (libstemmer, three-clause BSD license, vcpkg 2025.3.0.1): not used in version 1, which does not
  stem ([section 11.3](#113-normalization)); the candidate if stemming is wanted later.

**Decision: an own search over a precomputed index.**

1. **No candidate reads an index stored inside another file.** Each brings its own storage: a database file (SQLite,
   Xapian), a directory of segments (Lucene++, Tantivy), a saved index of its own (cpp-searchlib). Any of them would add
   a second file format and its reader to the package (S1), against the decision of [section
   4.3](#43-package-container-requirements-and-established-formats).
2. **The candidates that would fit fail elsewhere:** the small one (cpp-searchlib) is not released; the mature
   permissive one (SQLite) brings a database engine (S2); the mature full-featured ones (Xapian, SWISH++) are GPL, and
   SWISH++ reduces text to ASCII; the rest are unmaintained, too heavy or in another language.
3. **What is left to write is small, and the design is proven.** SWISH++ has served for many years with the same
   principle, an index built once and binary-searched in place without parsing. What is left is small because the
   expensive parts happen at build time and the Unicode parts come from libunibreak and utf8proc: binary and linear
   search over a sorted dictionary, merging posting lists, BM25F scoring and snippets. The estimate is 400 to 700 lines
   with their tests *(estimate)*, and the code is tested against a set of queries with expected results ([section
   17.1](#171-libngui_helpcore)).
4. **When to reconsider:** if the requirements outgrow this design, for example phrase search, tolerance for typing
   errors, stemming for many languages or corpora of 100,000 topics. Xapian stays excluded by its license, so SQLite
   FTS5 would be the candidate, as a second file beside the package, or a port from cpp-searchlib once it is released
   ([D-13](#21-open-decisions)).

### 11.2 Tokens

The compiler and the run time split text into words in the same way, with the same code in `libngui_helpcore`:

- Word boundaries follow Unicode's word boundary rules (UAX #29), computed by libunibreak (`set_wordbreaks_utf8()`,
  *function name not verified*), which NewGUI already builds through its overlay port ([ADR-132](../adr/132-libunibreak-overlay-port.md)).
- A token is a stretch between two boundaries that contains at least one letter or digit. Punctuation and spaces are not
  tokens.
- Tokens longer than 64 bytes are cut there; they are rare and cutting keeps the dictionary small.
- Fields: title, headings, keywords, alt texts of images and body text are counted separately for ranking. Code blocks
  and code spans count as body text.

### 11.3 Normalization

- **NFC.** The compiler normalizes all sources to NFC with utf8proc before parsing ([section
  11.1](#111-an-own-search-or-an-existing-engine)). Queries are not normalized at run time in version 1: keyboards and
  input methods produce composed characters *(assumption, not verified for every input method)*. If tests show
  otherwise, an NFC table joins the folding table ([D-5](#21-open-decisions)).
- **Case folding.** Unicode full case folding (the statuses C and F of [`CaseFolding.txt`](https://www.unicode.org/Public/UCD/latest/ucd/CaseFolding.txt)), so that `Straße` matches
  `STRASSE`. NewGUI has no Unicode case folding yet: menu triggers fold ASCII only ([`widgets/menu.cpp:93-94`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/widgets/menu.cpp#L93-L94)).
  `libngui_helpcore` brings a generated table (a few thousand entries), produced by a script from the Unicode data file
  and checked in with the Unicode version in its name; a test checks every mapping against the data file and against
  utf8proc's folding, which the compiler uses for the index.
- **No removal of diacritics:** in German `Bär` and `Bar` are different words.
- **No stemming** in version 1. Infix and prefix matches ([section 11.5](#115-queries)) cover the most common cases of
  German compounds and inflection without a language-specific stemmer. JavaHelp's own word forms exist for English only
  ([section 2.1](#21-compared-with-the-source-code-of-javahelp-2005)).

### 11.4 The index

The compiler builds, per package:

- a **dictionary** (`SDIC`) of all folded terms, sorted by bytes;
- for each term the **postings** (`SPST`): the topics containing it with the term's frequency per field and the first
  section where it occurs;
- **statistics** (`SDOC`): each topic's length per field in tokens.

Topics with `search: false` are left out. Tags are not terms of the dictionary: they have tables of their own (`TAGG`,
`TAGS`, `TAGT`, [section 9.2](#92-layout)) and select topics without a score. The dictionary of a help set of 200 topics
is estimated at 10,000 to 30,000 terms *(estimate)*.

### 11.5 Queries

A query has two parts: **words**, which are matched against the index and make up the score, and a **tag filter**, which
selects topics by their tags ([section 7.10](#710-tags)) and takes no part in the score. `parse_query()` turns the text
of the search field into a query; applications and scripts can also build one directly (`Query`, [section
12.5](#125-help-sets)). JavaHelp's search took natural-language queries and relaxed them *(verified, [JavaHelp
documentation, Full-Text Search](https://docs.oracle.com/cd/E19253-01/819-0913/author/search.html))*. Typing words stays
the normal case here too; the model below adds exclusion, alternatives and tags without a query language.

**Roles of words.**

| Role | Logic | Meaning | Score |
|---|---|---|---|
| `must` | AND | The topic contains the word through at least one of its expansions. | yes |
| `should` | OR | The topic may contain the word. If the query has no `must` word, the topic must contain at least one `should` word. | yes |
| `must_not` | AND NOT | The topic does not contain the word. Matched exactly and never expanded, so that excluding `druck` does not remove the topics about *Ausdruck*. | no |

**Phrases.** A word whose text has several tokens ([section 11.2](#112-tokens)) is a phrase: `"page setup"` in quotes,
but also `e-mail` typed as one word. The index stores no positions in version 1, so phrases are not evaluated exactly
([D-14](#21-open-decisions)):

- a `must` or `should` phrase counts as its tokens, each with the phrase's role; a topic that has all of them is found
  even if they are not next to each other;
- a `must_not` phrase is dropped, because excluding its tokens one by one would also remove topics that contain only one
  of them.

Both widen the result. That is the rule for everything version 1 cannot evaluate exactly: **it widens the result and
never narrows it.** A later version that stores positions then only removes hits; it never finds a topic that version 1
hid. `SearchResult::phrases_approximated` reports that a phrase was approximated.

**The tag filter** holds two lists of tag ids:

- `require`: of every tag group that has a tag in the list, the topic needs at least one of the listed tags. Tags of one
  group are alternatives (OR); the groups are all needed (AND). Choosing *Windows* and *Linux* of the group *Platform*
  and *Administrators* of *Audience* selects the topics for Windows or Linux that are for administrators.
- `exclude`: a topic with any of these tags is left out.

In a group marked `all_when_untagged` ([section 7.10](#710-tags)), a topic with none of the group's tags passes the
group's requirement and is not removed by its exclusions. A required tag id that no package declares forms a group of
its own that no topic passes, so the result is empty; an unknown excluded id has no effect. Both are listed in
`SearchResult::unknown_tags`, so that a misspelled id in code shows up in tests.

**Text syntax.** `parse_query()` understands, in version 1:

| Input | Query |
|---|---|
| `drucken seite` | two `must` words |
| `-entwurf` | a `must_not` word. A minus counts only at the start of the text or after white space, directly before a letter or digit: `e-mail` is one word, and the minus in `a - b` is punctuation. |
| `"page setup"` | one `must` word with the text `page setup`, a phrase |
| `-"page setup"` | one `must_not` phrase, which version 1 drops |
| `"page setup` | as if closed at the end of the text |
| anything else | text. `AND`, `OR`, `NOT`, `+`, `\|`, `(`, `)` and `#` are not operators. |

`parse_query()` never fails: every text is a query, possibly an empty one.

The text syntax has no `should` and no tags, and that is deliberate:

- Word operators are ordinary words in a translated help (*oder*, *ou*). Web search engines that offered them required
  them in capitals, and their users rarely used them: about one query in nine contained a Boolean operator, mostly AND,
  and only a small share of those nested them *(verified, [Jansen, Spink and Saracevic,
  1998](https://faculty.ist.psu.edu/jjansen/academic/pubs/sigdl98/sigdl98.html), a log of Excite queries; that users of
  a help system behave alike is an assumption)*.
- The relaxed search already turns a query without a complete match into "most of the words", which covers the usual
  need for OR.
- Tag ids are language-independent and their labels are translated, so typing them would mean knowing either. The help
  window shows the tags to choose instead ([section 13.3](#133-helpwindow)).

Programs that need `should` words, exclusions by tag or several groups build a `Query`.

**Expansion.** Each token of a `must` or `should` word, folded like the sources ([section 11.3](#113-normalization)), is
expanded to dictionary terms with a weight:

- the term itself if present, weight 1.0;
- terms starting with it, weight 0.6, if it has at least 3 characters: `druck` finds `druckeinstellungen`;
- terms containing it elsewhere, weight 0.3, if it has at least 4 characters: `einstellungen` finds
  `druckeinstellungen`.

Exact and prefix matches come from a binary search in the sorted dictionary; infix matches from a linear scan of it,
which is cheap at the dictionary sizes above *(to be measured, [section 18](#18-performance-budgets))*. At most 64
expansions per token are kept, those with the highest weight and then the highest document frequency. `must_not` tokens
are looked up exactly.

**Evaluation**, in this order:

1. The candidates are the help set's searchable topics (`search: true`).
2. The tag filter removes candidates.
3. `must_not` words remove the candidates that contain them in any field.
4. `must` words keep the candidates that contain all of their tokens. If none is left and there are at least two `must`
   tokens, the search relaxes: it keeps the candidates with the largest number of them, at least one, and marks the
   result as relaxed ("Results for some of the words"), the counterpart of JavaHelp's relaxation. Relaxing drops only
   `must` tokens; the tag filter and the `must_not` words always hold.
5. If there is no `must` word, `should` words keep the candidates that contain at least one of their tokens.
6. A query without `must` and `should` words but with required tags lists all remaining candidates: browsing by tag,
   "all reference topics". They come sorted by title, with score 0 and the topic's summary as snippet. A query with
   neither such words nor required tags gives no hits, so that an empty field with exclusions alone does not list the
   whole help.
7. All other results are ranked ([section 11.6](#116-ranking)).

**Later: positions.** Phrases become exact when the index stores the positions of terms, in a section of its own with a
list of positions per posting. A reader ignores sections it does not know, so this is a minor version of the format
([section 9.1](#91-principles)). Positions also allow a bonus for words that stand close together without quotes.
JavaHelp ranks by positions alone, with penalties for missing words, for words out of order and per word between them
([section 2.1](#21-compared-with-the-source-code-of-javahelp-2005)); its constants are a tested starting point for that
bonus.

### 11.6 Ranking

Topics are ranked with BM25F, BM25 over weighted fields:

```
                 Σ_f  w_f · tf(t, d, f)
tf'(t, d)  =  ─────────────────────────────────────────────
              Σ_f  w_f · (1 − b + b · len(d, f) / avglen(f))

score(d)   =  Σ_q  max_{t ∈ expand(q)}  weight(q, t) · idf(t) · tf'(t, d) · (k1 + 1) / (tf'(t, d) + k1)

idf(t)     =  ln(1 + (N − df(t) + 0.5) / (df(t) + 0.5))

field weights w: title 3.0, keywords 4.0, headings 2.0, alt texts 1.0, body 1.0;  k1 = 1.2;  b = 0.75
```

The sum runs over the `must` and `should` words of the query that the topic contains, by their tokens; `must_not` words
and tags take no part in the score.

`N`, `df` and the average lengths are computed over all packages of the help set in the same language when it is loaded,
so that the scores of an application's help and of its plugins' help are comparable. The constants are starting values,
to be tuned against a set of queries with expected results ([section 17.1](#171-libngui_helpcore)).

### 11.7 Results

A search returns hits sorted by score, each with the topic reference, its title, the section where the first matching
term occurs (the posting's `section`) and a snippet: about 160 characters of that section's text around the first match,
cut at word boundaries, with the byte ranges of all matching terms for highlighting. Snippets are made from the document
at run time; the package does not store them. Hits of a query without words (browsing by tag) carry the topic's summary
as snippet and no highlights.

## 12. The GUI-free core `libngui_helpcore`

### 12.1 Overview

`libngui_helpcore` is a library package of the workspace with the namespace `ngui_helpcore` ([section
19.1](#191-packages-and-targets)). It knows packages, documents, help sets, contents, index, context and search, and
nothing of windows or views. It links libunibreak and the standard library only, so that it builds and is tested without
a platform, a backend or a text system.

| Header | Contents |
|---|---|
| [`error.hpp`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/error.hpp) | `ErrorCode`, `Error`, `failure()` |
| `topic.hpp` | `TopicRef` (non-owning, `constexpr`), `TopicLocation` (owning) |
| `format.hpp` | the records of the package format ([section 9.3](#93-records)) |
| `document.hpp` | `NodeRef`, `Document` ([section 10](#10-the-document-model)) |
| `package.hpp` | `Package`: opening and validating one package |
| `query.hpp` | `Query`, `QueryWord`, `Occur`, `TagFilter`, `parse_query()` ([section 11.5](#115-queries)) |
| `help_set.hpp` | `HelpSet`: merged packages, contents, index, tags, context, search; `load_help_set()` |
| `text.hpp` | tokens and case folding, shared with the compiler |
| `qoi.hpp` | the QOI decoder |

### 12.2 Errors

The core cannot use `ngui::Error`, which lives in `ngui::ngui`. It has an error type of the same shape, which the GUI
binding converts one to one:

```cpp
// libngui_helpcore/libngui_helpcore/error.hpp
#pragma once

#include <cstdint>
#include <expected>
#include <string>
#include <utility>

namespace ngui_helpcore {

/// The kind of an error; the same names as ngui::ErrorCode.
enum class ErrorCode : std::uint8_t {
  invalid_argument,  ///< An argument is out of its domain.
  out_of_range,      ///< An index or position is out of range.
  not_supported,     ///< The operation is not supported, e.g. a newer format.
  not_found,         ///< A package, topic or anchor does not exist.
  out_of_memory,     ///< An allocation failed.
  bad_data,          ///< A package or image is malformed.
  io_error           ///< Reading a file failed.
};

/// The error type of the library: every fallible function returns
/// std::expected<T, Error>; no exception crosses the API.
struct Error {
  ErrorCode code;
  std::string message;  ///< Details for a human, e.g. the first violation.
  bool operator==(const Error& other) const = default;
};

/// The error value of a failed std::expected.
/// \param code What went wrong.
/// \param message Details for a human.
/// \return The unexpected value.
[[nodiscard]] inline std::unexpected<Error> failure(ErrorCode code, std::string message = {}) {
  return std::unexpected(Error{code, std::move(message)});
}

}  // namespace ngui_helpcore
```

### 12.3 Topic references

```cpp
// libngui_helpcore/libngui_helpcore/topic.hpp
#pragma once

#include <string>
#include <string_view>

namespace ngui_helpcore {

/// A topic, possibly a section of it, by name: what code and links refer to.
/// Does not own its strings; the generated header makes constants of it
/// (concept section 8.4).
struct TopicRef {
  std::string_view domain;  ///< The help domain, e.g. "example".
  std::string_view topic;   ///< The topic id, e.g. "printing.copies".
  std::string_view anchor;  ///< An anchor of the topic; empty for its top.

  bool operator==(const TopicRef& other) const = default;
};

/// A TopicRef that owns its strings: for messages, the history and anything
/// that outlives the help set the reference came from.
struct TopicLocation {
  std::string domain;
  std::string topic;
  std::string anchor;

  TopicLocation() = default;
  explicit TopicLocation(const TopicRef& ref)
      : domain(ref.domain), topic(ref.topic), anchor(ref.anchor) {}
  [[nodiscard]] TopicRef ref() const { return {domain, topic, anchor}; }
  /// "domain:topic#anchor", the form used in scripting and diagnostics.
  [[nodiscard]] std::string to_string() const;

  bool operator==(const TopicLocation& other) const = default;
};

}  // namespace ngui_helpcore
```

### 12.4 Packages

```cpp
// libngui_helpcore/libngui_helpcore/package.hpp
#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include <libngui_helpcore/document.hpp>
#include <libngui_helpcore/error.hpp>
#include <libngui_helpcore/export.hpp>
#include <libngui_helpcore/format.hpp>

namespace ngui_helpcore {

/// One compiled help package (.nguihelp) of one domain in one language,
/// validated completely when it is opened (concept section 9.4). Immutable
/// and thread-safe; shared by std::shared_ptr.
class LIBNGUI_HELPCORE_EXPORT Package {
 public:
  /// Opens a package from bytes, which it keeps.
  /// \param data The file's content.
  /// \return The package; ErrorCode::bad_data naming the first violation,
  /// ErrorCode::not_supported for another major version.
  static std::expected<std::shared_ptr<const Package>, Error> from_data(
      std::vector<std::byte> data);
  /// Reads and opens a package file.
  /// \param file The path.
  /// \return The package; ErrorCode::io_error if it cannot be read, or the
  /// errors of from_data().
  static std::expected<std::shared_ptr<const Package>, Error> load(
      const std::filesystem::path& file);

  Package(const Package&) = delete;
  Package& operator=(const Package&) = delete;
  Package(Package&&) = delete;
  Package& operator=(Package&&) = delete;
  ~Package();

  [[nodiscard]] std::string_view domain() const;
  [[nodiscard]] std::string_view language() const;
  [[nodiscard]] std::string_view source_language() const;
  [[nodiscard]] std::string_view title() const;
  [[nodiscard]] std::uint32_t content_version() const;
  /// Where its contents attach in a merged help set; empty domain for the top
  /// level.
  [[nodiscard]] TopicRef mount() const;

  /// The number of topics.
  [[nodiscard]] std::uint32_t count_topics() const;
  /// A topic's index by its id (binary search).
  /// \param id The topic id.
  /// \return The index; nullopt if there is none.
  [[nodiscard]] std::optional<std::uint32_t> find_topic(std::string_view id) const;
  /// The record of a topic.
  /// \param index Below count_topics().
  [[nodiscard]] const format::Topic& topic(std::uint32_t index) const;
  /// The document of a topic.
  /// \param index Below count_topics().
  [[nodiscard]] Document document(std::uint32_t index) const;
  /// The default topic of the manifest.
  [[nodiscard]] std::uint32_t default_topic() const;
  /// An anchor of a topic by its id.
  /// \return The heading's node; nullopt if the topic has no such anchor.
  [[nodiscard]] std::optional<NodeRef> find_anchor(std::uint32_t topic,
                                                   std::string_view anchor) const;
  /// A node by its index in the package (NodeRef's iterators use it).
  [[nodiscard]] NodeRef node(std::uint32_t index) const;

  /// The raw tables, for HelpSet and tests; validated.
  [[nodiscard]] std::span<const format::TocEntry> toc_entries() const;
  [[nodiscard]] std::span<const format::Keyword> keywords() const;
  [[nodiscard]] std::span<const format::KeywordTarget> keyword_targets() const;
  [[nodiscard]] std::span<const format::ContextEntry> context_entries() const;
  [[nodiscard]] std::span<const format::StrRef> context_names() const;
  [[nodiscard]] std::span<const format::Term> terms() const;
  [[nodiscard]] std::span<const format::Posting> postings() const;
  [[nodiscard]] std::span<const format::TopicStats> topic_stats() const;
  /// A string of the pool.
  [[nodiscard]] std::string_view string(format::StrRef ref) const;

 private:
  struct Data;
  explicit Package(std::unique_ptr<const Data> data);
  std::unique_ptr<const Data> data_;
};

}  // namespace ngui_helpcore
```

`Data` holds the bytes and the validated spans of all sections; the accessors return views into them.

### 12.5 Help sets

A help set is what a help window shows: the packages of one language for all domains of an application and its plugins,
merged, plus the packages of the source language as a fallback for topics a translation lacks.

The query model of [section 11.5](#115-queries) is a header of its own, so that code that only builds queries does not
need the help set:

```cpp
// libngui_helpcore/libngui_helpcore/query.hpp
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include <libngui_helpcore/export.hpp>

namespace ngui_helpcore {

/// How a word takes part in a query (concept 11.5).
enum class Occur : std::uint8_t {
  must,      ///< The topic must contain it (AND); adds to the score.
  should,    ///< Adds to the score; required only without must words (OR).
  must_not,  ///< The topic must not contain it, exactly (AND NOT); no score.
};

/// A word of a query as written; the search tokenizes and folds it. A text
/// of several tokens is a phrase, approximated in version 1 (concept 11.5).
struct QueryWord {
  std::string text;
  Occur occur = Occur::must;
};

/// Selects topics by tags (concept 7.10, 11.5); no part of the score.
struct TagFilter {
  /// Tag ids. Of every tag group with a tag in this list, a topic needs at
  /// least one of the listed tags; groups marked all_when_untagged let topics
  /// without any of their tags pass.
  std::vector<std::string> require;
  /// Tag ids; a topic with one of them is left out.
  std::vector<std::string> exclude;
};

/// A search request.
struct Query {
  std::vector<QueryWord> words;
  TagFilter tags;
  /// Whether the search may relax when no topic has all must words.
  bool relax = true;
};

/// Parses the text of a search field (concept 11.5): words become must
/// words, "-word" a must_not word, text in quotes one word (a phrase).
/// Never fails; an empty or blank text gives an empty query. The tag filter
/// stays empty: the text syntax has no tags.
/// \param text The text as typed; at most 256 bytes are read.
[[nodiscard]] LIBNGUI_HELPCORE_EXPORT Query parse_query(std::string_view text);

}  // namespace ngui_helpcore
```

The help set:

```cpp
// libngui_helpcore/libngui_helpcore/help_set.hpp
#pragma once

#include <cstdint>
#include <expected>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <libngui_helpcore/document.hpp>
#include <libngui_helpcore/error.hpp>
#include <libngui_helpcore/export.hpp>
#include <libngui_helpcore/package.hpp>
#include <libngui_helpcore/query.hpp>
#include <libngui_helpcore/topic.hpp>

namespace ngui_helpcore {

/// Something noticed while merging, e.g. a link to a missing domain.
struct Diagnostic {
  enum class Severity : std::uint8_t { warning, error };
  Severity severity = Severity::warning;
  std::string message;
};

/// An entry of the merged contents.
struct TocNode {
  std::string_view title;
  /// The topic it opens; empty domain for a group.
  TopicRef topic;
  std::vector<TocNode> children;
};

/// An entry of the merged keyword index.
struct KeywordEntry {
  std::string_view text;      ///< As written.
  std::string_view folded;    ///< Case-folded; what find_keyword() compares.
  std::string_view sort_key;  ///< Bytes from the compiler; the order (7.9).
  std::int32_t level = 0;     ///< 0 for a main entry, 1 for a sub-entry.
  std::vector<TopicRef> targets;
};

/// A tag of the merged vocabulary (concept 7.10).
struct TagEntry {
  std::string_view id;
  std::string_view label;
  std::int32_t topic_count = 0;  ///< Searchable topics with this tag.
};

/// A group of tags, in the order of the declarations (concept 7.10, 12.7).
struct TagGroupEntry {
  std::string_view id;
  std::string_view label;
  bool all_when_untagged = false;
  std::vector<TagEntry> tags;
};

/// The context entry that matched (concept section 7.5).
struct ContextMatch {
  TopicRef topic;               ///< With the entry's anchor, if any.
  std::int32_t level = 0;       ///< The level of the name path that matched.
  std::int32_t name_count = 0;  ///< The selector's length.
  bool is_default = false;      ///< Nothing matched: the default topic.
};

struct SearchOptions {
  std::int32_t max_hits = 50;
  std::int32_t snippet_length = 160;  ///< In characters, about.
};

/// A byte range of a snippet that matched a query term.
struct Highlight {
  std::uint32_t offset = 0;
  std::uint32_t length = 0;
};

struct SearchHit {
  TopicRef topic;            ///< With the anchor of the first matching section.
  std::string_view title;
  double score = 0;
  std::string snippet;
  std::vector<Highlight> highlights;
};

struct SearchResult {
  std::vector<SearchHit> hits;  ///< Best first; by title without words.
  /// Not every must word matched in the hits (the relaxed search, 11.5).
  bool relaxed = false;
  /// A phrase was searched as single words, or dropped after a minus,
  /// because the index has no positions (11.5).
  bool phrases_approximated = false;
  /// Tag ids of the filter that no package declares.
  std::vector<std::string> unknown_tags;
};

/// Packages of one language for several domains, merged (concept 12.7).
/// Immutable and thread-safe once created; shared by std::shared_ptr.
class LIBNGUI_HELPCORE_EXPORT HelpSet {
 public:
  /// Merges \a packages, the application's first, then its plugins'.
  /// \param packages One per domain, all in the same language.
  /// \param fallbacks The source-language packages of the same domains, for
  /// topics a package lacks; may be empty.
  /// \return The help set; ErrorCode::invalid_argument for an empty list,
  /// two packages of one domain or packages of different languages.
  static std::expected<std::shared_ptr<const HelpSet>, Error> create(
      std::vector<std::shared_ptr<const Package>> packages,
      std::vector<std::shared_ptr<const Package>> fallbacks = {});

  HelpSet(const HelpSet&) = delete;
  HelpSet& operator=(const HelpSet&) = delete;
  HelpSet(HelpSet&&) = delete;
  HelpSet& operator=(HelpSet&&) = delete;
  ~HelpSet();

  [[nodiscard]] std::string_view title() const;     ///< The first package's.
  [[nodiscard]] std::string_view language() const;
  [[nodiscard]] std::span<const Diagnostic> diagnostics() const;
  [[nodiscard]] std::span<const std::shared_ptr<const Package>> packages() const;

  /// The document of \a topic, from its package or from the fallback.
  /// \return The document; ErrorCode::not_found if neither has it.
  [[nodiscard]] std::expected<Document, Error> document(const TopicRef& topic) const;
  /// Whether \a topic (and its anchor, if any) exists.
  [[nodiscard]] bool has_topic(const TopicRef& topic) const;
  /// Whether \a topic is shown from the fallback, in the source language.
  [[nodiscard]] bool is_fallback(const TopicRef& topic) const;
  /// The first package's default topic.
  [[nodiscard]] TopicRef default_topic() const;

  /// The merged contents; its root is a group without title.
  [[nodiscard]] const TocNode& toc() const;
  /// The first entry of the contents that opens \a topic (anchor ignored).
  /// \return The path of child indices from the root; empty if none.
  [[nodiscard]] std::vector<std::int32_t> toc_path(const TopicRef& topic) const;
  /// The merged keyword index, sorted by sort key.
  [[nodiscard]] std::span<const KeywordEntry> keywords() const;
  /// The first entry, in index order, whose folded text starts with the
  /// folded \a prefix; a linear scan (concept 7.9).
  [[nodiscard]] std::optional<std::size_t> find_keyword(std::string_view prefix) const;

  /// The merged tag groups; empty if no package declares tags.
  [[nodiscard]] std::span<const TagGroupEntry> tag_groups() const;
  /// The tag ids of \a topic (anchor ignored), in the order of tag_groups().
  [[nodiscard]] std::vector<std::string_view> tags_of(const TopicRef& topic) const;

  /// The context entry for an element (concept 7.5).
  /// \param name_path The names from the window's top view down to the
  /// element, an empty string for an unnamed level (ngui::name_path()).
  /// \return The match; is_default if no entry matched.
  [[nodiscard]] ContextMatch resolve_context(
      std::span<const std::string_view> name_path) const;

  /// Searches the topics (concept 11.5 to 11.7).
  [[nodiscard]] SearchResult search(const Query& query,
                                    const SearchOptions& options = {}) const;
  /// search(parse_query(text), options).
  [[nodiscard]] SearchResult search(std::string_view text,
                                    const SearchOptions& options = {}) const;

 private:
  struct Data;
  explicit HelpSet(std::unique_ptr<const Data> data);
  std::unique_ptr<const Data> data_;
};

/// Where and in which languages load_help_set() looks.
struct LoadOptions {
  /// The languages to try, the most preferred first, in gettext's form; the
  /// GUI binding passes LocaleRoster::preferred_languages().
  std::vector<std::string> languages;
  /// Directories holding <language>/<domain>.nguihelp, searched in order.
  std::vector<std::filesystem::path> directories;
};

/// Finds and opens the packages of \a domains in the first preferred language
/// that has the first domain, with the source-language packages as fallbacks,
/// and merges them. A domain missing in that language comes in its source
/// language.
/// \param domains The domains, the application's first.
/// \param options Languages and directories.
/// \return The help set; ErrorCode::not_found if the first domain has no
/// package at all, or the errors of Package::load() and HelpSet::create().
LIBNGUI_HELPCORE_EXPORT std::expected<std::shared_ptr<const HelpSet>, Error>
load_help_set(std::span<const std::string> domains, const LoadOptions& options);

}  // namespace ngui_helpcore
```

### 12.6 Context resolution in detail

`resolve_context()` implements [section 7.5](#75-context-selectors) on the merged context entries. At creation the help
set builds one table of all entries of all packages, sorted by their last name and then by length (longest first), with
the package's position as the last key. A lookup:

```cpp
// Sketch of HelpSet::resolve_context(); entries_ is the merged, sorted table.
ContextMatch HelpSet::resolve_context(std::span<const std::string_view> path) const {
  // named[j]: the non-empty names of path[0..j], kept as we go down.
  std::vector<std::string_view> named;
  named.reserve(path.size());
  std::vector<std::size_t> named_count_at(path.size());
  for (std::size_t j = 0; j < path.size(); ++j) {
    if (!path[j].empty()) {
      named.push_back(path[j]);
    }
    named_count_at[j] = named.size();
  }
  for (std::size_t j = path.size(); j-- > 0;) {
    if (path[j].empty()) {
      continue;  // an unnamed level never matches
    }
    const std::span<const std::string_view> chain(named.data(), named_count_at[j]);
    // the entries whose last name is path[j], longest first
    for (const MergedEntry& entry : data_->entries_ending_in(path[j])) {
      if (entry.names.size() <= chain.size() &&
          std::ranges::equal(entry.names, chain.last(entry.names.size()))) {
        return {.topic = entry.topic,
                .level = static_cast<std::int32_t>(j),
                .name_count = static_cast<std::int32_t>(entry.names.size()),
                .is_default = false};
      }
    }
  }
  return {.topic = default_topic(), .level = 0, .name_count = 0, .is_default = true};
}
```

The first match in the longest-first order is the most specific one, and among equal selectors the earlier package's.
The cost per lookup is the number of levels times the entries ending in each level's name, which is small; F1 needs no
faster lookup.

### 12.7 Merging

| What | Rule | JavaHelp counterpart |
|---|---|---|
| Topics | Addressed by domain and id, so they never collide across packages. Two packages of the same domain in one help set are an error. | – |
| Contents | Each package's top entries attach at its mount point: at the top level in package order (`mount: none`), or as the last children of the first contents entry of the mount topic. A mount topic that does not exist gives a diagnostic and the top level. | `AppendMerge` |
| Keyword index | All entries in one list sorted by sort key, compared as bytes; entries with equal text and level become one entry with the targets of all. Packages of different `collation_version` give a diagnostic; their keys are compared anyway. | `SortMerge` |
| Search | All packages of the language with common statistics ([section 11.6](#116-ranking)). | – |
| Tags | Groups and tags with the same id are one. Groups and tags come in the order of the first package that declares them, those new in later packages after them. Label, group and `all_when_untagged` come from the first package that declares the tag or group; a later package that declares them differently, for example a tag in another group, gives a diagnostic and changes nothing. A tag's topics are those of all packages. | – |
| Context | All entries in one table; the same selector in two packages: the earlier package wins, with a diagnostic. | – |
| Links to other domains | Checked at creation; a missing target gives a diagnostic, and the link is drawn as text. | – |

JavaHelp's `UniteAppendMerge`, which merges entries of the same title at every level, is left out: with mount points a
plugin says where its help belongs, which is clearer than matching titles that are translated.

### 12.8 Tokens, folding and QOI

```cpp
// libngui_helpcore/libngui_helpcore/text.hpp
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include <libngui_helpcore/export.hpp>

namespace ngui_helpcore {

/// A word of a text (concept 11.2): a byte range.
struct Token {
  std::uint32_t offset = 0;
  std::uint32_t length = 0;
};

/// The words of \a text, UTF-8: Unicode word boundaries (UAX #29), keeping
/// only stretches with a letter or digit, each at most 64 bytes.
[[nodiscard]] LIBNGUI_HELPCORE_EXPORT std::vector<Token> tokenize(std::string_view text);

/// \a text with Unicode full case folding (statuses C and F).
[[nodiscard]] LIBNGUI_HELPCORE_EXPORT std::string fold_case(std::string_view text);

}  // namespace ngui_helpcore
```

```cpp
// libngui_helpcore/libngui_helpcore/qoi.hpp
#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <vector>

#include <libngui_helpcore/error.hpp>
#include <libngui_helpcore/export.hpp>

namespace ngui_helpcore {

/// Decoded pixels: 8-bit RGBA, not premultiplied, rows from the top.
struct RgbaImage {
  std::uint32_t width = 0;
  std::uint32_t height = 0;
  std::vector<std::byte> pixels;  ///< width * height * 4 bytes.
};

/// Decodes a QOI image. Ported from the reference implementation
/// (phoboslab/qoi, qoi.h, MIT; concept section 7.7).
/// \param data The encoded image.
/// \param max_pixels The largest width * height accepted.
/// \return The pixels; ErrorCode::bad_data for a malformed image,
/// ErrorCode::out_of_range for one larger than \a max_pixels.
[[nodiscard]] LIBNGUI_HELPCORE_EXPORT std::expected<RgbaImage, Error> decode_qoi(
    std::span<const std::byte> data, std::uint64_t max_pixels);

}  // namespace ngui_helpcore
```

## 13. The GUI binding `ngui::help`

### 13.1 Overview

`ngui::help` is a component of libngui, built by `libngui_add_library()` like `ngui::svg` ([`libngui/CMakeLists.txt:580`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/CMakeLists.txt#L580),
[section 19](#19-build-packages-and-repository-structure)). Its headers live in `libngui/libngui/help/`, its namespace
is `ngui::help` ([ADR-130](../adr/130-target-names-and-namespaces.md): an area with a vocabulary of its own), and its export macro is `LIBNGUI_HELP_EXPORT`,
generated like those of the other components ([`libngui/CMakeLists.txt:604`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/CMakeLists.txt#L604)).

| Header | Contents |
|---|---|
| `help/help.hpp` | `HelpOptions`, `install()`, `show_help()`, `enable_context_help()`, the message codes |
| `help/document_view.hpp` | `DocumentView`, the view that shows a document |
| `help/help_window.hpp` | `HelpWindow`, main and secondary windows |
| `help/help_pane.hpp` | `HelpPane`, help embedded in an application window |
| `help/context_help_filter.hpp` | `ContextHelpFilter`, F1 and "What's this?" |
| `help/coverage.hpp` | `check_context_coverage()` for tests ([section 17.3](#173-context-coverage)) |

### 13.2 `DocumentView`

```cpp
// libngui/libngui/help/document_view.hpp
#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <libngui/help/export.hpp>
#include <libngui/view.hpp>
#include <libngui_helpcore/help_set.hpp>

namespace ngui::help {

/// Shows one document of a help set, read-only (concept section 13.2): blocks
/// laid out with text::TextLayout, colors from the look's palette, links that
/// can be clicked and reached with Tab, images drawn by the vector icon
/// renderer. Its height depends on its width; put it in a ScrollView.
class LIBNGUI_HELP_EXPORT DocumentView : public View {
 public:
  /// An empty document view.
  /// \param name Its name.
  explicit DocumentView(std::string_view name);
  ~DocumentView() override;

  /// Shows \a document, which must come from \a set; keeps \a set alive.
  /// \param set The help set the document belongs to.
  /// \param document The document.
  void set_document(std::shared_ptr<const ngui_helpcore::HelpSet> set,
                    const ngui_helpcore::Document& document);
  /// Shows only the section of \a anchor (its heading and the blocks up to the
  /// next heading of the same or a higher level), or the summary if \a anchor
  /// is empty; for popups (concept 7.5).
  /// \return false if the topic has no such anchor; the view is then empty.
  bool set_excerpt(std::shared_ptr<const ngui_helpcore::HelpSet> set,
                   const ngui_helpcore::Document& document,
                   std::string_view anchor);
  /// Shows nothing.
  void clear();
  /// The topic shown; nullopt if none.
  [[nodiscard]] std::optional<ngui_helpcore::TopicLocation> topic() const;

  /// Scrolls its ScrollView so that the heading of \a anchor is at the top.
  /// \return false if the document has no such anchor.
  bool scroll_to_anchor(std::string_view anchor);
  /// The anchor of the section at the top of the visible area; empty above
  /// the first heading. For the history.
  [[nodiscard]] std::string visible_anchor() const;

  /// Marks the words that match \a terms (folded), e.g. after a search.
  void set_highlighted_terms(std::vector<std::string> terms);
  /// Smaller margins and spacing, for popups.
  void set_compact(bool compact);

  /// The message sent when a link is activated, with the fields of concept
  /// 13.10 added; its target is the next handler unless set_link_target()
  /// names another. Without one, links do nothing.
  void set_link_message(std::unique_ptr<Message> message);
  /// Where link messages go.
  void set_link_target(Messenger target);

  // View
  void attached_to_window() override;
  void draw(look::DrawContext& context) override;
  void frame_resized(float new_width, float new_height) override;
  bool has_height_for_width() override;
  void get_height_for_width(float width, float* min, float* max,
                            float* preferred) override;
  gfx::Size min_size() override;
  gfx::Size preferred_size() override;
  void mouse_down(gfx::Point where) override;
  void mouse_up(gfx::Point where) override;
  void mouse_moved(gfx::Point where, MouseTransit transit,
                   const Message* dragged) override;
  void key_down(std::string_view bytes) override;
  void make_focus(bool focus = true) override;
  void get_accessible_info(accessibility::AccessibleInfo* info) const override;
  void get_accessible_items(
      std::vector<accessibility::AccessibleItem>* items) const override;
  std::expected<void, Error> perform_accessible_item_action(
      std::int32_t index, accessibility::AccessibleAction action,
      const Message& data) override;

  // Scripting (concept 13.11)
  Handler* resolve_specifier(Message* message, std::int32_t index,
                             const Message& specifier, std::uint32_t form,
                             std::string_view property) override;
  std::expected<void, Error> get_supported_suites(Message* data) override;
  void message_received(Message* message) override;

 private:
  struct Layout;  // the laid-out blocks for one width, see below
  std::shared_ptr<const ngui_helpcore::HelpSet> set_;
  std::optional<ngui_helpcore::Document> document_;
  std::unique_ptr<Layout> layout_;
  std::int32_t focused_link_ = -1;
  std::int32_t hovered_link_ = -1;
  bool compact_ = false;
};

}  // namespace ngui::help
```

**Layout.** For a width, the view turns the document into a list of laid-out blocks and caches it until the width, the
document, the look, the text system or the scale changes:

1. **Styles** come from the window's look: the body font is the look's plain font
   (`text::Font::of_role(FontRole::plain)`), headings are bold at 1.6, 1.35, 1.15 and 1.0 times its size for levels 1 to
   4, code uses the fixed font at 0.92 times. Spacing is in units of the body font's line height: 0.75 between
   paragraphs, 1.25 above headings, 1.5 for the indentation of lists and quotes. These factors are starting values for
   the snapshots to settle *(not tuned)*.
2. **Text blocks** (paragraphs, headings, list items, table cells): the inline children are flattened into one UTF-8
   string and a list of `text::TextStyleRun`s ([`text/text_layout.hpp:35-40`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/text/text_layout.hpp#L35-L40)): a run per change of font or color. Strong
   text takes the bold face. **Emphasis** takes the italic face if the text system has one; the bundled fonts have none
   ([D-8](#21-open-decisions)). Code spans take the fixed font and a background drawn behind their selection rectangles.
   Links take the color role `link_text` (`link_visited` once visited in this session). Alongside the runs, the view
   keeps the byte ranges of links and of highlighted terms. A `text::TextLayout` is built with the block's width
   (`TextLayoutOptions::width`), and line breaking, bidirectional order and shaping come from it.
3. **Lists** reserve the indentation; bullets (`•`, `◦`, `▪` by depth) and numbers are laid out as separate small
   `TextLayout`s aligned to the first line's baseline.
4. **Quotes and admonitions** are indented with a 3-pixel bar on the leading side. Admonitions get a title line ("Note",
   "Tip", "Important", "Warning", "Caution", translated) and the bar color of a role: `control_highlight` for note and
   tip, `link_text` for important, `failure` for warning and caution ([`look/palette.hpp:63`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/look/palette.hpp#L63)). The choice is open for
   review in the snapshots.
5. **Code blocks** use the fixed font, wrap long lines and get the background `control_background`.
6. **Tables:** each column's minimum width is its longest word, its preferred width its longest cell; the available
   width is shared in proportion to the preferred widths but never below the minimum. If the minima do not fit, the
   table keeps them and the view becomes wider than its frame, which its `ScrollView` scrolls horizontally. The header
   row is bold; cell borders use `control_border`.
7. **Images:** SVG is rendered with `gfx::VectorIconRenderer::get_default()` ([`gfx/icon_utils.hpp:36-86`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/gfx/icon_utils.hpp#L36-L86)) into a
   `gfx::Bitmap` of the target size times the scale, QOI is decoded once with `ngui_helpcore::decode_qoi()`; both are
   cached per size and drawn with `gfx::Canvas::draw_image()` ([`gfx/canvas.hpp:180`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/gfx/canvas.hpp#L180), [`gfx/bitmap.hpp:194`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/gfx/bitmap.hpp#L194)). Without a
   renderer the alt text is shown in a frame. Inline images are drawn as their alt text in version 1, because
   `TextLayout` cannot reserve space for an object inside a line ([D-10](#21-open-decisions)).
8. **Rules** are a line of `control_border` across the width.

`has_height_for_width()` returns `true`; `get_height_for_width()` lays out at the width asked for and returns the height
of the result as minimum, maximum and preferred height.

**Drawing.** The background is `document_background`, text `document_text`. `draw()` walks only the blocks that
intersect the update rectangle and draws each text block with `TextLayout::draw()` ([`text/text_layout.hpp:247-257`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/text/text_layout.hpp#L247-L257)) at
its origin. Highlighted terms get the background `control_highlight` behind their selection rectangles
(`TextLayout::selection_rects()`, [`text/text_layout.hpp:234`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/text/text_layout.hpp#L234)).

**Interaction.**

- Over a link the cursor is `StandardCursor::follow_link` ([`cursor.hpp:40`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/cursor.hpp#L40)) and the link takes `link_hover`; pressing it
  takes `link_active`; releasing it over the same link activates it.
- The view is navigable. Tab and Shift+Tab move between its links (the focused link gets a frame in
  `keyboard_navigation`); at the first or last link they leave the view. Enter or Space activates the focused link.
- Page Up, Page Down, Home, End and the arrow keys scroll its `ScrollView`.
- **Activating a link** sends the link message ([section 13.10](#1310-messages)) to the link target; the help window or
  the popup decides what happens. The view itself does not navigate, so the same view serves the main window, secondary
  windows, panes and popups.

**Accessibility.** `get_accessible_info()` reports the role `document` with the topic's title as name.
`get_accessible_items()` reports one item per block, with `AccessibleItem::parent` giving the structure
([`accessibility/accessibility.hpp:225-235`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/accessibility/accessibility.hpp#L225-L235)): headings with role `heading` and their level, paragraphs with role
`paragraph` and their text as value, lists and list items, tables, rows and cells with their indices, images with role
`image` and their alt text as name, and every link with role `link` as a child of its block, its frame from the
selection rectangles of its range. `perform_accessible_item_action()` with `click` on a link activates it. The roles
`document`, `heading`, `paragraph` and `link` are new ([section 6.4](#64-accessibility-roles)).

### 13.3 `HelpWindow`

```cpp
// libngui/libngui/help/help_window.hpp
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include <libngui/help/export.hpp>
#include <libngui/window.hpp>
#include <libngui_helpcore/help_set.hpp>

namespace ngui::help {

class DocumentView;

/// What a help window shows besides the document.
enum class HelpWindowKind : std::uint8_t {
  /// Toolbar, navigation (contents, index, search) and content; hidden when
  /// closed, not destroyed (concept 13.3).
  main,
  /// Content only; reused while open, destroyed when closed (concept 13.4).
  secondary
};

/// A window that shows help (concept sections 13.3 and 13.4). Made and run by
/// the HelpController; applications do not create it themselves.
class LIBNGUI_HELP_EXPORT HelpWindow : public Window {
 public:
  /// A hidden help window.
  /// \param frame The content area, in screen coordinates.
  /// \param kind Main or secondary.
  /// \param key For a secondary window the name the application chose
  /// (show_help_in()); empty for the main window. The window's title comes
  /// from the help set and the topic.
  /// \param set The help set to show.
  HelpWindow(gfx::Rect frame, HelpWindowKind kind, std::string_view key,
             std::shared_ptr<const ngui_helpcore::HelpSet> set);
  ~HelpWindow() override;

  [[nodiscard]] HelpWindowKind kind() const;

  // Looper and Window
  void message_received(Message* message) override;
  bool quit_requested() override;
  Handler* resolve_specifier(Message* message, std::int32_t index,
                             const Message& specifier, std::uint32_t form,
                             std::string_view property) override;
  std::expected<void, Error> get_supported_suites(Message* data) override;

 private:
  void show_topic(const ngui_helpcore::TopicLocation& topic, bool add_to_history);
  void go_back();
  void go_forward();
  void sync_contents();
  void run_search();  // the field's text and the checked tags
  void rebuild_filter();  // check boxes from set_->tag_groups()
  void filter_index(std::string_view prefix);
  void link_activated(const Message& link);
  void set_help_set(std::shared_ptr<const ngui_helpcore::HelpSet> set);

  HelpWindowKind kind_;
  std::shared_ptr<const ngui_helpcore::HelpSet> set_;
  std::vector<ngui_helpcore::TopicLocation> history_;
  std::size_t history_position_ = 0;
  std::vector<std::string> checked_tags_;  // kept across help set changes
  DocumentView* document_ = nullptr;
};

}  // namespace ngui::help
```

**Structure of the main window.** Every view has a name, so that the window can be addressed, scripted, tested and
linted like any other ([section 6.1](#61-addressing-views)):

```
help                                  GroupView, vertical
  toolbar                             GroupView, horizontal
    back, forward, home               Buttons with icons and tooltips
  [1]                                 SplitView (made by add_split(), unnamed)
    navigation                        TabView
      contents_scroll / contents      ScrollView / OutlineListView
      index_page                      GroupView: index_field (TextField),
                                        index_scroll / index (ListView)
      search_page                     GroupView: search_field (TextField),
                                        filter_toggle (CheckBox "Filter"),
                                        filter (GroupView: per tag group a
                                          GroupBox named by the group's id,
                                          per tag a CheckBox named by its id),
                                        search_status (Label),
                                        results_scroll / results (ListView)
    document_scroll / document        ScrollView / DocumentView
```

**Behavior.**

- **Showing a topic** (`msg_help_show`, a link, the contents, the index, a search hit): the document view gets the
  document from the help set, scrolls to the anchor, the window's title becomes "help set title – topic title", the
  topic goes into the history (after the current position, dropping the forward part), and the contents select the
  topic's first entry (`HelpSet::toc_path()`), expanding its parents. That is JavaHelp's synchronized contents.
- **Back and forward** move in the history and restore the visible anchor of each entry
  (`DocumentView::visible_anchor()`), not only the topic. Alt+Left and Alt+Right do the same.
- **Index:** typing in `index_field` selects the first entry, in index order, whose folded text starts with the folded
  input (`HelpSet::find_keyword()`); Enter or a double click opens the entry's target, or a list of targets if it has
  several.
- **Search:** Enter in `search_field` runs `HelpSet::search()` on the window's thread; `results` lists title and
  snippet, `search_status` says how many hits and whether the search was relaxed. Opening a hit shows the topic at the
  hit's section with the query terms highlighted. If the text contained quotes and the result reports
  `phrases_approximated`, `search_status` adds "Phrases were searched as single words."
- **Filter by tags:** if the help set has tags (`HelpSet::tag_groups()`), the search page shows `filter_toggle`;
  checking it shows `filter` with a group box per tag group and a check box per tag, labeled with the tag's label and
  its number of topics ("Linux (12)"). Changing a check box runs the search again at once, with the checked tags as
  `TagFilter::require`. With an empty search field and at least one tag checked, the results list the topics of those
  tags by title. `search_status` names the checked tags even when `filter` is hidden, so that a filter is never active
  unseen. The checked tags survive a change of the help set, except for ids the new set does not have. Group boxes and
  check boxes are named by their ids, so a tag can be addressed, for example `search_page/filter/platform/linux`
  ([section 6.1](#61-addressing-views)). The widgets exist in NewGUI: `CheckBox` ([`widgets/check_box.hpp:27`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/widgets/check_box.hpp#L27)) and
  `GroupBox` with a label in its border ([`widgets/group_box.hpp:22-24`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/widgets/group_box.hpp#L22-L24)).
- **Topics in the source language:** a topic shown from the fallback ([section 15](#15-languages)) gets a line above it:
  "This topic is not available in your language."
- **Closing the main window hides it** (JavaHelp's main window is not destroyed). `quit_requested()` returns `true` only
  when the asking message has a waiting sender (`Message::is_source_waiting()`, [`message.hpp:202`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/message.hpp#L202)): that is the
  application asking every window before it quits ([`application.cpp:632-644`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/application.cpp#L632-L644)), and the help window must not refuse it. A
  click on the close button gets `false`, and the window hides. *(That the close button posts the message without a
  waiting sender is an assumption to check.)*
- The window keeps its frame for the session; the controller remembers it when the window is hidden.

### 13.4 Secondary windows

A secondary window shows one document without navigation; the controller keeps it under a key the application chose.
`show_help_in("shortcuts", topic)` shows the topic in the secondary window named `shortcuts`, creating it if no window
of that name is open; while it is open, further calls reuse it. Closing it destroys it. Links inside it open their
target in the same window. That is JavaHelp's secondary window.

### 13.5 Popup help

```cpp
// libngui/libngui/help/help.hpp (excerpt)
/// Shows \a topic's popup content (concept 7.5) in a popup of \a near's
/// window, below \a near or, if there is no room, above it. On the thread of
/// \a near's window. Replaces a popup that this function opened before.
/// \param near The view the popup belongs to.
/// \param topic The topic, with the anchor of the section to show, if any.
/// \return Nothing; ErrorCode::not_found if the help set has no such topic.
LIBNGUI_HELP_EXPORT std::expected<void, Error> show_popup_help(
    View& near, const ngui_helpcore::TopicRef& topic);
/// Closes the popup of show_popup_help() in \a window, if one is open.
LIBNGUI_HELP_EXPORT void close_popup_help(Window& window);
```

The popup is a `GroupView` with a compact `DocumentView` (`set_excerpt()`), at most 360 logical pixels wide and as high
as its content up to half the screen, with a frame in `control_border` and the background `tool_tip_background`. It is
opened with `Window::open_popup()` ([`window.hpp:701-711`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/window.hpp#L701-L711)) at a frame in screen coordinates computed from `near`'s frame
(`View::convert_to_window()`, `Window::convert_to_screen()`, [`window.hpp:410`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/window.hpp#L410)). Its last line is a link "More…" that
opens the topic in the main help window and closes the popup. The context help filter closes it ([section
13.7](#137-contexthelpfilter)).

### 13.6 `HelpPane`

JavaHelp's embeddable help windows correspond to a view that an application places in one of its own windows, for
example as a side panel:

```cpp
// libngui/libngui/help/help_pane.hpp
#pragma once

#include <cstdint>
#include <memory>
#include <string_view>

#include <libngui/help/export.hpp>
#include <libngui/view.hpp>
#include <libngui_helpcore/help_set.hpp>

namespace ngui::help {

/// What a pane shows besides the document.
enum class HelpPaneStyle : std::uint8_t {
  document_only,    ///< The document with back and forward buttons.
  with_navigation   ///< Also the contents, index and search, in tabs above it.
};

/// Help inside an application window (concept 13.6): the parts of the main
/// help window as a view. Navigation happens inside the pane.
class LIBNGUI_HELP_EXPORT HelpPane : public View {
 public:
  /// \param name Its name.
  /// \param style What it shows.
  /// \param set The help set; nullptr for the controller's current one.
  HelpPane(std::string_view name, HelpPaneStyle style,
           std::shared_ptr<const ngui_helpcore::HelpSet> set = nullptr);
  ~HelpPane() override;

  /// Shows \a topic in the pane.
  /// \return ErrorCode::not_found if the help set has no such topic.
  std::expected<void, Error> show(const ngui_helpcore::TopicRef& topic);

  void message_received(Message* message) override;
};

}  // namespace ngui::help
```

The main help window is built from the same parts as a pane with navigation, so both behave the same.

### 13.7 `ContextHelpFilter`

```cpp
// libngui/libngui/help/context_help_filter.hpp
#pragma once

#include <memory>

#include <libngui/help/export.hpp>
#include <libngui/message_filter.hpp>
#include <libngui_helpcore/help_set.hpp>

namespace ngui {
class Addressable;
class View;
class Window;
}  // namespace ngui

namespace ngui::help {

/// A common filter of one window (concept 5.3, 5.4): F1 and the Help key show
/// the focused element's help in the help window; Shift+F1 switches to
/// "What's this?" mode, in which the next click shows popup help for the
/// clicked element. Added with enable_context_help(); runs on the window's
/// thread.
class LIBNGUI_HELP_EXPORT ContextHelpFilter : public MessageFilter {
 public:
  /// \param window The window it is added to; not owned.
  explicit ContextHelpFilter(Window& window);
  ~ContextHelpFilter() override;

  FilterResult filter(Message* message, Handler** target) override;

  /// Switches "What's this?" mode on, as Shift+F1 does (for a Help menu item).
  void enter_whats_this();
  /// Switches it off.
  void leave_whats_this();
  [[nodiscard]] bool in_whats_this() const;

 private:
  FilterResult key_down(const Message& message);
  FilterResult mouse_down(const Message& message);
  // The element is the view or, for an ItemContainer, its item (6.1.9).
  void show_context_help(const Addressable* element);
  void show_popup_for(View& view, const Addressable& element);

  Window* window_;
  bool whats_this_ = false;
};

}  // namespace ngui::help
```

What `filter()` does, by message:

| Message | Condition | Action | Result |
|---|---|---|---|
| `msg_key_down` | key `f1_key_code` or `help_key_code`, no modifier | close a popup; `show_context_help()` for `window.current_focus()`, or its current item if it is an `ItemContainer` with one | `skip` |
| `msg_key_down` | the same with Shift | toggle "What's this?" mode | `skip` |
| `msg_key_down` | Escape, in the mode or with a popup open | leave the mode, close the popup | `skip` |
| `msg_mouse_down` | in the mode | `window.find_view(window.content_point(where))` ([section 6.3](#63-content-coordinates-in-filters)), and the item at that point if the view is an `ItemContainer`; popup for that element beside the view; leave the mode | `skip` |
| `msg_mouse_down` | a popup is open and the click is outside it | close the popup | `dispatch` |
| `msg_window_activated` | `"active"` is false | leave the mode, close the popup | `dispatch` |
| anything else | – | – | `dispatch` |

`show_context_help()` forms `ngui::name_path(*element)` ([section 6.1.5](#615-the-addressable-interface)), calls
`HelpSet::resolve_context()` on the current help set ([section 13.9](#139-helpcontroller-and-the-application-api)) and
sends `msg_help_show` to the controller. Without a focused view it shows the default topic. In the mode, the cursor is
the Haiku help cursor drawn from `libngui/data/cursors/haiku/cursor-22px/Help.svg` with `Cursor::from_svg()`
([`cursor.hpp:111-112`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/cursor.hpp#L111-L112), [ADR-071](../adr/071-cursors.md)), because SDL has no help cursor and would show the arrow ([`cursor.hpp:30-33`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/cursor.hpp#L30-L33)). It is set
with `Application::set_cursor()` ([`application.hpp:232-235`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/application.hpp#L232-L235)); views with a cursor of their own, such as text fields,
keep theirs while the mouse is over them. A window-wide cursor override would remove that inconsistency and is a
possible later addition to the core.

### 13.8 Actions

A link `action:print` asks the application to do something. The application registers each action it offers, with the
message to send and its target:

```cpp
help::register_action("print", std::make_unique<Message>(msg_print), Messenger(main_window));
```

The controller keeps the table. A link to an action that is not registered is drawn as plain text, never as a dead link.
An action can only send a message the application registered; help content cannot invent one. This is the only way help
content can cause an effect in the application ([section 16.3](#163-content-is-data)).

### 13.9 `HelpController` and the application API

```cpp
// libngui/libngui/help/help.hpp
#pragma once

#include <cstdint>
#include <expected>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include <libngui/error.hpp>
#include <libngui/help/export.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui_helpcore/help_set.hpp>
#include <libngui_helpcore/topic.hpp>

namespace ngui {
class Application;
class View;
class Window;
}  // namespace ngui

namespace ngui::help {

/// Show a topic (concept 13.10).
inline constexpr std::uint32_t msg_help_show = four_char_code("_HSH");
/// A link in a DocumentView was activated.
inline constexpr std::uint32_t msg_help_link = four_char_code("_HLK");
/// Search the help in the main help window.
inline constexpr std::uint32_t msg_help_search = four_char_code("_HSR");
/// The help set was loaded again (other languages); to help windows.
inline constexpr std::uint32_t msg_help_set_changed = four_char_code("_HSC");

/// How the application's help is found.
struct HelpOptions {
  /// The help domains, the application's first, then its plugins'.
  std::vector<std::string> domains;
  /// Directories with <language>/<domain>.nguihelp; empty for the defaults:
  /// "help" beside the executable and "../share/help" from it (concept 15).
  std::vector<std::filesystem::path> directories;
};

/// Loads the help set in the user's preferred languages
/// (locale::LocaleRoster::preferred_languages()) and adds the HelpController
/// to \a app's looper. On the application's thread, in ready_to_run() or
/// before run().
/// \param app The application.
/// \param options Domains and directories.
/// \return Nothing; the errors of ngui_helpcore::load_help_set(), converted,
/// e.g. ErrorCode::not_found if the application's help is not installed.
LIBNGUI_HELP_EXPORT std::expected<void, Error> install(Application& app,
                                                       HelpOptions options);

/// Loads the help set again, e.g. after the preferred languages changed; open
/// help windows switch to it. From any thread.
LIBNGUI_HELP_EXPORT std::expected<void, Error> reload();

/// The current help set; nullptr before install(). From any thread.
[[nodiscard]] LIBNGUI_HELP_EXPORT std::shared_ptr<const ngui_helpcore::HelpSet>
current_help_set();

/// Shows \a topic in the main help window. From any thread.
/// \return Nothing; ErrorCode::not_found before install().
LIBNGUI_HELP_EXPORT std::expected<void, Error> show_help(
    const ngui_helpcore::TopicRef& topic);
/// Shows the default topic in the main help window. From any thread.
LIBNGUI_HELP_EXPORT std::expected<void, Error> show_help_contents();
/// Shows the main help window with \a query in its search and the tags
/// \a tags (ids) checked in its filter, replacing the checked ones; runs the
/// search (concept 13.3). From any thread.
LIBNGUI_HELP_EXPORT std::expected<void, Error> search_help(
    std::string_view query, std::vector<std::string> tags = {});
/// Shows \a topic in the secondary window named \a window_name. From any
/// thread.
LIBNGUI_HELP_EXPORT std::expected<void, Error> show_help_in(
    std::string_view window_name, const ngui_helpcore::TopicRef& topic);

/// Adds the ContextHelpFilter to \a window: F1, the Help key and Shift+F1.
/// On \a window's thread or before it runs.
LIBNGUI_HELP_EXPORT void enable_context_help(Window& window);
/// Switches \a window into "What's this?" mode, as Shift+F1 does; for a Help
/// menu item. On \a window's thread.
LIBNGUI_HELP_EXPORT void enter_whats_this(Window& window);

/// Offers \a message to help content as the action \a name (concept 13.8).
/// From any thread.
LIBNGUI_HELP_EXPORT void register_action(std::string_view name,
                                         std::unique_ptr<Message> message,
                                         Messenger target);

/// Shows popup help; see concept 13.5.
LIBNGUI_HELP_EXPORT std::expected<void, Error> show_popup_help(
    View& near, const ngui_helpcore::TopicRef& topic);
/// Closes the popup of show_popup_help() in \a window, if one is open.
LIBNGUI_HELP_EXPORT void close_popup_help(Window& window);

/// ngui_helpcore's error as an ngui::Error (the codes have the same names).
[[nodiscard]] LIBNGUI_HELP_EXPORT Error to_error(const ngui_helpcore::Error& error);

}  // namespace ngui::help
```

The `HelpController` is a `Handler` that `install()` adds to the application's looper; it is an implementation detail
behind these functions (`ngui::help::details`), not part of the public API. It holds:

- the **current help set** in a `std::atomic<std::shared_ptr<const HelpSet>>`, which any thread reads without a lock,
  and which `reload()` replaces;
- the **messenger of the main help window**, if it has been created, and the frame it had when it was hidden;
- the **secondary windows** by name, as messengers;
- the **action table**.

Its `message_received()` handles `msg_help_show` (create or reuse the window and forward), `msg_help_search` and
`msg_help_set_changed`. The functions above reach it through a messenger to the application's looper, so they work from
any thread.

### 13.10 Messages

| Code | Sent by → to | Fields |
|---|---|---|
| `msg_help_show` | functions, filter, links → controller → help window | `"domain"`, `"topic"`, `"anchor"` (strings); `"window"` (string, a secondary window's name; absent for the main window); `"highlight"` (strings, optional: search terms) |
| `msg_help_link` | `DocumentView` → its link target | `"kind"` (`"topic"`, `"external"`, `"action"`), `"domain"`, `"topic"`, `"anchor"`, `"target"` (URL or action name) |
| `msg_help_search` | `search_help()` → controller → main window | `"query"` (string); `"tags"` (strings, optional: tag ids to check in the filter) |
| `msg_help_set_changed` | controller → help windows | none; they fetch `current_help_set()` |

The codes start with `_` like the toolkit's own ([`app_defs.hpp`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/app_defs.hpp), for example `msg_about_requested =
four_char_code("_ABR")`, line 80).

### 13.11 Scripting

The help window answers these properties besides those of every window and view (`PropertyInfoEntry`,
[`property_info.hpp:26-38`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/property_info.hpp#L26-L38)):

| Property | Commands | Specifier | Type | Meaning |
|---|---|---|---|---|
| `Topic` | get, set | direct | string | The topic shown, as `domain:topic#anchor`; setting it shows that topic. |
| `Search` | get, set | direct | string | The search text; setting it runs the search and shows the results tab. |
| `Tags` | get, set | direct | string list | The checked tags of the filter, as ids; setting them runs the search. |
| `Hits` | count | direct | int32 | The number of search results. |
| `History` | get | direct | string list | The history, oldest first. |

`DocumentView` answers `Topic` (get) and `Text` (get: the document's plain text). Example with `ngui-hey`:

```
ngui-hey example set Topic of Window "Example Help" to "example:printing.copies#collate"
ngui-hey example get Text of View "document" of Window "Example Help"
```

Windows are found by title ([ADR-082](../adr/082-scripting.md)), and the help window's title is translated; a script that must work in every
language addresses it by index or through the application's own scripting.

### 13.12 Favorites and glossary (later)

JavaHelp 2.0.05 has two navigators that its feature overview does not list ([section
2.1](#21-compared-with-the-source-code-of-javahelp-2005)). Both fit this concept; they come after phase 5 ([section
20](#20-implementation-phases)).

**Favorites** ([D-18](#21-open-decisions)). A tab `favorites` in the main window's navigation and a toolbar button "Add
to Favorites" keep the user's own list of topics. Each entry is a `TopicLocation` with the title it had when it was
added and an optional name the user gives it.

- The list belongs to the user, not to the help set, so it survives updates of the help. An entry whose topic no longer
  exists (`HelpSet::has_topic()`) is shown disabled, with an offer to remove it.
- JavaHelp keeps the favorites of all applications in one file, `~/.JavaHelp/Favorites.xml`
  ([`FavoritesView.java:162-163`](https://github.com/javaee/javahelp/blob/2.0_05/jhMaster/JavaHelp/src/new/javax/help/FavoritesView.java#L162-L163)). Here each application keeps its own, since topic references only mean something within
  its help set.
- NewGUI has no API yet for a per-user settings directory; only the remote control derives a runtime directory, for its
  socket ([`remote/remote_control.hpp:52`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/remote/remote_control.hpp#L52)). Favorites need that core addition first.
- The window's `Favorites` scripting property (get: the list as `domain:topic#anchor` strings) and messages to add and
  remove entries follow the pattern of [section 13.11](#1311-scripting).

**Glossary** ([D-19](#21-open-decisions)). JavaHelp shows a glossary as a navigator: a list of terms with the definition
beside it. Here a glossary needs no navigator of its own:

- A glossary is a topic whose sections are the terms, each with an explicit anchor (`## Collate {#collate}`). It is
  listed in the contents like any topic and found by the index and the search.
- What is missing is a link that shows a section in a popup instead of opening its topic, so that a term in running text
  explains itself where it stands: `[collate](../popup:glossary#collate)`. The popup is the one of "What's this?" ([section
  13.5](#135-popup-help)), opened beside the link.
- This needs a new link kind `popup` in the format ([section 9.3](#93-records)), a minor version, since readers of
  version 1.0 would refuse an unknown kind. The compiler checks the target like any topic link.
## 14. Threads

| Who | Thread | Reads | Writes |
|---|---|---|---|
| `ContextHelpFilter` | the window it belongs to | its own window's views; the current help set | popups of its own window; messages to the controller |
| `DocumentView` in a popup or `HelpPane` | the window it is in | the help set it holds | nothing outside the view |
| `HelpController` | the application's | the help set, its tables | the current help set (atomic), window messengers |
| `HelpWindow` | its own, started with `Looper::run()` | the help set it holds | its own views |
| `HelpSet`, `Package` | any | immutable data | nothing |

- **Between windows only messages** ([`CONVENTION.md` N2.4](https://github.com/dirkjink/NewGUI/blob/main/CONVENTION.md#n2-api-rules)): the filter reads only its own window and sends
  `msg_help_show`; it never touches a help window. `show_help()` and its siblings send without waiting for a reply, so
  no window blocks on another.
- **One immutable help set, shared.** `install()` and `reload()` publish a new `std::shared_ptr<const HelpSet>` through
  an atomic; readers take a copy. A `DocumentView` keeps the set it shows, so a document never refers to a package that
  was released by a reload; the help windows switch to the new set when they receive `msg_help_set_changed`.
- **Search runs on the help window's thread.** With the budget of [section 18](#18-performance-budgets) it does not hold
  up the window noticeably. If measurements show otherwise, the search moves to a looper of its own, which answers with
  the result as a message ([D-11](#21-open-decisions)); the API of `HelpSet` allows that, since `search()` is `const`
  and allocates per call.

## 15. Languages

**Where packages are.** `HelpOptions::directories` defaults to `help` beside the executable and `../share/help` from it,
the counterpart of the catalogs' `locale` and `../share/locale` ([`locale/locale_roster.hpp:83-87`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/locale/locale_roster.hpp#L83-L87), [ADR-049](../adr/049-translations.md)). A package's
path is `<directory>/<language>/<domain>.nguihelp`, in gettext's language form. This is also where `ngui_add_help()`
puts packages in the build tree and in an installation ([section 8.5](#85-cmake-integration)). GNOME installs Mallard
help in a similar layout, `share/help/<language>/<application>` *(not verified)*.

**Which language.** `install()` passes `LocaleRoster::get_default().preferred_languages()`: `NGUI_LANGUAGE`, then
gettext's variables, each language followed by its language alone ([`locale/locale_roster.hpp:28-33`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/locale/locale_roster.hpp#L28-L33)). `load_help_set()`
takes the first language in which the application's domain has a package; plugins' domains come in the same language if
they have it, otherwise in their source language. `x-pseudo`, the pseudo-localization of the catalogs, has no help
packages and is skipped.

**Missing topics.** A translation compiled with `--allow-missing` may lack topics. The help set then shows the source
language's topic (`HelpSet::is_fallback()`), the window says so, and search covers it in its source language. Whether
such packages are allowed at all is decision [D-4](#21-open-decisions).

**Changing languages.** `LocaleRoster::set_preferred_languages()` does not notify anyone at `f466a2d`. An application
that offers a language switch calls `help::reload()` after it.

**The help window's own texts** (buttons, tabs, admonition titles, "More…", the fallback note) are translated with
`LIBNGUI_TRANSLATE()` in libngui's catalog, like the texts of `widgets::Alert` and `widgets::FilePanel`.

## 16. Security and robustness

### 16.1 Threat model

Help packages are files installed with the application. They may be damaged, and an attacker who can write to the
installation can replace them. Reading them must therefore never read outside the data, never run anything and never
take unbounded time or memory; the worst outcome of a bad package is that help is not available. Help content is shipped
with the application and is trusted to say what it says, but not to act: it cannot run code ([section
16.3](#163-content-is-data)).

### 16.2 Parsers and their fuzz targets

| Parser | Package | Fuzz target ([TEST-8](https://dirkjink.github.io/cmake-canonical/spec/testing/#test-8)) | Invariants checked |
|---|---|---|---|
| `Package::from_data()` | `libngui_helpcore` | `libngui_helpcore.package.fuzz` | no read outside the data; after a successful open, every accessor and a full walk of every document, contents and index succeed; `HelpSet::create()` and a few searches on the package succeed |
| `decode_qoi()` | `libngui_helpcore` | `libngui_helpcore.qoi.fuzz` | no read or write outside; output size equals width × height × 4; the pixel limit holds |
| `tokenize()`, `fold_case()` | `libngui_helpcore` | `libngui_helpcore.text.fuzz` | tokens lie inside the text on code point boundaries; output is valid UTF-8 for valid input |
| `parse_query()`, `HelpSet::search()` | `libngui_helpcore` | `libngui_helpcore.search.fuzz` (query text and a tag filter fuzzed on a fixed package with tags) | terminates; hits sorted; highlights inside their snippets; every hit passes the tag filter and contains no `must_not` word |
| `Address::parse()` | libngui | `libngui.addressable.fuzz` | parse and `to_string()` round-trip; no crash |
| manifest, front matter, selectors, `tags.md` | `ngui_helpc` | `ngui_helpc.front_matter.fuzz` | no crash; errors carry a position inside the input |
| `DocumentView` layout and drawing | `ngui::help` | `libngui.help.document_view.fuzz` (packages from the corpus of the package target, drawn on the dump backend at several widths) | terminates; no crash; every drawn rectangle finite |

Corpora start from packages the compiler makes of the test help trees, plus every finding ([TEST-9](https://dirkjink.github.io/cmake-canonical/spec/testing/#test-9)).

### 16.3 Content is data

- **No scripts, no HTML.** The document model has no element that runs anything.
- **External links** are restricted to `https`, `http` and `mailto`, by the compiler and again by the validation when a
  package is opened ([section 9.4](#94-what-the-validation-checks)), and opened by the system's handler through
  `Application::open_url()`, which checks the scheme a third time. The status line of the help window shows the URL
  while the mouse is over the link.
- **Actions** run only what the application registered ([section 13.8](#138-actions)).
- **Images** are decoded with size limits; SVG goes through the same renderer as the application's icons.

### 16.4 Limits

The limits of [appendix D.3](#d3-limits) are checked by the compiler (error H6xx) and by the validation. Searches read
at most 256 bytes of query text, use at most 16 tokens of all words together and expand each to at most 64 dictionary
terms; a tag filter holds at most 64 ids. What is cut is dropped, which widens the result ([section
11.5](#115-queries)). Layout cost is linear in the number of nodes of a topic, which is limited.

## 17. Tests and evidence

Every test carries the rationale block of [TEST-7](https://dirkjink.github.io/cmake-canonical/spec/testing/#test-7); tests are deterministic, with injected time and a
fixed text system.

### 17.1 `libngui_helpcore`

- **Format and validation:** a package built in the test from records, then every check of [section
  9.4](#94-what-the-validation-checks) violated one at a time, each refused with `bad_data` and a message naming it.
- **Documents:** walking documents of the test trees and comparing with the `--dump` text.
- **Context:** the table of [section 7.5](#75-context-selectors) as a parameterized test; precedence across packages.
- **Merging:** mount points, sorted index, diagnostics for missing domains and duplicate selectors.
- **Index order:** sort keys for German (*Abend*, *Ärger*, *Auto*), Swedish (*Zebra* before *Ärta*), Spanish (*nube*
  before *ñandú*) and the levels (*Bar*, *bar*, *Bär*); sub-entries after their main entry; `find_keyword()` with
  umlauts and `ß`.
- **Search:** tokenization on Unicode's word break test file; folding on [`CaseFolding.txt`](https://www.unicode.org/Public/UCD/latest/ucd/CaseFolding.txt); a set of queries with
  expected first hits on a test help tree, which is also where the ranking constants are tuned (`ß`/`ss`, compounds,
  typos without a hit).
- **Queries:** `parse_query()` as a table of texts and expected queries (a minus inside a word, `a - b`, unclosed
  quotes, negated phrases, blank text); the evaluation order of [section 11.5](#115-queries) with exclusions that are
  not expanded, phrases that widen and relaxing that never drops a `must_not` word.
- **Tags:** the filter as a parameterized table: alternatives within a group, all groups together, `all_when_untagged`
  for requirements and exclusions, unknown ids in `require` and in `exclude`, browsing by tag sorted by title; merging
  of vocabularies with the diagnostics of [section 12.7](#127-merging).
- **QOI:** the reference images of the format.

```cpp
TEST(HelpSetContext, TheNearestNamedAncestorWithAnEntryWins) {
  // What is tested: resolve_context() for the focused text input inside the
  //   text field "copies" of the print dialog of concept section 7.5.
  // Success criteria: The entry "print_dialog/copies" of topic
  //   printing.copies matches at level 2, not "print_dialog" at level 0.
  // Why it matters: F1 must show the help of the control the user is in,
  //   not of the dialog around it; the inner TextInput has no entry of its own.
  //
  // Given
  const auto set = test_help_set("print-dialog");  // compiled from tests/data
  const std::vector<std::string_view> path = {"print_dialog", "", "copies",
                                              "_input_"};
  // When
  const ngui_helpcore::ContextMatch match = set->resolve_context(path);
  // Then
  EXPECT_FALSE(match.is_default);
  EXPECT_EQ(match.topic.topic, "printing.copies");
  EXPECT_EQ(match.level, 2);
  EXPECT_EQ(match.name_count, 2);
}
```

```cpp
TEST(HelpSetSearch, AnExcludedWordIsMatchedExactlyAndNotExpanded) {
  // What is tested: search("drucken -druck") on a help tree in which
  //   topic a contains "drucken" and "druck", topic b "drucken" and
  //   "ausdruck", and topic c only "drucken".
  // Success criteria: b and c are found, a is not; "ausdruck" in b does
  //   not count as "druck", and the result is not relaxed.
  // Why it matters: an exclusion that went through the infix expansion
  //   would remove topics the user did not mean to exclude, without the
  //   user seeing why they are missing.
  //
  // Given
  const auto set = test_help_set("exclusion");  // compiled from tests/data
  // When
  const ngui_helpcore::SearchResult result = set->search("drucken -druck");
  // Then
  std::vector<std::string_view> found;
  for (const ngui_helpcore::SearchHit& hit : result.hits) {
    found.push_back(hit.topic.topic);
  }
  std::ranges::sort(found);
  EXPECT_EQ(found, (std::vector<std::string_view>{"b", "c"}));
  EXPECT_FALSE(result.relaxed);
}
```

### 17.2 `ngui-helpc`

- Diagnostics: one source tree per error code with the expected message, compared as text.
- Reproducibility: compile a tree twice, compare the bytes.
- Golden packages: the `--dump` text of the test trees as references, reviewed in pull requests like snapshots.
- The generated header compiles and contains exactly the explicit anchors and the tags, including ids that need a
  trailing `_` (`linux`), compiled once with `-std=gnu++23`.

### 17.3 Context coverage

The context map cannot be checked at build time, because views exist only in the running application. A function in
`ngui::help` checks it against a window, and a test of the application runs it for each of its windows:

```cpp
// libngui/libngui/help/coverage.hpp
/// What check_context_coverage() found in one window.
struct CoverageReport {
  /// Context selectors whose first name is a top view of the window but
  /// which match no view in it: probably renamed views.
  std::vector<std::string> unmatched_selectors;
  /// Addresses of focusable views (ViewFlag::navigable) that get only the
  /// default topic.
  std::vector<std::string> uncovered_views;
};

/// Checks \a set's context entries against \a window. On the window's thread.
[[nodiscard]] LIBNGUI_HELP_EXPORT CoverageReport check_context_coverage(
    const Window& window, const ngui_helpcore::HelpSet& set);
```

```cpp
TEST(ExampleHelp, EveryContextEntryOfThePrintDialogMatchesAView) {
  // What is tested: The context entries of the help against the print
  //   dialog of the example application, opened on the headless platform.
  // Success criteria: No selector that starts at the dialog is unmatched,
  //   and every focusable view of the dialog has a topic of its own.
  // Why it matters: Renaming a view breaks its help without a compiler
  //   error; this test is where that shows.
  //
  // Given
  test::TestEnvironment environment;
  test::FixedTextSystem text;
  ExampleApp app;
  test::Driver driver(app);
  ASSERT_TRUE(help::install(app, {.domains = {"example"},
                                  .directories = {test_help_directory()}})
                  .has_value());
  open_print_dialog(driver);
  const test::WindowRef dialog = driver.window("Print");
  // When
  help::CoverageReport report;
  ASSERT_TRUE(dialog.find_by_path("print_dialog")
                  .run([&](View& view) {
                    report = help::check_context_coverage(
                        *view.window(), *help::current_help_set());
                  })
                  .has_value());
  // Then
  EXPECT_TRUE(report.unmatched_selectors.empty())
      << ::testing::PrintToString(report.unmatched_selectors);
  EXPECT_TRUE(report.uncovered_views.empty())
      << ::testing::PrintToString(report.uncovered_views);
}
```

`ViewRef::run()` runs the check on the window's thread ([`test/driver.hpp:114-120`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/test/driver.hpp#L114-L120)). The second list can be relaxed with
an exclusion list where some views deliberately share the dialog's help.

### 17.4 GUI binding

- **Snapshots** of `DocumentView` with a test topic that uses every node kind, per look, backend and scale, with the
  fixed text system ([`CONVENTION.md` N6](https://github.com/dirkjink/NewGUI/blob/main/CONVENTION.md#n6-tests-evidence-and-api-documentation), `LIBNGUI_EXPECT_IMAGE_SNAPSHOT`), plus right-to-left text and a narrow width
  that forces wrapping in tables and code.
- **Items:** F1 on a named row of a list and on a tab shows the item's topic, on an unnamed row the list's; "What's
  this?" on a row opens the item's popup; `name_path()` and `resolve_address()` reach rows (`ListItem` names) and tabs
  (pages).
- **Layout snapshot and lint** of the help window (`test::layout_text()`, `test::lint()`, [`test/lint.hpp:96-120`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/test/lint.hpp#L96-L120)) across
  the default lint matrix, pseudo-localized included.
- **Behavior through the driver:** F1 on a focused control shows the expected topic in the help window (window title and
  the `Topic` property); Shift+F1 and a click open a popup with the expected section and do not press the clicked
  button; Escape closes it; back and forward; the index; a search with a relaxed result; a link to an action sends the
  registered message; an external link reaches the headless platform's URL record. F1 needs a driver function that sends
  a key code: today `Driver::key()` sends text and named keys only ([`test/driver.hpp:358-364`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/test/driver.hpp#L358-L364)), so the test kit gets
  `Driver::key_code(std::int32_t code, ModifierFlags modifiers)`.
- **Accessibility:** the accessibility tree of a help window (`WindowRef` gives it, [`test/driver.hpp:209-213`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/test/driver.hpp#L209-L213)) contains
  the document with headings, links and their levels.
- **Scripting:** `Topic`, `Search`, `Hits`, `History` through messages, as the list view's tests do
  ([`tests/api/list_view_test.cpp:1431-1439`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/tests/api/list_view_test.cpp#L1431-L1439)).
- **Threads:** a stress test reloads the help set while two windows ask for context help, under ThreadSanitizer in the
  sanitizer preset.

## 18. Performance budgets

All figures are **budgets to be confirmed by measurement**, not measurements. Each gets a benchmark in `ngui_bench` with
a generated help tree of 1,000 topics and a realistic one of 200.

| Operation | Budget | Why it matters |
|---|---|---|
| Opening and validating a 5 MB package | < 10 ms | F1 at start-up must not wait; validation is linear |
| `HelpSet::create()` for three packages | < 5 ms | Merging contents, index and statistics |
| `resolve_context()` | < 50 µs | Runs in the filter on every F1 |
| `search()` with an infix expansion over 30,000 terms | < 10 ms | Runs on the help window's thread ([section 14](#14-threads)) |
| Layout of a long topic (5,000 words) at one width | < 15 ms | Window resizing re-lays out; the cache avoids repeats |
| Compiling 200 topics in two languages | < 1 s | Runs on every change of the sources ([section 8.6](#86-structure-of-the-compiler)) |

## 19. Build, packages and repository structure

### 19.1 Packages and targets

The names follow the template's naming rules ([CMK-7](https://dirkjink.github.io/cmake-canonical/spec/cmake/#cmk-7), [structure guide, section "Naming"](https://dirkjink.github.io/cmake-canonical/guide/structure/#naming)) and [ADR-134](../adr/134-names-of-the-template.md). They are provisional
([D-9](#21-open-decisions)).

| Element | GUI-free core | GUI binding | Compiler |
|---|---|---|---|
| Kind | library package | component of libngui | program package |
| Directory | `libngui_helpcore/libngui_helpcore/` | `libngui/libngui/help/` | `ngui_helpc/ngui_helpc/` |
| `project()` | `libngui_helpcore` | (part of `libngui`) | `ngui_helpc` |
| CMake target | `libngui_helpcore` | `libngui_help` (`libngui_add_library(help …)`) | `ngui_helpc` |
| Export, alias | `ngui_helpcore::ngui_helpcore` | `ngui::help` | `ngui_helpc::ngui_helpc` (imported executable) |
| Output | `libngui_helpcore.a` / `.so` | `libngui_help.a` / `.so` | `ngui-helpc` |
| C++ namespace | `ngui_helpcore` | `ngui::help` | `ngui_helpc_app` |
| Export macro | `LIBNGUI_HELPCORE_EXPORT` | `LIBNGUI_HELP_EXPORT` | – |
| Test switch | `LIBNGUI_HELPCORE_BUILD_TESTS` | `LIBNGUI_BUILD_TESTS` | `NGUI_HELPC_BUILD_TESTS` |
| CMake option | – | `LIBNGUI_WITH_HELP` | `NEWGUI_BUILD_HELPC` |
| vcpkg feature | `help` (libunibreak) | `help` | `helpc` (md4c, libpng, utf8proc) |

The GUI binding is a component of libngui rather than a package of its own because it is developed together with the
core's views and windows, like `ngui::svg` and `ngui::text`, and because a separate package would need the name
`libngui_help`, which the component's target already takes (`libngui_add_library()` names its targets `libngui_<name>`,
[`docs/feature-toggles.md`, section 2](../feature-toggles.md#2-cmake-options)).

### 19.2 Workspace

```cmake
# CMakeLists.txt of the workspace (excerpt)
add_subdirectory(libngui_helpcore)   # producer of libngui's help component
add_subdirectory(libngui)
add_subdirectory(ngui_hey)
add_subdirectory(ngui_replay)
if(NEWGUI_BUILD_HELPC)
    add_subdirectory(ngui_helpc)
endif()
```

`libngui_helpcore` comes first because libngui's help component links it ("Include producers before consumers"). libngui
finds it with `if(NOT TARGET ngui_helpcore::ngui_helpcore) find_package(libngui_helpcore …)` only when
`LIBNGUI_WITH_HELP` is on, and `libngui-config.cmake` declares the dependency with `find_dependency()` only when the
help component is installed.

### 19.3 vcpkg

```json
{
  "features": {
    "help": {
      "description": "In-application help: libngui_helpcore and ngui::help",
      "dependencies": [ "libunibreak" ]
    },
    "helpc": {
      "description": "The help compiler ngui-helpc",
      "dependencies": [ "md4c", "libpng", "utf8proc" ]
    }
  }
}
```

`libunibreak` comes from the overlay port of [ADR-132](../adr/132-libunibreak-overlay-port.md), as for `text`. QOI needs no port: decoder and encoder are ported
into the sources ([section 7.7](#77-images)). `md4c`, `libpng` and `utf8proc` are dependencies of a build tool: they do
not reach applications, and the SBOM of shipped dependencies ([ADR-099](../adr/099-vulnerability-scan.md)) does not list them. The presets `skia` and `docs`
would add both features; `base` adds `help` so that the core and its tests build in every CI job.

### 19.4 When help could move to a repository of its own

It stays in the workspace while it is developed together with libngui. Measurable criteria for moving parts out, with
the template's mechanism for [repositories of our own](https://dirkjink.github.io/cmake-canonical/guide/submodules/#external) (releases, `external/`):

- **`libngui_helpcore` and `ngui-helpc`:** when a second user outside NewGUI appears, or when the package format has had
  a stable major version for a release cycle. They do not link libngui, so moving them is mechanical: the directories
  move, the names stay.
- **`ngui::help`:** only when libngui publishes releases with `SameMajorVersion` compatibility, that is from 1.0
  ([`docs/RELEASE.md`](../RELEASE.md), ADR-142). The
  evidence: count, over the last pull requests, how many changed `libngui/libngui/help/` together with other parts of
  libngui; while that happens often, the component stays where it is.

## 20. Implementation phases

Each phase is one or a few pull requests on a feature branch, with tests, and leaves `main` working.

| Phase | Content | Depends on |
|---|---|---|
| 0 | ADRs: addressing ([D-1](#21-open-decisions), [D-2](#21-open-decisions), syntax, `Addressable`) and the help system (this concept's decisions) | – |
| 1 | Core: `Addressable`, `Address`, `address_of()`, `resolve_address()`, `name_path()`; `View` implements it; `path_specifier`; test kit and lint on addresses; lint warning `duplicate_sibling_name`; fuzz target for `Address::parse()` | 0 |
| 2 | `libngui_helpcore`: format, `Package` with validation, documents, QOI, tokens and folding, fuzz targets; `ngui-helpc` without search and context; `DocumentView` with snapshots; accessibility roles | 0 |
| 3 | Contents, index, tags, search and the query model in core and compiler; `HelpSet` with merging; benchmarks | 2 |
| 4 | `HelpWindow` (main and secondary) with the tag filter, `HelpController`, the application API, actions, `Application::open_url()`, `HelpPane` | 3 |
| 5 | Context: selectors in the compiler, `resolve_context()`, `ContextHelpFilter` with F1 and "What's this?", items inside views (`ItemContainer`, named `ListItem`, `ListView`, `TabView`), popups, key codes, `Window::content_point()`, `Driver::key_code()`, coverage check; the demo gets help | 1, 4 |
| 6 | Later: help on menu items ([section 6.6](#66-names-for-menu-items-later)) and rows of `ColumnListView`, favorites (after a settings directory in the core) and `popup:` links for glossaries ([section 13.12](#1312-favorites-and-glossary-later)), inline images, italic face, printing a topic | 5 |

Estimated size of phases 1 to 5 together: 8,000 to 15,000 lines including tests *(estimate, [section
4.5](#45-placement-a-repository-of-its-own-or-the-workspace))*.

## 21. Open decisions

| # | Decision | Options | Recommendation |
|---|---|---|---|
| D-1 | Names of views ([6.1.2](#612-names-generated-or-computed-decision-d-1)) | A: always a name, generated if none, `set_name()` refuses `""`; B: optional, computed steps for unnamed views | B |
| D-2 | Same names among siblings ([6.1.3](#613-uniqueness-among-siblings-decision-d-2)) | A: `add_child()` refuses; B: allowed, `name[k]` in addresses, lint warning | B |
| D-3 | Binding help to the UI ([4.4](#44-binding-help-to-the-user-interface)) | help id on views; selectors in the help sources | selectors |
| D-4 | Translations with missing topics ([15](#15-languages)) | refuse (H501 an error); allow with `--allow-missing` and show the source language | allow, with the note in the window |
| D-5 | Normalizing queries ([11.3](#113-normalization)) | none; NFC at run time | none until a test shows the need |
| D-6 | Raster images ([7.7](#77-images)) | SVG only; PNG converted to QOI, the decoder ported from [`qoi.h`](https://github.com/phoboslab/qoi/blob/ffb2d2cb74a1de60819b21b939f7209aa53e91c1/qoi.h); QOI through the vcpkg port `qoi` | QOI, ported |
| D-7 | Compression of packages ([9.1](#91-principles)) | none; per section | none until packages are measured |
| D-8 | Emphasis without an italic face ([13.2](#132-documentview)) | bundle an italic face with `ngui::text`; draw emphasis as regular; draw it in another color | bundle an italic face, since help text needs it |
| D-9 | Names of packages and namespaces ([19.1](#191-packages-and-targets)) | as proposed; others | the maintainer decides |
| D-10 | Inline images ([13.2](#132-documentview)) | alt text in version 1; inline objects in `TextLayout` | alt text first, inline objects as a core change later |
| D-11 | Where search runs ([14](#14-threads)) | the help window's thread; a looper of its own | the window's thread until a benchmark says otherwise |
| D-12 | Package container ([4.3](#43-package-container-requirements-and-established-formats)) | an own format modeled on `.mo`; FlatBuffers | the own format |
| D-13 | Search engine ([11.1](#111-an-own-search-or-an-existing-engine)) | own search over the precomputed index; SQLite FTS5 as a second file; a port from cpp-searchlib once it is released | own search |
| D-14 | Query syntax ([11.5](#115-queries)) | A: words only; B: words, `-word` and quotes, phrases approximated until the index has positions, `should` words and tags through the API; C: a query language with `AND`, `OR`, `NOT` and parentheses | B, with positions in a later minor format version |
| D-15 | What tags filter ([7.10](#710-tags)) | the search only; also the contents and the index, so that an application hides topics of other platforms or editions; an application's default filter, checked when the help window opens | the search only in version 1; the others once an application needs them, since hiding contents raises the question of links to hidden topics |
| D-16 | Order of the keyword index ([7.9](#79-keywords-and-the-index)) | case-folded bytes (puts *Ärger* after *Zylinder*); sort keys from the compiler: marks removed, tailorings for a few languages, three levels; ICU collation keys in the compiler (exact for every language, but keys of different ICU versions do not compare, which matters when an application and a plugin were compiled apart) | keys from the compiler with tailorings; ICU when a language needs more than a tailoring |
| D-17 | Help for items inside views ([6.1.9](#619-items-inside-views)) | only the help of the view that holds them; named items as `Addressable` with `ItemContainer`; help ids computed by code, like JavaHelp's `CSH.Manager` | named items, since computed ids would move the assignment of help back into code ([D-3](#21-open-decisions)) |
| D-18 | Favorites ([13.12](#1312-favorites-and-glossary-later)) | none; per application, after the core has a per-user settings directory; one file for all applications, as JavaHelp does | per application |
| D-19 | Glossary ([13.12](#1312-favorites-and-glossary-later)) | a navigator as in JavaHelp; a glossary topic plus `popup:` links; none | a glossary topic plus `popup:` links |

## Appendix A: a complete help source tree

```
help/
  help.manifest
  en/
    toc.md
    tags.md
    index.md
    printing/print-dialog.md
    printing/copies.md
    reference/shortcuts.md
    images/print-dialog.svg
  de/
    toc.md
    tags.md
    index.md
    printing/print-dialog.md
    printing/copies.md
    reference/shortcuts.md
```

`help/en/index.md`:

```markdown
---
title: Welcome to Example
keywords: [overview, getting started]
summary: What Example does and where to start.
---

# Welcome to Example

Example edits and prints documents. Start with
[the print dialog](printing.print-dialog) or press **F1** in any window
to get help for what you are doing.

> [!NOTE]
> Press **Shift+F1** and click a control to see what it does.
```

`help/en/tags.md` declares the tags of [section 7.10](#710-tags); the manifest lists `platform` under
`all_when_untagged`. `help/de/tags.md` has the same ids with German labels (`- Zielgruppe {#audience}`, `  -
Administratoren {#admin}`, …).

`help/en/printing/print-dialog.md`:

```markdown
---
title: The print dialog
keywords: [printing, print dialog, printer]
tags: [users]
context:
  - print_dialog
---

# The print dialog {#top}

![The print dialog with its settings](../images/print-dialog.svg)

| Setting | What it does |
|---|---|
| Copies | [How many copies](printing.copies) are printed. |
| Collate | [Whether copies are kept together](printing.copies#collate). |

[Open the print dialog](action:print)
```

## Appendix B: application integration

```cpp
#include <libngui/application.hpp>
#include <libngui/help/help.hpp>
#include <libngui/layout/layout_builder.hpp>
#include <libngui/locale/catalog.hpp>
#include <libngui/widgets/button.hpp>
#include <libngui/widgets/menu_bar.hpp>
#include <libngui/window.hpp>

#include <example/help_topics.hpp>  // generated by ngui_add_help()

namespace example_app {

using namespace ngui;

constexpr const char* translation_context = "Example";  // ADR-049
constexpr std::uint32_t msg_print = four_char_code("Prnt");
constexpr std::uint32_t msg_help_contents = four_char_code("HlpC");
constexpr std::uint32_t msg_whats_this = four_char_code("HlpW");
constexpr std::uint32_t msg_admin_help = four_char_code("HlpA");

class MainWindow : public Window {
 public:
  MainWindow() : Window(gfx::Rect{100, 100, 700, 500}, "Example") {
    auto menu_bar = std::make_unique<widgets::MenuBar>("menu bar");
    layout::builder::Menu<>(menu_bar.get())
        .add_menu(LIBNGUI_TRANSLATE("File"))
        .add_item(LIBNGUI_TRANSLATE("Print\u2026"), msg_print, 'P')
        .end()
        .add_menu(LIBNGUI_TRANSLATE("Help"))
        .add_item(LIBNGUI_TRANSLATE("Example Help"), msg_help_contents)
        .add_item(LIBNGUI_TRANSLATE("What's This?"), msg_whats_this)
        .add_item(LIBNGUI_TRANSLATE("Help for Administrators"), msg_admin_help)
        .end();
    // … the window's content, with named views
    help::enable_context_help(*this);  // F1, Help key, Shift+F1
  }

  void message_received(Message* message) override {
    switch (message->what) {
      case msg_help_contents:
        (void)help::show_help_contents();
        return;
      case msg_whats_this:
        help::enter_whats_this(*this);
        return;
      case msg_admin_help:
        // All topics tagged "admin", by title (concept 7.10, 11.5).
        (void)help::search_help("", {std::string(example::help_topics::tags::admin)});
        return;
      default:
        Window::message_received(message);
    }
  }
};

// A dialog's Help button opens its topic; F1 inside the dialog finds the
// topic of the focused control through the selectors.
std::unique_ptr<widgets::Button> help_button() {
  auto button = std::make_unique<widgets::Button>(
      "help", LIBNGUI_TRANSLATE("Help"), std::make_unique<Message>(msg_help_contents));
  // Instead of the message, the button can call show_help() directly:
  //   help::show_help(example::help_topics::printing_print_dialog);
  return button;
}

class ExampleApp : public Application {
 public:
  ExampleApp(int argc, char** argv)
      : Application("application/x-vnd.example", argc, argv) {}

  void ready_to_run() override {
    if (auto installed = help::install(*this, {.domains = {"example"}, .directories = {}});
        !installed.has_value()) {
      // No help installed: the Help menu items show an alert instead.
    }
    auto window = std::make_unique<MainWindow>();
    help::register_action("print", std::make_unique<Message>(msg_print),
                          Messenger(window.get()));
    window->show();
    (void)Looper::run(std::move(window));
  }
};

}  // namespace example_app
```

The menu builder is the one the demo uses ([`ngui_demo/ngui_demo/ngui_demo.cpp:627-640`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/ngui_demo/ngui_demo/ngui_demo.cpp#L627-L640)); starting the window follows the
demo's `ready_to_run()` ([`ngui_demo/ngui_demo/ngui_demo.cpp:1140-1144`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/ngui_demo/ngui_demo/ngui_demo.cpp#L1140-L1144)).

## Appendix C: `ngui-helpc` reference

```
ngui-helpc --source <dir> --output <dir> [options]

  --source <dir>        help source tree with help.manifest
  --output <dir>        writes <dir>/<language>/<domain>.nguihelp
  --language <lang>     compile only this language (repeatable); default: all of the manifest
  --header <file>       write the header of topic references (from the source language)
  --namespace <ns>      C++ namespace of the header; default <domain>::help_topics
  --depfile <file>      write a Makefile-style depfile for the build system
  --allow-missing       translations may lack topics (H501 becomes a warning)
  --werror              treat warnings as errors
  --dump <package>      print a package as text (section 9.5) and exit
  --version             print the compiler's and the format's versions

Exit codes: 0 success, 1 errors in the sources, 2 usage error, 3 I/O error.
```

## Appendix D: package format reference

### D.1 Sections

| Id | Required | Record | Size (bytes) | Order |
|---|---|---|---|---|
| `META` | yes | `Meta` | 64 | one record |
| `STRS` | yes | bytes | – | – |
| `TOPC` | yes | `Topic` | 48 | by id |
| `NODE` | yes | `Node` | 16 | pre-order, one range per topic |
| `ANCH` | yes | `Anchor` | 16 | by id within a topic |
| `LINK` | yes | `Link` | 48 | – |
| `IMGS` | yes | `Image` | 32 | – |
| `IMGD` | yes | bytes | – | – |
| `TOCE` | yes | `TocEntry` | 24 | pre-order |
| `KEYW` | yes | `Keyword` | 40 | by sort key, as bytes |
| `KEYT` | yes | `KeywordTarget` | 8 | – |
| `CTXE` | yes | `ContextEntry` | 16 | by last name, longer first |
| `CTXN` | yes | `StrRef` | 8 | – |
| `SDIC` | yes | `Term` | 16 | by bytes |
| `SPST` | yes | `Posting` | 12 | by topic within a term |
| `SDOC` | yes | `TopicStats` | 12 | as `TOPC` |
| `TAGG` | no, but all three or none | `TagGroup` | 24 | as declared |
| `TAGS` | no, but all three or none | `Tag` | 32 | by group, as declared |
| `TAGT` | no, but all three or none | `uint32_t` (index into `TOPC`) | 4 | ascending within a tag |

Empty tables are sections of size 0.

### D.2 Node kinds

| Kind | Parent may be | Children | Fields |
|---|---|---|---|
| `document` | – (root) | blocks | – |
| `heading` | `document`, `quote`, `admonition`, `list_item` | inlines | `param` level 1–4, `a` anchor |
| `paragraph` | blocks that hold blocks | inlines | – |
| `bullet_list`, `ordered_list` | blocks that hold blocks | `list_item` | `a` first number (ordered) |
| `list_item` | lists | blocks or inlines | – |
| `quote`, `admonition` | blocks that hold blocks | blocks | `param` kind (admonition) |
| `code_block` | blocks that hold blocks | `text`, `line_break` | `a`, `b` info string |
| `table` | blocks that hold blocks | `table_row` | `param` columns |
| `table_row` | `table` | `table_cell` (at most `param` of the table) | `flags` bit 0 header |
| `table_cell` | `table_row` | inlines | `param` alignment |
| `rule` | blocks that hold blocks | none | – |
| `text` | inline containers | none | `a`, `b` text |
| `emphasis`, `strong`, `strikethrough`, `code`, `link` | inline containers | inlines (`code`: `text` only) | `a` link index (`link`) |
| `image` | inline containers | `text` (alt) | `a` image index |
| `line_break`, `soft_break` | inline containers | none | – |

### D.3 Limits

| Limit | Value |
|---|---|
| Package size | 256 MiB |
| One string | 1 MiB |
| Topics per package | 65,535 |
| Nodes per topic | 1,000,000 |
| Nesting depth of a document | 32 |
| Anchors per topic | 65,534 (the posting's `section` is 16 bits) |
| Contents depth | 8 |
| Selector length | 16 names |
| Image size | 16 megapixels (QOI), 4 MiB (SVG) |
| Dictionary terms | 4,000,000 |
| Token length | 64 bytes |
| Tag groups per package | 64 |
| Tags per package | 1,024 |
| Tags per topic | 32 |

## Appendix E: from JavaHelp to this concept

The table shows where an idea of this concept came from; it rests on JavaHelp's documentation and on its source code at
2.0.05 ([section 2.1](#21-compared-with-the-source-code-of-javahelp-2005)). It is not a compatibility table: none of the
JavaHelp formats or interfaces in the left column is read, written or offered ([section 1.1](#11-goal)).

| JavaHelp 2.0 | This concept | Section |
|---|---|---|
| Helpset file (`.hs`) | `help.manifest`, compiled into `META`; `HelpSet` at run time | 7.2, 12.5 |
| Map file (help id → URL) | topic ids and anchors; the generated header for code | 7.3, 8.4 |
| `CSH.setHelpIDString()` on components | context selectors in the help sources | 7.5 |
| Walking up to the nearest component with a help id | resolution from the element up to the nearest level with an entry | 7.5, 12.6 |
| TOC and index in XML | `toc.md` and `keywords`, compiled into `TOCE` and `KEYW` | 7.8, 7.9 |
| Full-text search with relaxation rules | precomputed index, BM25F, prefix and infix expansion, relaxed search | 11 |
| JAR file; unpacked files for development | `.nguihelp`; the build recompiles on change | 9, 8 |
| HTML 3.2 in `JEditorPane` | the document model in `DocumentView` | 10, 13.2 |
| Main window (not destroyed) | `HelpWindow` of kind `main`, hidden when closed | 13.3 |
| Secondary window (reused, destroyed when closed) | `HelpWindow` of kind `secondary` | 13.4 |
| Popup (open while focused) | popup of the window, closed on Escape, an outside click or deactivation | 13.5 |
| Embeddable help windows | `HelpPane` | 13.6 |
| `AppendMerge` (contents) | mount points | 12.7 |
| `SortMerge` (index) | merged, sorted index | 12.7 |
| `UniteAppendMerge`, `NoMerge` | left out | 12.7 |
| `SortMerge` sorting with the locale's collator | sort keys computed by the compiler | 7.9 |
| `CSH.Manager` (help ids computed by code); cells of tables, trees and lists in "What's this?" | named items inside views, `ItemContainer` | 6.1.9 |
| Favorites navigator | a favorites tab, later | 13.12 |
| Glossary navigator | a glossary topic with `popup:` links, later | 13.12 |
| Presentations in the helpset | decided by the application's code | 13.4, 13.6 |

Tags ([section 7.10](#710-tags)) and the query model with exclusion, `should` words and phrases ([section
11.5](#115-queries)) have no counterpart in JavaHelp, whose search took natural-language queries without operators.

## Appendix F: evidence index

All paths at commit `f466a2d` (2026-12-17); paths without a directory are in `libngui/libngui/`.

| Statement | Evidence |
|---|---|
| No stable API yet | [`README.md:19`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/README.md#L19) |
| A repository developed together becomes a workspace package | [`docs/cmake-project-structure-p1204r0-guide.md:621`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/docs/cmake-project-structure-p1204r0-guide.md#L621) |
| Package naming rules | [`docs/cmake-project-structure-p1204r0-guide.md:240-257`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/docs/cmake-project-structure-p1204r0-guide.md#L240-L257) |
| Components are built by `libngui_add_library()`, targets `libngui_<name>` | [`docs/feature-toggles.md`, section 2](../feature-toggles.md#2-cmake-options); [`libngui/CMakeLists.txt:580`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/CMakeLists.txt#L580)[`,604`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/CMakeLists.txt#L604) |
| `TextLayout` is part of the core | [`libngui/CMakeLists.txt:256`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/CMakeLists.txt#L256) |
| Names are optional | [`handler.hpp:45`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/handler.hpp#L45)[`,86-91`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/handler.hpp#L86-L91) |
| `find_view()` searches depth first, itself included | [`view.cpp:201-214`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/view.cpp#L201-L214); [`window.hpp:266-268`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/window.hpp#L266-L268) |
| Scripting resolves names with `find_view()`, indices with `child_at()` | [`view.cpp:1820-1824`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/view.cpp#L1820-L1824) |
| Specifier forms; `specifiers_end` | [`message.hpp:89-103`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/message.hpp#L89-L103) |
| A window's name is its title | [`window.cpp:493`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/window.cpp#L493) |
| Window titles are translated | [`ngui_demo/ngui_demo/ngui_demo.cpp:1076`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/ngui_demo/ngui_demo/ngui_demo.cpp#L1076) |
| Fixed names of inner views | [`widgets/text_input.cpp:38`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/widgets/text_input.cpp#L38); [`widgets/color_control.cpp:307-311`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/widgets/color_control.cpp#L307-L311); [`widgets/alert.cpp:444`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/widgets/alert.cpp#L444)[`,487`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/widgets/alert.cpp#L487); [`widgets/option_pop_up.cpp:60`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/widgets/option_pop_up.cpp#L60) |
| The layout builder makes unnamed views | [`layout/layout_builder.hpp:318`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/layout/layout_builder.hpp#L318)[`,345`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/layout/layout_builder.hpp#L345); [`layout/layout_views.cpp:31`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/layout/layout_views.cpp#L31)[`,56`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/layout/layout_views.cpp#L56) |
| Paths in the test kit and the lint | [`test/driver.hpp:203-208`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/test/driver.hpp#L203-L208); [`test/driver.cpp:363-395`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/test/driver.cpp#L363-L395); [`test/lint.hpp:51`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/test/lint.hpp#L51); [`test/lint.cpp:117`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/test/lint.cpp#L117) |
| `navigable` means Tab focus | [`view.hpp:68`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/view.hpp#L68); [`window.hpp:947`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/window.hpp#L947) |
| Items of views have accessibility ids | [`accessibility/accessibility.hpp:238-240`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/accessibility/accessibility.hpp#L238-L240) |
| No document, heading, paragraph or link role | [`accessibility/accessibility.hpp:54-99`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/accessibility/accessibility.hpp#L54-L99) |
| Mixin interfaces | [`widgets/control.hpp:47`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/widgets/control.hpp#L47); [`widgets/menu_item.hpp:42`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/widgets/menu_item.hpp#L42) |
| Key codes are USB HID usage ids; F10 is `0x43` | [`interface_defs.hpp:80-86`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/interface_defs.hpp#L80-L86) |
| Common filters run before the dispatch | [`looper.cpp:274-289`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/looper.cpp#L274-L289); [`window.cpp:2016-2018`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/window.cpp#L2016-L2018) |
| The point is converted to content coordinates after the filters | [`window.cpp:1820-1828`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/window.cpp#L1820-L1828)[`,3816-3824`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/window.cpp#L3816-L3824); the test kit adds the frame offset itself ([`tests/api/list_view_test.cpp:1404-1407`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/tests/api/list_view_test.cpp#L1404-L1407)) |
| The last view the mouse moved over | [`window.hpp:278-281`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/window.hpp#L278-L281) |
| Window popups; no keyboard focus | [`window.hpp:701-717`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/window.hpp#L701-L717); [ADR-057](../adr/057-popups-belong-to-window.md) |
| Tooltips hide when the mouse moves | [`widgets/tool_tip.hpp:34-37`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/widgets/tool_tip.hpp#L34-L37) |
| Keys go to the menu tracking first | [`window.cpp:3293-3297`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/window.cpp#L3293-L3297) |
| The application asks every window before it quits | [`application.cpp:632-644`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/application.cpp#L632-L644); [`message.hpp:202`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/message.hpp#L202) |
| SDL has no help cursor; cursors from SVG | [`cursor.hpp:30-33`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/cursor.hpp#L30-L33)[`,111-112`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/cursor.hpp#L111-L112); [ADR-071](../adr/071-cursors.md); [`libngui/data/cursors/haiku/README.md`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/data/cursors/haiku/README.md) |
| Application cursor | [`application.hpp:232-235`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/application.hpp#L232-L235) |
| The PNG writer avoids zlib: "Deterministic and without dependencies" | [`gfx/private/png_writer.hpp:15-19`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/gfx/private/png_writer.hpp#L15-L19) |
| Ported foreign code keeps its notice and names source and commit | [`CONVENTION.md` N4](https://github.com/dirkjink/NewGUI/blob/main/CONVENTION.md#n4-file-headers) |
| QOI: compression close to PNG, format final, MIT, fuzz harness | README and [`LICENSE`](https://github.com/phoboslab/qoi/blob/ffb2d2cb74a1de60819b21b939f7209aa53e91c1/LICENSE) of [phoboslab/qoi](https://github.com/phoboslab/qoi) |
| QOI: decoder about 100 lines, switchable `stdio` and `malloc()`, 400-million-pixel limit, 64-entry color table | [`qoi.h`](https://github.com/phoboslab/qoi/blob/ffb2d2cb74a1de60819b21b939f7209aa53e91c1/qoi.h) of phoboslab/qoi, lines [52-55](https://github.com/phoboslab/qoi/blob/ffb2d2cb74a1de60819b21b939f7209aa53e91c1/qoi.h#L52-L55), [305-306](https://github.com/phoboslab/qoi/blob/ffb2d2cb74a1de60819b21b939f7209aa53e91c1/qoi.h#L305-L306), [332](https://github.com/phoboslab/qoi/blob/ffb2d2cb74a1de60819b21b939f7209aa53e91c1/qoi.h#L332), [488-590](https://github.com/phoboslab/qoi/blob/ffb2d2cb74a1de60819b21b939f7209aa53e91c1/qoi.h#L488-L590), [492](https://github.com/phoboslab/qoi/blob/ffb2d2cb74a1de60819b21b939f7209aa53e91c1/qoi.h#L492) |
| Search candidates: licenses, versions, dependencies | vcpkg registry (`ports/<name>/vcpkg.json`: [sqlite3](https://github.com/microsoft/vcpkg/blob/128b6e2fda15c95abecae4d5185bdb97510e2903/ports/sqlite3/vcpkg.json) 3.55.0, [xapian](https://github.com/microsoft/vcpkg/blob/128b6e2fda15c95abecae4d5185bdb97510e2903/ports/xapian/vcpkg.json) 1.4.22, [utf8proc](https://github.com/microsoft/vcpkg/blob/128b6e2fda15c95abecae4d5185bdb97510e2903/ports/utf8proc/vcpkg.json) 2.12.0, [libstemmer](https://github.com/microsoft/vcpkg/blob/128b6e2fda15c95abecae4d5185bdb97510e2903/ports/libstemmer/vcpkg.json) 2025.3.0.1; no ports for Lucene++, CLucene, Tantivy); project pages of cpp-searchlib (README), BitFunnel, Tantivy, Xapian, Lucene++, CLucene, utf8proc |
| SWISH++: GPL v2 or later, programs, mmap'ed index, ranks per word and file, ASCII reduction, English stemmer | repository `paul-j-lucas/swishxx` at commit `ed17ce5` (2026-12-15): [`COPYING`](https://github.com/paul-j-lucas/swishxx/blob/ed17ce5ce050bc19927a910fdd18b1e840659f29/COPYING), [`README.md`](https://github.com/paul-j-lucas/swishxx/blob/ed17ce5ce050bc19927a910fdd18b1e840659f29/README.md), [`configure.ac:23`](https://github.com/paul-j-lucas/swishxx/blob/ed17ce5ce050bc19927a910fdd18b1e840659f29/configure.ac#L23), [`src/Makefile.am:23`](https://github.com/paul-j-lucas/swishxx/blob/ed17ce5ce050bc19927a910fdd18b1e840659f29/src/Makefile.am#L23), [`src/word_info.h:67-69`](https://github.com/paul-j-lucas/swishxx/blob/ed17ce5ce050bc19927a910fdd18b1e840659f29/src/word_info.h#L67-L69), [`src/charsets/unicode.h:51-53`](https://github.com/paul-j-lucas/swishxx/blob/ed17ce5ce050bc19927a910fdd18b1e840659f29/src/charsets/unicode.h#L51-L53), [`src/iso8859-1.h:26-46`](https://github.com/paul-j-lucas/swishxx/blob/ed17ce5ce050bc19927a910fdd18b1e840659f29/src/iso8859-1.h#L26-L46), [`src/stem_word.cpp:250`](https://github.com/paul-j-lucas/swishxx/blob/ed17ce5ce050bc19927a910fdd18b1e840659f29/src/stem_word.cpp#L250)[`,260`](https://github.com/paul-j-lucas/swishxx/blob/ed17ce5ce050bc19927a910fdd18b1e840659f29/src/stem_word.cpp#L260) |
| JavaHelp 2.0.05: help ids as client property, walk up to the parents, `CSH.Manager`, cells in "What's this?" | `javaee/javahelp` at tag `2.0_05`, [`jhMaster/JavaHelp/src/new/javax/help/CSH.java:183-188`](https://github.com/javaee/javahelp/blob/2.0_05/jhMaster/JavaHelp/src/new/javax/help/CSH.java#L183-L188)[`,257-262`](https://github.com/javaee/javahelp/blob/2.0_05/jhMaster/JavaHelp/src/new/javax/help/CSH.java#L257-L262)[`,328-341`](https://github.com/javaee/javahelp/blob/2.0_05/jhMaster/JavaHelp/src/new/javax/help/CSH.java#L328-L341)[`,904-1015`](https://github.com/javaee/javahelp/blob/2.0_05/jhMaster/JavaHelp/src/new/javax/help/CSH.java#L904-L1015)[`,1017-1206`](https://github.com/javaee/javahelp/blob/2.0_05/jhMaster/JavaHelp/src/new/javax/help/CSH.java#L1017-L1206) |
| JavaHelp 2.0.05: index sorted with the locale's collator | [`jhMaster/JavaHelp/src/new/javax/help/SortMerge.java:222`](https://github.com/javaee/javahelp/blob/2.0_05/jhMaster/JavaHelp/src/new/javax/help/SortMerge.java#L222) |
| JavaHelp 2.0.05: favorites file, glossary and presentations | [`jhMaster/JavaHelp/src/new/javax/help/FavoritesView.java:162-163`](https://github.com/javaee/javahelp/blob/2.0_05/jhMaster/JavaHelp/src/new/javax/help/FavoritesView.java#L162-L163)[`,197-200`](https://github.com/javaee/javahelp/blob/2.0_05/jhMaster/JavaHelp/src/new/javax/help/FavoritesView.java#L197-L200), [`GlossaryView.java`](https://github.com/javaee/javahelp/blob/2.0_05/jhMaster/JavaHelp/src/new/javax/help/GlossaryView.java), [`JHelpGlossaryNavigator.java`](https://github.com/javaee/javahelp/blob/2.0_05/jhMaster/JavaHelp/src/new/javax/help/JHelpGlossaryNavigator.java), [`HelpSet.java:591-611`](https://github.com/javaee/javahelp/blob/2.0_05/jhMaster/JavaHelp/src/new/javax/help/HelpSet.java#L591-L611)[`,828`](https://github.com/javaee/javahelp/blob/2.0_05/jhMaster/JavaHelp/src/new/javax/help/HelpSet.java#L828) |
| JavaHelp 2.0.05: search penalties, hit limit, lower-casing, English word forms, stop words | [`jhMaster/JSearch/client/com/sun/java/help/search/Query.java:69`](https://github.com/javaee/javahelp/blob/2.0_05/jhMaster/JSearch/client/com/sun/java/help/search/Query.java#L69)[`,99`](https://github.com/javaee/javahelp/blob/2.0_05/jhMaster/JSearch/client/com/sun/java/help/search/Query.java#L99)[`,103`](https://github.com/javaee/javahelp/blob/2.0_05/jhMaster/JSearch/client/com/sun/java/help/search/Query.java#L103), [`QueryEngine.java:82`](https://github.com/javaee/javahelp/blob/2.0_05/jhMaster/JSearch/client/com/sun/java/help/search/QueryEngine.java#L82)[`,94`](https://github.com/javaee/javahelp/blob/2.0_05/jhMaster/JSearch/client/com/sun/java/help/search/QueryEngine.java#L94), [`Search.java:66`](https://github.com/javaee/javahelp/blob/2.0_05/jhMaster/JSearch/client/com/sun/java/help/search/Search.java#L66), [`LiteMorph_en.java`](https://github.com/javaee/javahelp/blob/2.0_05/jhMaster/JSearch/client/com/sun/java/help/search/LiteMorph_en.java); [`jhMaster/JSearch/indexer/com/sun/java/help/search/DefaultIndexBuilder.java:84-104`](https://github.com/javaee/javahelp/blob/2.0_05/jhMaster/JSearch/indexer/com/sun/java/help/search/DefaultIndexBuilder.java#L84-L104) |
| utf8proc: case folding and mark stripping | [`utf8proc.h`](https://github.com/JuliaStrings/utf8proc/blob/v2.12.0/utf8proc.h) at tag `v2.12.0`, lines [191](https://github.com/JuliaStrings/utf8proc/blob/v2.12.0/utf8proc.h#L191) and [211](https://github.com/JuliaStrings/utf8proc/blob/v2.12.0/utf8proc.h#L211) |
| Items without views: list rows, tabs, accessibility items | [`widgets/list_view.hpp:51`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/widgets/list_view.hpp#L51)[`,205`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/widgets/list_view.hpp#L205)[`,287`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/widgets/list_view.hpp#L287); [`widgets/list_item.hpp:40`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/widgets/list_item.hpp#L40); [`widgets/tab_view.hpp:41-42`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/widgets/tab_view.hpp#L41-L42)[`,144`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/widgets/tab_view.hpp#L144)[`,209`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/widgets/tab_view.hpp#L209)[`,234`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/widgets/tab_view.hpp#L234)[`,305`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/widgets/tab_view.hpp#L305); [`widgets/column_list_view.hpp:117`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/widgets/column_list_view.hpp#L117); [`view.hpp:664-668`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/view.hpp#L664-L668) |
| No API for a per-user settings directory; the remote control derives a runtime directory | [`remote/remote_control.hpp:52`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/remote/remote_control.hpp#L52) |
| Widgets of the tag filter: check box, group box with a label in its border | [`widgets/check_box.hpp:27`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/widgets/check_box.hpp#L27); [`widgets/group_box.hpp:22-24`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/widgets/group_box.hpp#L22-L24)[`,33`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/widgets/group_box.hpp#L33) |
| NewGUI builds without compiler extensions; GCC predefines `linux` and `unix` in GNU modes | [`CMakePresets.json:20`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/CMakePresets.json#L20), [`libngui/cmake/NguiCompilerOptions.cmake:27`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/cmake/NguiCompilerOptions.cmake#L27); `g++ -std=gnu++23 -dM -E` (g++ 13) |
| JavaHelp: natural-language queries, relaxation | [Full-Text Search](https://docs.oracle.com/cd/E19253-01/819-0913/author/search.html) of the JavaHelp documentation |
| Use of Boolean operators in web search | [Jansen, Spink and Saracevic 1998](https://faculty.ist.psu.edu/jjansen/academic/pubs/sigdl98/sigdl98.html) |
| `TextStyleRun`, `TextLayout` and its drawing | [`text/text_layout.hpp:35-40`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/text/text_layout.hpp#L35-L40)[`,119-130`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/text/text_layout.hpp#L119-L130)[`,234`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/text/text_layout.hpp#L234)[`,247-257`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/text/text_layout.hpp#L247-L257) |
| Bundled fonts: Regular and Bold; other faces are ignored | [`text/text_system.hpp:45-46`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/text/text_system.hpp#L45-L46); [`text/font.hpp:166-170`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/text/font.hpp#L166-L170) |
| Link color roles; `failure` | [`look/palette.hpp:57-60`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/look/palette.hpp#L57-L60)[`,63`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/look/palette.hpp#L63) |
| `DrawContext` | [`look/control_look.hpp:245-256`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/look/control_look.hpp#L245-L256) |
| Vector icon renderer | [`gfx/icon_utils.hpp:36-86`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/gfx/icon_utils.hpp#L36-L86) |
| Drawing images | [`gfx/canvas.hpp:180`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/gfx/canvas.hpp#L180); [`gfx/bitmap.hpp:194`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/gfx/bitmap.hpp#L194) |
| No Unicode case folding yet | [`widgets/menu.cpp:93-94`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/widgets/menu.cpp#L93-L94) |
| Catalog directories and languages | [`locale/locale_roster.hpp:28-33`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/locale/locale_roster.hpp#L28-L33)[`,83-87`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/locale/locale_roster.hpp#L83-L87) |
| Property tables | [`property_info.hpp:26-38`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/property_info.hpp#L26-L38) |
| Test kit: running on the window's thread, keys | [`test/driver.hpp:114-120`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/test/driver.hpp#L114-L120)[`,358-364`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/test/driver.hpp#L358-L364) |
| Snapshot macros | [`test/gtest.hpp:263-264`](https://github.com/dirkjink/NewGUI/blob/f466a2d53f0a2a12da63538638fe9d4153af82f9/libngui/libngui/test/gtest.hpp#L263-L264); [`CONVENTION.md` N6](https://github.com/dirkjink/NewGUI/blob/main/CONVENTION.md#n6-tests-evidence-and-api-documentation) |
| Rationale blocks, fuzz targets | [TEST-7](https://dirkjink.github.io/cmake-canonical/spec/testing/#test-7), [TEST-8](https://dirkjink.github.io/cmake-canonical/spec/testing/#test-8) |
| md4c 0.6.0: flags, admonition types | [`md4c.h`](https://github.com/mity/md4c/blob/v0.6.0/src/md4c.h) at tag `v0.6.0`, lines [340-342](https://github.com/mity/md4c/blob/v0.6.0/src/md4c.h#L340-L342) and [386-411](https://github.com/mity/md4c/blob/v0.6.0/src/md4c.h#L386-L411) |

## Appendix G: open-source projects

The open-source projects this concept names, grouped by the part they play in it, with their home page, their source
repository and their license. The last column links the sections that mention them.

**How this was checked** (2026-12-17): every GitHub repository exists (`git ls-remote`); licenses come from the license
file of the repository, or from the file or page the cell names; home pages are those that the project's README or
package metadata links to, unless the cell says otherwise. [Appendix F](#appendix-f-evidence-index) is not counted in the last column. Products that
are not open source and are named only for comparison are not listed: Dash, Microsoft HTML Help with its HTML Help
Workshop, and Apple Help Books. Ziphelp and Mallard are specifications, listed because the concept evaluates them as
open formats.

### G.1 NewGUI and its surroundings

| Project | Home page | Source | License | In this concept |
|---|---|---|---|---|
| NewGUI | – | <https://github.com/dirkjink/NewGUI> | MIT | the whole document |
| Haiku | <https://www.haiku-os.org/> | <https://github.com/haiku/haiku> | MIT for most of the code; single files differ | [3](#3-constraints-from-newgui), [4.1](#41-existing-help-systems), [6.1](#61-addressing-views), [6.5](#65-opening-external-links), [7.7](#77-images), [13.7](#137-contexthelpfilter) |
| SDL | <https://www.libsdl.org/> | <https://github.com/libsdl-org/SDL> | Zlib | [6.5](#65-opening-external-links), [13.7](#137-contexthelpfilter) |
| Skia | <https://skia.org> | <https://github.com/google/skia> | BSD-3-Clause | [19.3](#193-vcpkg) |
| HarfBuzz | – | <https://github.com/harfbuzz/harfbuzz> | MIT ("Old MIT") | [3](#3-constraints-from-newgui) |
| libunibreak | – | <https://github.com/adah1972/libunibreak> | Zlib | [3](#3-constraints-from-newgui), [5.1](#51-parts), [11.1](#111-an-own-search-or-an-existing-engine), [11.2](#112-tokens), [12.1](#121-overview), [19.1](#191-packages-and-targets), [19.3](#193-vcpkg) |
| SheenBidi | – | <https://github.com/Tehreer/SheenBidi> | Apache-2.0 | [3](#3-constraints-from-newgui) |
| Expat | – | <https://github.com/libexpat/libexpat> | MIT | [3](#3-constraints-from-newgui), [4.3](#43-package-container-requirements-and-established-formats) |
| GNU gettext | <https://www.gnu.org/software/gettext/> | – | GPL (programs), LGPL (libintl) *(from the manual, through search results)* | [4.3](#43-package-container-requirements-and-established-formats), [7.2](#72-the-manifest), [9.3](#93-records), [12.5](#125-help-sets), [15](#15-languages) |
| CMake | <https://cmake.org> | <https://github.com/Kitware/CMake> | BSD-3-Clause | [3](#3-constraints-from-newgui), [4.5](#45-placement-a-repository-of-its-own-or-the-workspace), [5.1](#51-parts), [8.5](#85-cmake-integration), [19.1](#191-packages-and-targets), [19.4](#194-when-help-could-move-to-a-repository-of-its-own) |
| vcpkg | – | <https://github.com/microsoft/vcpkg> | MIT | [4.2](#42-rendering-litehtml-or-an-own-document-model), [4.3](#43-package-container-requirements-and-established-formats), [7.4](#74-the-markdown-dialect), [7.7](#77-images), [11.1](#111-an-own-search-or-an-existing-engine), [19.1](#191-packages-and-targets), [19.3](#193-vcpkg), [21](#21-open-decisions) |
| GoogleTest | <https://google.github.io/googletest/> | <https://github.com/google/googletest> | BSD-3-Clause | [17.1](#171-libngui_helpcore), [17.3](#173-context-coverage) |
| GCC | <https://gcc.gnu.org/> | <https://gcc.gnu.org/git.html> | GPL-3.0 ([`COPYING3`](https://github.com/gcc-mirror/gcc/blob/master/COPYING3), read in the mirror <https://github.com/gcc-mirror/gcc>) | [8.4](#84-the-generated-header) |
| LLVM: clang-tidy | <https://clang.llvm.org/> | <https://github.com/llvm/llvm-project> | Apache-2.0 WITH LLVM-exception | [4.3](#43-package-container-requirements-and-established-formats) |
| OSV | <https://google.github.io/osv.dev/> | <https://github.com/google/osv.dev> | Apache-2.0 | [3](#3-constraints-from-newgui) |

### G.2 Libraries the help system uses

| Project | Home page | Source | License | In this concept |
|---|---|---|---|---|
| md4c | – | <https://github.com/mity/md4c> | MIT | [3](#3-constraints-from-newgui), [4.2](#42-rendering-litehtml-or-an-own-document-model), [5.1](#51-parts), [5.2](#52-dependencies), [7.4](#74-the-markdown-dialect), [8.1](#81-pipeline), [8.6](#86-structure-of-the-compiler), [19.1](#191-packages-and-targets), [19.3](#193-vcpkg) |
| QOI | https://qoiformat.org/ | <https://github.com/phoboslab/qoi> | MIT | [7.7](#77-images), [8.1](#81-pipeline), [8.6](#86-structure-of-the-compiler), [9.2](#92-layout), [9.3](#93-records), [9.4](#94-what-the-validation-checks), [10](#10-the-document-model), [12.1](#121-overview), [12.8](#128-tokens-folding-and-qoi), [13.2](#132-documentview), [17.1](#171-libngui_helpcore), [19.3](#193-vcpkg), [20](#20-implementation-phases), [21](#21-open-decisions), [D.3](#d3-limits) |
| libpng | – | <https://github.com/pnggroup/libpng> | PNG Reference Library License version 2 | [5.1](#51-parts), [7.7](#77-images), [8.6](#86-structure-of-the-compiler), [19.1](#191-packages-and-targets), [19.3](#193-vcpkg) |
| utf8proc | <https://juliastrings.github.io/utf8proc/> | <https://github.com/JuliaStrings/utf8proc> | MIT ("expat") plus the Unicode data license | [5.1](#51-parts), [7.9](#79-keywords-and-the-index), [11.1](#111-an-own-search-or-an-existing-engine), [11.3](#113-normalization), [19.1](#191-packages-and-targets), [19.3](#193-vcpkg) |

### G.3 Help systems and formats

| Project | Home page | Source | License | In this concept |
|---|---|---|---|---|
| JavaHelp | – | <https://github.com/javaee/javahelp/tree/2.0_05> (tag `2.0_05`, compared in [section 2.1](#21-compared-with-the-source-code-of-javahelp-2005)) | GPL-2.0-only with Classpath Exception (file headers); the repository's license file also contains CDDL-1.1 | [1.1](#11-goal), [1.2](#12-requirements), [1.3](#13-non-goals), [2](#2-conceptual-model), [2.1](#21-compared-with-the-source-code-of-javahelp-2005), [4.1](#41-existing-help-systems), [4.3](#43-package-container-requirements-and-established-formats), [4.4](#44-binding-help-to-the-user-interface), [6.1](#61-addressing-views), [7.9](#79-keywords-and-the-index), [7.10](#710-tags), [11.3](#113-normalization), [11.5](#115-queries), [12.7](#127-merging), [13.3](#133-helpwindow), [13.4](#134-secondary-windows), [13.6](#136-helppane), [13.12](#1312-favorites-and-glossary-later), [21](#21-open-decisions), [App. E](#appendix-e-from-javahelp-to-this-concept) |
| Qt Help, Qt Assistant | <https://www.qt.io/> | <https://github.com/qt/qttools> | Assistant: GPL-3.0-only WITH Qt-GPL-exception-1.0, or commercial (SPDX header of [`src/assistant/assistant/main.cpp`](https://github.com/qt/qttools/blob/dev/src/assistant/assistant/main.cpp)) | [4.1](#41-existing-help-systems), [4.3](#43-package-container-requirements-and-established-formats), [11.1](#111-an-own-search-or-an-existing-engine) |
| wxWidgets (`wxHtmlHelpController`) | <https://www.wxwidgets.org/> | <https://github.com/wxWidgets/wxWidgets> | wxWindows Library Licence 3.1 | [4.1](#41-existing-help-systems), [4.3](#43-package-container-requirements-and-established-formats) |
| CHMLib | <http://www.jedrea.com/chmlib/> *(from distribution packages; not opened)* | <https://github.com/jedwing/CHMLib> | LGPL-2.1 | [4.1](#41-existing-help-systems), [4.3](#43-package-container-requirements-and-established-formats) |
| Free Pascal (`chmcmd`) | <https://www.freepascal.org/> | <https://github.com/fpc/FPCSource> | `chmcmd`: LGPL-2.0-or-later (header of [`packages/chm/src/chmcmd.lpr`](https://github.com/fpc/FPCSource/blob/main/packages/chm/src/chmcmd.lpr)) | [4.1](#41-existing-help-systems) |
| GNOME Yelp | – | <https://gitlab.gnome.org/GNOME/yelp> (linked from the README; not reachable from the workspace) | GPL-2.0 ([`COPYING`](https://github.com/GNOME/yelp/blob/master/COPYING), read in the mirror <https://github.com/GNOME/yelp>) | [4.1](#41-existing-help-systems) |
| Mallard | <http://projectmallard.org/> | <https://github.com/projectmallard/projectmallard.org> | a specification; its license was not checked | [4.1](#41-existing-help-systems), [15](#15-languages) |
| Zeal | <https://zealdocs.org> | <https://github.com/zealdocs/zeal> | GPL-3.0 | [4.1](#41-existing-help-systems), [4.3](#43-package-container-requirements-and-established-formats) |
| Ziphelp | <https://www.helpandmanual.com/ziphelp/> | – | an open specification by EC Software, not software | [4.1](#41-existing-help-systems) |
| litehtml | <http://www.litehtml.com/> | <https://github.com/litehtml/litehtml> | BSD-3-Clause | [1.3](#13-non-goals), [4.2](#42-rendering-litehtml-or-an-own-document-model), [4.3](#43-package-container-requirements-and-established-formats) |
| Gumbo | – | <https://github.com/google/gumbo-parser> | Apache-2.0 | [4.2](#42-rendering-litehtml-or-an-own-document-model) |

### G.4 Containers and serialization

| Project | Home page | Source | License | In this concept |
|---|---|---|---|---|
| SQLite (with FTS5) | <https://sqlite.org/> | <https://github.com/sqlite/sqlite> (Git mirror; the Fossil repository at <https://sqlite.org/src> is the original) | Public domain | [3](#3-constraints-from-newgui), [4.1](#41-existing-help-systems), [4.3](#43-package-container-requirements-and-established-formats), [11.1](#111-an-own-search-or-an-existing-engine), [21](#21-open-decisions) |
| FlatBuffers | <https://flatbuffers.dev> | <https://github.com/google/flatbuffers> | Apache-2.0 | [4.3](#43-package-container-requirements-and-established-formats), [21](#21-open-decisions) |
| Cap'n Proto | <https://capnproto.org> | <https://github.com/capnproto/capnproto> | MIT | [4.3](#43-package-container-requirements-and-established-formats) |
| Protocol Buffers | <https://protobuf.dev> | <https://github.com/protocolbuffers/protobuf> | BSD-3-Clause | [4.3](#43-package-container-requirements-and-established-formats) |
| zlib | <https://zlib.net/> | <https://github.com/madler/zlib> | Zlib | [4.3](#43-package-container-requirements-and-established-formats), [7.7](#77-images), [9.3](#93-records), [11.1](#111-an-own-search-or-an-existing-engine) |

### G.5 Search engines and their parts

| Project | Home page | Source | License | In this concept |
|---|---|---|---|---|
| cpp-searchlib | – | <https://github.com/yhirose/cpp-searchlib> | MIT | [11.1](#111-an-own-search-or-an-existing-engine), [21](#21-open-decisions) |
| cpp-fstlib (`fstlib`) | – | <https://github.com/yhirose/cpp-fstlib> | MIT | [11.1](#111-an-own-search-or-an-existing-engine) |
| cpp-peglib (`peglib`) | – | <https://github.com/yhirose/cpp-peglib> | MIT | [11.1](#111-an-own-search-or-an-existing-engine) |
| cpp-unicodelib (`unicodelib`) | – | <https://github.com/yhirose/cpp-unicodelib> | MIT | [11.1](#111-an-own-search-or-an-existing-engine) |
| BitFunnel | <http://bitfunnel.org/> | <https://github.com/BitFunnel/bitfunnel> | MIT | [11.1](#111-an-own-search-or-an-existing-engine) |
| Tantivy | – | <https://github.com/quickwit-oss/tantivy> | MIT | [11.1](#111-an-own-search-or-an-existing-engine) |
| Xapian | <https://xapian.org/> | <https://github.com/xapian/xapian> | GPL-2.0-or-later | [11.1](#111-an-own-search-or-an-existing-engine) |
| Apache Lucene | <https://lucene.apache.org/> | <https://github.com/apache/lucene> | Apache-2.0 | [11.1](#111-an-own-search-or-an-existing-engine) |
| Lucene++ | – | <https://github.com/luceneplusplus/LucenePlusPlus> | LGPL-3.0-or-later or Apache-2.0 | [11.1](#111-an-own-search-or-an-existing-engine) |
| CLucene | <https://clucene.sourceforge.net/> | <https://sourceforge.net/projects/clucene/> | LGPL or Apache-2.0 *(from the project's SourceForge page, through search results)* | [11.1](#111-an-own-search-or-an-existing-engine) |
| Boost | <https://www.boost.org/> | <https://github.com/boostorg/boost> | BSL-1.0 | [11.1](#111-an-own-search-or-an-existing-engine) |
| util-linux (`libuuid`) | – | <https://github.com/util-linux/util-linux> | `libuuid`: BSD-3-Clause | [11.1](#111-an-own-search-or-an-existing-engine) |
| wink-bm25-text-search | <http://winkjs.org/> | <https://github.com/winkjs/wink-bm25-text-search> | MIT | [11.1](#111-an-own-search-or-an-existing-engine) |
| Searchlite | – | <https://github.com/ult666666/searchlite> | MIT | [11.1](#111-an-own-search-or-an-existing-engine) |
| zfulltext | – | <https://github.com/lovez-dev/zfulltext> | MIT | [11.1](#111-an-own-search-or-an-existing-engine) |
| Snowball (`libstemmer`) | <https://snowballstem.org/> | <https://github.com/snowballstem/snowball> | BSD-3-Clause | [11.1](#111-an-own-search-or-an-existing-engine) |
| SWISH++ | – | <https://github.com/paul-j-lucas/swishxx> | GPL-2.0-or-later | [11.1](#111-an-own-search-or-an-existing-engine) |
