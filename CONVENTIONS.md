# Konventionen für NewGUI

| | |
|---|---|
| **Status** | Entwurf 0.1 |
| **Datum** | 2026-11-22 |
| **Bezug** | [`canvas-core-profil-spezifikation.md`](docs/canvas-core-profil-spezifikation.md), Grundsätze K1, K4 und K5 |

Die Schlüsselwörter **MUSS**, **DARF NICHT**, **SOLL** und **KANN** sind im Sinne von RFC 2119 zu lesen.

---

## 1. Grundlagen

| Thema | Festlegung |
|---|---|
| Sprache | **C++23**, ohne Module |
| Compiler | GCC 13 oder neuer, Clang 19 oder neuer, MSVC 2022 (17.x), unter macOS Xcodes Clang (16 oder neuer; libc++ hat kein `std::atomic<std::shared_ptr>` und vor LLVM 20 kein `std::from_chars` für Gleitkommazahlen). Clang 17 und 18 fallen aus, weil sie mit der GNU-Standardbibliothek kein `std::expected` bekommen (sie melden `__cpp_concepts` als `201907L`, die Bibliothek verlangt `202002L`). |
| Lizenz | **MIT** |
| Namensraum | **`ngui`**, Untermodule als verschachtelte Namensräume (`ngui::gfx`, `ngui::test` …). Die Programme des Workspace haben einen eigenen Namensraum, den Paketnamen mit `_app` (`ngui_hey_app`, `ngui_demo_app` …), nie den der Bibliothek: Eine gleichnamige Funktion in Programm und Bibliothek würde sonst in einer gemeinsamen Bibliothek die der Bibliothek verdrängen (Vorlage cmake-canonical). `main()` ruft nur `<Paket>_app::Main()` auf. |
| Header-Schutz | `#pragma once` |
| Sprache im Code | US-Englisch für Namen und Kommentare (wie in Haiku). Projektdokumente sind auf Deutsch; ausgenommen sind die Berichte der Fehleranalyse (`docs/assessment/`) und die Architekturentscheidungen (`docs/adr/`), die auf Englisch sind. |
| Warnungen | Der Build ist warnungsfrei: `-Wall -Wextra -Wpedantic` (GCC/Clang) bzw. `/W4` (MSVC). Warnungen werden behoben, nicht unterdrückt. Ein unvermeidbarer Workaround wird kommentiert und entfernt, sobald er nicht mehr nötig ist. |

## 2. Zwei Phasen

| Phase | Zeitraum | Ziel |
|---|---|---|
| **Port-Phase** | bis zur ersten öffentlichen Freigabe | Code aus Haiku mit möglichst **wenigen unnötigen Änderungen** übertragen. So bleiben Diffs gegenüber Haiku lesbar, und Fehlerbehebungen aus Haiku lassen sich übernehmen. |
| **Ziel-Phase** | ab der ersten öffentlichen Freigabe | endgültige Namen und Konventionen (Abschnitt 6) |

Die Umstellung (Abschnitt 7) MUSS **vor der ersten öffentlichen Freigabe** abgeschlossen sein. Ab Version 1.0 gilt Semantic Versioning (Spezifikation, Grundsatz K1), danach wäre jede Umbenennung ein Bruch der API.

## 3. Regeln für beide Phasen (Semantik und API-Gestalt)

Diese Regeln betreffen Bedeutung und Signaturen. Sie lassen sich später nicht mechanisch ändern und gelten deshalb **von Anfang an**, auch für portierten Code:

1. **Geometrie und Farbe** kommen aus `ngui::gfx`: `Point`, `Size`, `Rect` (halboffen, Spezifikation 4.1), `Color`. Haikus `BPoint`, `BSize`, `BRect` und `rgb_color` werden für die öffentliche API und für neuen Code **nicht** portiert. Portierter Code wird an den betreffenden Stellen umgestellt, und jede Rechnung mit inklusiven Grenzen (`right - left + 1`, `right--` …) ist dabei ausdrücklich zu prüfen.

   **Ausnahme: die interne Kompatibilitätsschicht** (`libngui/libngui/compat/` mit den Headern in `libngui/libngui/private/compat/`, Spezifikation 17, K2 und K3). Für die 1:1-Ports der ControlLooks enthält sie `BPoint`, `BSize` und `BRect` mit Haikus Semantik (inklusiv), `rgb_color` sowie Haikus `B_`-Konstanten, alles im Namensraum `ngui::compat`. Die `CompatView` rechnet erst beim Zeichnen mit `FromBRect` und `PixelCenter` um (17.1). So bleibt der Look-Code nahe am Original. Diese Typen erscheinen nie in öffentlichen Headern, und ihre Header werden nicht installiert.
