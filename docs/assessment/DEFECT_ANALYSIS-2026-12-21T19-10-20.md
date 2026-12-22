# Code & Defect Analysis: NewGUI / libngui – T4 TextView, T5 Menu, T6 Listen

1. Identification of the codebase
   - **Repository:** `https://github.com/dirkjink/NewGUI.git` (origin)
   - **Commit (full object ID, SHA-1 object format):** `34cd8344869a81cb5f0546963c3af7533999fc49`
   - **Reference (branch/tag):** `refs/heads/main`, kein Tag am Commit
   - **Working tree:** Im Scope sauber (`git diff --quiet HEAD -- libngui` ohne Abweichung, keine unversionierten Dateien unter `./libngui/`). Unversioniert außerhalb des Scope: die Eingabe `./large-file-refactoring-plan.md` (SHA-256 `fc54522e8c30f3f530e03f598d20f723d775ed534d2e95595e17bff734dfda64`), `./docs/showcase-agent-prompt.md` und der während dieser Prüfung von einer parallelen Sitzung angelegte Bericht `./docs/assessment/DEFECT_ANALYSIS-2026-12-21T19-00-10.md` (T7–T9). Ein archivierter Snapshot einschließlich der unversionierten Dateien fehlt. Der Gesamtzustand des Arbeitsbaums ist deshalb nicht rekonstruierbar. Der analysierte Code ist es über den Commit.
2. Scope of the analysis
   - **Included:** die Dateien der Themen T4, T5 und T6 aus `./large-file-refactoring-plan.md:246-310`, so wie sie nach Abschluss dieser Themen am Commit vorliegen (Step 1 und die Step-2-Commits `37e20f95`, `8462eef3`, `24b3e7fc`):
     - T4: `./libngui/libngui/widgets/text_view{,_editing,_keys,_mouse,_settings,_navigation,_run_array,_accessibility}.cpp`, `./libngui/libngui/widgets/text_view.hpp`, `./libngui/libngui/widgets/private/text_undo_buffer.hpp`, `./libngui/libngui/widgets/private/text_view_internal.hpp`
     - T5: `./libngui/libngui/widgets/menu{,_frame,_layout}.cpp`, `./libngui/libngui/widgets/menu.hpp`, `./libngui/libngui/widgets/private/menu_private.hpp`, dazu die Hook-Überschreibungen aus `8462eef3`: `./libngui/libngui/widgets/menu_bar.{cpp,hpp}`, `./libngui/libngui/widgets/menu_field_bar.cpp`, `./libngui/libngui/widgets/private/menu_field_bar.hpp`
     - T6: `./libngui/libngui/widgets/column_list_view{,_tree,_layout,_accessibility,_views}.cpp`, `./libngui/libngui/widgets/column_list_view.hpp`, `./libngui/libngui/widgets/private/column_list_view_private.hpp`, `./libngui/libngui/widgets/list_view{,_selection,_scripting}.cpp`, `./libngui/libngui/widgets/list_view.hpp`, `./libngui/libngui/private/current_event.hpp`
     - Gezielt entlang der Pfade: `./libngui/libngui/widgets/menu_item.cpp`, `./libngui/libngui/widgets/menu_tracker.cpp`, `./libngui/libngui/widgets/pop_up_menu.{cpp,hpp}`, `./libngui/libngui/widgets/outline_list_view.cpp`, `./libngui/libngui/widgets/abstract_spinner_parts.cpp`, `./libngui/libngui/view{,_layout,_geometry}.cpp`, `./libngui/libngui/view.hpp`, `./libngui/libngui/private/scripting_support.hpp`, `./libngui/libngui/private/screen_frame.hpp`, `./libngui/libngui/remote/details/hey.cpp`
   - **Excluded:** übrige Bibliothek, Programme, Benchmarks, plattformspezifische Backends, generierte und fremde Quellen in `./build/`, `./vcpkg-ports/`. `./libngui/libngui/widgets/text_style_buffer.cpp` und `./libngui/libngui/widgets/outline_list_view.hpp` wurden nicht gelesen.
   - **Test-scope variant:** (b) – `./libngui/tests/`, `./libngui/libngui/**/*.test.cpp` und `./libngui/libngui/**/*.fuzz.cpp` ausschließlich als Abdeckungsnachweis. Keine Bewertung der Testqualität.
3. Analysis environment & tools
   - **Target environment:** x86_64-linux-gnu, LP64, glibc 2.39-0ubuntu8.13, GCC 13.3.0 (Ubuntu 13.3.0-6ubuntu2~24.04.2), libstdc++ 13 (`__GLIBCXX__=20240904`, `_GLIBCXX_USE_CXX11_ABI=1`), `-std=c++23`, `__cpp_lib_expected=202211L`, `__cpp_range_based_for=201603L` (P2718 nicht umgesetzt).
   - **Build system:** CMake 4.5.1, Ninja 1.11.1, vcpkg (Baseline `277978ad2eddc3b05ecf288dcd33071968cd2f79` aus `./vcpkg-configuration.json`, Triplet x64-linux).
   - **Analyzed build configuration:** Preset `ci`, statisch, `Release`, `-O3 -DNDEBUG -fPIC -fvisibility=hidden -fvisibility-inlines-hidden`, Warnungen `-Wall -Wextra -Wpedantic -Wconversion -Wdate-time -Werror`. Exceptions und RTTI aktiv, kein LTO, kein Fast-Math, `-fwrapv` oder `-fno-strict-aliasing`, keine Sanitizer, weder `_GLIBCXX_ASSERTIONS` noch `_GLIBCXX_DEBUG`. Die Ubuntu-Specs setzen `_FORTIFY_SOURCE=3`. Quelle: `./build/ci/compile_commands.json` (Eintrag für `menu.cpp`) und `./build/ci/CMakeCache.txt`. Assertions entfallen in dieser Konfiguration.
   - **Analysis tools used:** statische Quellprüfung, Git 2.43, grep/awk für Zählungen. Lektüre in drei parallelen Teilprüfungen (je Thema eine), jeder Kandidat danach am Quelltext nachgeprüft (siehe Abschnitt 2). Kein Build, kein Testlauf. Ein CI-Lauf für den Commit ist nicht belegt (`gh run list --commit …` ohne Ergebnis).
4. Placement & Output
   - **Working directory (workdir):** `/home/dirk/IdeaProjects/NewGUI` (absoluter Bezugspunkt)
   - **Report output path:** `./docs/assessment/DEFECT_ANALYSIS-2026-12-21T19-10-20.md` (Europe/Berlin)
   - **Scope root (relative to the workdir):** `./libngui/libngui/`, eingeschränkt auf die oben genannten Dateien
   - **Path convention for finding locations:** `./<Pfad ab workdir>:<Zeile>`, Zeilen am Commit, ab 1

## 1. Executive summary

Die drei Themen sind am Commit vollständig umgesetzt: Die Dateien sind aufgeteilt, und die drei Step-2-Commits sind eingespielt. Für zwei davon (`8462eef3` Menu-Hooks, `24b3e7fc` Modifier-Helper) bestätigt die Prüfung „keine Verhaltensänderung“. Der dritte, `37e20f95` (`replace_range()`), führt eine Regression ein: Nach dem Tippen, Löschen und Einfügen setzt er den Caret nach der angeforderten Länge statt nach dem, was die überschreibbaren Hooks `insert_text()`/`delete_text()` tatsächlich getan haben. Laut Vertrag dürfen diese Hooks den Text ändern. Mit einer solchen Überschreibung landet der Caret mitten in einem UTF-8-Zeichen oder hinter dem Textende, und die nächste Eingabe erzeugt ungültiges UTF-8 (Nr. 1).

Die zweite Gruppe sind Use-after-free-Pfade, die schon vor den Refactorings bestanden:
- TextView arbeitet nach `invalidate_layout()` und nach Größenänderungen des Containers weiter, obwohl die dabei laufenden Hooks die View zerstören dürfen (Nr. 3, 4, 5).
- MenuBar zerstört ein an „»“ verliehenes Untermenü, das gerade mit `PopUpMenu::go()` offen ist (Nr. 2).

