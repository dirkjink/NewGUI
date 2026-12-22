# Code & Defect Analysis: NewGUI / libngui – T1, T2, T3 (Looks, Window, View)

1. Identification of the codebase
   - **Repository:** `https://github.com/dirkjink/NewGUI.git` (origin)
   - **Commit (full object ID, SHA-1 object format):** `34cd8344869a81cb5f0546963c3af7533999fc49`
   - **Reference (branch/tag):** `refs/heads/main` am 21.12.2026, kein Tag am Commit (`git describe`: `v0.1.0-698-g34cd8344`)
   - **Working tree:** Im Scope sauber: keine geänderten versionierten Dateien. Unversioniert sind `./large-file-refactoring-plan.md` (Eingabe dieser Analyse, kein Code; SHA-256 `fc54522e8c30f3f530e03f598d20f723d775ed534d2e95595e17bff734dfda64`) und `./docs/showcase-agent-prompt.md` (außerhalb des Scope). Ein archivierter Snapshot mit den unversionierten Dateien liegt nicht vor. Der Code-Stand ist über den Commit rekonstruierbar. Den vollständigen Arbeitsstand einschließlich des Plans kann man nur so lange nachprüfen, wie die Datei mit der obigen Prüfsumme existiert.
2. Scope of the analysis
   - **Included:** Die Code-Bereiche der Themen T1, T2 und T3 aus `./large-file-refactoring-plan.md:133-243`, in dem Stand, den die bereits ausgeführten Moves und Step-2-Reduktionen hinterlassen haben (Commits `60d8ffea`…`34cd8344`):
     - **T1:** `./libngui/libngui/look/haiku/haiku_control_look*.cpp` (7), `./libngui/libngui/look/be/be_control_look*.cpp` (6) und `./libngui/libngui/look/flat/flat_control_look*.cpp` (6). Dazu die privaten Header in `./libngui/libngui/look/{haiku,be,flat}/private/` (Control Look, Konstanten), `./libngui/libngui/look/private/ported_look.hpp`, die gemeinsamen Templates aus Step 2 in `./libngui/libngui/compat/private/control_look.hpp`, sowie `./libngui/libngui/look/{haiku,be,flat}_look.hpp` und die `*_look.cpp`.
     - **T2:** `./libngui/libngui/window.cpp`, `window_{geometry,frame,registry,popup,mouse,keyboard,drag,accessibility,surface,scripting}.cpp`, `./libngui/libngui/window.hpp`, `./libngui/libngui/private/{window_internal,window_list,window_pictures,current_event}.hpp`.
     - **T3:** `./libngui/libngui/view.cpp`, `view_{geometry,drawing,layout,scripting}.cpp`, `./libngui/libngui/view.hpp`, `./libngui/libngui/private/{view_private,view_text}.hpp`.
     - Punktuell, wo ein Pfad dorthin führt: `./libngui/libngui/layout/layout.cpp`, `layout_item.cpp`, `./libngui/libngui/looper.cpp:538-579`, `./libngui/libngui/compat/compat_view.cpp`, `./libngui/libngui/text/{font,font_text_system}.cpp`, die Label- und Feld-Items der Widgets, `./libngui/libngui/widgets/{channel_slider,abstract_spinner_parts,text_view_mouse}.cpp`.
   - **Excluded:** Die Decorators (`./libngui/libngui/look/*/*_decorator.cpp`, gehören nicht zum Schnitt von T1), alle übrigen Themen (T4 bis T11; T7 bis T9 behandelt `./docs/assessment/DEFECT_ANALYSIS-2026-12-21T19-00-10.md`), Plattformcode, Programme, Benchmarks. Ebenfalls ausgenommen sind generierte und fremde Quellen in `./build/`, `./vcpkg-ports/` und `./vcpkg_installed/`, die Haiku-Originalquellen außerhalb des Repositorys (nur als Vergleich für Abweichungen gelesen) sowie Build- und CI-Skripte als Prüfgegenstand.
   - **Test-scope variant:** (b). `./libngui/tests/**` sowie `./libngui/libngui/**/*.test.cpp` und `*.fuzz.cpp` wurden ausschließlich als Abdeckungsnachweis gelesen. Die Testqualität wurde nicht bewertet.
3. Analysis environment & tools
   - **Target environment:** x86_64-linux-gnu, ELF, System V AMD64 LP64, glibc 2.39 (Ubuntu 2.39-0ubuntu8.13). GCC 13.3.0 (Ubuntu 13.3.0-6ubuntu2~24.04.2), libstdc++ 13 (`__GLIBCXX__=20240904`, `_GLIBCXX_USE_CXX11_ABI=1`), GNU ld 2.42, `-std=c++23`. Weitere unterstützte Compiler mit eigenen CI-Jobs (GCC 14.2, Clang 20.1, MSVC 2022) wurden nicht gesondert analysiert.
   - **Build system:** CMake 4.5.1, Generator Ninja 1.11.1, vcpkg (Checkout `0e54c56a29db185d784a3afeb864b8ca822c1866`, Baseline `277978ad2eddc3b05ecf288dcd33071968cd2f79` laut `./vcpkg-configuration.json`, Triplet `x64-linux`).
   - **Analyzed build configuration:** Preset `ci`: `Release`, statisch (`LIBNGUI_STATIC_DEFINE`), `-O3 -DNDEBUG -std=c++23 -fPIC -fvisibility=hidden -fvisibility-inlines-hidden`, Warnungen `-Wall -Wextra -Wpedantic -Wconversion -Wdate-time -Werror`, Exceptions und RTTI aktiv. Kein LTO, kein `-ffast-math`, kein `-fwrapv`, kein `-fno-strict-aliasing`, keine Sanitizer. `_GLIBCXX_ASSERTIONS` und `_GLIBCXX_DEBUG` sind nicht gesetzt; die Ubuntu-Specs setzen bei Optimierung `_FORTIFY_SOURCE=3` (geprüft mit `c++ -O3 -dM -E`). Mit `NDEBUG` entfallen alle `assert`. Quellen: `./build/ci/compile_commands.json` (Eintrag `window.cpp`, Stand 21.12.2026 18:50), `./build/ci/CMakeCache.txt`, `./CMakePresets.json:65-78`.
   - **Analysis tools used:** Statische Quellprüfung, verteilt auf fünf parallele Teilprüfungen mit anschließender eigener Nachprüfung jedes gemeldeten Befunds am Code. Dazu Git 2.43 (`git show` und ein Mengenvergleich der entfernten und hinzugefügten Zeilen je Move-Commit), ripgrep/grep, Python 3 sowie `nm` über `./build/ci/libngui/libngui.a` (gebaut 21.12.2026 18:49 aus dem Baum, der als HEAD eingecheckt wurde): keine doppelt definierten starken Symbole. Nichts wurde neu kompiliert oder ausgeführt. Ein CI-Lauf für den analysierten Commit lag zum Zeitpunkt der Analyse noch nicht vor (letzter Lauf auf `main` für `280832d1`, noch nicht abgeschlossen) **[MISSING - please supply: CI-Ergebnis für 34cd8344]**.
4. Placement & Output
   - **Working directory (workdir):** `/home/dirk/IdeaProjects/NewGUI` (absoluter Bezugspunkt; alle relativen Pfade beziehen sich darauf)
   - **Report output path:** `./docs/assessment/DEFECT_ANALYSIS-2026-12-21T19-12-44.md` (Ortszeit Europe/Berlin)
   - **Scope root (relative to the workdir):** `./libngui/libngui/`, eingeschränkt auf die oben genannten Dateien
   - **Path convention for finding locations:** `./<Pfad ab workdir>:<Zeile>`, Zeilen des Commits `34cd8344`, ab 1

## 1. Executive summary

Die Moves von T1, T2 und T3 haben das Verhalten nicht verändert. Für jeden Move-Commit wurde die Menge der entfernten gegen die der hinzugefügten Zeilen verglichen: Abweichungen gibt es nur in Dateiköpfen, Include-Blöcken und Namespace-Klammern. Die neuen privaten Header enthalten nur `inline`-Funktionen, Templates und `constexpr`-Konstanten. Objekte mit dynamischer Initialisierung blieben bei ihren Nutzern, sodass keine Initialisierungsreihenfolge über Übersetzungseinheiten entsteht.

Die Step-2-Reduktionen ändern das Verhalten nur so, wie ihre Commit-Nachrichten es angeben. Das gilt für die gemeinsamen Zeichenfunktionen der Looks, die Hooks für Flat, die eine Decorator-Erzeugung, die Backend-Wahl, die Popup- und View-Durchläufe nach Token und `move_over()`. Alle früher behobenen Befunde im Bereich sind weiterhin behoben (Abschnitt 2).