2. **Fehlerbehandlung** mit `std::expected<T, ngui::Error>` statt `status_t`. Über die API-Grenze werden keine Exceptions geworfen.
3. **Besitz** ist ausdrücklich geregelt: `std::unique_ptr` für exklusiven Besitz, `std::shared_ptr` nur bei echt geteiltem Besitz (z. B. Look-Objekte, Spezifikation L4/L10). Übergibt eine Funktion Besitz, ist das in der Signatur sichtbar.
4. **Nebenläufigkeit:** Über Fenstergrenzen hinweg wird ausschließlich mit Nachrichten gearbeitet. Kein Zugriff auf Views fremder Fenster, kein Locking von außen.

   **Looper gehören ihrem Thread** (G3, gilt ebenso für `BWindow` und `BApplication`): `BLooper::Run(std::unique_ptr<BLooper>)` übergibt den Looper an seinen Thread und gibt einen `BMessenger` zurück. Der Thread zerstört den Looper, wenn seine Schleife endet. Andere Threads beenden ihn mit `kQuitRequested` über den Messenger; `Quit()`, `Lock()`, `AddHandler()` und `PostMessage()` gehören dem eigenen Thread oder der Zeit vor `Run()`. Haikus `new BLooper`, `delete this` in `Quit()` und `LockLooper()` aus fremden Threads gibt es nicht. Beim Portieren ändern sich dadurch die Stellen, an denen Looper und Fenster erzeugt und beendet werden.

   **Die Anwendung gehört `main`** (G4): `MyApp app(signature, argc, argv); return app.Run();`. `Run()` blockiert den Haupt-Thread mit der Schleife der Anwendung. Einen globalen Zeiger wie Haikus `be_app` gibt es nicht; andere Threads erreichen die Anwendung über `AppMessenger()`, das Gegenstück zu `be_app_messenger`.
5. **Aufzählungen** sind `enum class` mit Werten in UpperCamelCase. Bitmengen gibt es über eine `Flags<E>`-Vorlage (Spezifikation L5). Haikus `B_`-Konstanten werden entsprechend abgebildet, z. B. `B_CONTROL_ON` → `BControlValue::On` in der Port-Phase bzw. `ngui::ControlValue::On` in der Ziel-Phase.
6. **Typen in Signaturen** kommen aus der Standardbibliothek: `std::string`/`std::string_view` statt `BString`, `std::vector`/`std::span` statt `BList`/`BObjectList`, `std::function` für Rückrufe.
7. **Entfällt vollständig:** Archivierung (`Archive`, `Instantiate`, Konstruktoren aus Archiv-Messages), Replicants, `_Reserved*`-Slots, `Perform()`-Hooks und andere Mittel zur Binärkompatibilität mit BeOS.
8. **K5: Gleicher Name nur bei gleicher Bedeutung.** Ein Haiku-Name darf nur für eine Klasse, Funktion oder Konstante verwendet werden, deren Verhalten dem Haiku-Original entspricht. Ändert sich die Semantik, bekommt das Element einen neuen Namen (siehe Tabelle in 4.2).

## 4. Port-Phase

### 4.1 Grundsatz K4