Dazu kommen funktionale Fehler:
- dauerhaft deaktivierte Untermenüs nach einer deaktivierten, zu schmalen Leiste (Nr. 6)
- Menüplatzierung, die einen Bildschirmursprung bei 0 annimmt (Nr. 7)
- eine Off-by-one-Prüfung im Scripting von ListView, die jeden Bereich bis zum letzten Element ablehnt (Nr. 8)

Die Befunde beruhen auf statischen Ausführungsskizzen. Eine dynamische Bestätigung steht aus und braucht deine Freigabe (Phase 3).

**Testurteil, Variante b.** Für keinen der Auslösepfade wurde ein Test gefunden. Die nächstliegenden Tests prüfen jeweils die Basisklasse ohne Hook-Überschreibung, einen einzigen Bildschirm im Ursprung oder Bereiche, die das Listenende nicht erreichen. Die Testqualität wurde nicht bewertet.

| Nr. | Nächstliegender Test und geprüfter Sollwert | Lücke (no test found within the searched scope) |
|---|---|---|
| 1, 9 | `./libngui/tests/api/text_view_test.cpp:1114` APasteOverASelectionLaysTheTextOutOnce („Hello there“, Auswahl 11/11, ein Layout), `:1152` EnterWithAutoindentLaysTheTextOutOnce, `./libngui/tests/api/text_view_undo_test.cpp:777` AHookMayReplaceTheTextWhileAnInputMethodComposes (Klasse `Replacing` `:711`, getippter Text am Caret; leere Auswahl, `delete_text` läuft nicht) | Überschreibung von `insert_text`, die die Länge ändert; `delete_text`-Hook bei Backspace, Delete, Tippen über Auswahl oder Paste; Undo danach |
| 2, 6 | `./libngui/tests/api/menu_tracking_test.cpp:822` AMenuInTheOverflowOpensThere (Tracking der Leiste, Item selbst aus- und eingeschaltet), `./libngui/libngui/widgets/menu_field.test.cpp:520` GoOnTheFieldsMenuStaysInThatMenu (go() mit Supermenü, MenuFieldBar läuft nie über) | go() auf ein an „»“ verliehenes Untermenü, Relayout währenddessen; Leiste deaktiviert, während Items überlaufen |
| 3 | `./libngui/tests/api/view_hook_test.cpp:1363` AViewMayEndItselfWhenItsLayoutIsInvalidated (nur `View::invalidate_layout` selbst) | TextView-Setter mit einem solchen Hook |
| 4 | `./libngui/tests/api/text_view_test.cpp:462` AResizableTextFitsItsContainer (nur Geometrie), `./libngui/tests/api/view_hook_test.cpp:1156` AViewMayEndItselfInAFrameHook | `make_resizable` mit einem Frame-Hook, der zerstört |
| 5 | `./libngui/tests/api/text_view_window.hpp:165` (Hilfsfunktion für bestätigte Eingabe), `./libngui/tests/api/spinner_test.cpp:482` (nur unbestätigte Komposition) | bestätigte Eingabe an eine View, deren `key_down` sie beendet |
| 7 | `./libngui/tests/api/menu_tracking_test.cpp:334` PopUpMenusAreMovedOntoTheScreen, `:375` SubmenusMoveWhereTheyFit (ein Bildschirm bei 0,0) | Display mit Ursprung ≠ 0 |
| 8 | `./libngui/tests/api/scripting_properties_test.cpp:520–546` (Bereich (0,2) bei 4 Items, Sollwert {0,1,2} bei vorher gewähltem Item 2; INT32_MAX → out_of_range) | Bereich bis `count-1`, `reverse_range_specifier` |
| 10 | `./libngui/tests/api/text_view_test.cpp:1085` UndoingACutLaysTheTextOutOnce (Basisklasse) | Undo mit längenändernder `insert_text`-Überschreibung |
| 11 | `./libngui/tests/api/column_list_view_test.cpp:146` RowsSortByTheSortColumns (eingebaute Spalten, absteigend) | `compare_fields` mit `INT_MIN` |
| 12–15 | `./libngui/tests/api/column_list_view_input_test.cpp:625` AColumnMayRemoveTheRowPressedOn (nur Entfernen) | Listenänderung während eines gehaltenen Drucks, Einklappen während des Drucks, Entfernen des Anker-Items am Ende, Hook während `take_subtree` |

Suchumfang: `./libngui/tests/**/*.{cpp,hpp}` und `./libngui/libngui/**/*.{test,fuzz}.cpp`, nach den genannten Testnamen, nach Überschreibungen von `insert_text(`/`delete_text(`/`layout_invalidated(`/`frame_resized(`/`compare_fields(` sowie nach `go(`, `"be:confirmed"`, `reverse_range_specifier` und `add_specifier(`. Die Fuzzer `./libngui/libngui/widgets/{text_style,list_view,column_list_view,outline_list_view,menu_bar}.fuzz.cpp` verwenden Basisklassen und prüfen weder Auswahl- noch Caret-Invarianten.

## 2. Scope & methodology

**Vorgehen.** Zuerst ein Recon: Stand der Themen am Commit (`git log ab05326f..HEAD -- libngui/libngui/widgets/`), Build-Konfiguration und frühere Berichte. In `./docs/assessment/DEFECT_ANALYSIS-2026-12-19T23-26-45.md` waren die Widget-Dateien nur „skimmed“ oder gezielt gelesen; Befunde von dort wurden nicht übernommen. Danach je Thema eine vollständige Lektüre aller Scope-Dateien entlang der Heuristik aus Phase 2, mit Augenmerk auf den drei verhaltensändernden Step-2-Commits.

Jeder gemeldete Kandidat wurde danach am Quelltext nachgeprüft: Vertragsstelle, Pfad mit Zeilen und Vorher-Stand per `git show`. Kandidaten ohne belegbaren Pfad wurden gestrichen oder sind unten als offene Fragen geführt. Die Review-Tiefe in Abschnitt 4 nennt die erreichte Lesetiefe. Bei der Nachprüfung wurden die belegenden Stellen jedes Befunds selbst gelesen.

**Erkannter Stack.**
- **Threads:** Ein Fenster läuft in einem Thread, alle Pfade unten laufen auf dem Fensterthread. Es gibt keine Datenrennen-Befunde.
- **Fehlermodell:** gemischt, `std::expected<…, Error>` an der API, Hooks ohne Rückgabe, Assertions entfallen mit `NDEBUG`.
- **Besitz:** Views besitzen ihre Kinder, Menüs ihre Items, Items ihre Untermenüs. Eine gezeigte Menüinstanz gehört ihrem Popup. Hooks sind virtuell, und ADR-150 (`./libngui/libngui/view.hpp:247-258`) erlaubt Baum-, Geometrie- und Event-Hooks ausdrücklich, Views zu zerstören, die eigene eingeschlossen. Das ist der Maßstab für Nr. 3–5.
- **I/O:** Scripting-Nachrichten (`hey`, Remote) und Zwischenablage, sonst keines.

**Statische und dynamische Analyse.**

| Werkzeug | Konfiguriert | Ausgeführt / Ergebnis |
|---|---|---|
| Compiler-Warnungen mit `-Werror` | ja (`./build/ci/compile_commands.json`) | Der lokale Build `build/ci` existiert. Seine Zuordnung zum Commit ist nicht belegt. |
| clang-tidy | ja (`./.clang-tidy`, Preset `tidy`) | Für diesen Commit kein Ergebnis zugeordnet. |
| ASan/UBSan | Preset `asan` | `./build/asan/Testing/Temporary/LastTest.log`: Start 18:30, 1.570 „Test Passed“, 0 „Test Failed“. Der Lauf liegt vor dem Commit-Zeitpunkt 18:50:09. Er deckt die Pfade unten nicht ab, weil kein Test sie ausführt. |
| ctest `ci` | ja | `./build/ci/Testing/Temporary/LastTest.log`: Start 18:50, 1.574 „Test Passed“, 0 „Test Failed“. Die Zuordnung zum Commit ist zeitlich nicht eindeutig. |
| Fuzzing | Workflow `fuzz.yml`, Fuzzer im Scope (siehe oben) | Kein zuordenbarer Lauf. Die Fuzzer verwenden keine Hook-Überschreibungen. |
| TSan/MSan | nicht belegt | – |