Die eigentlichen Risiken sind älter als das Refactoring. Es sind sieben Lebensdauerdefekte derselben Art: Ein Aufruf erreicht einen Hook nur indirekt, über `Layout`, `LayoutItem`, `WindowPictures` oder die Dispatch-Reihenfolge, und der Aufrufer benutzt danach einen Zeiger ohne Wächter. Laut ADR-150 dürfen diese Hooks Views zerstören. Die direkten Hook-Aufrufe sind durchgehend gesichert, die indirekten Wege nicht. Vier davon sind Use-after-free auf seltenen, aber zulässigen Pfaden (High):

- `View::drag_message()` nach dem eigenen Snapshot,
- `View::invalidate_parent_layout()` mit mehreren Layout-Items,
- `View::remove_child()`, wenn der Elternknoten im Layout-Hook endet,
- `Window::focus_context_menu()`.

Dazu kommen zwei Mittel-Befunde der gleichen Klasse (`on_look_changed()`, Backend-Zeiger im Snapshot) und ein Zustandsdefekt beim Wieder-Einhängen einer View während ihres eigenen `detach()`.

Die Looks haben keine Laufzeitdefekte mittlerer oder hoher Schwere. Es bleiben ungebundene Zählwerte aus dem Haiku-Original und zwei Abweichungen, die Step 2 ohne `NewGUI:`-Markierung eingeführt hat.

**Testurteil, Variante b.** Für keinen der Laufzeitpfade 1 bis 7, 9 und 10 wurde ein Test gefunden, der die auslösende Kombination ausführt. Die nächstliegenden Tests und ihre Sollwerte stehen in der Tabelle. Gesucht wurde in `./libngui/tests/**/*.{cpp,hpp}` und `./libngui/libngui/**/*.{test,fuzz}.cpp` nach den angegebenen Symbolen; dort endete die Suche jeweils. Die Testqualität wurde nicht bewertet.

| Nr. | Suchbegriffe | Nächstliegender Test und geprüfter Sollwert |
|---|---|---|
| 1 | `drag_message(`, `snapshot` | `./libngui/tests/api/window_snapshot_test.cpp:495` `TheFrameBeforeAnExportMayEndItsView`: `View::snapshot()` liefert nach Selbstzerstörung im Frame einen Fehler. `./libngui/tests/api/drag_test.cpp:166` `AViewDragsAMessageToAnotherView`: Ziel erhält den Drop, Quelle lebt. |
| 2 | `create_label_layout_item`, `create_text_view_layout_item`, `layout_invalidated` | `./libngui/tests/api/view_hook_test.cpp:880` `ALayoutInvalidatedHookMayChangeTheSiblingsThatFollow`: Durchlauf über Nachkommen, keine Views mit zwei Items. `./libngui/tests/api/menu_field_test.cpp:142-160`: Items ohne Tree-Hook. |
| 3 | `remove_child`, `layout_invalidated`, `remove_self` | `./libngui/tests/api/view_hook_test.cpp:1363` `AViewMayEndItselfWhenItsLayoutIsInvalidated`: deckt `set_layout`, `add_child`, `Layout::add_view` ab, nicht `remove_child`. `:536` `ADetachHookMayEndTheParentThatRemovesItsView`: ohne Layout. |
| 4 | `context_menu_requested` | `./libngui/tests/api/context_menu_key_test.cpp:117` `TheFocusAndItsParentsAreAsked`: Reihenfolge der Befragten, kein Hook zerstört eine View. |
| 5 | `detach_current_message`, `msg_look_changed`, `layout_invalidated` | `./libngui/tests/api/window_hook_test.cpp:312` `AViewMayTakeAMessageThatEveryViewHears`: Übernahme von `msg_colors_updated` in `message_received`, Ergebnis `{"taker colors","after colors"}`. |
| 6 | `use_backend` in `draw` | `./libngui/tests/api/window_hook_test.cpp:184` `ADrawHookMayResizeItsWindow`: nur der Frame-Pfad. |
| 7 | `add_child` in `detached_from_window`/`all_detached` | `./libngui/tests/api/view_hook_test.cpp:447` `AViewMayTakeItselfOutWhileItIsDetached`: View wird nur herausgenommen. |
| 9 | `start_drag`, `drag_message(` im `exited`-Hook | `./libngui/tests/api/drag_test.cpp:374` `AWindowMayQuitWhileItsDragEnds`: kein zweiter Drag. |
| 10 | `remove_child` mit Adresswiederverwendung | `./libngui/tests/api/view_hook_test.cpp:680` und `:744`: Adresswiederverwendung nur für `grow_frame` und den Fensterdurchlauf. |
| 11, 12 | `draw_menu_field_background`, `draw_slider_hash_marks`, große Werte | `./libngui/tests/look/ported_look_paths_test.cpp:987` `LargerFontsWidenHaikusPopUpIndicator` (Größen 12 und 24). `./libngui/tests/api/slider_test.cpp:684-700`: Begrenzung im Widget, Look-Stub. |

## 2. Scope & methodology

**Abgrenzung und Tiefe.** Der Plan beschreibt die Schnitte für den Stand `ab05326f`. Der analysierte Stand `34cd8344` hat die Moves und mehrere Step-2-Reduktionen von T1 bis T3 bereits umgesetzt (55 Commits auf den Dateien des Scope seit `ab05326f`). Analysiert wurde deshalb der heutige Code dieser Dateien, rund 24.000 physische Zeilen. Alle 21 Quelldateien und alle privaten Header des Scope wurden vollständig gelesen. `window.hpp`, `view.hpp` und `look/control_look.hpp` wurden gezielt gelesen: Member, Inline-Code und die Verträge der betroffenen Funktionen. Jede Datei mit Wert 4 oder 5 wurde vollständig gelesen.

Zusätzlich wurde jeder Refactoring-Commit geprüft:

- **Moves:** Mengenvergleich der mit `git show -U0` entfernten und hinzugefügten Zeilen.
- **Step 2:** Vergleich des alten mit dem neuen Verhalten an jeder früheren Aufrufstelle, mit Blick auf virtuellen Aufruf, Namensverdeckung, Rundung und die Reihenfolge der Hooks.
- **Regression:** Rückprüfung der früheren Befunde 1–5, 14, 15 und 17 aus `./docs/assessment/DEFECT_ANALYSIS-2026-12-19T23-26-45.md`, 3, 5–8, 29, 67, 71, 77, 83, 87 und 109 aus `./docs/assessment/DEFECT_ANALYSIS-2026-12-19T20-52-47.md` sowie 1, 2 und 18 aus `./docs/assessment/DEFECT_ANALYSIS-2026-12-19T12-40-14.md`. Alle sind am heutigen Code weiterhin behoben (109 wie dokumentiert nur teilweise).

Übernommen wurde aus früheren Berichten nur, was am heutigen Code bestätigt wurde. Das betrifft die Einstufung der Hash-Mark-Zählung als „Seen, not changed“ (2026-12-19T20-52-47, Abschnitt Statistik). Befund 12 führt sie mit dem heutigen Stand.

**Ergebnis der Commit-Prüfung (Kurzform):**