In der Port-Phase gelten die **Coding Guidelines von Haiku** (<https://www.haiku-os.org/development/coding-guidelines/>) vollständig, mit den Abweichungen aus Abschnitt 3 und 4.3. Der gesamte Code liegt im Namensraum `ngui`. Wie in Haiku wird innerhalb von Namensräumen nicht eingerückt:

```cpp
namespace ngui {


BButton::BButton(const char* name, const char* label, BMessage* message)
	:
	BControl(name, label, message, B_WILL_DRAW | B_NAVIGABLE),
	fDrawAsDefault(false)
{
}


} // namespace ngui
```

### 4.2 Namen in der Port-Phase

| Element | Konvention |
|---|---|
| Portierte Klassen mit gleicher Bedeutung | Haiku-Name mit `B`-Präfix, im Namensraum `ngui` (`ngui::BWindow`, `ngui::BView`, `ngui::BButton`, `ngui::BLooper`, `ngui::BMessage` …) |
| Neue Klassen ohne Haiku-Vorbild oder mit geänderter Bedeutung | **ohne** `B`-Präfix, schon in der Port-Phase (`ngui::gfx::Canvas`, `ngui::gfx::Rect`, `ngui::ControlLook`, `ngui::DrawContext`) |
| Member-Variablen, statische Variablen, globale Variablen, Konstanten | Präfixe `f`, `s`, `g`, `k` |
| private Methoden | `_PrivateMethod()` |
| Ausgabeparameter | Präfix `_` (`_width`, `_height`) |
| lokale Variablen, Parameter | lowerCamelCase, ausgeschriebene Namen |

**Keine Makronamen der Plattformen** (ADR-129): Ein Name in einem öffentlichen Header ist kein Makro von `<windows.h>` (ohne `WIN32_LEAN_AND_MEAN` und `NOMINMAX`) oder von Xlib, etwa `None`, `Bool`, `Success`, `CursorShape`, `CreateWindow`. `std::min`, `std::max` und `max()`-Member stehen dort in Klammern: `(std::max)(a, b)`. Ausgenommen sind Haikus Methoden `SendMessage`, `PostMessage`, `DispatchMessage` und `DrawText`; wie man unter Windows damit umgeht, beschreibt die API-Referenz (Seite „NewGUI and the platform's headers“). Das Ziel `ngui_platform_macro_check` (`libngui/tests/platform_macros/`) übersetzt jeden öffentlichen Header nach diesen Headern.

Beispiele für **neue Namen wegen geänderter Bedeutung** (Regel K5):

| Haiku | NewGUI | Grund |
|---|---|---|
| `BRect` | `ngui::gfx::Rect` | halboffen statt inklusiv |
| `BPoint`, `BSize`, `rgb_color` | `ngui::gfx::Point`, `Size`, `Color` | ein einheitlicher Satz Geometrie- und Farbtypen (Abschnitt 3, Regel 1) |
| `BControlLook` | `ngui::ControlLook` | andere Schnittstelle (`DrawContext`, Canvas), Spezifikation 18.3 |
| `status_t` | `std::expected<T, ngui::Error>` | anderes Fehlermodell |
| anonyme `B_`-Konstanten | `enum class` mit `B`-Präfix im Typnamen, z. B. `BControlValue` | typsicher (Abschnitt 3, Regel 5) |

### 4.3 Abweichungen von den Haiku-Guidelines

| Haiku-Guideline | Port-Phase | Grund |
|---|---|---|
| `#ifndef KLASSE_H` … `#endif` | `#pragma once` | Entscheidung für das Projekt |
| `BString`, `BObjectList`, `status_t`, `AutoLock` bevorzugen | Standardbibliothek, `std::expected`, `std::scoped_lock` | Abschnitt 3 |
| C-Header (`string.h`) bevorzugen | in portierten Dateien wie im Original, in neuen Dateien C++-Header (`<cstring>`) | geringe Diffs bzw. Zielkonvention |
| `NULL` statt `0` | in portierten Dateien `NULL` wie im Original, in neuen Dateien `nullptr` | geringe Diffs bzw. Zielkonvention |
| `int32`, `uint32` … aus `SupportDefs.h` | als Aliase in `libngui/SupportDefs.hpp` (`using int32 = std::int32_t;` …) für portierten Code, in neuen Dateien `<cstdint>`-Typen | geringe Diffs bzw. Zielkonvention |
| Kopf mit „Haiku, Inc.“ | Kopf nach 4.4 | eigenes Projekt |

**Faustregel:** In portierten Dateien gilt wie in Haiku „konsistent mit dem umgebenden Code“. Neue Dateien folgen in den Punkten aus Abschnitt 4.3 bereits den Zielkonventionen. So entsteht später weniger Arbeit beim Umstellen.

### 4.4 Datei-Köpfe

**Neue Datei:**

```cpp
/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
```

**Aus Haiku portierte Datei.** Der Haiku-Hinweis und die Autorenliste MÜSSEN erhalten bleiben. Herkunft und Ausgangs-Commit werden angegeben:

```cpp
/*
 * Copyright 2001-2015, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/Button.cpp (commit b1d497bb69)
 *
 * Authors (Haiku):
 *		Marc Flerackers (mflerackers@androme.be)
 *		...
 */
```

**Code, den Haiku selbst übernommen hat** (bisher nur `RegionSupport` aus X11, `libngui/libngui/gfx/RegionSupport.cpp` und `libngui/libngui/private/gfx/RegionSupport.hpp`): Die Original-Hinweise bleiben wörtlich erhalten. Davor steht ein kurzer NewGUI-Kopf mit Herkunft und der SPDX-Zeile für diese Hinweise, nicht `MIT`:

```cpp
/*
 * Copyright 2026, The NewGUI Authors.
 * SPDX-License-Identifier: MIT-open-group AND HPND
 *
 * Ported from Haiku: src/kits/interface/RegionSupport.cpp (commit b1d497bb69),
 * which takes it from X11. The original notices follow and also cover
 * NewGUI's changes: ...
 */
```

Bis zum ersten `#include` folgen, wie in Haiku, zwei Leerzeilen.

### 4.5 Formatierung (Kurzfassung der Haiku-Guidelines)

- Einrückung mit Tabs, Tabbreite 4, höchstens 100 Spalten
- Fortsetzungszeilen: mindestens ein zusätzlicher Tab, ein weiterer pro Klammerebene. `&&` und `||` stehen am Anfang der Fortsetzungszeile.
- Der Rückgabetyp steht auf einer eigenen Zeile, darunter `Klasse::Methode(...)`, dann `{` auf eigener Zeile.
- Initialisierungsliste: eine Zeile nur mit `:`, dann eine Initialisierung pro Zeile, jeweils mit einem Tab eingerückt
- Bei `if`, `for`, `while` und `switch` steht `{` auf derselben Zeile, ebenso `} else {`. Einzeilige Rümpfe stehen ohne Klammern auf der nächsten Zeile.
- `case` wird um einen Tab eingerückt. Deklariert ein `case` Variablen, bekommt es eigene Klammern.
- Genau zwei Leerzeilen zwischen Funktionen und zwischen den Blöcken mit Includes, Definitionen und Funktionen
- `*` und `&` stehen am Typ: `BView* view`
- Klassendeklarationen tabellarisch ausgerichtet, `public:`/`private:` in Spalte 0, eigenes `private:` vor den Feldern
- Include-Reihenfolge: eigener Header, dann Systemheader, Standardbibliothek, Abhängigkeiten (Skia, SDL3 …), Header aus `ngui`, lokale Header. Jede Gruppe ist mit einer Kommentarzeile versehen und alphabetisch sortiert.
- Kommentare mit `//`, API-Dokumentation als Doxygen `/*! */`. Kein auskommentierter Code, kein `#if 0`, keine Namen oder Wertungen in Kommentaren.
- Casts im C++-Stil, keine Zuweisung in Bedingungen, kein `else` nach `return`, keine Klammern um Rückgabewerte, explizite Vergleiche (`pointer != NULL` bzw. `!= nullptr`)

## 5. Werkzeuge

| Werkzeug | Zweck | Stand |
|---|---|---|
| `.editorconfig` | Tabs, Tabbreite, Zeilenenden, Leerzeichen am Zeilenende | vorhanden |
| **haiku-format** (<https://github.com/owenca/haiku-format>, eine Abwandlung von clang-format) | Formatierung im Haiku-Stil einschließlich tabellarischer Klassendeklarationen | **einzurichten**; vorher prüfen, ob es mit C++23-Code zurechtkommt |
| `checkstyle.py` aus Haiku (`src/tools/checkstyle/`) | Prüfung der Haiku-Regeln in der Port-Phase | optional |
| clang-tidy (`.clang-tidy`, Preset `tidy`) | in der Port-Phase Prüfungen ohne Stilregeln (`bugprone-*`, `performance-*`); für die Umstellung in Abschnitt 7 die `modernize-*`-Prüfungen und die Namensregeln, die `.clang-tidy` schon im Haiku-Stil beschreibt. Ausgenommen sind Prüfungen, die der Port-Phase widersprechen (die Begründungen stehen in `.clang-tidy`). Ein verworfenes `std::expected` ist erlaubt wie in Haiku ein verworfenes `status_t`. Eine Ausnahme im Code steht als `NOLINT(<Prüfung>)` mit Begründung | Port-Phase eingerichtet |

## 6. Ziel-Konventionen (ab Freigabe)

- Formatierung, Präfixe `f`/`s`/`g`/`k`, `_PrivateMethod` und die Regeln aus 4.5 **bleiben**.
- Klassen im Namensraum `ngui` **ohne** `B`-Präfix: `ngui::Window`, `ngui::View`, `ngui::Button`, `ngui::Looper`, `ngui::Message`.
- `enum class`-Typen ohne `B`-Präfix: `ngui::ControlValue`.
- Überall `nullptr`, `<cstdint>`-Typen und C++-Header. Die Aliase aus `libngui/SupportDefs.hpp` entfallen.
- Ein eventuell verbliebenes `B_`-Präfix an Konstanten entfällt.

## 7. Umstellung vor der Freigabe

| Schritt | Werkzeug |
|---|---|
| 1. Klassen ohne `B`-Präfix umbenennen, nach einer gepflegten Zuordnungstabelle | clang-rename bzw. clang-tidy auf Basis des Syntaxbaums, **nicht** `sed` |
| 2. `NULL` → `nullptr` | `clang-tidy modernize-use-nullptr` |
| 3. `int32` … → `std::int32_t` …, danach Aliase entfernen | clang-tidy bzw. skriptgesteuert mit anschließendem Übersetzen |
| 4. C-Header → C++-Header | `clang-tidy modernize-deprecated-headers` |
| 5. Kopf-Kommentare und Dokumentation an die neuen Namen anpassen | Skript und Durchsicht |
| 6. Nachweis | vollständiger Testlauf mit allen Snapshot-Arten (Spezifikation 20.5). Layout-, DisplayList- und SVG-Snapshots MÜSSEN unverändert bleiben, abgesehen von Namen im Layout-Snapshot. |

Grobe Größenordnung: Tage bis zwei Wochen, solange die Regeln aus Abschnitt 3 von Anfang an eingehalten wurden.

## 8. Verzeichnisstruktur und Build

### 8.1 Verzeichnisse

Das Repository ist ein Workspace aus Paketen nach dem kanonischen Projektlayout [P1204R0](https://wg21.link/P1204R0). Das Wurzelverzeichnis (`CMakeLists.txt`) setzt sie nur zusammen; jedes Paket baut auch für sich. Eine Kurzfassung von Layout und Regeln steht in [`docs/project-structure.md`](docs/project-structure.md).

| Verzeichnis | Inhalt |
|---|---|
| `libngui/` | das Bibliothekspaket mit allen Bibliotheken (Kern, `text`, `svg`, `skia`, `blend2d`, `sdl3`, `testkit`) |
| `libngui/libngui/` | Header und Implementierung nebeneinander, ein Unterverzeichnis je Modul (`libngui/libngui/gfx/` …). Eingebunden wird immer als `<libngui/…>`. |
| `libngui/libngui/private/` | interne Header mit derselben Unterstruktur; sie werden nicht installiert, und kein öffentlicher Header bindet sie ein |
| `libngui/libngui/details/` | öffentliche Header, die nur die Werkzeuge des Workspace brauchen (`details/Hey.hpp`) |
| `libngui/libngui/**/<Name>.test.cpp` | Unit-Tests neben dem Code, ein Testprogramm je Datei (`libngui.<Pfad>.<Name>.test`); sie dürfen interne Header einbinden |
| `libngui/libngui/**/<Name>.fuzz.cpp` | Fuzz-Ziele neben dem Code (Abschnitt 8.3) |
| `libngui/tests/<Gruppe>/` | Funktionstests über die öffentliche API, ein Testprogramm je Gruppe (`libngui-tests.<Gruppe>`), dazu `snapshots/`, `data/` und gemeinsame Helfer; bauen auch gegen eine Installation |
| `libngui/fuzz/` | das Gerüst der Fuzz-Ziele und ihre Korpora (`fuzz/corpus/<Ziel>/`) |
| `libngui/cmake/` | CMake-Module (`Ngui*.cmake`), die Paketkonfiguration (`libngui-config.cmake.in`) und die API-Referenz (`libngui-api-docs.cmake`) |
| `libngui/data/`, `libngui/docs/` | Schriften und Icons, Doxygen-Seiten |
| `ngui_hey/`, `ngui_replay/`, `ngui_demo/`, `ngui_bench/` | die Programmpakete `ngui-hey`, `ngui-replay`, die Demo `ngui-demo` und die Benchmarks `ngui-bench`, Quellen in `<Paket>/<Paket>/`; die Demo bringt ihre Übersetzungen in `po/` und `locale/` mit |
| `vcpkg-ports/` | vcpkg-Overlay-Ports (`vcpkg-ports/README.md`) |
| `docs/` | Projektdokumente (Spezifikation, Funktionsübersicht, Werkzeuge, vcpkg, Releases) und die Quellen der Doku-Site. Im Wurzelverzeichnis bleiben nur `README.md`, `LICENSE`, `CONVENTIONS.md` und `SECURITY.md`. |

**Dateinamen** folgen wie in Haiku der wichtigsten Klasse der Datei, in UpperCamelCase und ohne `B`-Präfix: `Rect.hpp`/`Rect.cpp`, `Button.hpp`/`Button.cpp` für `BButton`. So bleiben die Dateinamen bei der Umstellung in Abschnitt 7 unverändert. Generierte Header (`libngui/Version.hpp` aus `libngui/libngui/Version.hpp.in`) entstehen im Build-Verzeichnis und werden nicht eingecheckt.

### 8.2 Build

- **CMake** 3.28 oder neuer mit **Presets** (`CMakePresets.json`), Generator **Ninja**; das Preset `tidy` braucht 3.30 (`docs/TOOLSET.md`). Lokale Abweichungen gehören in `CMakeUserPresets.json`, das nicht eingecheckt wird.
- **Abhängigkeiten** ausschließlich über das **vcpkg-Manifest** (`vcpkg.json`) mit festgeschriebener Baseline der Registry in `vcpkg-configuration.json` (`docs/VCPKG.md`). Eine Aktualisierung der Baseline ist eine eigene, nachvollziehbare Änderung. Abhängigkeiten, die nur für Tests nötig sind, stehen im Feature `tests`.
- **Jedes Ziel** bekommt seine Einstellungen über `ngui_configure_target()` (`libngui/cmake/NguiCompilerOptions.cmake`): C++23 ohne Compiler-Erweiterungen, bei MSVC `/utf-8 /Zc:__cplusplus /permissive-`, bei GCC und Clang `-ffile-prefix-map` (siehe *Reproduzierbare Builds*). **Warnungen, Sanitizer und Coverage setzen die Presets** (`CMAKE_CXX_FLAGS`), nicht die CMake-Dateien: `-Wall -Wextra -Wpedantic -Wdate-time` bzw. `/W4`, Warnungen als Fehler (`CMAKE_COMPILE_WARNING_AS_ERROR`) in `ci`, `ci-msvc`, `shared-msvc`, `skia`, `docs` und `fuzz`. Die Optionen der Pakete heißen `LIBNGUI_*` (`LIBNGUI_WITH_SKIA`, `LIBNGUI_BUILD_TESTS` …), Makros im Code weiterhin `NGUI_*`.
- **Programme** (Werkzeuge, Beispiele, Benchmarks) rufen zusätzlich `ngui_strip_in_release()` auf: Im Build-Typ Release linken sie ohne Symboltabelle und Debug-Informationen (ADR-121). Bibliotheken sowie RelWithDebInfo- und Debug-Builds bleiben unverändert.
- **SDL nur in der Plattformschicht** (ADR-072): SDL-Header binden nur `libngui/libngui/platform/sdl3/`, die internen Header in `libngui/libngui/private/platform/sdl3/` und `libngui/tests/sdl3/` ein, kein öffentlicher Header. SDL linkt nur `libngui_sdl3_exposed`, und zwar `PRIVATE`, damit niemand SDLs Include-Pfade erbt. Unter Linux macht `ngui::sdl3` SDLs Symbole außerdem lokal (`libngui/cmake/NguiHideSdl.cmake`, ADR-120); NewGUIs eigene Plattform-Tests nutzen `libngui_sdl3_exposed`. Der Job `sdl-boundary` prüft beides (`.github/scripts/check-sdl-boundary.py`, Teil des Pflicht-Checks).
- **Export-Makros** (ADR-131): Jede Bibliothek wird mit verborgener Sichtbarkeit übersetzt (`CXX_VISIBILITY_PRESET hidden`); eine gemeinsame Bibliothek exportiert nur, was markiert ist, unter Linux und macOS wie unter Windows. Eine Klasse in einem öffentlichen Header, die Member in einer Quelldatei oder virtuelle Funktionen hat, trägt das Makro ihrer Bibliothek (`class NGUI_EXPORT BButton`; `NGUI_SKIA_EXPORT`, `NGUI_TEXT_EXPORT` … aus `<libngui/Export*.hpp>`, von CMake erzeugt), ebenso eine in einer Quelldatei definierte freie Funktion, dort mit dem Makro in einer eigenen Zeile über der Deklaration (Abschnitt 4.5). Templates, Inline-Funktionen und Klassen, die ganz im Header stehen, bleiben ohne Makro. Interne Funktionen, die eine andere Bibliothek des Pakets braucht, tragen das Makro in ihrem privaten Header, mit einem Kommentar, wer sie braucht. Ein fehlendes Makro zeigen nur die gemeinsamen Builds: `shared` und unter Windows `shared-msvc`.
- **Tests** mit GoogleTest. Sie werden über `gtest_discover_tests` bei CTest registriert. Das Preset `ci` bricht ab, wenn keine Tests gefunden werden. Unit-Tests gibt es nur bei statischer Bibliothek (sie sehen interne Symbole); die Funktionstests laufen auch gegen die gemeinsame Bibliothek (Preset `shared`) und gegen eine Installation (Job `standalone`).
- **Prüfung vor jedem Commit:** `cmake --workflow --preset ci` (konfigurieren, bauen, testen mit Warnungen als Fehler); unter Windows `ci-msvc`.
- **Reproduzierbare Builds:** Gleicher Commit und gleicher Compiler ergeben byte-identische Artefakte, unabhängig vom Ablageort, auch mit Debug-Informationen. Das gilt auch, wenn eine Anwendung NewGUI per `add_subdirectory()` einbindet und das Build-Verzeichnis damit außerhalb der Quellen liegt (ADR-098). Dafür setzt `ngui_configure_target()` `-ffile-prefix-map` für Quell-, Build- und vcpkg-Verzeichnis, außer im Coverage-Build; anders als in der Vorlage cmake-canonical, die solche Flags nur in Presets setzt, denn die Presets erreichen eine einbindende Anwendung nicht. Dazu kommt `-Wdate-time` (kein `__DATE__`/`__TIME__`) in den Presets. Der Build-Workflow baut den Workspace an zwei Orten mit Debug-Informationen und vergleicht die Prüfsummen der Bibliotheken und Programme (Job `reproducible`, Teil des Pflicht-Checks).
- **SBOM und Schwachstellen-Scan:** Die SBOM (SPDX 2.3) fasst die SPDX-Dokumente zusammen, die vcpkg je Port erzeugt, ohne das Feature `tests` und ohne vcpkgs Hilfsports (`.github/scripts/vcpkg-sbom.py`). `.github/scripts/osv-scan.py` prüft die Upstream-Quellen gegen OSV, bei jedem PR, auf `main` und wöchentlich. Eine Ausnahme kommt nur mit Begründung und Ablaufdatum in `osv-scanner.toml`, das Gate wird nicht entfernt.
- **Preset `docs`** (`cmake --workflow --preset docs`, GCC oder Clang): instrumentierter Build (`--coverage`) mit allen Backends, SDL3 und AccessKit, damit auch Skia-Backend, SDL3-Plattform, Icon-Renderer und die Referenzbild-Tests zählen, Testlauf mit JUnit-Ausgabe (`build/docs/test-results.xml`) und API-Referenz mit Doxygen (`LIBNGUI_BUILD_API_DOCS`, Ziel `libngui_api_docs`). Der Docs-Workflow erzeugt daraus die Doku-Site (Abschnitt 8.3).

### 8.3 Tests, Nachweis und API-Dokumentation

- **Begründungsblock:** Ein Test beginnt mit drei Kommentaren in genau dieser Reihenfolge: `What is tested:`, `Success criteria:`, `Why it matters:`. Ein Label darf über mehrere Zeilen gehen, ein viertes Label gibt es nicht. Folgen Given/When/Then-Kommentare, steht davor eine Zeile, die nur `//` enthält. Für einen Test ohne getrennte Phasen genügt `// Given / When / Then` bzw. `// When / Then`, die Phasen-Kommentare sind optional.

  ```cpp
  TEST(RectTest, IntersectionIsHalfOpen)
  {
  	// What is tested: ...
  	// Success criteria: ...
  	// Why it matters: ...
  	//
  	// Given
  	...
  }
  ```

- **Snapshots** (Spezifikation 20.5) mit der Bibliothek `ngui::testkit` und den Makros aus `<libngui/test/GTest.hpp>`: `EXPECT_LIST_SNAPSHOT` vergleicht den Dump einer DisplayList, `EXPECT_IMAGE_SNAPSHOT` ein gerendertes Bild mit den Toleranzen aus 21.2 (`Tolerance::Exact()` für achsparallele Primitive, `AntiAliased()`, `Gradient()`, `Text()`). Die Referenzen liegen in `libngui/tests/snapshots/` als `<Testsuite>_<Name>.<Look>.<Backend>.<Skalierung>x.<Endung>`. Schlägt ein Vergleich fehl, liegt der HTML-Bericht mit Referenz, Ergebnis und Differenzbild bzw. Zeilen-Diff in `build/<Preset>/snapshot-report/`, in der CI als Artefakt `snapshot-report-<Job>`.
  - **Neue oder geänderte Referenzen** entstehen mit `NGUI_UPDATE_SNAPSHOTS=1 ctest --preset <Preset>` (oder `--update-snapshots` beim Aufruf des Testprogramms). Eine Referenz innerhalb der Toleranz wird dabei nicht neu geschrieben. Jede geänderte Referenz wird im PR wie Code geprüft: Der Bericht oder der Diff zeigt, was sich ändert.
  - Auch für die 1:1-Ports erzeugt NewGUI die Referenzen selbst; Bildschirmfotos aus Haiku dienen nicht als Referenz (Spezifikation 21.3, entschieden in 24.11).
- Aus den Blöcken und dem Testlauf erzeugt `.github/scripts/generate-test-catalog.py` die Seite **Test-Nachweis** der Doku-Site. Der Build-Workflow prüft die Form der Blöcke bei jedem PR (`--check`). Die erzeugten Seiten (`docs/tests/`, `docs/project/`) werden **nicht** eingecheckt und nicht von Hand bearbeitet.
- **Fuzzing:** Code, der Daten von außen verarbeitet oder Grenzen berechnet (Region, Bilder, Schriften, serialisierte DisplayLists …), bekommt ein Fuzz-Ziel `<Name>.fuzz.cpp` neben dem Code, z. B. `libngui/libngui/gfx/Region.fuzz.cpp`, mit `NGUI_FUZZ_TARGET(Name) { … }` aus `libngui/fuzz/FuzzTarget.hpp`. Der Rumpf prüft die Invarianten mit `NGUI_FUZZ_CHECK` und trägt denselben Begründungsblock wie ein Test. Das Ziel heißt wie die Datei mit Pfad, `libngui.gfx.Region.fuzz`. Es läuft auf zwei Arten:
  - **Regression, in jedem Testlauf** und mit jedem Compiler als Test `libngui.<Pfad>.<Name>.fuzz`: mit `libngui/fuzz/regression_main.cpp` gelinkt, spielt es die leere Eingabe und alle Dateien in `libngui/fuzz/corpus/<Ziel>/` ab.
  - **Fuzzing, nachts** im Workflow `fuzz.yml`: libFuzzer mit AddressSanitizer und UndefinedBehaviorSanitizer (Preset `fuzz`, nur Clang, `CC=clang CXX=clang++`), je Ziel ein eigener Job. Lokal: `cmake --preset fuzz && cmake --build --preset fuzz`, dann `build/fuzz/libngui/<Ziel> <Arbeitsverzeichnis> libngui/fuzz/corpus/<Ziel>`. Ziele, die mit Skia zeichnen (sie binden `libngui/gfx/PdfDocument.hpp` oder `SkiaBackend.hpp` ein, z. B. `libngui.gfx.skia.PdfExport.fuzz`), baut der Workflow mit dem Preset `fuzz-skia`.

  Ein Fund (Artefakt `fuzz-finding-<Ziel>`) kommt nach `libngui/fuzz/corpus/<Ziel>/` und ist damit dauerhaft eine Regressionseingabe. Danach wird der Code korrigiert. Die Ziele werden über den Dateinamen gefunden, eine Liste der Ziele gibt es nicht.
- **API-Dokumentation:** Jedes Element der öffentlichen Header bekommt einen Doxygen-Kommentar `/*! */`. Bei Feldern, Aufzählungswerten und Methoden mit kurzer Beschreibung steht er nachgestellt als `/*!< */`: bei Feldern in derselben Zeile, bei Methoden in der Zeile darunter, eingerückt bis zur Namensspalte plus ein Tab. So bleibt die tabellarische Klassendeklaration (Abschnitt 4.5) lesbar. Doxygen bricht bei einem undokumentierten Element ab. Namensräume und die Hauptseite der Referenz sind in `libngui/docs/*.dox` dokumentiert.

### 8.4 Release

1. **Versions-Commit** (per PR): die Version in `CMakeLists.txt` (`project(... VERSION x.y.z)`) und in `vcpkg.json` (`version-semver`) setzen. Der Release-Workflow bricht ab, wenn beide nicht zur Version des Tags passen. Ein Pre-Release-Tag `vX.Y.Z-rc.N` gibt die Version `X.Y.Z` frei.
2. **Release** auf GitHub mit dem Tag `vX.Y.Z` auf dem gemergten Commit in `main` veröffentlichen. Der Workflow `release.yml` baut aus dem Tag das Quellarchiv `newgui-X.Y.Z.tar.gz` und die SBOM `newgui-X.Y.Z.spdx.json`, hängt beide an das Release und ergänzt eine signierte SLSA-Provenance (`newgui-X.Y.Z.intoto.jsonl`). Die Namen tragen die volle Version des Tags ohne `v`, bei einem Pre-Release also z. B. `newgui-0.1.0-rc.1.tar.gz`; das gilt auch für das Präfix im Archiv (Schritt 3).
3. **Reproduzierbarkeit:** Alle Zeitstempel kommen aus dem getaggten Commit (`SOURCE_DATE_EPOCH`), ein manuell gepflegter Zeitstempel ist nicht nötig. Jede Kopie des Quellarchivs lässt sich nachbauen und gegen das Release-Asset prüfen:

   ```sh
   git archive --format=tar --prefix=newgui-X.Y.Z/ vX.Y.Z | gzip -9n | sha256sum
   gh release download vX.Y.Z --pattern '*.tar.gz' --output - | sha256sum
   ```

4. **Herkunft prüfen** mit [slsa-verifier](https://github.com/slsa-framework/slsa-verifier):

   ```sh
   slsa-verifier verify-artifact newgui-X.Y.Z.tar.gz \
   	--provenance-path newgui-X.Y.Z.intoto.jsonl \
   	--source-uri github.com/dirkjink/NewGUI --source-tag vX.Y.Z
   ```