**Lokale Verifikation:** keine. Phase 3 (Reproduktionen unter ASan außerhalb des workdir) braucht deine Freigabe.

**Grenzen:**
- Nur Linux/GCC.
- Windows-, macOS- und Shared-Builds wurden nicht betrachtet.
- `text_style_buffer.cpp` wurde nicht gelesen.
- `outline_list_view.cpp` nur gezielt.
- Ausnutzbarkeit war kein Prüfgegenstand.

## 3. Statistics

| Befundtyp | Critical | High | Medium | Low | Summe |
|---|---:|---:|---:|---:|---:|
| Runtime defect | 0 | 4 | 9 | 2 | 15 |
| Build/link defect | 0 | 0 | 0 | 0 | 0 |
| Coverage gap (als Testurteil in Abschnitt 1) | 0 | 0 | 0 | 0 | 0 |
| Maintainability risk | 0 | 0 | 0 | 0 | 0 |
| Convention deviation | 0 | 0 | 0 | 0 | 0 |
| **Summe** | 0 | 4 | 9 | 2 | 15 |

- **Offene Fragen:** 7 (nicht in der Statistik)
- **Systemische Muster:** 3
- **Step-2-Commits:**
  - `37e20f95`: eine Regression (Nr. 1)
  - `8462eef3`: keine Verhaltensänderung gefunden
  - `24b3e7fc`: keine Verhaltensänderung gefunden, alle neun ersetzten Stellen gegen `./libngui/libngui/private/current_event.hpp:21-38` geprüft

Zur Einordnung: Der parallel entstandene Bericht `./docs/assessment/DEFECT_ANALYSIS-2026-12-21T19-00-10.md` stuft den gleichartigen Zugriff nach `invalidate_layout()` in `./libngui/libngui/widgets/scroll_bar.cpp:900` als Critical ein. Hier steht High, weil der Auslöser ein zerstörender Layout- oder Frame-Hook ist, also kein Normalbetrieb. Für eine einheitliche Priorisierung sollte eine der beiden Stufen für beide Berichte gelten.

## 4. File-ranking table

| Datei | Zeilen | Wert | Begründung | Tiefe |
|---|---:|---:|---|---|
| `./libngui/libngui/widgets/text_view.cpp` | 1.098 | 5 | `replace_range()`, Hooks, `refresh`, Setter nach `invalidate_layout` (Nr. 1, 3) | full |
| `./libngui/libngui/widgets/text_view_editing.cpp` | 817 | 5 | Eingabemethode, Paste, Drop, `insert_styled` (Nr. 1, 5, 9, 10) | full |
| `./libngui/libngui/widgets/menu_bar.cpp` | 408 | 5 | Überlauf „»“, Verleihen und Zurückgeben der Untermenüs, fünf Hook-Überschreibungen (Nr. 2, 6) | full |
| `./libngui/libngui/widgets/column_list_view_tree.cpp` | 737 | 5 | Cache sichtbarer Zeilen, Auswahl, Sortiervergleich (Nr. 11, 15) | full |
| `./libngui/libngui/widgets/column_list_view_views.cpp` | 765 | 5 | Druckzustand, Spalten-Hooks, Zeichenschleife über den Cache (Nr. 15, OF 16) | full |
| `./libngui/libngui/widgets/list_view_selection.cpp` | 898 | 5 | Indexbuchführung, Sortierung, Tausch, Benachrichtigung | full |
| `./libngui/libngui/widgets/text_view_keys.cpp` | 827 | 4 | Aufrufer von `replace_range`, Tipp-Undo (Nr. 1, 9) | full |
| `./libngui/libngui/widgets/private/text_undo_buffer.hpp` | 373 | 4 | Wiederherstellungs-Offsets, Besitz (Nr. 9) | full |
| `./libngui/libngui/widgets/menu.cpp` | 908 | 4 | Item-API, Serial-Suche, Hook-Aufrufe | full |
| `./libngui/libngui/widgets/menu_frame.cpp` | 650 | 4 | Besitzwechsel bei show/hide, Platzierung, Scroller (Nr. 2, 7) | full |
| `./libngui/libngui/widgets/menu_item.cpp` | 713 | 4 | Destruktor gibt zurück, Aktivierung propagiert (Nr. 2, 6) | targeted (Pfade) |
| `./libngui/libngui/widgets/menu_tracker.cpp` | 1.107 | 4 | Stop/Alive-Protokoll, Überlaufindizes, Hooks (OF 18) | targeted (Pfade) |
| `./libngui/libngui/widgets/column_list_view.cpp` | 925 | 4 | Besitz von Zeilen und Spalten, `swap_rows`, `make_empty` | full |
| `./libngui/libngui/widgets/list_view.cpp` | 894 | 4 | Maus- und Tastenverfolgung, `remove_item(s)` mit Hooks (Nr. 13, 14) | full |
| `./libngui/libngui/widgets/list_view_scripting.cpp` | 288 | 4 | Spezifizierer aus fremden Nachrichten (Nr. 8) | full |
| `./libngui/libngui/widgets/outline_list_view.cpp` | 1.222 | 4 | Freund von ListView, ändert `list_` direkt (Nr. 12) | targeted (`take_subtree`, Sortierung) |
| `./libngui/libngui/widgets/text_view_settings.cpp` | 715 | 3 | Setter nach `invalidate_layout` (Nr. 3) | full |
| `./libngui/libngui/widgets/text_view_mouse.cpp` | 568 | 3 | `auto_resize` mit Frame-Hooks, Tracking (Nr. 4, OF 21) | full |
| `./libngui/libngui/widgets/text_view_accessibility.cpp` | 346 | 3 | Offset-Umrechnung begrenzt, Länge nach Anforderung (Nr. 9) | full |
| `./libngui/libngui/widgets/text_view_run_array.cpp` | 193 | 3 | Fremde Bytes, Grenzen eingehalten | full |
| `./libngui/libngui/widgets/text_view.hpp` | 1.027 | 3 | Hook-Verträge | full |
| `./libngui/libngui/widgets/menu_layout.cpp` | 448 | 3 | Layout-Arithmetik, UTF-8-Trigger, Aufruf von `items_laid_out` | full |
| `./libngui/libngui/widgets/menu.hpp` | 509 | 3 | Verträge, private Hooks | full |
| `./libngui/libngui/widgets/menu_bar.hpp` | 207 | 3 | Überlaufvertrag | full |
| `./libngui/libngui/widgets/column_list_view_accessibility.cpp` | 210 | 3 | Index-zu-Zeile-Abbildung, Aktionen | full |
| `./libngui/libngui/widgets/column_list_view_layout.cpp` | 450 | 3 | Spaltenbreiten, Scrollbalken, Neuaufbau des Caches | full |
| `./libngui/libngui/widgets/column_list_view.hpp` | 1.028 | 3 | Verträge (Hooks, Fokus sichtbar, Zeichenverbote) | full |
| `./libngui/libngui/widgets/list_view.hpp` | 542 | 3 | Verträge (`selection_changed`, `draw_item`) | full |
| `./libngui/libngui/widgets/pop_up_menu.cpp` | – | 3 | go() mit Supermenü (Eingang von Nr. 2) | targeted |
| `./libngui/libngui/widgets/text_view_navigation.cpp` | 246 | 2 | Begrenzte Grenzfunktionen | full |
| `./libngui/libngui/widgets/menu_field_bar.cpp` | 213 | 2 | `items_laid_out` ohne Wirkung, Key-Bar sichern und wiederherstellen | full |
| `./libngui/libngui/widgets/private/menu_private.hpp` | 125 | 2 | Deklarationen MenuFrame/MenuTracking | full |
| `./libngui/libngui/widgets/private/column_list_view_private.hpp` | 160 | 2 | Druckzustand, kleine Helfer | full |
| `./libngui/libngui/private/current_event.hpp` | 40 | 2 | Helfer aus `24b3e7fc`, gleichwertig zum alten Code | full |
| `./libngui/libngui/widgets/private/text_view_internal.hpp` | 68 | 1 | Konstanten, `put_on_clipboard` | full |
| `./libngui/libngui/widgets/private/menu_field_bar.hpp` | 65 | 1 | Deklarationen | full |
| `./libngui/libngui/widgets/private/text_style_buffer.hpp` | – | 2 | Schnittstelle; `.cpp` nicht gelesen | targeted |
| `./libngui/libngui/widgets/outline_list_view.hpp` | 411 | 2 | – | not reviewed |