| Commit | Ergebnis |
|---|---|
| T1-Moves `60d8ffea`, `68273859`, `c5276ef6`, `b2cbcb70`, `7273c25b`, `953366b8`, `0e752b2c`, `829d9e0f`, `00eb0443`, `44b50fd1`, `36657374`, `1a9c9b29`, `48fb2b1c`, `2a96c152`, `4f03bd1a`, `e1719e68`, `33a889ff`, `ec99b5a7`, `ce29d972` | Keine semantische Änderung. Datei-lokale Helfer stehen in anonymen Namespaces mit je einem Nutzer. `button_pop_up_indicator_width` ist in Haiku (`std::int32_t`, −1003) und Flat (`float`, 11) gleichnamig, mit interner Bindung und dokumentiert; ein gemeinsames Include würde nicht übersetzen, statt still falsch zu arbeiten. |
| `c92a4a0c` (Flat übernimmt Haikus wortgleiche Überladungen) | Beabsichtigt. `draw_button_background_with_radii` und `draw_menu_field_background_outside` wurden virtuell, Flat überschreibt sie. Von einem Flat-Objekt aus erreichen alle übernommenen Überladungen dieselben Helfer wie zuvor. Fehlende Markierung: Befund 14. |
| `7d9304be` (Flat übernimmt Haikus zweifarbige Slider-Leiste) | Beabsichtigt. Die senkrechte Teilung wird nun in `double` gerechnet (wie Haikus `FlatControlLook.cpp:746`). Sie kann in Randfällen um 1 px abweichen, die Snapshots sind unverändert. Der `NewGUI:`-Vermerk ging verloren: Befund 13. |
| `1a8b9988` (gemeinsame Slider-Leiste und Splitter von Be und Haiku) | Beabsichtigt. `port.draw_slider_bar` und `port.draw_raised_border` werden wie zuvor virtuell aufgerufen. Die Splitter-Mitte in `double` ist für jede Eingabe als `float` identisch. |
| T2-Moves `d168c95f`, `b9779a4e`, `91e31e90`, `feb87591`, `68498c10`, `74470e45`, `1a972838`, `d237b0b3`, `e656cf5f`, `520e9ec8`, `7a668a79`, `25af4364`; `11cbb052` | Keine semantische Änderung. `window_registry()` ist eine funktionslokale statische Variable, `window_properties` bleibt in `window_scripting.cpp`. |
| `f75357a1` (Decorator an einer Stelle) | Keine Änderung. Look, Flags, Titel und Fokus des Fensters stimmen per Invariante mit dem alten Decorator überein. Die geänderte Setter-Reihenfolge in `set_look` ergibt dasselbe Layout. Diese Gleichwertigkeit ist nur statisch begründet: Kein Test prüft Titel, Fokus oder Flags nach `look_changed`/`set_look`. |
| `d0240838` (Popups beim Look-Wechsel neu layouten) | Beabsichtigt. Vergrößert nebenbei die Hook-Menge von Befund 5 um die Popups. |
| `d1971a88`, `a1036dfc`, `ec35c5ba`, `1fb2d4d7`, `280832d1`, `34cd8344`, `24b3e7fc` | Beabsichtigt (Identität per Token statt Adresse) oder keine Änderung. Die beiden früheren Kopien der Backend-Wahl hatten dieselbe Bedingung. |
| T3-Moves `d837398c`, `7783dab4`, `6fcc0b09`, `bd35eb23`, `d3b9db46`, `b5ec84a7` | Keine semantische Änderung. `view_properties` wird dynamisch initialisiert, aber nur aus Funktionen der eigenen Übersetzungseinheit gelesen. |
| `927e8ca5`, `9cde5d4a`, `f2cbd0c8` | Beabsichtigt. Kinder werden per Token identifiziert und in der Reihenfolge der lebenden Liste besucht. Wiederhinzugefügte Views verhalten sich wie vorher: offene Frage 20. |

**Erkannter Stack.**

- **Nebenläufigkeit:** Jedes `Window` ist ein `Looper` mit eigenem Thread. Views und Looks laufen auf dem Fensterthread (`./libngui/docs/libngui.dox`). Die Fensterregistratur ist prozessweit und durch `registry.lock` geschützt; alle Zugriffe im Scope stehen unter der Sperre (`./libngui/libngui/window_registry.cpp`).
- **Fehlermodell:** `std::expected<T, Error>` an der API, keine Exceptions über die API (`./CONVENTIONS.md`, ADR-138). Daneben gibt es Hook-Verträge (ADR-150), wonach Tree- und Event-Hooks Views hinzufügen, entfernen und zerstören dürfen.
- **Besitz:** `std::unique_ptr` für Kinder, Layouts und Popups. Rohe, nicht besitzende Zeiger auf Views, Layout-Items und Backends werden über Hooks hinweg gehalten. Dagegen wirken `details::ViewWatch` (ein thread-lokaler Stapel von Wächtern), Handler-Tokens und `DispatchedMessage`.
- **I/O und Persistenz:** im Scope nur Snapshot, Export, Druck und Aufzeichnung über Backends.

**Statische und dynamische Analyse.**

- **Konfiguriert:** In `./.github/workflows/build.yml` stehen die Presets `ci` (GCC 13, Clang, GCC 14, MSVC), `asan` (`-fsanitize=address,undefined`, Debug, `./CMakePresets.json:137-148`), `tidy` (clang-tidy 20), `multi` und `shared`. Fuzzing läuft in `./.github/workflows/fuzz.yml`, mit Fuzz-Zielen für die Listen-Widgets, aber keinem für Window, View oder Looks.
- **Nachweislich ausgeführt:** Für `34cd8344` gibt es keinen Nachweis, weil noch kein Lauf vorliegt. Kein Fuzz-Ziel erreicht die Pfade der Befunde.
- **Lokale Verifikation:** Keine. Phase 3 (Reproduktion unter ASan) erfordert eine ausdrückliche Freigabe und fand nicht statt. Alle Befunde stützen sich auf statische Argumente.

**Bekannte Grenzen.** Plattformzweige für Windows und macOS und die Decorators wurden nicht analysiert. Die Rundungsfragen in den Looks wurden nur für die Step-2-Änderungen untersucht. Die Haiku-Treue der übrigen Zeichenfunktionen ist nicht Gegenstand dieser Analyse; die Snapshots sichern sie.

## 3. Statistics

| Finding type | Critical | High | Medium | Low | Summe |
|---|---:|---:|---:|---:|---:|
| Runtime defect | 0 | 4 | 3 | 4 | 11 |
| Coverage gap | 0 | 0 | 1 | 0 | 1 |
| Maintainability risk | 0 | 0 | 0 | 1 | 1 |
| Convention deviation | 0 | 0 | 0 | 2 | 2 |
| **Summe bestätigter Befunde** | **0** | **4** | **4** | **7** | **15** |

Offene Fragen, nicht mitgezählt: 5. Systemische Muster: 5.

## 4. File-ranking table

| Datei | Wert | Begründung | Tiefe |
|---|---:|---|---|
| `./libngui/libngui/view.cpp` | 5 | Baumoperationen, `attach`/`detach`-Durchläufe, Neusuche in `remove_child` (Befunde 3, 7, 10) | full |
| `./libngui/libngui/view_layout.cpp` | 5 | Layout-Hooks, Layout-Item-Listen über Hooks hinweg (Befund 2) | full |
| `./libngui/libngui/private/view_private.hpp` | 5 | `ViewWatch`, `visit_children`, `for_each_child_still_there` | full |
| `./libngui/libngui/window.cpp` | 4 | Dispatch-Schalter, `tell_views`, `visit_views_still_there` (Befund 5) | full |
| `./libngui/libngui/window_surface.cpp` | 4 | Snapshot, Aufzeichnung und Druck führen Hooks aus, während rohe Zeiger gehalten werden (Befund 6) | full |
| `./libngui/libngui/view_drawing.cpp` | 4 | `record_tree`, Snapshot und Drag erreichen Hooks (Befund 1) | full |
| `./libngui/libngui/view_geometry.cpp` | 4 | Frame-Hooks, NaN-Wächter, folgende Kinder | full |
| `./libngui/libngui/window_mouse.cpp` | 3 | Maus-Hooks, `move_over`, Kontextmenü (Befund 4) | full |
| `./libngui/libngui/window_drag.cpp` | 3 | Wiedereintritt über synchrone Selbstzustellung (Befund 9) | full |
| `./libngui/libngui/window_popup.cpp` | 3 | Lebensdauer von Popups in Hooks, Token-Durchlauf | full |
| `./libngui/libngui/window_frame.cpp` | 3 | Lebenszyklus des Decorators, Frame-Tracking über Hooks | full |
| `./libngui/libngui/view.hpp` | 3 | Member, Klassenkommentar, Hook-Verträge | targeted (Inline-Code, Member, Verträge für Baum, Zeichnen, Drag, Layout) |
| `./libngui/libngui/compat/private/control_look.hpp` (Templates aus Step 2) | 3 | Von Be und Haiku geteilt, Dispatch über `port` | targeted (`:37-217`) |
| `./libngui/libngui/look/flat/private/flat_control_look.hpp` | 3 | using-Deklarationen, neue `override`s von Hooks, verdeckte Helfer | full |
| `./libngui/libngui/look/flat/flat_control_look_{button,menu,slider}.cpp` | 3 | Hooks, die Haikus Rümpfe nun virtuell erreichen | full |
| `./libngui/libngui/look/haiku/haiku_control_look_menu.cpp` | 3 | Schleife über eine vom Font abgeleitete Anzahl (Befund 11) | full |
| `./libngui/libngui/look/be/be_control_look_{slider,tab}.cpp` | 3 | Weiterleitung an die Templates, ungebundene Zählung und Index | full |
| `./libngui/libngui/window_keyboard.cpp` | 2 | Shortcut-Tabelle, Menüeinträge per Adresse | full |
| `./libngui/libngui/window_geometry.cpp` | 2 | `move_to`/`resize_to` mit Hooks, NaN-Wächter vorhanden | full |
| `./libngui/libngui/window_registry.cpp` | 2 | Prozessweite Registratur, alle Zugriffe unter Sperre | full |
| `./libngui/libngui/private/window_internal.hpp` | 2 | Gemeinsame Inline-Helfer, Float-zu-Int in `present()` | full |
| `./libngui/libngui/window.hpp` | 2 | Deklarationen, Member-Reihenfolge | targeted (`:905-1224` sowie die Verträge von `use_backend`, `open_popup`, `snapshot`) |
| `./libngui/libngui/view_scripting.cpp` | 2 | `DispatchedMessage`, statische Tabelle | full |
| `./libngui/libngui/look/haiku/haiku_control_look_{button,slider}.cpp`, `look/haiku/private/haiku_control_look.hpp` | 2 | Hooks aus Step 2, Hash-Marks (Befund 12) | full |
| `./libngui/libngui/look/be/be_control_look{,_button,_menu,_scroll_bar}.cpp`, `look/be/private/be_control_look.hpp`, `look/flat/flat_control_look{,_scroll_bar,_tab}.cpp`, `look/private/ported_look.hpp` | 2 | Reine Moves oder Weiterleitungen | full |
| `./libngui/libngui/look/haiku/haiku_control_look{,_scroll_bar,_shapes,_tab}.cpp`, die Konstanten-Header, `look/{haiku,be,flat}_look.hpp` und `*_look.cpp` | 1 | Reine Moves, Fabriken, Konstanten | full |
| `./libngui/libngui/window_scripting.cpp`, `window_accessibility.cpp`, `private/{window_list,window_pictures,current_event,view_text}.hpp` | 1 | Konstante Builder, Deklarationen, triviale Helfer | full |
| `./libngui/libngui/look/control_look.hpp` | – | Nur Verträge | targeted |

