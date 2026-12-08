# Projektstruktur auf einen Blick

Ein CMake-Workspace aus unabhängigen Paketen im Layout von [P1204R0](https://wg21.link/P1204R0) (Canonical Project Structure), übernommen aus der Vorlage [cmake-canonical](https://github.com/dirkjink/cmake-canonical). Diese Seite ist die Kurzfassung. Die verbindlichen Regeln stehen in den [Konventionen](../CONVENTIONS.md), Abschnitt 8; die Gründe hinter dem Layout und den CMake-Regeln im [CMake-Strukturleitfaden](https://github.com/dirkjink/cmake-canonical/blob/main/docs/cmake-project-structure-p1204r0-guide.md) der Vorlage.

## Layout

```
NewGUI/
├── CMakeLists.txt             # setzt die Pakete zusammen; trägt die Release-Version
├── CMakePresets.json          # Build-Politik: Warnungen, -Werror, statisch/gemeinsam, Sanitizer
├── vcpkg.json                 # die Abhängigkeiten aller Pakete, ein Feature je Bibliothek
├── vcpkg-configuration.json   # Baseline der Registry, Overlay-Ports
├── vcpkg-ports/               # Overlay-Ports (plutovg, lunasvg, libunibreak, accesskit-c)
├── libngui/                   # Bibliothekspaket: Kern und alle Bibliotheken
│   ├── CMakeLists.txt         # nennt jede Quelle und jeden Header
│   ├── libngui/               # Quellen und Header nebeneinander = Include-Präfix
│   │   ├── Button.hpp         # #include <libngui/Button.hpp>
│   │   ├── Button.cpp
│   │   ├── Menu.test.cpp      # Unit-Test neben dem Code
│   │   ├── Message.fuzz.cpp   # Fuzz-Ziel neben dem Code
│   │   ├── gfx/               # Modul: Namensraum ngui::gfx
│   │   ├── details/           # installiert, nur für die Werkzeuge des Workspace
│   │   └── private/           # interne Header, nie installiert
│   ├── tests/<Gruppe>/        # Funktionstests, ein eigenes Projekt (libngui-tests)
│   ├── fuzz/                  # Gerüst der Fuzz-Ziele, Korpora in fuzz/corpus/<Ziel>/
│   ├── cmake/                 # Ngui*.cmake, Paketkonfiguration, API-Referenz
│   └── data/ docs/
├── ngui_hey/                  # Programmpaket: ngui_hey/ngui_hey/ngui_hey.cpp
├── ngui_replay/               # Programmpaket
├── ngui_demo/                 # Programmpaket: die Demo, mit po/ und locale/
├── ngui_bench/                # Programmpaket: die Benchmarks des CPU-Pfads
├── docs/                      # Projektdokumente, ADRs, Quellen der Doku-Site
└── build/<preset>/            # alles, was ein Build erzeugt; ignoriert
```

## Regeln in Kürze

- **Das Paket ist die Einheit.** Es enthält eine Bibliothek oder ein Programm, hat ein eigenes `project()` und konfiguriert, baut, testet und installiert für sich. Die CI baut jedes Paket auch für sich gegen eine Installation von `libngui` (Jobs `standalone` und `standalone-programs`). Die Bibliotheken `skia`, `blend2d`, `text`, `svg`, `sdl3` und `testkit` sind Ziele im Paket `libngui`, keine eigenen Pakete; Optionen `LIBNGUI_WITH_*` schalten sie zu.
- **Includes immer mit dem Paket-Präfix**, auch im Paket selbst: `#include <libngui/gfx/Region.hpp>`.
- **Dateimengen entscheiden über die Sichtbarkeit:** öffentliche Header in `FILE_SET HEADERS`, generierte (`libngui/Version.hpp`, `libngui/Export.hpp`) in `generated`, interne in `private`, das nie installiert wird. Was nicht installiert wird, ist keine API. Kein öffentlicher Header bindet einen internen ein.
- **Namen:** Ziel `libngui`, Datei `libngui.a`, Export und Alias `ngui::ngui`; die weiteren Bibliotheken `libngui_skia` → `ngui::skia` usw. Optionen `LIBNGUI_*`, Makros im Code `NGUI_*`, Namensraum `ngui`, ein Modul als `ngui::<Modul>`; ein Programm hat einen eigenen Namensraum `<Paket>_app` (`ngui_hey_app`). Dateinamen folgen der wichtigsten Klasse in UpperCamelCase ohne `B`-Präfix (`Button.hpp` für `BButton`); die Code-Konventionen sind die der Port-Phase ([Konventionen](../CONVENTIONS.md), Abschnitte 4 bis 7).
- **Exporte:** Jede Bibliothek wird mit verborgener Sichtbarkeit übersetzt und hat ein eigenes Export-Makro (`NGUI_EXPORT` aus `<libngui/Export.hpp>`, `NGUI_SKIA_EXPORT` usw.). Eine gemeinsame Bibliothek exportiert nur, was markiert ist: Klassen mit Membern in einer Quelldatei oder virtuellen Funktionen und in Quelldateien definierte freie Funktionen (ADR-131).
- **Pakete kennen sich nur über den Exportnamen:** `if(NOT TARGET ngui::ngui) find_package(libngui ...)`. Derselbe Code funktioniert dann im Workspace und gegen eine Installation.
- **Build-Politik steht in den Presets, nicht in den CMake-Dateien der Pakete:** keine Warnungs-Flags, kein `-Werror`, kein `CMAKE_CXX_STANDARD`. Jedes Ziel ruft `ngui_configure_target()` auf: C++23 über `target_compile_features`, ohne Compiler-Erweiterungen, bei MSVC `/utf-8 /Zc:__cplusplus /permissive-`. **Abweichung von der Vorlage:** Die Funktion setzt auch `-ffile-prefix-map`, damit der Build reproduzierbar bleibt, wenn eine Anwendung NewGUI per `add_subdirectory()` einbindet (ADR-098); Presets erreichen eine solche Anwendung nicht.
- **Tests:**
  - Unit-Tests sind `*.test.cpp` neben dem Code, je Datei ein Testprogramm (`libngui.<Pfad>.<Name>.test`); sie laufen in statischen Builds und dürfen interne Header einbinden;
  - Funktionstests in `tests/<Gruppe>/` nutzen nur die öffentliche API, je Gruppe ein Testprogramm (`libngui-tests.<Gruppe>`); sie laufen auch gegen die gemeinsame Bibliothek (Preset `shared`) und gegen eine Installation (Job `standalone`);
  - Code, der Daten von außen verarbeitet oder Grenzen berechnet, bekommt ein Ziel `*.fuzz.cpp`; es läuft in jedem Testlauf als Regression über sein Korpus und nachts mit libFuzzer;
  - Snapshots (DisplayList, Bild) liegen in `libngui/tests/snapshots/`;
  - jeder Test beginnt mit einem Begründungsblock (*What is tested*, *Success criteria*, *Why it matters*), aus dem die Seite [Test-Nachweis](tests/test-evidence.md) entsteht.
- **Abhängigkeiten** kommen aus vcpkg (Manifest im Wurzelverzeichnis, ein Feature je optionaler Bibliothek, Testabhängigkeiten im Feature `tests`) und erreichen ein Paket nur über `find_package` ([vcpkg](VCPKG.md)).
- **Keine Submodule** (ADR-095): Fremdcode kommt über vcpkg; muss ein Port angepasst werden, liegt er als Overlay-Port in `vcpkg-ports/` ([`vcpkg-ports/README.md`](../vcpkg-ports/README.md)).

## Presets

| Preset | Für |
| --- | --- |
| `dev` | tägliche Arbeit: Debug, statisch, Unit- und Funktionstests |
| `ci` | Release, Warnungen als Fehler, als Workflow: `cmake --workflow --preset ci` |
| `ci-msvc` | dasselbe mit MSVC |
| `shared` | gemeinsame Bibliotheken: Exporte, Funktionstests |
| `shared-msvc` | dasselbe als DLLs mit MSVC |
| `multi` | Debug und Release in einem Baum |
| `tidy` | clang-tidy auf jeder Datei (CMake ≥ 3.30) |
| `asan` | AddressSanitizer + UndefinedBehaviorSanitizer |
| `skia`, `skia-msvc` | alle Backends, SDL3, AccessKit und die Demo, Warnungen als Fehler |
| `docs` | Coverage mit allen Backends, Test-Nachweis und API-Referenz für die Doku-Site |
| `fuzz`, `fuzz-skia` | libFuzzer-Ziele (Clang), `fuzz-skia` für die Ziele, die mit Skia zeichnen |
| `bench` | Benchmarks des CPU-Pfads |

```sh
export VCPKG_ROOT=~/vcpkg
cmake --workflow --preset ci
cmake --preset tidy && cmake --build --preset tidy
```

Versionen von CMake, Compilern und Werkzeugen: [Werkzeuge](TOOLSET.md).

## Code hinzufügen

- **Eine Quelle oder ein Header:** in `libngui/CMakeLists.txt` eintragen; kein `file(GLOB)`. Ein interner Header kommt nach `libngui/libngui/private/` in dieselbe Unterstruktur. Eine neue öffentliche Klasse oder Funktion bekommt das Export-Makro ihrer Bibliothek; ein fehlendes zeigen nur die Presets `shared` und `shared-msvc`.
- **Ein Unit-Test:** `<Name>.test.cpp` neben den Code legen und mit `libngui_add_unit_test()` eintragen.
- **Ein Fuzz-Ziel:** `<Name>.fuzz.cpp` neben den Code legen, mit `NGUI_FUZZ_TARGET(Name)` aus `libngui/fuzz/FuzzTarget.hpp`, und ein Korpus in `libngui/fuzz/corpus/libngui.<Pfad>.<Name>.fuzz/` anlegen. Die Ziele werden über den Dateinamen gefunden, eine Liste gibt es nicht.
- **Ein Funktionstest:** als `<Name>Test.cpp` in die passende Gruppe unter `libngui/tests/` legen. In den Gruppen `api`, `gfx`, `layout`, `look`, `platform`, `test` und `text` sammelt `libngui/tests/CMakeLists.txt` die Dateien selbst ein; in den übrigen wird die Datei dort eingetragen.
- **Ein Modul:** ein Unterverzeichnis von `libngui/libngui/` mit dem Namensraum `ngui::<Modul>`; die Quellen stehen weiterhin in `libngui/CMakeLists.txt`.
- **Eine Bibliothek mit eigener Abhängigkeit:** ein Feature in `vcpkg.json`, eine Option `LIBNGUI_WITH_*` und ein Aufruf von `libngui_add_library()` mit `EXPORT_HEADER` in `libngui/CMakeLists.txt`; der Kern bleibt ohne Fremdabhängigkeiten (ADR-094).
- **Ein Paket:** der Checkliste am Ende des [CMake-Strukturleitfadens](https://github.com/dirkjink/cmake-canonical/blob/main/docs/cmake-project-structure-p1204r0-guide.md#checklist-for-a-new-package) folgen.