## 5. Findings

**Addendum on the fix status (2026-12-22, PR #478, branch `fix/defect-analysis-2026-12-21`).** Every finding was checked against the code at `e1c9272f`. A ticked entry is fixed in the pull request; an entry without a tick is open. Fixed: 1 to 15 and the open question 22. The open questions 16 to 21 are not fixed: the wanted behavior has to be decided first.

**Second addendum (2026-12-22, branch `fix/open-questions-2026-12-21`).** The maintainer decided the open questions; each carries the decision and what was done. The questions 16 to 21 are all settled.

### 🔴 Critical

Keine.

### 🟠 High

- [x] 1. [./libngui/libngui/widgets/text_view.cpp:497] {High} {Confidence: high} {Runtime defect} {correctness}
  - Caret und Auswahl stehen nach einer Bearbeitung neben dem Text, mitten in einem Zeichen oder hinter seinem Ende → `replace_range()` setzt sie nach `from + text.size()` (`:499-501`, `behind_text`) bzw. `from` (`:497-498`). Was die überschreibbaren Hooks `delete_text()`/`insert_text()` getan haben, bleibt unbeachtet, und eingefügt wird am vorab berechneten `from` (`:494`), auch wenn `delete_text()` den Text ersetzt hat.
    - Violated contract/invariant: `./libngui/libngui/widgets/text_view.hpp:752-756` („the selection follows. An override may change the text itself, also with set_text(); this holds for delete_text() and select() too“). Offsets sind UTF-8-Bytes, der Caret bewegt sich in Graphemen (`text_view.hpp:81-82`). Vor `37e20f95` folgte der Caret den Hooks (`caret_offset_ = sel_end_` nach `do_insert_text`, `caret_offset_ = sel_end_ = sel_start_` nach `delete_text`, siehe `git show 37e20f95 -- libngui/libngui/widgets/text_view_keys.cpp`).
    - Feasible path (a): Unterklasse mit `insert_text()`, die `'` als U+2019 (3 Bytes) über `TextView::insert_text` einsetzt. Text „a“, Caret 1, `key_down("'")` → `./libngui/libngui/widgets/text_view_keys.cpp:749-750` → `replace_range(1,1,"'")` → Hook, Caret 4 (`./libngui/libngui/widgets/text_view.cpp:855-864`) → `:499-501` setzt ihn auf 2, also in E2 80 99 → `key_down("b")` ergibt `"a\xE2b\x80\x99"`.
    - Feasible path (b): `delete_text()`-Hook ruft `set_text("fresh")` (wie `Replacing`, `./libngui/tests/api/text_view_undo_test.cpp:711`). Text „Hello world“, Backspace am Ende → `./libngui/libngui/widgets/text_view_keys.cpp:260` → `replace_range(10,11)` → Caret und Auswahl 10 bei Länge 5. Tippen über eine Auswahl ergibt „freshx“ statt „xfresh“, Paste (`./libngui/libngui/widgets/text_view_editing.cpp:344-346`) „freshabc“. Das folgende Tipp-Undo erfasst die Offsets 10/11 und stellt nichts wieder her (`./libngui/libngui/widgets/private/text_undo_buffer.hpp:324-329`).
    - Triggering condition & premises: Unterklasse mit vertraglich erlaubter `insert_text`- oder `delete_text`-Überschreibung, die die Länge ändert oder den Text ersetzt. Alle Abfragen begrenzen ihre Offsets (`text_view.cpp:521-535`, `:876-877`), deshalb kein UB.
    - Evidence status: statisches Argument, Vorher-Stand per `git show 37e20f95`.
    - Impact: falscher Text (ungültiges UTF-8 im Puffer, Text an falscher Stelle), Caret außerhalb des Textes, Undo ohne Wirkung. Regression vom 21.12.2026.
  - Fix strategy: Den Caret nach den Hooks aus `sel_*` ableiten, wie es `follows_text` tut, und die Bearbeitung beenden, wenn ein Hook den Text ersetzt hat.

- [x] 2. [./libngui/libngui/widgets/menu_bar.cpp:274] {High} {Confidence: medium} {Runtime defect} {lifetime & memory}
  - Lesezugriff auf freigegebenen Speicher, nachdem `restore_overflow()` ein Untermenü zerstört hat, das an „»“ verliehen und mit `PopUpMenu::go()` geöffnet war → Ein gezeigtes Untermenü gehört seinem Popup, sodass `proxy->owned_submenu_` leer ist. `restore_overflow` überspringt den Stellvertreter deshalb (`:274-276`) und zerstört ihn trotzdem mit allen anderen (`:283`). `~MenuItem` versteckt das Menü (`./libngui/libngui/widgets/menu_item.cpp:166-168`), `hide_menu()` legt es zurück in `superitem_->owned_submenu_` (`./libngui/libngui/widgets/menu_frame.cpp:311-312`), also in den sterbenden Stellvertreter, und es wird mit ihm gelöscht. `X->submenu_` des Original-Items hängt danach.
    - Violated contract/invariant: `./libngui/libngui/widgets/pop_up_menu.hpp:46-49` („go() also works on a menu that has a supermenu … the supermenu is left as it was“), `./libngui/libngui/widgets/menu_bar.hpp:53-58` (verliehene Untermenüs werden zurückgegeben, „The bar's items stay as they are“).
    - Feasible path: Leiste `in_row`, zu schmal. Item X mit PopUpMenu P ist versteckt, P an einen Stellvertreter verliehen (`menu_bar.cpp:248-252`) → App ruft `P->go(where)` → `show_menu` verschiebt P aus `proxy->owned_submenu_` ins Popup (`menu_frame.cpp:257-262`) → während P offen ist, ändert ein Timer `bar->item_at(i)->set_label()` (`menu_item.cpp:175-180`) → Relayout → `items_laid_out` → `update_overflow` (`menu_bar.cpp:216-220` prüft nur den Tracker der Leiste, nicht den von P) → `restore_overflow` → P gelöscht → `update_overflow:256` `original->is_enabled()` → `submenu_->is_enabled()` auf freigegebenem P (`menu_item.cpp:260-262`). Gleiches Ende über `bar->remove_item(X)`, `MenuBar::detached_from_window` oder `~MenuBar`.
    - Triggering condition & premises: PopUpMenu als Untermenü eines Leisten-Items, versteckt im Überlauf, mit go() geöffnet, dazu Relayout, Entfernen, Abmelden oder Zerstören der Leiste während es offen ist. Deterministisch, sobald die Bedingungen zusammenkommen.
    - Evidence status: statisches Argument über fünf Funktionen, nicht ausgeführt.
    - Impact: Use-after-free (UB), danach hängender App-Zeiger auf P.
  - Fix strategy: `restore_overflow` sollte ein verliehenes Untermenü, das ein anderer Tracker zeigt, zuerst schließen, oder `update_overflow` sollte aussetzen, solange ein verliehenes Untermenü `is_shown()` ist.

- [x] 3. [./libngui/libngui/widgets/text_view_settings.cpp:331] {High} {Confidence: high} {Runtime defect} {lifetime & memory}
  - TextView-Setter greifen auf die View zu, nachdem ein `layout_invalidated()`-Hook sie zerstört haben kann → `set_insets()` ruft `invalidate_layout(); reset_text_rect();` (`:331-333`), `set_word_wrap()` `invalidate_layout();` dann `scroll_to_offset()` (`:428-431`), `set_font_and_color()` `invalidate_layout(); refresh(); show_caret();` (`./libngui/libngui/widgets/text_view.cpp:755-758`), `on_look_changed()` (`./libngui/libngui/widgets/text_view.cpp:349-350`). Keiner dieser Setter prüft mit `ViewWatch`.
    - Violated contract/invariant: `./libngui/libngui/view.hpp:247-258` (ADR-150: `layout_invalidated()` darf Views zerstören, auch die eigene). `View::invalidate_layout` selbst schützt sich (`./libngui/libngui/view_layout.cpp:198-202`), sein Aufrufer nicht. Das projekteigene Muster steht in `./libngui/libngui/widgets/group_box.cpp:169-172`.
    - Feasible path: TextView in einem Elternteil, beide einmal vermessen (`min_max_valid_` wahr). Die Unterklasse, oder über `invalidate_parent_layout` (`view_layout.cpp:214-217`) der Elternteil, ruft in `layout_invalidated()` `remove_self()` oder zerstört die View → App ruft `set_insets(…)` → `invalidate_layout` kehrt nach `watch.destroyed()` zurück → `reset_text_rect()` liest `bounds()` des freigegebenen Objekts.
    - Triggering condition & premises: ein zerstörender Layout-Hook (vertraglich erlaubt, kein Normalbetrieb), dazu ein Aufruf eines der vier Setter.
    - Evidence status: statisches Argument.
    - Impact: Use-after-free (UB).
  - Fix strategy: Nach jedem `invalidate_layout()` mit weiterem Code eine `ViewWatch` prüfen oder den Aufruf ans Ende stellen. Gilt auch für das Muster M1.

- [x] 4. [./libngui/libngui/widgets/text_view_mouse.cpp:402] {High} {Confidence: medium} {Runtime defect} {lifetime & memory}
  - `auto_resize()` schreibt in die View, nachdem Frame-Hooks sie zerstört haben können → `container_view_->move_by/resize_by` (`:395-402`) lösen synchron `frame_resized()`/`parent_resized()` der Kinder aus (`./libngui/libngui/view_geometry.cpp:115-133`). Danach folgen `text_rect_.offset_to` und `scroll_to_offset(0)` (`:405-408`), im Aufrufer `refresh()` (`./libngui/libngui/widgets/text_view.cpp:1088-1091`) zusätzlich `invalidate`, `update_scrollbars` und `show_caret`.
    - Violated contract/invariant: `./libngui/libngui/view.hpp:247-258` (`frame_moved()`/`frame_resized()` dürfen Views zerstören). Der Rückgabewert `!watch.destroyed()` von `resize_by` betrifft nur den Container, nicht die TextView.
    - Feasible path: `make_resizable(true, box)` (`./libngui/libngui/widgets/text_view.hpp:609-617`), TextView folgt `box`. Die TextView-Unterklasse mit `frame_events` oder `box` zerstört die TextView in `frame_resized()` → Tippen → `replace_range` → `refresh` → `auto_resize` → `resize_by` → Hook zerstört → `:405` schreibt in freigegebenen Speicher.
    - Triggering condition & premises: Auto-Größe aktiv und ein zerstörender Frame-Hook. Die Einrichtung ist ungewöhnlich, der Pfad aber durchgehend synchron.
    - Evidence status: statisches Argument.
    - Impact: Use-after-free beim Tippen.
  - Fix strategy: Eine `ViewWatch` auf die TextView über `move_by`/`resize_by` legen und bei Zerstörung zurückkehren, auch in `refresh()`.

### 🟡 Medium

- [x] 5. [./libngui/libngui/widgets/text_view_editing.cpp:704] {Medium} {Confidence: high} {Runtime defect} {lifetime & memory}
  - Bei bestätigter Eingabemethoden-Eingabe ruft die Schleife je Zeichen das virtuelle `key_down()` auf und geht danach über `this` weiter (`:698-708`, dann `update_text_input_area()`), obwohl der Hook die View zerstören darf.
    - Violated contract/invariant: ADR-150 (`./libngui/libngui/view.hpp:247-258`, Event-Hooks dürfen zerstören). `./libngui/libngui/widgets/abstract_spinner.hpp:118-123` lässt `value_changed()` den Spinner zerstören. Das Feld sagt in `./libngui/libngui/widgets/abstract_spinner_parts.cpp:360-362` selbst, es werde mitzerstört.
    - Feasible path: Das Feld eines Spinners hat den Fokus → `msg_input_method_event` mit `input_method_changed`, `be:confirmed=true`, `be:string="5 "` → `handle_input_method_changed` (`:635`) → `key_down(" ")` des Feldes → `set_value_from_text` → `value_changed()` zerstört den Spinner → die nächste Iteration oder `:708` läuft auf freigegebenem `this`. Ebenso bei einer Unterklasse, die sich bei Enter beendet (Umbenennungsfeld).
    - Triggering condition & premises: Das SDL-Backend sendet nur `be:confirmed=false` (`./libngui/libngui/platform/sdl3/sdl_events.cpp:281`). Erreichbar ist der Pfad über von der App gepostete oder per Scripting gesendete Nachrichten (`./libngui/libngui/remote/details/hey.cpp:490` kennt `B_INPUT_METHOD_EVENT`). Bestätigte Eingabe ist unterstützt und getestet (`./libngui/tests/api/text_view_window.hpp:165`).
    - Evidence status: statisches Argument.
    - Impact: Use-after-free.
  - Fix strategy: `this` über jedes `key_down()` der Schleife mit `ViewWatch` beobachten.

- [x] 6. [./libngui/libngui/widgets/menu_bar.cpp:256] {Medium} {Confidence: high} {Runtime defect} {correctness}
  - Nachdem die Leiste wieder aktiviert ist, bleiben die Untermenüs versteckter Items deaktiviert → `update_overflow` überträgt den abgeleiteten Zustand `original->is_enabled()` mit `proxy->set_enabled(false)` (`:256-258`). Über `MenuItem::set_enabled` (`./libngui/libngui/widgets/menu_item.cpp:183-192`) setzt das `S->enabled_ = false` im verliehenen Untermenü S (`./libngui/libngui/widgets/menu.cpp:496-511`), und `restore_overflow` setzt es nie zurück.
    - Violated contract/invariant: `./libngui/libngui/widgets/menu.hpp:260-263`/`menu.cpp:537-543` (`is_enabled()` = Menü und alle Supermenüs aktiv; eine deaktivierte Leiste deaktiviert ihre Items nur, solange sie es selbst ist). `./libngui/libngui/widgets/menu_bar.hpp:55-56` („The bar's items stay as they are“).
    - Feasible path: `bar->set_enabled(false)`. `X->is_enabled()` ist falsch, weil `S->super_` noch die Leiste ist (`menu_item.cpp:260-262`; `init_menu_data` setzt nur `superitem_`, `menu_item.cpp:520-528`) → Relayout der zu schmalen Leiste → `proxy->set_enabled(false)` → `S->enabled_ = false` → `bar->set_enabled(true)`, verbreitern → X bleibt deaktiviert. `X->set_enabled(true)` wirkt nicht, weil `X->enabled_` schon wahr ist (`menu_item.cpp:184-186`).
    - Triggering condition & premises: Leiste deaktiviert (etwa während einer langen Operation), Fenster zu schmal, Relayout. Häufig erreichbar.
    - Evidence status: statisches Argument.
    - Impact: falsches Ergebnis. Das Menü bleibt bis zu einem expliziten Umschalten unbenutzbar.
  - Fix strategy: Den eigenen Zustand des Items (`enabled_`) übertragen statt `is_enabled()`, oder `set_enabled` bei Stellvertretern mit Untermenü auslassen.

- [x] 7. [./libngui/libngui/widgets/menu_frame.cpp:85] {Medium} {Confidence: high} {Runtime defect} {correctness}
  - Menüs öffnen auf Bildschirmen, deren Ursprung nicht bei 0 liegt, auf dem falschen Monitor → `place_beside_item` verschiebt bei `frame.left < 0` auf x = 6 (`:85-86`), `move_onto_screen` verschiebt um `-frame.top`/`-frame.left` statt auf `screen_frame.top/left` (`:66-67`, `:72-73`). Das ist ein übernommener Rest aus Haikus Ein-Bildschirm-Annahme.
    - Violated contract/invariant: `./libngui/libngui/private/screen_frame.hpp:18-21` (der Bildschirm, auf dem `where` liegt, aus `platform->displays()`, „used to place menus“), `./libngui/libngui/widgets/pop_up_menu.hpp` go() („on the screen, moved onto it if needed“).
    - Feasible path: zweiter Monitor links vom primären (x0 < 0), Untermenü einer Spalte → `show_menu` → `calc_frame` → `place_beside_item` → jedes `frame.left < 0` → das Untermenü erscheint bei x = 6 auf dem primären Monitor. Für einen Monitor mit x0 > 0 verschiebt `move_onto_screen` ein knapp links überstehendes Popup auf x = 0.
    - Triggering condition & premises: Mehrschirmbetrieb mit globalen Koordinaten (X11). Auf diesem Bildschirm deterministisch.
    - Evidence status: statisches Argument.
    - Impact: falsche Platzierung, Untermenüs fern ihrem Item.
  - Fix strategy: Gegen `screen_frame.left/top` messen statt gegen 0.

- [x] 8. [./libngui/libngui/widgets/list_view_scripting.cpp:139] {Medium} {Confidence: high} {Runtime defect} {correctness}
  - Ein Scripting-Bereich, der bis zum letzten Element reicht, wird mit out_of_range abgelehnt → `range >= count - first` lehnt `range == count - first` ab, obwohl `[first, first+range)` dann genau in der Liste liegt. Jeder `reverse_range_specifier` mit Länge = Index wird abgelehnt (`first = count - index`, `./libngui/libngui/private/scripting_support.hpp:36-45`).
    - Violated contract/invariant: der Kommentar der Funktion (`:122-123`, „[first, last); empty if they are not all in the list“), `./libngui/libngui/message.hpp:95` und `:267-271` (`range` = Anzahl der Items).
    - Feasible path: `msg_set_property` mit `add_specifier("Selection", 2, 2)` an eine Liste mit 4 Items → `set_specified_selection` (`:166-176`) → `specified_items` → `{0,0}` → out_of_range. Ebenso `"Item"` execute (`:149-157`). `hey "[2 to 4]"` baut `range = 2` (`./libngui/libngui/remote/details/hey.cpp:154-160`).
    - Triggering condition & premises: jeder Bereich, dessen Ende das letzte Item ist. Bleibt offen, ob Haikus inklusives Ende gemeint war: Dann wäre die Rückgabe um eins zu kurz. Unter beiden Lesarten widersprechen Prüfung und Ergebnis einander.
    - Evidence status: statisches Argument, Sollwert aus dem Code-Kommentar.
    - Impact: falsches Ergebnis. Skripte können das Listenende nicht wählen oder ausführen.
  - Fix strategy: die Bedeutung von `range` festlegen und Prüfung und Rückgabe angleichen.

- [x] 9. [./libngui/libngui/widgets/text_view_keys.cpp:741] {Medium} {Confidence: medium} {Runtime defect} {correctness}
  - Undo-, Eingabemethoden- und Accessibility-Buchführung zählen die angeforderte Länge, nicht die eingefügte → `input_character(bytes.size()+indent.size())` (`:740-743`), danach `erase(typed_start_, typed_end_)` im Undo (`./libngui/libngui/widgets/private/text_undo_buffer.hpp:324-329`). Ebenso `inline_->length = composed.size()` (`./libngui/libngui/widgets/text_view_editing.cpp:674`), das beim nächsten Update gelöscht wird.
    - Violated contract/invariant: `./libngui/libngui/widgets/text_view.hpp:325-328` (Undo stellt wieder her, was dort war), `:752-756` (der Hook darf den Text ändern).
    - Feasible path: Unterklasse wie in Nr. 1 (a) → `'` tippen → das Undo erfasst 1 Byte, eingefügt wurden 3 → `undo()` löscht nur E2 → `\x80\x99` bleibt.
    - Triggering condition & premises: längenändernde `insert_text`-Überschreibung. Bestand schon vor `37e20f95`.
    - Evidence status: statisches Argument.
    - Impact: ungültiges UTF-8 im Text, Undo stellt falsch wieder her.
  - Fix strategy: die Wirkung nach dem Hook über `text_length()` und `sel_*` messen, nicht über die Eingabe.

- [x] 10. [./libngui/libngui/widgets/text_view_editing.cpp:516] {Medium} {Confidence: medium} {Runtime defect} {correctness}
  - Nach einem Undo mit einer längenändernden `insert_text`-Überschreibung bleibt das Layout veraltet → `insert_styled()` kehrt bei abweichender Länge vor `refresh()` zurück (`:516-517`). Der Kommentar setzt voraus, dass die Überschreibung neu gelayoutet hat, „as set_text() does“. `TextView::insert_text` (`./libngui/libngui/widgets/text_view.cpp:855-870`) layoutet aber nicht.
    - Violated contract/invariant: `./libngui/libngui/widgets/text_view.hpp:752-756` (die Überschreibung darf mit anderem Text einfügen), Anzeige und Navigation folgen dem Text.
    - Feasible path: Ausschneiden → `undo()` → `UndoBuffer::undo_self` → `insert_styled` → `do_insert_text(…, false)` (`text_view.cpp:504-506` ohne Layout) → die Überschreibung fügt einen anderen Text ein → Rückkehr ohne Layout → `draw()` zeigt den alten Text, `previous_grapheme_start`/`next_grapheme_start` (`./libngui/libngui/widgets/text_view_navigation.cpp:113-134`) nutzen die alten Grenzen.
    - Triggering condition & premises: Undo mit einer längenändernden Überschreibung.
    - Evidence status: statisches Argument.
    - Impact: falsche Anzeige, Caret außerhalb von Graphemgrenzen, teilweises Löschen eines Codepoints.
  - Fix strategy: auch auf dem frühen Rückweg layouten.

- [x] 11. [./libngui/libngui/widgets/column_list_view_tree.cpp:415] {Medium} {Confidence: high} {Runtime defect} {undefined behavior}
  - Vorzeichenbehafteter Überlauf beim absteigenden Sortieren → `order = -order` mit dem Ergebnis einer Nutzer-`compare_fields()`, die laut Vertrag jeden negativen Wert liefern darf, also auch `INT_MIN`.
    - Violated contract/invariant: `./libngui/libngui/widgets/column_list_view.hpp:251-258` („Negative if field1 comes first“). `-INT_MIN` ist UB ([expr.pre]/4).
    - Feasible path: `Column`-Unterklasse liefert `INT_MIN` → `set_sort_column(col, false, false)` → `sort_all` (`:445-448`) → `stable_sort` (`:433`) → `row_less` (`:413-418`). Ebenso `insert_index` (`:450-463`) bei `add_row`/`update_row`.
    - Triggering condition & premises: eigene Spalte und absteigende Sortierung. Die eingebauten Spalten liefern −1/0/1 (`./libngui/libngui/widgets/column_types.cpp:167-347`).
    - Evidence status: statisches Argument. GCC darf `-order < 0` bei -O3 zu `order > 0` falten.
    - Impact: UB. Im beobachtbaren Fall ist der Vergleich inkonsistent und die Zeilen kommen in falscher Reihenfolge. Ein Lesen außerhalb der Grenzen ist bei deterministischem Vergleich in libstdc++ nicht zu erwarten.
  - Fix strategy: nach dem Vorzeichen vergleichen und die Rollen tauschen statt zu negieren.

- [x] 12. [./libngui/libngui/widgets/outline_list_view.cpp:1077] {Medium} {Confidence: medium} {Runtime defect} {lifetime & memory}
  - Während `take_subtree()` laufen Hooks, solange `first_selected_`/`last_selected_` auf entfernte Indizes zeigen. Ein lesender Hook dereferenziert dabei `nullptr` → Das Lambda hebt die Auswahl direkt mit `leaving->deselect()` auf (`:1076-1079`), an `do_deselect` vorbei. `ListView::remove_item` sieht kein gewähltes Item und lässt den Bereich auf dem entfernten Index stehen (`./libngui/libngui/widgets/list_view.cpp:681-688`). Beim letzten sichtbaren Item ist das `count_items()`. `update_selection_range()` läuft erst nach der Schleife (`outline_list_view.cpp:1096-1097`).
    - Violated contract/invariant: `first_selected_..last_selected_` liegen in `[0, count)` oder sind −1. Davon hängt `current_selection()` ab (`./libngui/libngui/widgets/list_view_selection.cpp:250-265`, `item_at(i)->is_selected()`). Der Code nennt die dabei laufenden Hooks selbst (`outline_list_view.cpp:1091-1093`: `value_changed()` eines Scrollbalkens, `get_preferred_size()`).
    - Feasible path: OutlineListView mit gewähltem letztem Item und dessen Unterbaum → `remove_item(item)` → `take_subtree` → `ListView::remove_item` → `fixup_scroll_bar()` (`list_view.cpp:698`) → `get_preferred_size`-Überschreibung oder ScrollBar-`value_changed` ruft `current_selection(1)` oder `invoke()` → `item_at(count)` liefert `nullptr` → Dereferenzierung.
    - Triggering condition & premises: Nutzer-Hook, der an dieser Stelle die Auswahl liest. Kein Vertrag verbietet das.
    - Evidence status: statisches Argument.
    - Impact: Null-Dereferenzierung (UB, Absturz).
  - Fix strategy: über `do_deselect` abwählen oder den Bereich vor dem Entfernen aktualisieren.

- [x] 13. [./libngui/libngui/widgets/list_view.cpp:371] {Medium} {Confidence: medium} {Runtime defect} {correctness}
  - `track_.item_index` wird nicht angepasst, wenn sich die Liste während eines gehaltenen Drucks ändert → `add_item`, `remove_item(s)` und `do_move_item` passen first, last und anchor an (`:566-759`, `./libngui/libngui/widgets/list_view_selection.cpp:688`), den Druckindex nicht.
    - Violated contract/invariant: `./libngui/libngui/widgets/list_view.hpp:104-108` („released off the items, the pressed item is selected again“), `:373-380` (`initiate_drag` erhält „The index of the pressed item“).
    - Feasible path: Einzelauswahl, Druck auf Item 3 → `do_selection` → `selection_changed()` (vom Vertrag erlaubt, die Liste zu ändern, `list_view.hpp:367-371`) entfernt Item 0 → Loslassen neben den Items → `:414-431` wählt Index 3, beim Druck Item 4. Alternativ 5 px Bewegung → `initiate_drag(…, 3, …)` mit veraltetem, eventuell ≥ `count_items()`, Index.
    - Triggering condition & premises: Listenänderung durch einen Hook oder eine Nachricht des Fensterthreads während des Drucks. Die Bibliothek prüft `item_at` auf `nullptr`, Überschreibungen von `initiate_drag` eventuell nicht.
    - Evidence status: statisches Argument.
    - Impact: falsches Item gewählt oder gezogen.
  - Fix strategy: den Druckindex in derselben Buchführung wie den Anker anpassen oder das Item per Serial merken.

### 🟢 Low

- [x] 14. [./libngui/libngui/widgets/list_view.cpp:691] {Low} {Confidence: medium} {Runtime defect} {correctness}
  - `remove_item` lässt den Anker eine Stelle hinter dem Ende stehen, wenn das entfernte Item der Anker am Listenende war → Nur `index < anchor_index_` verringert. `remove_items` setzt in diesem Fall −1 (`:744-746`).
    - Violated contract/invariant: Anker −1 oder ein gültiger Index (so hält es `remove_items`).
    - Feasible path: Anker auf dem letzten Item → `remove_item(count-1)` → Shift+End ergibt `select(count, count-1)` (`:217-219`) und wählt nichts. Bei Shift+Up mit erweiterter Auswahl (`:291-300`) bleibt `deselect(count)` ohne Wirkung, die Taste verpufft.
    - Triggering condition & premises: Randfall Ende der Liste. Alle Zugriffe sind begrenzt.
    - Evidence status: statisches Argument.
    - Impact: falsches Ergebnis, eine Taste ohne Wirkung.
  - Fix strategy: dieselbe Klemmung wie in `remove_items`.

- [x] 15. [./libngui/libngui/widgets/column_list_view_tree.cpp:651] {Low} {Confidence: medium} {Runtime defect} {correctness}
  - Eine während des Drucks verborgene Zeile wird gewählt und zur Fokus- und Ankerzeile → `click_row` prüft nicht, ob die Zeile noch sichtbar ist (`:651-671`). Aufrufer sind `mouse_up` (`./libngui/libngui/widgets/column_list_view_views.cpp:640-642`) und der Pfad nach dem Spalten-Hook (`:559-611`, nur `event_row_ == row` wird geprüft).
    - Violated contract/invariant: `./libngui/libngui/widgets/column_list_view.hpp:389` („Only visible rows are selected“), `:494-499` (Fokuszeile ist eine sichtbare Zeile).
    - Feasible path: Ein `Column::mouse_down`-Hook klappt den Elternteil ein. Bei Command-Klick in Mehrfachauswahl setzt `:658` dann `is_selected_` einer verborgenen Zeile. Alternativ: Druck auf eine mitgewählte Zeile, zweimal Pfeil links während des Drucks, dann Loslassen → `select_only(R)` hebt die ganze sichtbare Auswahl auf, Fokus und Anker landen auf der verborgenen Zeile.
    - Triggering condition & premises: Einklappen während eines Drucks. Selten.
    - Evidence status: statisches Argument.
    - Impact: falsche Auswahl, Invariante verletzt. Kein Speicherfehler.
  - Fix strategy: vor `click_row` `visible_index_of(row) >= 0` prüfen.

### ❔ Open questions

- [x] 16. [./libngui/libngui/widgets/column_list_view_views.cpp:428] {potential High} {Confidence: medium} {Open question} {lifetime & memory}
  - **Decided (2026-12-22, `fix/open-questions-2026-12-21`):** the drawing hooks may not expand or collapse rows or items either; documented at `ColumnListView`, `ListView` and `ListItem`, and in ADR-150.
  - Dürfen Zeichen-Hooks Zeilen ein- oder ausklappen? `ColumnRowView::draw` hält eine Referenz `rows` und den Iterator `shown` in `visible_rows_` (`:406-468`). `expand_or_collapse()` aus `draw_field`/`draw_row_background`/`draw_latch` endet in `rows_changed()` → `visible_rows()` und baut den Vektor neu auf (`./libngui/libngui/widgets/column_list_view_layout.cpp:301`, `:336`). Danach nutzen `++shown` und `shown->top` freigegebenen Speicher. Analog nimmt `ListView::draw` die Anzahl einmal (`./libngui/libngui/widgets/list_view.cpp:115-138`), sodass ein `collapse()` im `draw_item` zu `item_at(i) == nullptr` führt.
    - Missing premise: Die Verträge (`./libngui/libngui/widgets/column_list_view.hpp:231-234`, `:811-815`, `./libngui/libngui/widgets/list_view.hpp:471-474`) verbieten „add, remove or move rows“, nennen Ein- und Ausklappen aber nicht.
    - Missing evidence: eine Festlegung im Vertrag oder eine Entscheidung, ob Ein- und Ausklappen als Entfernen gilt.
    - Potential impact if confirmed: Use-after-free beim Zeichnen.

- [x] 17. [./libngui/libngui/widgets/column_list_view_tree.cpp:454] {potential Low} {Confidence: low} {Open question} {correctness}
  - **Decided (2026-12-22, `fix/open-questions-2026-12-21`):** the order lasts only until the list sorts again; documented at `swap_rows()`.
  - `insert_index` nutzt `upper_bound` und setzt damit voraus, dass die Geschwister nach `row_less` geordnet sind. Das gilt nicht nach `swap_rows` bei aktiver Sortierung, nach `Row::set_field` ohne `update_row` und bei einer Nutzer-`compare_fields` ohne strikte schwache Ordnung.
    - Missing premise: ob die Reihenfolge nach `swap_rows` unter Sortierung bestehen bleiben soll.
    - Missing evidence: Vertrag für `swap_rows` unter Sortierung.
    - Potential impact if confirmed: Zeilen an falscher Stelle. In libstdc++ kein Zugriff außerhalb der Grenzen.

- [x] 18. [./libngui/libngui/widgets/menu_tracker.cpp:291] {potential High} {Confidence: medium} {Open question} {lifetime & memory}
  - **Decided (2026-12-22, `fix/open-questions-2026-12-21`):** a tracking hook may close the menus, set another hook, and destroy the bar or the pop-up menu; the tracker calls a copy of the hook and checks that it still lives. The same holds for the focus the bar takes and gives back. Test `WidgetHookTest.AMenuBarMayEndWhileItsMenusTakeTheFocusOrAreTracked`.
  - Nach `menu->tracking_hook_(menu)` (`:291-297`) arbeitet der Tracker ohne Lebenszeichenprüfung weiter (`stop`, `hook_ticker_`, `window_`). Zerstört der Hook Menü oder Leiste, folgt ein Use-after-free, und die gerade laufende `std::function` wird mitzerstört.
    - Missing premise: `./libngui/libngui/widgets/menu.hpp:327-335` erlaubt oder verbietet das Zerstören nicht, anders als bei `done`/`menus_ended`, wo „may destroy“ dokumentiert ist.
    - Missing evidence: Festlegung des Vertrags.
    - Potential impact if confirmed: Use-after-free.

- [x] 19. [./libngui/libngui/widgets/menu_bar.cpp:298] {potential High} {Confidence: low} {Open question} {lifetime & memory}
  - **Decided (2026-12-22, `fix/open-questions-2026-12-21`):** menus that `menus_ended()` opens again while an item leaves the bar are closed once more; documented at `MenuBar` and `Window::menus_ended()`. Test `MenuBarTest.MenusEndedMayReopenTheMenusOrMoveTheItemThatLeaves`.
  - `restore_overflow_for_change` stoppt den Tracker. Ruft das ausgelöste `menus_ended()` über `perform_accessible_item_action(i, click)` neues Tracking auf, läuft `restore_overflow` (`:303`) bei offenen Menüs, also der Weg aus Nr. 2 auf einem zweiten Pfad.
    - Missing premise: ob ein `menus_ended()`, das Menüs wieder öffnet, eine unterstützte Nutzung ist.
    - Missing evidence: Vertrag von `menus_ended`.
    - Potential impact if confirmed: Use-after-free.

- [x] 20. [./libngui/libngui/widgets/menu.cpp:320] {potential Low} {Confidence: low} {Open question} {correctness}
  - **Decided (2026-12-22, `fix/open-questions-2026-12-21`):** the new item goes where the old one was when it left. Same test as 19.
  - `replace_item` fügt das neue Item am alten `index` des Aufrufers ein, auch wenn `menus_ended()` die Items verschoben hat und `remove_item_at` das alte per Serial an anderer Stelle fand.
    - Missing premise: Sollposition (Index des Aufrufers oder tatsächliche Stelle) ist nicht dokumentiert. Das ist eine fachliche Frage.
    - Missing evidence: Festlegung im Vertrag von `replace_item`.
    - Potential impact if confirmed: Item an falscher Stelle.

- [x] 21. [./libngui/libngui/widgets/text_view_mouse.cpp:80] {potential High} {Confidence: low} {Open question} {lifetime & memory}
  - **Decided (2026-12-22, `fix/open-questions-2026-12-21`):** `make_focus(false)` of the view that loses the focus may destroy views, the one that is to get the focus included; the widgets watch themselves across it. Documented at `View::make_focus()` and in ADR-150. Test `WidgetHookTest.AViewMayEndWhileItGetsTheFocus`.
  - `TextView::make_focus` (`./libngui/libngui/widgets/text_view.cpp:256`) und `mouse_down` (`./libngui/libngui/widgets/text_view_mouse.cpp:80-89`) arbeiten nach `make_focus()` weiter. Der Fokuswechsel ruft `make_focus(false)` der vorigen Fokus-View, die laut `./libngui/libngui/view.cpp:410-416` „this view out of the window“ nehmen darf.
    - Missing premise: `./libngui/libngui/view.hpp:728-731` sagt nicht, ob dieser Hook andere Views zerstören darf.
    - Missing evidence: Vertragstext oder ein Test im Stil von `view_hook_test` für `make_focus`.
    - Potential impact if confirmed: Use-after-free.

- [x] 22. [./libngui/libngui/widgets/text_view.cpp:415] {potential High} {Confidence: low} {Open question} {lifetime & memory}
  - `insert(text())` übergibt einen `string_view` auf `text_` selbst, anders als `set_text` (`:399-404`), das kopiert. In der Basisklasse ist das sicher, weil libstdc++ `_M_replace` Aliasing behandelt. Eine `select()`-Überschreibung, die laut `./libngui/libngui/widgets/text_view.hpp:754` den Text ändern darf, würde die gesehenen Bytes aber freigeben, bevor `insert_text` sie liest.
    - Missing premise: ob `insert()` den eigenen Text annehmen muss.
    - Missing evidence: Festlegung im Vertrag von `insert`.
    - Potential impact if confirmed: Use-after-free.

## 6. Systemic patterns

**M1 – Weiterarbeit nach `invalidate_layout()` ohne Lebensdauerprüfung.**
- Etwa 42 Stellen bibliotheksweit. Zählbasis: `*.cpp` unter `./libngui/libngui/` ohne Tests und Fuzzer, `invalidate_layout();`, dem in der nächsten Zeile weiterer Code folgt, der kein `return` und keine `watch`/`destroyed`-Prüfung ist. Das ist eine grobe Obergrenze: Einige Treffer prüfen weiter unten.
- Im Scope:
  - `./libngui/libngui/widgets/text_view.cpp:349` und `:755`
  - `./libngui/libngui/widgets/text_view_settings.cpp:331` und `:428`
  - `./libngui/libngui/widgets/menu.cpp:176`, `:224`, `:654`, `:669`, `:688`, `:782`
  - `./libngui/libngui/widgets/column_list_view.cpp:726`
- Bestätigt sind nur die TextView-Stellen in Nr. 3. Die Menu- und ColumnListView-Stellen folgen demselben Mechanismus, wurden aber nicht einzeln bis zur Zerstörung verfolgt.
- Außerhalb des Scope bestätigt der parallele Bericht `./docs/assessment/DEFECT_ANALYSIS-2026-12-21T19-00-10.md` dasselbe für `./libngui/libngui/widgets/scroll_bar.cpp:900` (dort Nr. 4).
- Verwandt sind Frame-Hooks über `move_by`/`resize_by` (Nr. 4) und Event-Hooks in Schleifen (Nr. 5).

**M2 – Buchführung nach angeforderter statt beobachteter Wirkung virtueller Bearbeitungs-Hooks.**
- Etwa 9 Stellen. Zählbasis: Stellen in den T4-Dateien, die nach `insert_text`/`delete_text`/`do_insert_text` Offsets oder Längen aus den Argumenten statt aus `sel_*`/`text_length()` ableiten:
  - `./libngui/libngui/widgets/text_view.cpp:497-501`
  - `./libngui/libngui/widgets/text_view_keys.cpp:740-743`
  - `./libngui/libngui/widgets/text_view_editing.cpp:516`, `:674`
  - `./libngui/libngui/widgets/private/text_undo_buffer.hpp:181`, `:192-194`, `:223`, `:240-241`
  - `./libngui/libngui/widgets/text_view_accessibility.cpp:317-322`
- Bestätigte Befunde: Nr. 1, 9, 10.
- Der Vertrag, dass Hooks den Text ändern dürfen (`./libngui/libngui/widgets/text_view.hpp:752-756`), wird nur an einzelnen Stellen eingehalten.

**M3 – Indexbuchführung aus dem Haiku-Port ohne geprüfte Invariante.**
- Etwa 4 Zustände in ListView/OutlineListView: `anchor_index_`, `track_.item_index`, `first_selected_`/`last_selected_` bei direktem `deselect()`. Zählbasis: Mitglieder, die `add_item`/`remove_item(s)`/`do_move_item`/`take_subtree` in `./libngui/libngui/widgets/list_view*.cpp` und `./libngui/libngui/widgets/outline_list_view.cpp` nicht oder nur teilweise anpassen.
- Bestätigte Befunde: Nr. 12, 13, 14.
- `remove_items` klemmt, `remove_item` nicht: zwei auseinandergelaufene Kopien derselben Regel.