## 5. Findings

**Addendum on the fix status (2026-12-22, PR #478, branch `fix/defect-analysis-2026-12-21`).** Every finding was checked against the code at `e1c9272f`. A ticked entry is fixed in the pull request; an entry without a tick is open. Fixed: 1 to 15 and the open questions 16 and 19; the coverage gap 8 is closed by `./libngui/tests/api/view_indirect_hook_test.cpp`, which has a test for each of the findings 1 to 7. The open questions 17, 18 and 20 are not fixed.

**Second addendum (2026-12-22, branch `fix/open-questions-2026-12-21`).** The maintainer decided the open questions; each carries the decision and what was done. The questions 17, 18 and 20 are settled, so every entry of this report is.

### 🔴 Critical

Keine Befunde dieser Stufe. Die Befunde 1 bis 4 sind undefiniertes Verhalten, setzen aber einen Hook voraus, der Views auf einem seltenen Pfad zerstört. Sie wurden deshalb als High eingestuft.

### 🟠 High

- [x] 1. [./libngui/libngui/view_drawing.cpp:412] {High} {Confidence: high} {Runtime defect} {lifetime & memory} **`drag_message()` benutzt seine View nach dem eigenen Snapshot ohne Wächter**
  - Der Snapshot für das Drag-Bild führt den ausstehenden Frame, das Layout und `draw()` der View aus. Danach greift `drag_message()` auf `this` zu: `convert_to_screen` in `:415`, `this->window()` in der zweiten Überladung `:424`. Ob ein Hook die View zerstört hat, prüft niemand.
    - Violated contract/invariant: Zeichen- und Layout-Hooks dürfen Views zerstören, auch die eigene; eine zerstörte View wird nicht mehr berührt (`./libngui/libngui/view.hpp:247-259`, `./docs/adr/150-hooks-that-change-the-view-tree.md`, „The promise“). `View::snapshot()` meldet diesen Fall als `invalid_argument` (`./libngui/libngui/view.hpp:668-679`), `drag_message()` übergeht ihn.
    - Feasible path: Anwendung ruft in `mouse_down()` → `./libngui/libngui/view_drawing.cpp:401` → `:412` `snapshot()` → `:390` → `./libngui/libngui/window_surface.cpp:553-572` → `record()` `:454` `update_if_needed()` (Layout-Hooks), `:458` `layout()` oder `:487` `record_tree()` (der View-eigene `draw()`) → ein Hook entfernt und zerstört die Quell-View → `record()` liefert einen Fehler (`:455`, `:460`) oder nach Selbstzerstörung im eigenen `draw()` eine Liste → `./libngui/libngui/view_drawing.cpp:415` → `./libngui/libngui/view_geometry.cpp:292-298` liest `parent_`/`frame_` der freigegebenen View.
    - Triggering condition & premises: Fensterthread. Ein ausstehender Frame, etwa weil die View sich in `mouse_down()` invalidiert hat, und ein `do_layout()`/`layout_changed()`-Hook eines Vorfahren, der seine Kinder neu aufbaut, oder ein `draw()`, das die eigene View entfernt. Deterministisch, sobald diese Hooks so handeln.
    - Evidence status: static argument
    - Impact: undefined behavior (Heap-Use-after-free, danach Start eines Drags mit Zeigern aus freigegebenem Speicher)
  - Fix strategy: Die View über den Snapshot hinweg mit einem `ViewWatch` samt Fensterprüfung bewachen und ohne Drag zurückkehren, wenn sie zerstört wurde oder das Fenster verlassen hat. Dokumentieren, dass `drag_message()` die Hooks des ausstehenden Frames ausführt.

- [x] 2. [./libngui/libngui/view_layout.cpp:361] {High} {Confidence: high} {Runtime defect} {lifetime & memory} **`invalidate_parent_layout()` läuft über eine Kopie roher Layout-Item-Zeiger, deren Items ein Hook zerstört**
  - Eine View mit mehreren Layout-Items invalidiert jedes Item-Layout nacheinander. Die erste Invalidierung erreicht den `layout_invalidated()`-Hook des Elternknotens. Nimmt er die View heraus, werden alle ihre Items zerstört, und die nächste Iteration ruft `item->layout()` auf freigegebenem Speicher auf. Der Kommentar in `:358-359` sagt selbst, dass der Code von einer unveränderten Liste nicht abhängen soll.
    - Violated contract/invariant: `layout_invalidated()` ist ein Tree-Hook, der Views entfernen und zerstören darf (ADR-150, „The promise“, und `./libngui/libngui/view.hpp:247-259`).
    - Feasible path: Ein `TextField` T liegt mit Label-Item und Feld-Item im `GridLayout` G seines Elternknotens P (`./libngui/libngui/widgets/text_field.cpp:428`, `:438`; beide Items melden sich bei T an, `./libngui/libngui/layout/layout_item.cpp:127-129`) → `T->hide()` (`./libngui/libngui/view_geometry.cpp:392-397`) oder `T->invalidate_layout()` → `./libngui/libngui/view_layout.cpp:217` → `:361-363` → `./libngui/libngui/layout/layout.cpp:299-330` → `P->invalidate_layout()` → `./libngui/libngui/view_layout.cpp:200` P-Hook ruft `P->remove_child(T)` → `./libngui/libngui/view.cpp:234` → `./libngui/libngui/view_layout.cpp:382-388` zerstört beide Items → zweite Iteration in `:362`.
    - Triggering condition & premises: Nur Views mit mindestens zwei Layout-Items (`TextField`, `MenuField`, die Spinner über ihre Label- und Feld-Items) in einem bereits gelayouteten Fenster. Ein Tree-Hook von P oder eines Vorfahren nimmt die View heraus. Mit nur einem Item ist der Pfad sicher, weil `:219` den Wächter fragt.
    - Evidence status: static argument
    - Impact: undefined behavior (Heap-Use-after-free mit virtuellem Aufruf)
  - Fix strategy: Vor jedem weiteren Item fragen, ob die View noch lebt und das Item noch in `layout_items_` steht. Alternativ jedes Layout einmal aus einer neu gelesenen Liste invalidieren und abbrechen, sobald die View ihren Elternknoten verlassen hat.

- [x] 3. [./libngui/libngui/view.cpp:234] {High} {Confidence: medium} {Runtime defect} {lifetime & memory} **`remove_child()` berührt den Elternknoten und dessen Layout, nachdem dessen Layout-Hook ihn zerstört hat**
  - Der Wächter in `remove_child()` deckt nur `detach()` ab (`:217-221`). Danach entfernt `remove_layout_items_from_layout()` die Items des Kindes. `Layout::remove_item()` ruft `Layout::invalidate_layout()` auf, das über `owner_->invalidate_layout()` den `layout_invalidated()`-Hook des Elternknotens erreicht. Zerstört dieser Hook den Elternknoten, stirbt dessen Layout mit (`drop_layout()`, `./libngui/libngui/view_layout.cpp:402-410`). Darauf folgen zwei Zugriffe auf freigegebenen Speicher: `./libngui/libngui/layout/layout.cpp:333` und `:338` lesen Felder des freigegebenen `Layout`, und `./libngui/libngui/view.cpp:235` ruft `invalidate_layout()` virtuell auf dem freigegebenen Elternknoten auf.
    - Violated contract/invariant: ADR-150 (Tree-Hooks dürfen ihre eigene View zerstören). Die Invariante im Kommentar `./libngui/libngui/view.cpp:192-199`. Das Muster „eine Gruppe schließt, wenn ihr letztes Mitglied geht“ ist Motivation von `./libngui/tests/api/view_hook_test.cpp:536`.
    - Feasible path: `P->remove_child(C)`, P hat ein Layout G mit dem Item von C und wurde schon gelayoutet → `./libngui/libngui/view.cpp:212-230` → `:234` → `./libngui/libngui/view_layout.cpp:384` → `./libngui/libngui/layout/layout_item.cpp:36` → `./libngui/libngui/layout/layout.cpp:231-257` → `:299-330` → `./libngui/libngui/view_layout.cpp:187-200` P-Hook: `remove_self()`, Ergebnis verworfen → `./libngui/libngui/layout/layout.cpp:333` → `./libngui/libngui/view.cpp:235`.
    - Triggering condition & premises: Fensterthread oder Besitzerthread vor dem Start. Der Zustand von G ist nicht `layout_cache_invalid`, also nach einem Layout-Durchlauf. Der Hook des Elternknotens zerstört ihn selbst.
    - Evidence status: static argument. Die Konfidenz ist medium, weil die genaue Zustandsfolge von `state_` in G nach dem letzten Durchlauf nur gelesen und nicht ausgeführt wurde.
    - Impact: undefined behavior (Use-after-free einschließlich eines virtuellen Aufrufs über einen freigegebenen vptr)
  - Fix strategy: `this` über `remove_layout_items_from_layout()` bewachen und die abschließende Invalidierung auslassen, wenn er zerstört wurde; das Kind ist im lokalen `unique_ptr` sicher. Zusätzlich `Layout::invalidate_layout()` nach dem Hook des Besitzers gegen dessen Lebensende sichern.

- [x] 4. [./libngui/libngui/window_mouse.cpp:475] {High} {Confidence: high} {Runtime defect} {lifetime & memory} **Das Kontextmenü per Taste liest `parent()` einer View, die ihr Hook zerstört hat**
  - `focus_context_menu()` fragt `context_menu_requested()` der Fokus-View und ihrer Vorfahren. Gibt der Hook `false` zurück, liest der Schleifenschritt `view = view->parent()` die View nach dem Hook, ohne `ViewWatch`.
    - Violated contract/invariant: ADR-150: Event-Hooks (Tastatur) dürfen Views entfernen und zerstören, „after the hook the dispatch asks a ViewWatch before it touches the target again“. Laut `./libngui/libngui/view.hpp:1071-1078` reicht `false` die Anfrage weiter.
    - Feasible path: Menütaste oder Shift+F10 → `Window::key_event` `./libngui/libngui/window_keyboard.cpp:144-145` → `./libngui/libngui/window_mouse.cpp:474` → `:477` der Hook entfernt und zerstört die eigene View oder den Teilbaum mit ihr und gibt `false` zurück → `:475` dereferenziert sie.
    - Triggering condition & premises: Fensterthread. Ein `context_menu_requested()`, das seine View zerstört und ablehnt.
    - Evidence status: static argument
    - Impact: undefined behavior (Use-after-free)
  - Fix strategy: Den Elternknoten vor dem Hook merken und ihm nur folgen, wenn ein `ViewWatch` bestätigt, dass er noch lebt und im Fenster steht. Alternativ die Kette über Handler-Tokens gehen.

### 🟡 Medium

- [x] 5. [./libngui/libngui/window.cpp:634] {Medium} {Confidence: medium} {Runtime defect} {lifetime & memory} **Beim Look-Wechsel laufen Hooks, bevor die Übernahme der Nachricht erkannt werden kann**
  - `on_look_changed()` führt über `look_changed()` (`./libngui/libngui/window_frame.cpp:295`) oder `invalidate_all_views()` (`./libngui/libngui/window.cpp:638`) die `layout_invalidated()`-Hooks aller Views und Popups aus. Erst danach entsteht in `tell_views()` (`:615`) die `DispatchedMessage`. Hat ein Hook die Nachricht mit `detach_current_message()` übernommen und zerstört, ist `current_message()` dann schon `nullptr`. Damit bleibt `taken()` falsch, `:616` kopiert die freigegebene Nachricht, `:619` reicht den Zeiger an die Views und `:642` an `Looper::dispatch_message()`.
    - Violated contract/invariant: `./libngui/libngui/window.hpp:250-256`: Ein Hook, den das Fenster während einer Nachricht aufruft, darf sie übernehmen, und das Fenster liest sie danach nicht mehr. ADR-150: „What the dispatch needs of the message is read before the first hook“.
    - Feasible path: `LookRegistry::set_current()` `./libngui/libngui/look/look_registry.cpp:182` → `post_to_windows(msg_look_changed)` `./libngui/libngui/window_registry.cpp:337-349` → Fensterthread `./libngui/libngui/window.cpp:821-823` → `:631` → `:634`/`:638` → `./libngui/libngui/window_popup.cpp:110` und `:115` → `./libngui/libngui/view_layout.cpp:200` der Hook übernimmt und zerstört die Nachricht → `./libngui/libngui/window.cpp:641` → `:615-619` → `:642`.
    - Triggering condition & premises: Eine gelayoutete View, deren `layout_invalidated()` die laufende Nachricht übernimmt. Ungewöhnlich, weil der Hook die Nachricht nicht selbst erhält, nach `window.hpp:250` aber zulässig. Älter als das Refactoring: Derselbe Ablauf steht an `ab05326f` in `window.cpp:2050-2064`; `d0240838` hat die Popups hinzugefügt.
    - Evidence status: static argument
    - Impact: undefined behavior (Lesen und Zustellen einer freigegebenen `Message`)
  - Fix strategy: Die `DispatchedMessage` in `on_look_changed()` vor `look_changed()`/`invalidate_all_views()` anlegen, an `tell_views()` weiterreichen und abbrechen, sobald die Nachricht übernommen wurde.

- [x] 6. [./libngui/libngui/window_surface.cpp:560] {Medium} {Confidence: high} {Runtime defect} {lifetime & memory} **Der Snapshot hält das Fenster-Backend als rohen Zeiger über die Zeichen-Hooks**
  - Ohne eigenes Backend (`own == nullptr`) merkt sich `WindowPictures::snapshot()` `window.backend_.get()`. Danach führt `record()` (`:571-572`) Layout- und `draw()`-Hooks aus. Ruft ein `draw()` `window()->use_backend(…)`, ersetzt das `backend_` und zerstört das alte. `Window::use_backend()` lehnt erst ab `frame_count_ > 0` ab (`./libngui/libngui/window.cpp:258`). Anschließend laufen `create_offscreen_surface`, `begin_frame`, `render` und `end_frame` (`:591-599`) auf dem freigegebenen Backend.
    - Violated contract/invariant: Die Bibliothek erwartet diesen Fall selbst: `./libngui/libngui/window_surface.cpp:278-280` nennt „another backend before the first frame“ als Änderung, die `draw()` vornehmen darf. Der Frame-Pfad ist dagegen gesichert, der Snapshot-Pfad nicht.
    - Feasible path: Fenster mit Backend aus `use_backend()`, noch ohne Frame, etwa verborgen (`:342-344`) → `Window::snapshot()` → `./libngui/libngui/window_surface.cpp:555-572` → `draw()` ruft `use_backend()` → `:588-599`.
    - Triggering condition & premises: Seltene Kombination: ein `draw()`, das das Backend tauscht, vor dem ersten Frame und während eines Snapshots. Der rohe Zeiger stammt aus der früheren `take_snapshot`; `1fb2d4d7` hat ihn unverändert übernommen.
    - Evidence status: static argument
    - Impact: undefined behavior (Use-after-free des Backends)
  - Fix strategy: Nach `record()` das Backend neu aus `window.backend_` lesen, wenn kein eigenes erzeugt wurde. Alternativ `use_backend()` ablehnen, solange ein Snapshot oder eine Aufzeichnung läuft.

- [x] 7. [./libngui/libngui/view.cpp:580] {Medium} {Confidence: medium} {Runtime defect} {correctness} **Eine View, die sich in ihrem eigenen Detach-Hook in einen anderen Elternknoten einhängt, bleibt im Baum, aber losgelöst**
  - In `detached_from_window()` nimmt `remove_self()` die View nur heraus, weil `detaching_` gesetzt ist (`:212`). `Q->add_child(std::move(c))` ruft dann `attach()` (`:175-182`), ohne `detaching_` zu prüfen. `window->add_handler(this)` (`:537`) löst in Debug-Builds die Assertion `./libngui/libngui/looper.cpp:542-543` aus; mit `NDEBUG` wird die Anmeldung abgelehnt (`:544-545`). `attached_to_window()` und `all_attached()` laufen mitten im Detach. Danach setzt `detach()` fort und meldet die Kinder ab (`:588-595`), meldet die View beim Fenster ab und setzt `window_ = nullptr` (`:603-606`). Bei `all_detached()` kehrt sich das um: Die Kinder hängen wieder angemeldet unter einer abgemeldeten View.
    - Violated contract/invariant: „Every child of an attached view is attached that way, so that the window hears when it leaves“ (`./libngui/libngui/view.cpp:562-564`). ADR-150 erlaubt Tree-Hooks, Views hinzuzufügen.
    - Feasible path: `P->remove_child(C)` im Fenster → `:220` `C->detach()` → `:580` C-Hook: `remove_self()` → `Q->add_child(…)` (Q im selben Fenster) → `:181` → `:536-537` → zurück in `:582-606`.
    - Triggering condition & premises: Ein Detach-Hook, der seine eigene View umhängt. Ob ADR-150 diesen Fall erlauben soll, steht dort nicht ausdrücklich. Der Befund stützt sich auf die Invariante in `:562-564`.
    - Evidence status: static argument
    - Impact: Abbruch per Assertion in Debug-Builds. In Release ist C im Baum, aber kein Handler, und Nachrichten, `invalidate()` und `damage()` erreichen sie nicht mehr (`./libngui/libngui/view_drawing.cpp:81`).
  - Fix strategy: Das Einhängen einer View mit `detaching_` zurückstellen, bis ihr `detach()` fertig ist, und sie dann anmelden. Alternativ den Fall als Programmierfehler festlegen (Assert und Ignorieren nach ADR-138).

- [x] 8. [./libngui/libngui/view_layout.cpp:361] {Medium} {Confidence: high} {Coverage gap} {test quality} **Indirekte Hook-Pfade ohne Test**
  - Die Hook-Tests sichern die direkten Hook-Aufrufe ab, nicht die indirekten Wege über `Layout`, `LayoutItem`, `WindowPictures` und die Dispatch-Reihenfolge.
    - Risk path: Befunde 1 bis 7 (`./libngui/libngui/view_drawing.cpp:412`, `./libngui/libngui/view_layout.cpp:361`, `./libngui/libngui/view.cpp:234`, `./libngui/libngui/window_mouse.cpp:475`, `./libngui/libngui/window.cpp:634`, `./libngui/libngui/window_surface.cpp:560`, `./libngui/libngui/view.cpp:580`)
    - Search scope: `./libngui/tests/**/*.{cpp,hpp}` und `./libngui/libngui/**/*.{test,fuzz}.cpp` nach den Suchbegriffen der Tabelle in Abschnitt 1. Die Suche endete bei den dort genannten Tests.
    - Result: no test found within the searched scope
    - Evidence status: static argument (Suche)
    - Impact: concealed defect. Die Hook-Verträge von ADR-150 gelten für diese Pfade ungeprüft.
  - Fix strategy: Je Pfad einen Hook-Test nach dem Muster von `./libngui/tests/api/view_hook_test.cpp`, der den Hook zerstörend handeln lässt und im `asan`-Preset läuft.

### 🟢 Low

- [x] 9. [./libngui/libngui/window_drag.cpp:253] {Low} {Confidence: medium} {Runtime defect} {resources} **Ein Drag, den der `exited`-Hook beim Beenden des alten startet, wird überschrieben und verwaist**
  - `start_drag()` beendet einen laufenden Drag mit `end_drag()`. Liegt dieser über dem eigenen Fenster, wird „gone“ synchron zugestellt (`:360-361` → `drag_track` `:391-399` → `exited`-Hook). Ruft der Hook `drag_message()`, setzt der innere `start_drag()` `drag_` und öffnet ein Bild-Popup (`:267`). Der äußere überschreibt `drag_` in `:254`: Das innere `Drag` endet ohne `end_drag()`, sein Popup bleibt in `popups_` (`Drag::image` ist ein roher Zeiger, `./libngui/libngui/private/window_internal.hpp:325`).
    - Violated contract/invariant: `drag_to()` rechnet damit, dass ein Hook einen neuen Drag startet (`./libngui/libngui/window_drag.cpp:279-284`). `start_drag()` tut das nicht.
    - Feasible path: Zweiter Tastendruck während eines Drags (`./libngui/libngui/window_mouse.cpp:417-433` fängt nur Bewegungen und Loslassen ab) → `mouse_down()` → `drag_message()` → `./libngui/libngui/window_drag.cpp:253` → `exited`-Hook → `drag_message()` → zurück in `:254`.
    - Triggering condition & premises: Ein `exited`-Hook, der selbst einen Drag startet. Selten.
    - Evidence status: static argument
    - Impact: leak. Ein verwaistes Drag-Bild bleibt sichtbar, bis das Fenster sich verbirgt oder endet, und das andere Fenster behält einen veralteten Hover-Zustand.
  - Fix strategy: Nach `end_drag()` prüfen, ob schon wieder ein Drag besteht, mit derselben Nummernlogik wie `ended()`, und ihn behalten oder ausdrücklich beenden.

- [x] 10. [./libngui/libngui/view.cpp:223] {Low} {Confidence: medium} {Runtime defect} {correctness} **`remove_child()` sucht das Kind nach den Detach-Hooks per Adresse**
  - Ein Detach-Hook kann C zerstören und eine neue View N an P hängen. N kann Cs Adresse erhalten (glibc tcache bei gleicher Größenklasse). Die Neusuche `is_child` (`:201-203`) findet dann N, entnimmt N ohne `detach()` und gibt N als C zurück.
    - Violated contract/invariant: ADR-150 „Identity is the token … never by its address“. `./libngui/libngui/view.hpp:352-353`: Für ein Kind, das nicht mehr da ist, ist das Ergebnis `nullptr`.
    - Feasible path: `P->remove_child(C)` → `:220` `C->detach()` → `:580` C-Hook: `remove_self().reset()`, dann `P->add_child(new N)` → `:223` findet N → `:226-235`.
    - Triggering condition & premises: Adresswiederverwendung durch den Allokator. Nicht deterministisch, aber mit glibc bei gleicher Klasse wahrscheinlich.
    - Evidence status: static argument
    - Impact: wrong result. Die neue View verschwindet aus dem Baum. Behält der Aufrufer sie, ist sie angemeldet, aber außerhalb des Baums.
  - Fix strategy: Das Token des Kindes vor `detach()` nehmen und das Kind per Token wiederfinden, oder vorher `ViewWatch::destroyed()`/`left_parent()` fragen.

- [x] 11. [./libngui/libngui/look/haiku/haiku_control_look_menu.cpp:250] {Low} {Confidence: medium} {Runtime defect} {robustness} **Die Trennlinien-Schleife des Menüfeldes ist durch die Schriftgröße nicht begrenzt**
  - `spacing = round(compose_spacing(button_pop_up_indicator_width) / 11)` (`:220-223`), mit `compose_spacing(−1003) = ceil(font_size(plain) · 0,85)` (`./libngui/libngui/look/haiku/haiku_control_look.cpp:76-79`, `:90-95`). Die Schleife `for (int i = 0; float(i) < spacing; i++)` zeichnet `spacing` Linien, jede ein Eintrag in der Display-List (`./libngui/libngui/compat/compat_view.cpp:259-267`).
    - Violated contract/invariant: Projektregel, dass eine berechnete Zahl nicht bestimmt, wie lange der Fensterthread zeichnet. Angewendet in `./libngui/libngui/widgets/slider.cpp:486-494` und im 2^24-Wächter der Splitter (Befund 95 von 2026-12-19T20-52-47).
    - Feasible path: `FontTextSystem::create(…, +inf)` wird angenommen (`./libngui/libngui/text/font_text_system.cpp:167` prüft nur `!(size > 0)`; `Font::set_size` lehnt unendlich ab, `./libngui/libngui/text/font.cpp:146-147`). `MenuFieldBar::draw` (`./libngui/libngui/widgets/menu_field_bar.cpp:97`) → `./libngui/libngui/look/private/ported_look.hpp:234-241` → `./libngui/libngui/look/haiku/haiku_control_look_menu.cpp:107-112` → `:210` → `:250`.
    - Triggering condition & premises: Nur ein Randfall: eine Rollen-Schriftgröße um 1e8 oder größer, oder unendlich. Ab etwa 2,8e10 läuft `i++` nach INT_MAX Iterationen über (UB); bei `+inf` endet die Schleife nie. Flat ist nicht betroffen, weil seine Konstante 11 die Schleife begrenzt. Unverändert aus Haikus Original.
    - Evidence status: static argument
    - Impact: hang oder `std::bad_alloc` auf dem Fensterthread, ab INT_MAX Iterationen undefined behavior
  - Fix strategy: `spacing` im Look auf die Breite des Indikators begrenzen (höchstens eine Linie je Pixel). Getrennt davon `FontTextSystem::create` nicht endliche Größen ablehnen lassen.

- [x] 12. [./libngui/libngui/look/haiku/haiku_control_look_slider.cpp:47] {Low} {Confidence: high} {Runtime defect} {undefined behavior} **Die Hash-Marks der Looks nehmen jede Anzahl eines direkten Aufrufers**
  - `begin_line_array(hash_mark_count * 2)` (`:47`, `:81`) läuft ab 2^30 als `std::int32_t` über. Unabhängig davon fügen die Schleifen `2 · count` Linien an (`./libngui/libngui/compat/compat_view.cpp:282-288`). Be ist gleich (`./libngui/libngui/look/be/be_control_look_slider.cpp:53`, `:84`).
    - Violated contract/invariant: `./docs/adr/138-failure-contract.md:39-40` („a count is clamped to its maximum“). `./libngui/libngui/look/control_look.hpp:883-897` nennt für `count` keinen Wertebereich. Nur das Widget begrenzt (`./libngui/libngui/widgets/slider.cpp:486-494`).
    - Feasible path: Eigene View ruft `look::create_haiku_look()->draw_slider_hash_marks(ctx, r, base, INT32_MAX, …)` → `./libngui/libngui/look/private/ported_look.hpp:425-434` → `./libngui/libngui/look/haiku/haiku_control_look_slider.cpp:506-549` → `:47`.
    - Triggering condition & premises: Nur ein direkter Aufruf der öffentlichen Look-API mit großer Anzahl. Im Bericht 2026-12-19T20-52-47 als „Seen, not changed“ geführt, am heutigen Stand unverändert bestätigt.
    - Evidence status: static argument
    - Impact: undefined behavior (signed overflow), danach hang oder `std::bad_alloc`
  - Fix strategy: `count` in den Looks von Haiku und Be auf die Pixel entlang `rect` begrenzen, wie das Widget, oder eine Vorbedingung in `control_look.hpp` festlegen und mit Assert und Ignorieren prüfen.

- [x] 13. [./libngui/libngui/look/flat/private/flat_control_look.hpp:47] {Low} {Confidence: high} {Convention deviation} {maintainability} **Flats Abweichung bei der Slider-Füllung hat ihren `NewGUI:`-Vermerk verloren**
  - `7d9304be` entfernte Flats zweifarbiges `draw_slider_bar` samt dem einzigen Vermerk („NewGUI: each side in its own fill color, as HaikuControlLook does; Haiku's flat look swaps them“). Der Dateikopf `./libngui/libngui/look/flat/flat_control_look.cpp:13`, `:18-19` behauptet weiterhin, jede Änderung sei im Code markiert.
    - Rule: `./docs/adr/012-marked-deviations.md`: Jede Abweichung in einem 1:1-Port wird im Code mit `NewGUI:` markiert. Dieselbe Abweichung ist das Ausgangsbeispiel der ADR.
    - Deviation: `./libngui/libngui/look/flat/private/flat_control_look.hpp:40-47` (using-Deklaration ohne Vermerk). Haikus `FlatControlLook.cpp` hat weiterhin ein eigenes `DrawSliderBar` mit vertauschten Farben; wer Flat neu abgleicht, findet keinen Hinweis.
    - Evidence status: static argument
    - Impact: maintainability. Heute korrekt; die Snapshots `./libngui/tests/snapshots/flat/*/TextSkiaTest_Slider*` sichern das Verhalten.
  - Fix strategy: An der using-Deklaration einen `NewGUI:`-Vermerk anbringen und den Punkt im Dateikopf darauf verweisen lassen.

- [x] 14. [./libngui/libngui/look/haiku/private/haiku_control_look.hpp:349] {Low} {Confidence: medium} {Convention deviation} {maintainability} **Die neuen virtuellen Hooks und die entfernten Flat-Überschreibungen sind nicht als Abweichung markiert**
  - `c92a4a0c` machte Haikus nicht virtuelle `_DrawButtonBackground` und `_DrawMenuFieldBackgroundOutside` zu virtuellen Hooks (`:349-352`, `:376-377`). Außerdem entfernte der Commit fünf Überschreibungen, die Haikus `FlatControlLook.h` deklariert; `1a8b9988` ersetzte Rümpfe durch Weiterleitungen. Keine dieser Stellen trägt `NewGUI:`, und die Änderungslisten der Dateiköpfe nennen sie nicht. Die Korrektheit hängt nun daran, dass beide Helfer virtuell bleiben: Ohne `virtual` zeichnen Flats übernommene Überladungen Haikus Menüfeld und Pop-up-Button (Radius 0 statt 3).
    - Rule: `./docs/adr/012-marked-deviations.md`
    - Deviation: `./libngui/libngui/look/haiku/private/haiku_control_look.hpp:346-352`, `:376-377`; `./libngui/libngui/look/flat/private/flat_control_look.hpp:40-47`; `./libngui/libngui/compat/private/control_look.hpp:41-43`
    - Evidence status: static argument. `./libngui/tests/look/flat/flat_look_variants_test.cpp:623` `TheFlatRadiusGivenDrawsAsTheFlatDefault` schlägt laut Commit ohne die Hooks fehl.
    - Impact: maintainability
  - Fix strategy: Den Hook-Kommentar und den Block der using-Deklarationen mit `NewGUI:` einleiten und je Dateikopf einen Punkt in der Änderungsliste ergänzen.

- [x] 15. [./libngui/libngui/widgets/channel_slider.cpp:259] {Low} {Confidence: high} {Maintainability risk} {maintainability} **Die Regel „Tasten und Knöpfe des laufenden Ereignisses“ existiert nach `24b3e7fc` in fünf Formen**
  - `24b3e7fc` führte `details::current_modifiers()`/`current_mouse_buttons()` ein (`./libngui/libngui/private/current_event.hpp:23-38`). Vier Stellen rechnen die Knöpfe weiterhin selbst über `window()->current_message()`.
    - Locations: `./libngui/libngui/widgets/channel_slider.cpp:259-260`, `./libngui/libngui/widgets/abstract_spinner_parts.cpp:215-216` und `:357-358`, `./libngui/libngui/widgets/text_view_mouse.cpp:89-90`
    - Mechanism: Eine künftige Änderung der Regel, etwa eines Vorgabewertes `absent` wie bei TabView, ScrollBar und MenuBar, erreicht diese Kopien nicht. `text_view_mouse.cpp:88` benutzt den Helfer für die Tasten, aber nicht für die Knöpfe derselben Nachricht.
    - Evidence status: static argument (grep nach `current_message()` außerhalb von `window*`/`looper`)
    - Impact: maintainability
  - Fix strategy: Die vier Stellen auf `details::current_mouse_buttons()` umstellen.

### ❔ Open questions

- [x] 16. [./libngui/libngui/window.cpp:141] {Potential: Low} {Confidence: low} {Open question} {undefined behavior} **Wertebereich von `PlatformWindow::scale()`**
  - Bei der Erzeugung wird der Maßstab ungeprüft übernommen (`./libngui/libngui/window.cpp:141`, `./libngui/libngui/window_popup.cpp:220`). Aus Nachrichten wird er mit `> 0 ? : 1` bereinigt (`./libngui/libngui/window_popup.cpp:328`, `./libngui/libngui/window_frame.cpp:476`).
    - Missing premise: Ob die Erweiterungsschnittstelle 0, NaN oder unendlich liefern darf. `./libngui/libngui/platform/extension/platform.hpp:271-277` nennt keinen Bereich.
    - Missing evidence: ein festgelegter Bereich im Vertrag der Erweiterung, oder dieselbe Prüfung (`> 0` und endlich) an beiden Erzeugungsstellen.
    - Potential impact if confirmed: NaN erreicht `present()` (`./libngui/libngui/private/window_internal.hpp:155-158`), wo `std::clamp(NaN, …)` NaN liefert und `static_cast<std::int32_t>` undefiniert ist. Die Backends lehnen nicht positive Maßstäbe ab, sodass das Fenster nie gezeichnet wird.
  - Fix strategy: Eine Regel festlegen und an allen vier Stellen gleich anwenden.

- [x] 17. [./libngui/libngui/window_frame.cpp:279] {Potential: Low} {Confidence: low} {Open question} {correctness} **Beim Austausch des Decorators geht dessen Zustand verloren**
  - **Decided (2026-12-22, `fix/open-questions-2026-12-21`):** the tab keeps its place when the look changes, as far as the new frame has room; a pressed button does not go along. Test `WindowFramesTest.TheTabStaysWhereItIsWhenTheLookChanges`.
  - `look_changed()` ersetzt den Decorator, ohne Tab-Position, gedrückten Knopf und Hover-Zustand zu übernehmen. Ein verschobener oder über `set_decorator_settings("tab location")` gesetzter Tab springt zurück, und ein beim Look-Wechsel gehaltener Rahmenknopf wirkt beim Loslassen nicht mehr (`:730-731`). Vor und nach `f75357a1` gleich.
    - Missing premise: Ob die Tab-Position, die `./libngui/libngui/look/window_frames.test.cpp:966-967` „a saved decorator setting“ nennt, einen Look-Wechsel überdauern muss.
    - Missing evidence: Haikus Verhalten in `Window::ReloadDecor()` oder eine Entscheidung des Maintainers.
    - Potential impact if confirmed: Die Tab-Position des Benutzers geht still verloren.
  - Fix strategy: Nach der Entscheidung die Einstellungen des alten Decorators in den neuen übertragen oder das Verhalten dokumentieren.

- [x] 18. [./libngui/libngui/window.cpp:105] {Potential: Low} {Confidence: low} {Open question} {error handling} **Der Konstruktor meldet das Fenster an, bevor Allokationen werfen können**
  - **Decided (2026-12-22, `fix/open-questions-2026-12-21`):** allocation failure ends the program (ADR-151). No code change.
  - Das Fenster steht ab `:105-108` in der Registratur und setzt dort später `platform_window`. Wirft danach ein `std::make_unique` (`:112`, `:160-170`) oder `frame_changed()` (`:151`), läuft `~Window` nicht, und der Eintrag zeigt auf zerstörten Speicher. `send_behind()` eines anderen Fensters (`./libngui/libngui/window_registry.cpp:86-104`) würde ihn dereferenzieren.
    - Missing premise: Ob ein Allokationsfehler in Konstruktoren der Bibliothek zum Fehlervertrag gehört (`./CONVENTIONS.md` „No exception crosses the API“, ADR-138).
    - Missing evidence: ein Entscheidungsdokument.
    - Potential impact if confirmed: Use-after-free nach Speichermangel.
  - Fix strategy: Die Anmeldung an das Ende des Konstruktors legen oder sie an ein RAII-Objekt binden, das sie bei einer Exception zurücknimmt.

- [x] 19. [./libngui/libngui/look/be/be_control_look_tab.cpp:308] {Potential: Low} {Confidence: low} {Open question} {undefined behavior} **`selected - 1` mit einem Index außerhalb des dokumentierten Bereichs**
  - `index != selected - 1` läuft für `selected = INT32_MIN` über.
    - Missing premise: Ob `look::ControlLook::draw_inactive_tab` Werte außerhalb von „-1 for none“ (`./libngui/libngui/look/control_look.hpp:930`) dulden muss. `TabView` übergibt nur −1 oder ≥ 0 (`./libngui/libngui/widgets/tab_view.cpp:367`).
    - Missing evidence: ein festgelegter Wertebereich nach ADR-138 (Assert und Ignorieren oder Begrenzen).
    - Potential impact if confirmed: undefined behavior bei einem direkten Aufruf. Der Ausdruck stammt aus Haikus Original.
  - Fix strategy: Den Bereich festlegen und am Eingang prüfen.

- [x] 20. [./libngui/libngui/private/view_private.hpp:161] {Potential: Low} {Confidence: low} {Open question} {correctness} **Wiederhinzugefügte Views in den Token-Durchläufen**
  - **Decided (2026-12-22, `fix/open-questions-2026-12-21`):** a view that was taken out and added again before its turn is visited; ADR-150 says so. Test `ViewHookTest.AViewTakenOutAndAddedAgainIsStillVisited`.
  - Eine View, die ein Hook vor ihrem Zug entfernt und wieder einhängt, behält ihr Token und wird besucht (`./libngui/libngui/private/view_private.hpp:161-177`, `./libngui/libngui/window.cpp:446-481`). Das war vor `9cde5d4a` ebenso.
    - Missing premise: Ob ADR-150 („a removed one gets no further hook of that walk … a view added during the walk is not visited“) für eine View gilt, die entfernt und wieder hinzugefügt wurde.
    - Missing evidence: eine Festlegung des Maintainers und ein Test.
    - Potential impact if confirmed: ein zusätzlicher Hook-Aufruf an einer View, die im Baum steht.
  - Fix strategy: Den Fall in ADR-150 festlegen und mit einem Test sichern.
  - Hinweis außerhalb des Scope: Handler-Tokens sind ein `int32`-Zähler (`./libngui/libngui/handler.cpp:33-35`). „Never gives out twice“ gilt nur bis 2^31 Handler; siehe die offene Frage 103 von 2026-12-19T20-52-47.

## 6. Systemic patterns

1. **Ein Aufruf erreicht einen Tree- oder Event-Hook nur indirekt, und danach wird ein Zeiger ohne Wächter benutzt.** 7 Stellen: `./libngui/libngui/view_drawing.cpp:412-417`, `./libngui/libngui/view_layout.cpp:361-363`, `./libngui/libngui/view.cpp:234-235` mit `./libngui/libngui/layout/layout.cpp:333-338`, `./libngui/libngui/window_mouse.cpp:475`, `./libngui/libngui/window.cpp:634-641`, `./libngui/libngui/window_surface.cpp:560-599`, `./libngui/libngui/window_drag.cpp:253-254` (Zustand statt Zeiger). Gezählt wurden die Aufrufstellen in den Dateien des Scope, deren Aufrufkette `layout_invalidated`, `do_layout`, `draw` oder einen Event-Hook erreicht und die danach `this`, einen gespeicherten Zeiger oder Zustand benutzen. Die direkten Hook-Aufrufe sind durchgehend gesichert. Bestätigte Befunde: 1–6 und 9.
2. **„Noch da“ wird nach Hooks per Adresse entschieden, gegen ADR-150 („Identity is the token“).** Etwa 7 Stellen: `./libngui/libngui/view.cpp:223`, `./libngui/libngui/window_mouse.cpp:427`, `:461` (`is_surface_root`), `./libngui/libngui/window_popup.cpp:117` (`popup_of`), `./libngui/libngui/window_mouse.cpp:301`, `:319` (`skip` von `to_listeners`), `./libngui/libngui/window_keyboard.cpp:83`, `:106` (Menü-IDs als Adressen). Gezählt beim Lesen der Dateien des Scope. Bestätigt ist nur Befund 10; an den übrigen Stellen trifft eine Verwechslung lebende Objekte, ohne dass UB nachgewiesen ist.
3. **Öffentliche Einstiegspunkte der Looks nehmen ungebundene ganze Zahlen, und nur die Widgets begrenzen sie.** 4 Stellen: `./libngui/libngui/look/haiku/haiku_control_look_menu.cpp:250`, `./libngui/libngui/look/haiku/haiku_control_look_slider.cpp:47`/`:81`, `./libngui/libngui/look/be/be_control_look_slider.cpp:53`/`:84`, `./libngui/libngui/look/be/be_control_look_tab.cpp:308`. Gezählt per grep nach `for (int|std::int32_t i` und nach Index-Arithmetik in `./libngui/libngui/look/{haiku,be,flat}/*.cpp`, ohne die Decorators und ohne Schleifen mit konstanter Grenze. Befunde 11, 12 und offene Frage 19.
4. **Step-2-Änderungen an Ports ohne `NewGUI:`-Vermerk.** 4 Stellen: die beiden Hooks und der Block der using-Deklarationen (Befund 14) sowie die verlorene Markierung der Slider-Füllung (Befund 13). Gezählt aus den Diffs von `c92a4a0c`, `7d9304be` und `1a8b9988`. Verwandt: Flat verdeckt weiterhin etwa 10 nicht virtuelle Haiku-Helfer (`./libngui/libngui/look/flat/private/flat_control_look.hpp:210-264`), von denen 2 zu Hooks wurden. Jede künftige Entfernung einer Flat-Überschreibung verlangt dieselbe Prüfung wie `c92a4a0c`.
5. **Kopien einer Regel, die nach einer Step-2-Reduktion stehen blieben.** 2 Regeln: die Knöpfe des laufenden Ereignisses an 4 Stellen (Befund 15, per grep nach `current_message()`), und der Splitter in Flat als dritte Fast-Kopie von `draw_dotted_splitter` (`./libngui/libngui/look/flat/flat_control_look_tab.cpp:246-368`). Die Kopie in Flat weicht in Tönung, Muster und `float`-Mitte ab und ist zu Haikus Flat treu; sie ist kein Defekt.
