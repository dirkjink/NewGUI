# Code & Defect Analysis: NewGUI

1. Identification of the codebase
   - **Repository:** `https://github.com/dirkjink/NewGUI.git` (NewGUI 0.1.0)
   - **Commit (full object ID, SHA-1 object format):** `1edf5d33c16d590064c677838a67a64689119aee`
   - **Reference (branch/tag):** `refs/heads/docs/conventions-from-template` / kein Tag auf HEAD
   - **Working tree:** Zum Prüfzeitpunkt keine geänderten oder unversionierten Dateien im Quellumfang. Außerhalb lag `./docs/showcase-agent-prompt.md` unversioniert vor. Der gesamte analysierte Arbeitsstand einschließlich lokaler Artefakte ist ohne archivierten Snapshot nicht rekonstruierbar. Der referenzierte Commit identifiziert die versionierten Quellen.
2. Scope of the analysis
   - **Included:** `./libngui/libngui/` mit Kern, öffentlichen und privaten Headern, Widgets, Layout, Grafik, Druck, Text, Remote und Linux-Plattformanteilen sowie `./ngui_demo/`, `./ngui_hey/` und `./ngui_replay/`. Maßgeblich sind die 406 Einträge in Abschnitt 4.
   - **Excluded:** `./ngui_bench/`, `./libngui/libngui/test/`, `./libngui/tests/` als eigene Prüfobjekte, `./libngui/fuzz/`, `./libngui/data/`, `./vcpkg-ports/`, `./vcpkg_installed/`, generierte und fremde Quellen in `./build/`, CI-Hilfsskripte, reine Windows- und macOS-Pfade, Objective-C++ und alle in der Linux-Konfiguration inaktiven Zweige. Build- und CI-Dateien dienen der Einordnung.
   - **Test-scope variant:** (b) – `./libngui/tests/` sowie `./libngui/libngui/**/*.test.cpp` und `./libngui/libngui/**/*.fuzz.cpp` ausschließlich als Abdeckungsbelege. Keine Bewertung der Testqualität.
3. Analysis environment & tools
   - **Target environment:** Linux x86_64, ELF, SysV ABI, LP64, glibc 2.39. GCC/G++ 13.3.0, libstdc++-13-dev und g++-13 in Version `13.3.0-6ubuntu2~24.04.2`, `__GLIBCXX__=20240904`, `_GLIBCXX_USE_CXX11_ABI=1`, installiertes libstdc++6 `14.2.0-4ubuntu2~24.04.2`. Effektiv `-std=c++23`. Binutils 2.42.
   - **Build system:** CMake 4.5.1, Ninja 1.11.1, vcpkg `2026-11-30-43a535d19973ad34883828ded8ccac274e6905ed`, Triplet `x64-linux`, Baseline `277978ad2eddc3b05ecf288dcd33071968cd2f79` aus `./vcpkg-configuration.json`.
   - **Analyzed build configuration:** `RelWithDebInfo`, statisch, `-O2 -g -DNDEBUG`, Bibliothek mit `-fPIC -fvisibility=hidden -fvisibility-inlines-hidden`. Exceptions und RTTI gemäß GCC-Vorgaben aktiv. Keine expliziten Flags für Fast-Math, `-fno-strict-aliasing`, `-fwrapv`, LTO, Sanitizer, `_FORTIFY_SOURCE`, `_GLIBCXX_DEBUG` oder `_GLIBCXX_ASSERTIONS`. Quellen sind `./build/skia/compile_commands.json`, `./build/skia/CMakeCache.txt` und `./build/skia/CMakeFiles/4.5.1/CMakeCXXCompiler.cmake` sowie die lokalen Compiler- und Paketdaten.
   - **Analysis tools used:** Manuelle statische Analyse, Git, ripgrep, Python 3 mit deaktiviertem Bytecode-Cache, JavaScript für Indizierung und Auswertung. Vorhandene Warnflags `-Wall -Wextra -Wpedantic -Wconversion -Wdate-time -Werror`. Keine neue Übersetzung oder dynamische Analyse.
4. Placement & Output
   - **Working directory (workdir):** `/home/dirk/IdeaProjects/NewGUI`
   - **Report output path:** `./docs/assessment/DEFECT_ANALYSIS-2026-12-19T12-40-14.md` (Ortszeit Europe/Berlin, UTC+01:00)
   - **Scope root (relative to the workdir):** `./`
   - **Path convention for finding locations:** `./<Pfad ab workdir>:<Zeile>`, Bereiche mit Endzeile. Alle Fundstellen beziehen sich auf den oben genannten Stand.

## 1. Executive summary

Für die untersuchte Linux-Konfiguration ergeben sich 16 statisch belegte Laufzeitfehler und ein Wartungsrisiko. Drei Befunde haben höchste Priorität. Ein Pulse kann eine bereits zerstörte View lesen und ein Layout-Hook kann die Iteratoren des laufenden Durchgangs ungültig machen. Beim Abbestellen eines Timers kann die Freigabe des letzten Runner-Besitzers denselben Mutex erneut anfordern. Alle drei Abläufe sind schon in einem Thread möglich. Die bedeutendsten Risiken für gespeicherte oder geteilte Daten liegen im Überschreiben einer Aufnahme über einen Hardlink und im verlorenen Clipboard-Update. Beim Remote-Client kann unbegrenztes Warten sofort mit einem Verbindungsabbruch enden. Eine offene Lebensdauerfrage bei Shortcuts bleibt außerhalb der Defektzahlen.

### Testurteil für Variante (b)

Die Suche umfasst 277 C++-Test- und Hilfsdateien im oben abgegrenzten Testumfang. Die Suchspalte nennt die je Pfad verwendeten regulären Ausdrücke ohne Beachtung der Großschreibung. Zu den Treffern wurden benannte Fälle und ihre Erwartungen abgeglichen. Der Beleg beschreibt jeweils die tatsächlich geprüfte Variante. **Ø** bedeutet für die präzise Bedingung in der letzten Spalte **no test found within the searched scope**. Die Suche endet an diesen Dateien, einschließlich der dortigen Fuzz-Einstiege. Keine Bewertung der Testqualität, keine Aussage über die gesamte Suite.

| Nr. | Suchmuster | Gefundener Fall und erwartetes Ergebnis | Konkreter Risikopfad |
|---:|---|---|---|
| 1 | `pulse` oder `remove_self` | `./libngui/tests/api/window_placement_test.cpp:468` · ViewsThatNeedItGetThePulse · Z. 513–514 prüfen 500 ms und zwei Pulse. | Selbstzerstörung im Pulse (Ø) |
| 2 | `layout_changed` oder `add_child` | `./libngui/tests/layout/group_grid_test.cpp:534` · AFrameHookThatRemovesAnItemLaysOutAnew · Z. 562–566 prüfen zwei verbleibende Einträge, abgetrenntes Kind und neue Frames. | Geschwisterzugang im Abschluss-Hook (Ø) |
| 3 | `cancel\(` oder `MessageRunner` | `./libngui/tests/api/clock_test.cpp:27` · ManualClockRunsDueActionsInOrder · Z. 59–65 prüfen Reihenfolge und Abbestellen mit true, dann false. | letzter Runner-Besitzer in der entfernten Aktion (Ø) |
| 4 | `set_strings` oder `find_string` | `./libngui/tests/api/message_test.cpp:825` · MessengersMessagesAndStringsCanBeSet · Z. 887–898 prüfen Ersatzliste, Typfehler und Entfernung. | geborgener Feldname aus dem ersetzten Wert (Ø) |
| 5 | `commit\(true\)` oder `conflict` | `./libngui/tests/api/clipboard_test.cpp:48` · ClipboardsOfANameShareTheirContent · Z. 86–91 erwarten nach abgeschlossenem anderem Commit einen Konflikt und nach Revert den neuen Inhalt. | zwei gleichzeitig bestandene Versionsprüfungen (Ø) |
| 6 | `\.part` oder `hard_link` | `./libngui/libngui/remote/recording.test.cpp:329` · WriteErrorsAreReported · Z. 394–399 erwarten io_error, elf unveränderte Bytes und entfernte Zwischendatei. | Hardlink auf das Ziel vor dem Speicherfehler (Ø) |
| 7 | `PdfDocument` oder `exceptions\(` | `./libngui/tests/skia/pdf_document_test.cpp:254` · ItIsTheSameEveryTimeAndSaysWhatIsWrong · Z. 308–320 prüfen das PDF-Ende und io_error bei Ausgabefehler. | werfender Stream im Destruktor (Ø) |
| 8 | `Recording::load` oder `--dump` | `./libngui/libngui/remote/recording.test.cpp:452` · TheFileIsFramesThatMayBeCutOff · Z. 513–521 erwarten drei geladene Ereignisse und io_error bei fehlender Datei. | Fehler beim Lesen nach erfolgreichem Öffnen (Ø) |
| 9 | `infinite_timeout` oder `ClientsKeepTheirTimeout` | `./libngui/libngui/remote/remote_control.test.cpp:938` · ClientsKeepTheirTimeout · Z. 985–992 erwarten timed_out bei Nullfrist und voller Warteschlange. | unbegrenztes Warten auf verzögerte Antwort (Ø) |
| 10 | `invoke_channel` | `./libngui/tests/api/channel_control_test.cpp:225` · InvokedMessagesCarryTheChannels · Z. 277–290 prüfen Restkanäle 20 und 30 sowie ungültigen Start. | Start 1 mit INT32_MAX als Anzahl (Ø) |
| 11 | `set_channel_count` oder `current_channel` | `./libngui/tests/api/channel_control_test.cpp:62` · ChannelsAndLimitsOutOfRangeAreRefused · Z. 124–128 und 154–158 prüfen Index 0 nach Reduktion und Wert 60 nach Entfall aller Kanäle. | Basiswert unmittelbar nach Reduktion auf einen abweichenden Kanal (Ø) |
| 12 | `hash_value` oder `move\(.*messenger` | `./libngui/tests/api/messenger_test.cpp:368` · MessengersHashAsTheyCompare · Z. 394–397 prüfen Mengengröße, Kopie und erhaltenen Hash nach Looper-Ende. | Hash der verschobenen Quelle gegen leeres Objekt (Ø) |
| 13 | `send_reply` oder `DUPLICATE_REPLY` | `./libngui/tests/api/messenger_test.cpp:90` · RepliesCanGoToAnotherLooper · Z. 130–133 erwarten invalid_argument für die zweite asynchrone Antwort. SynchronousSendWaitsForTheReply im selben Testfile ab Z. 49 erwartet 42 und msg_no_reply, Z. 82–87. | zweite synchrone Antwort (Ø) |
| 14 | `set_title\(` | `./libngui/tests/sdl3/sdl_window_test.cpp:116` · AWindowTakesItsTitlePlaceSizeAndTextArea · Z. 172 erwartet sofort sichtbaren neuen Titel beim direkten Plattformaufruf. | überlappender Suffix aus Window::title (Ø) |
| 15 | `set_text\(.*text\(` | `./libngui/tests/api/text_view_test.cpp:1173` · AReversedRangeDeletesNothing · Z. 1194–1197 erwarten unverändertes hello und Caret 5 nach umgekehrtem Löschbereich. | Ersetzung aus der eigenen Textsicht (Ø) |
| 16 | `FontMode::face` oder `continuous_get_style` | `./libngui/libngui/widgets/text_style.test.cpp:112` · WhatTheFirstRunsDoNotShareStaysCleared · Z. 144–148 erwarten für Bold und Plain drei Abschnitte, gelöschte Familien- und Größenbits sowie explizit gesetztes Face-Bit. | Test trifft die Maskenberechnung und erwartet den in Nr. 16 beschriebenen Istzustand. |
| 17 | `farewell` oder `ItsEndWaits` | `./libngui/tests/api/application_test.cpp:465` · ItsEndWaitsForTheThreadsOfLoopers · Z. 505–507 erwarten zwei Abschiede und beendete Looper. | Rückkehr nach zehn Sekunden mit verbliebenem Hintergrundthread (Ø) |
| 18 | `add_shortcut` oder `remove_handler` | `./libngui/tests/api/window_test.cpp:1189` · AShortcutGoesWithItsTargetView · Z. 1211–1213 erwarten den Wegfall des S-Shortcuts einer entfernten View und das Fortbestehen von D. | zuvor entfernter Handler ohne View (Ø) |

## 2. Scope & methodology

### Aufbau und Prüfreihenfolge

Ausgangspunkt waren die versionierten Dateien, die Zielstruktur in `./CMakeLists.txt:43-50` und `./libngui/CMakeLists.txt:154-155` sowie die lokale Übersetzungsdatenbank. Die Rangfolge entstand vor der Detailprüfung aus Komplexität, Ereignishäufigkeit, Synchronisierung, Besitzübergängen, Fehlergrenzen und I/O. Die Tabelle in Abschnitt 4 ergänzt die tatsächlich erreichte Tiefe. Untersucht wurden 176 Implementierungen und 230 Header einschließlich einer Vorlage. Die 13 Dateien der Stufe 5 und 30 der Stufe 4 umfassen zusammen 23.014 Zeilen. Der ausführbare Code dieser Dateien wurde vollständig durchgegangen, bei der verdichteten Ansicht wurden Includes und Kommentare teilweise ausgeblendet. Vertragsstellen wurden im Original gegengeprüft. Weitere 23 Dateien wurden gezielt verfolgt. Bei 340 Dateien beschränkte sich die Durchsicht auf Struktur, automatisierte Mustersuche und teils einzelne Fundstellen. Das gilt auch für viele Dateien der Stufe 3. Aussagen über nicht untersuchte Funktionskörper lassen sich daraus nicht ableiten.

- **Ziele und Abhängigkeiten.** `libngui` bildet den Kern. `./libngui/CMakeLists.txt:647-946` ergänzt Skia mit FreeType, OpenGL und PDF, Blend2D, Text mit HarfBuzz, libunibreak und SheenBidi, SVG mit LunaSVG sowie SDL3. Der lokale Cache aktiviert diese Erweiterungen, AccessKit und versteckte SDL-Symbole. Linux-Pfade umfassen X11, Wayland und D-Bus. Die Programme `ngui_demo`, `ngui_hey` und `ngui_replay` sind eigene Einstiegspunkte. Testkit und Testkit-Main sind lokal konfiguriert und aus der Produktionsprüfung ausgenommen. Keine Aussage über die Auslieferung eines konkreten Binärpakets. `./.github/workflows/release.yml` dient als Kontext für die Quellveröffentlichung.
- **Sprache und Fehler.** Klassische Header und Übersetzungseinheiten, mit Templates und Inline-Code. Das verwendete `std::expected` ist in den ermittelten Headern verfügbar (`__cpp_lib_expected=202211L`). Die API transportiert Fehler als `expected` mit `ngui::Error`. Betriebssystem- und C++-Streamfehler treffen an diesen Grenzen zusammen. Unter `NDEBUG` entfallen Assertions. Prüfmaßstab sind vor allem `./CONVENTION.md:267-279` und `./CONVENTION.md:305-318`, die öffentlichen Header und einschlägige ADRs.
- **Ausführung und Besitz.** Die Application bedient die Hauptschleife. Looper laufen auf eigenen Threads mit Nachrichtenport, Messenger und Antworttoken. Threadlokale Wächter registrieren das tatsächliche Thread-Ende. `SystemClock` hat einen Worker, `ManualClock` führt fällige Aktionen beim Fortschalten aus. Fenster und Views rufen virtuelle Hooks synchron auf. Exklusiver Baumbesitz, geliehene Zeiger, gemeinsam genutzte Portzustände und schwache Verweise bestimmen deren Lebensdauer. Die Prüfung umfasst auch statische Uhren, Register, Abbaupfade und SDL-Callbacks.
- **Datenpfade.** Eigene Message-Serialisierung, gerahmte Nachrichten über lokale Sockets, Aufzeichnungen, Datei-/Streamausgabe, Clipboard und plattformübergreifende Grafik- und Druckschnittstellen. Bei jedem gemeldeten Laufzeitpfad wurden zulässige Eingaben, Besitzer, Threadzuordnung, Abbruch, Fehlerweitergabe und die jeweilige C++- oder API-Regel geprüft. Speicherfehler werden hinsichtlich Robustheit betrachtet. Eine Bewertung der Ausnutzbarkeit liegt außerhalb des Auftrags.

### Verifikation und Grenzen

Die Pfade aller 176 Implementierungen wurden in der Übersetzungsdatenbank gefunden. Alle dortigen Befehle für diese Dateien verwenden C++23, -O2 und NDEBUG. Die lokale Build-Datenbank vom 19.12.2026 gegen 00:40 Uhr liegt zeitlich vor dem analysierten HEAD. Sie belegt die gewählte Konfiguration. Die Zuordnung eines vollständig neu gebauten Binärstands zu diesem Commit ist **[MISSING - please supply]**. Für eine vollständige Laufzeitdokumentation wären ein commitbezogenes Buildprotokoll und die zugehörigen Laufberichte erforderlich. Die vorliegende Analyse verwendet die dokumentierte Konfiguration als Prämisse. Es wurden weder ein Snapshot noch temporäre Builds, Reproduktionstests oder Patches erzeugt. Eine Freigabe für solche Phase-3-Läufe lag nicht vor.

| Verfahren | Konfiguriert | Ausführung nachweisbar | Ergebnis und Grenze |
|---|---|---|---|
| Compiler und clang-tidy | Warnflags laut Metadaten, `./.clang-tidy:24-42` u. a. bugprone, clang-analyzer, cppcoreguidelines, performance mit Ausnahmen. CI-Matrix `./.github/workflows/build.yml:278` | Kein neuer Lauf und kein zu HEAD verifizierter Jobbericht | Keine Aussage zur Warnungsfreiheit |
| ASan und UBSan | CI-Matrix und `./CMakePresets.json:137`, lokal `./build/asan/compile_commands.json` mit `-fsanitize=address,undefined` und `-g` | Historischer Testlauf in `./build/asan/Testing/Temporary/LastTest.log` vom 15.12.2026. Zuordnung der Instrumentierung zum ausgeführten Binärstand und zu HEAD ungeklärt | 841 Marker »Test Passed«, kein »Test Failed«, »ERROR: AddressSanitizer« oder »runtime error:« im untersuchten Log. Kein Nachweis für die hier beschriebenen Abläufe |
| libFuzzer mit ASan/UBSan | `./CMakePresets.json:175`, `./.github/workflows/fuzz.yml:92-145`, Ziele nach `./libngui/CMakeLists.txt:1223-1226` | Kein verifizierter Lauf für HEAD | Ergebnis unbekannt |
| TSan, MSan, Valgrind und Coverage | Keine entsprechende Aktivierung in der gewählten Konfiguration festgestellt | Kein verifizierter Lauf | Keine dynamische Aussage über Rennen oder Zweigabdeckung |

Die Testsuche folgt Variante (b). Die Testtabelle trennt benachbarte Prüffälle von der untersuchten Bedingung. Die Suchgrenzen werden nicht nochmals als separate Defekte gezählt. Frühere Analysedokumente wurden weder als Beleg noch zur Priorisierung verwendet.

## 3. Statistics

| Finding type | Critical | High | Medium | Low | Summe |
|---|---:|---:|---:|---:|---:|
| Runtime defect | 3 | 7 | 6 | 0 | 16 |
| Build/link defect | 0 | 0 | 0 | 0 | 0 |
| Test defect | – | – | – | – | außerhalb des Umfangs |
| Coverage gap | 0 | 0 | 0 | 0 | 0 |
| Maintainability risk | 0 | 0 | 0 | 1 | 1 |
| Convention deviation | 0 | 0 | 0 | 0 | 0 |
| **Bestätigte Befunde, statisch** | **3** | **7** | **6** | **1** | **17** |

Separat gezählt wurden **1 offene Frage** und **4 systemische Muster**. Keine dynamisch bestätigten Befunde.

## 4. File-ranking table

Bewertung von 5 (höchstes Prüfgewicht) bis 1. Die Dateigröße und die Rohzählungen in der Begründung sind Indikatoren einschließlich Kommentaren. K zählt Schlüsselwörter `if, switch, for, while, catch`, S die Wörter `mutex, jthread, condition_variable, atomic, thread_local, unique_lock, lock_guard, scoped_lock`, I die Wörter `ostream, istream, ofstream, ifstream, fopen, FILE, write, read, send, recv, filesystem` und M die Wörter `reinterpret_cast, memcpy, memmove, malloc, delete, new, span, string_view`. Nullwerte außer K sind ausgelassen. Die Einstufung berücksichtigt zusätzlich die Rolle der Datei. `full` steht für eine vollständige Durchsicht der Programmlogik, `targeted` für die genannten Teile, `skimmed` für die begrenzte Übersicht gemäß Abschnitt 2.

| Datei | Score | Begründung | Prüftiefe |
|---|---:|---|---|
| `./libngui/libngui/application.cpp` | 5 | Mainloop, Shutdown, Fensterregister · 1244 Z., 126 K, 44 S, 12 I, 26 M | full |
| `./libngui/libngui/looper.cpp` | 5 | Zustellung, Sperren, Shutdown · 592 Z., 73 K, 2 S, 3 I, 8 M | full |
| `./libngui/libngui/looper_port.cpp` | 5 | Zustellung, Sperren, Shutdown · 507 Z., 40 K, 40 S, 6 M | full |
| `./libngui/libngui/message_runner.cpp` | 5 | Timer und Weckbedingungen · 196 Z., 19 K, 10 S | full |
| `./libngui/libngui/messenger.cpp` | 5 | Zustellung, Sperren, Shutdown · 187 Z., 26 K, 4 I, 1 M | full |
| `./libngui/libngui/platform/sdl3/sdl_platform.cpp` | 5 | Native Ressourcen und Ereignisse · 2590 Z., 242 K, 73 S, 5 I, 40 M | full |
| `./libngui/libngui/private/looper_port.hpp` | 5 | Zustellung, Sperren, Shutdown · 284 Z., 33 K, 15 S, 2 I, 10 M | full |
| `./libngui/libngui/remote/local_socket.cpp` | 5 | Protokoll, Wartezeiten und I/O · 596 Z., 75 K, 5 S, 26 I, 9 M | full |
| `./libngui/libngui/remote/recording.cpp` | 5 | Protokoll, Wartezeiten und I/O · 535 Z., 60 K, 13 S, 32 I, 12 M | full |
| `./libngui/libngui/remote/remote_control.cpp` | 5 | Protokoll, Wartezeiten und I/O · 612 Z., 70 K, 38 I, 15 M | full |
| `./libngui/libngui/view.cpp` | 5 | Baumbesitz und Hooks · 1885 Z., 228 K, 1 S, 16 M | full |
| `./libngui/libngui/widgets/file_panel.cpp` | 5 | Dialogcallback und Besitz · 312 Z., 28 K, 19 S, 9 I, 10 M | full |
| `./libngui/libngui/window.cpp` | 5 | Fensterdispatch, Hooks, Lebensdauer · 5375 Z., 702 K, 26 S, 5 I, 38 M | full |
| `./libngui/libngui/clipboard.cpp` | 4 | Sperren und geteilter Zustand · 195 Z., 19 K, 9 S, 4 M | full |
| `./libngui/libngui/clock.cpp` | 4 | Timer und Weckbedingungen · 173 Z., 10 K, 14 S, 1 M | full |
| `./libngui/libngui/clock.hpp` | 4 | Timer und Weckbedingungen · 179 Z., 17 K, 5 S, 1 I, 9 M | full |
| `./libngui/libngui/gfx/bitmap.cpp` | 4 | Speichergröße und Pixelzugriff · 320 Z., 32 K, 8 M | full |
| `./libngui/libngui/gfx/skia/pdf_document.cpp` | 4 | Ausgabe, Abbruch und Abschluss · 233 Z., 21 K, 8 I, 3 M | full |
| `./libngui/libngui/handler.cpp` | 4 | Registrierung und Lebensdauer · 212 Z., 18 K, 2 S, 4 M | full |
| `./libngui/libngui/layout/grid_layout.cpp` | 4 | Geometrie und Indizes · 488 Z., 62 K, 2 M | full |
| `./libngui/libngui/locale/plural_forms.cpp` | 4 | Formatierung und Parsing · 381 Z., 54 K, 1 I, 9 M | full |
| `./libngui/libngui/locker.cpp` | 4 | Sperren und geteilter Zustand · 97 Z., 5 K, 7 S, 2 M | full |
| `./libngui/libngui/locker.hpp` | 4 | Sperren und geteilter Zustand · 111 Z., 23 K, 7 S, 6 M | full |
| `./libngui/libngui/looper.hpp` | 4 | Zustellung, Sperren, Shutdown · 294 Z., 44 K, 16 M | full |
| `./libngui/libngui/message.cpp` | 4 | Nachrichtenformat und Feldzugriffe · 1465 Z., 178 K, 11 I, 71 M | full |
| `./libngui/libngui/message_runner.hpp` | 4 | Timer und Weckbedingungen · 106 Z., 19 K, 4 I, 6 M | full |
| `./libngui/libngui/messenger.hpp` | 4 | Zustellung, Sperren, Shutdown · 177 Z., 36 K, 7 I, 1 M | full |
| `./libngui/libngui/platform/sdl3/accesskit_bridge.cpp` | 4 | Native Ressourcen und Ereignisse · 645 Z., 78 K, 13 S, 1 I, 1 M | full |
| `./libngui/libngui/platform/sdl3/dbus_accent.cpp` | 4 | Native Ressourcen und Ereignisse · 207 Z., 22 K, 6 S, 3 I, 4 M | full |
| `./libngui/libngui/platform/sdl3/dbus_notifications.cpp` | 4 | Native Ressourcen und Ereignisse · 312 Z., 26 K, 8 S, 1 I, 4 M | full |
| `./libngui/libngui/print/print_job.cpp` | 4 | Ausgabe, Abbruch und Abschluss · 321 Z., 26 K, 10 S, 1 I, 2 M | full |
| `./libngui/libngui/print/skia_print_service.cpp` | 4 | Ausgabe, Abbruch und Abschluss · 307 Z., 34 K, 4 S, 7 I, 7 M | full |
| `./libngui/libngui/remote/private/local_socket.hpp` | 4 | Protokoll, Wartezeiten und I/O · 125 Z., 12 K, 5 S, 5 I, 6 M | full |
| `./libngui/libngui/remote/private/recorder.hpp` | 4 | Protokoll, Wartezeiten und I/O · 68 Z., 2 K, 2 I | full |
| `./libngui/libngui/remote/private/remote_server.hpp` | 4 | Protokoll, Wartezeiten und I/O · 72 Z., 0 K, 2 S, 7 I, 7 M | full |
| `./libngui/libngui/remote/private/remote_source.hpp` | 4 | Protokoll, Wartezeiten und I/O · 34 Z., 0 K, 1 I | full |
| `./libngui/libngui/widgets/decimal_spinner.cpp` | 4 | Wertebereich und Arithmetik · 356 Z., 31 K, 10 M | full |
| `./libngui/libngui/widgets/range.hpp` | 4 | Wertebereich und Arithmetik · 29 Z., 2 K | full |
| `./libngui/libngui/widgets/spinner.cpp` | 4 | Wertebereich und Arithmetik · 302 Z., 25 K, 1 I, 8 M | full |
| `./libngui/libngui/widgets/text_input.cpp` | 4 | Textindizes und Editieren · 171 Z., 18 K, 3 M | full |
| `./libngui/libngui/widgets/text_style_buffer.cpp` | 4 | Textindizes und Editieren · 406 Z., 49 K | full |
| `./ngui_hey/ngui_hey/ngui_hey.cpp` | 4 | Protokoll, Wartezeiten und I/O · 205 Z., 23 K, 1 I, 10 M | full |
| `./ngui_replay/ngui_replay/ngui_replay.cpp` | 4 | Protokoll, Wartezeiten und I/O · 108 Z., 9 K, 1 I, 4 M | full |
| `./libngui/libngui/layout/layout.cpp` | 3 | Geometrie und Indizes · 452 Z., 59 K, 2 M | skimmed |
| `./libngui/libngui/platform/headless_platform.cpp` | 3 | Plattformzustand · 703 Z., 28 K, 79 S, 10 I, 5 M | skimmed |
| `./libngui/libngui/text/text_layout.cpp` | 3 | Textdaten und Lebensdauer · 1248 Z., 158 K, 14 M | skimmed |
| `./libngui/libngui/widgets/abstract_spinner.cpp` | 3 | Wertebereich und Arithmetik · 1363 Z., 109 K, 17 M | skimmed |
| `./libngui/libngui/widgets/column_list_view.cpp` | 3 | Widgetzustand und Ereignisse · 2232 Z., 240 K, 1 I, 5 M | skimmed |
| `./libngui/libngui/widgets/list_view.cpp` | 3 | Widgetzustand und Ereignisse · 1934 Z., 255 K, 1 I, 8 M | skimmed |
| `./libngui/libngui/widgets/menu_tracker.cpp` | 3 | Widgetzustand und Ereignisse · 1072 Z., 151 K, 6 M | skimmed |
| `./libngui/libngui/widgets/outline_list_view.cpp` | 3 | Widgetzustand und Ereignisse · 1165 Z., 130 K, 1 I, 5 M | skimmed |
| `./libngui/libngui/widgets/scroll_bar.cpp` | 3 | Widgetzustand und Ereignisse · 1334 Z., 152 K, 5 S, 4 M | skimmed |
| `./libngui/libngui/widgets/slider.cpp` | 3 | Widgetzustand und Ereignisse · 1223 Z., 112 K, 17 M · Arithmetik Z. 386–417 | targeted |
| `./libngui/libngui/widgets/text_view.cpp` | 3 | Textindizes und Editieren · 4494 Z., 527 K, 1 I, 50 M · Ersetzen, Löschen, Einfügen und Stilauswahl | targeted |
| `./libngui/libngui/accessibility/accessibility.cpp` | 3 | API und lokale Logik · 299 Z., 30 K, 5 M | skimmed |
| `./libngui/libngui/application.hpp` | 3 | Mainloop, Shutdown, Fensterregister · 484 Z., 69 K, 1 S, 8 I, 20 M · Thread-Ende und run | targeted |
| `./libngui/libngui/compat/compat_view.cpp` | 3 | Darstellung und Konvertierungen · 447 Z., 31 K | skimmed |
| `./libngui/libngui/cursor.cpp` | 3 | API und lokale Logik · 291 Z., 24 K, 11 S, 10 M | skimmed |
| `./libngui/libngui/environment.cpp` | 3 | API und lokale Logik · 140 Z., 12 K, 3 S, 16 M | skimmed |
| `./libngui/libngui/frame_trace.cpp` | 3 | API und lokale Logik · 34 Z., 1 K, 3 S, 2 M | skimmed |
| `./libngui/libngui/gfx/backend_registry.cpp` | 3 | Zeichnen und Datenrepräsentation · 116 Z., 9 K, 4 S, 4 M | skimmed |
| `./libngui/libngui/gfx/backend_registry.hpp` | 3 | Zeichnen und Datenrepräsentation · 100 Z., 15 K, 2 S, 12 M | skimmed |
| `./libngui/libngui/gfx/bitmap.hpp` | 3 | Speichergröße und Pixelzugriff · 226 Z., 31 K, 1 I, 8 M · Thread-Vertrag und Speicher | targeted |
| `./libngui/libngui/gfx/blend2d/blend2d_backend.cpp` | 3 | Zeichnen und Datenrepräsentation · 1068 Z., 85 K, 10 S, 2 I, 14 M | skimmed |
| `./libngui/libngui/gfx/blend2d_backend.hpp` | 3 | Zeichnen und Datenrepräsentation · 142 Z., 21 K, 1 I, 12 M | skimmed |
| `./libngui/libngui/gfx/canvas.cpp` | 3 | Zeichnen und Datenrepräsentation · 486 Z., 47 K, 6 M | skimmed |
| `./libngui/libngui/gfx/color_conversion.cpp` | 3 | Zeichnen und Datenrepräsentation · 805 Z., 51 K, 6 I, 12 M | skimmed |
| `./libngui/libngui/gfx/display_list.cpp` | 3 | Zeichnen und Datenrepräsentation · 992 Z., 100 K, 4 I, 82 M | skimmed |
| `./libngui/libngui/gfx/display_list.hpp` | 3 | Zeichnen und Datenrepräsentation · 454 Z., 35 K, 2 I, 25 M | skimmed |
| `./libngui/libngui/gfx/display_list_builder.cpp` | 3 | Zeichnen und Datenrepräsentation · 332 Z., 9 K, 15 I, 14 M | skimmed |
| `./libngui/libngui/gfx/dump.cpp` | 3 | Zeichnen und Datenrepräsentation · 745 Z., 61 K, 8 I, 16 M | skimmed |
| `./libngui/libngui/gfx/dump_backend.hpp` | 3 | Zeichnen und Datenrepräsentation · 127 Z., 12 K, 2 S, 10 M | skimmed |
| `./libngui/libngui/gfx/export_backend.hpp` | 3 | Zeichnen und Datenrepräsentation · 73 Z., 5 K, 7 I, 4 M | skimmed |
| `./libngui/libngui/gfx/extension/backend.hpp` | 3 | Zeichnen und Datenrepräsentation · 260 Z., 29 K, 1 I, 17 M | skimmed |
| `./libngui/libngui/gfx/icon_utils.cpp` | 3 | Zeichnen und Datenrepräsentation · 327 Z., 36 K, 9 S, 37 I, 23 M · Lesen aus Dateistream | targeted |
| `./libngui/libngui/gfx/icon_utils.hpp` | 3 | Zeichnen und Datenrepräsentation · 169 Z., 32 K, 13 I, 15 M | skimmed |
| `./libngui/libngui/gfx/image_registry.cpp` | 3 | Zeichnen und Datenrepräsentation · 159 Z., 14 K, 9 S, 1 M | skimmed |
| `./libngui/libngui/gfx/image_registry.hpp` | 3 | Zeichnen und Datenrepräsentation · 127 Z., 24 K, 2 S, 6 M | skimmed |
| `./libngui/libngui/gfx/pdf_document.hpp` | 3 | Ausgabe, Abbruch und Abschluss · 208 Z., 26 K, 8 I, 9 M · Stream und Abschluss | targeted |
| `./libngui/libngui/gfx/region.cpp` | 3 | Zeichnen und Datenrepräsentation · 418 Z., 35 K, 14 M | skimmed |
| `./libngui/libngui/gfx/region_support.cpp` | 3 | Zeichnen und Datenrepräsentation · 1252 Z., 152 K, 16 M | skimmed |
| `./libngui/libngui/gfx/shape.cpp` | 3 | Zeichnen und Datenrepräsentation · 403 Z., 30 K, 1 I, 8 M | skimmed |
| `./libngui/libngui/gfx/skia/skia_backend.cpp` | 3 | Zeichnen und Datenrepräsentation · 1178 Z., 97 K, 9 S, 5 I, 17 M | skimmed |
| `./libngui/libngui/gfx/svg_export_backend.cpp` | 3 | Zeichnen und Datenrepräsentation · 926 Z., 81 K, 4 I, 16 M · Ausgabestream und Fehlerpfad | targeted |
| `./libngui/libngui/invoker.hpp` | 3 | API und lokale Logik · 113 Z., 19 K, 5 I, 5 M | skimmed |
| `./libngui/libngui/layout/collapsing_layouter.cpp` | 3 | Geometrie und Indizes · 297 Z., 29 K | skimmed |
| `./libngui/libngui/layout/complex_layouter.cpp` | 3 | Geometrie und Indizes · 586 Z., 54 K, 12 M | skimmed |
| `./libngui/libngui/layout/grid_layout.hpp` | 3 | Geometrie und Indizes · 255 Z., 39 K, 7 M | skimmed |
| `./libngui/libngui/layout/layout.hpp` | 3 | Geometrie und Indizes · 253 Z., 46 K, 10 M | skimmed |
| `./libngui/libngui/layout/layout_builder.hpp` | 3 | Geometrie und Indizes · 1849 Z., 355 K, 60 M | skimmed |
| `./libngui/libngui/layout/layout_optimizer.cpp` | 3 | Geometrie und Indizes · 873 Z., 117 K, 6 M | skimmed |
| `./libngui/libngui/layout/layout_utils.cpp` | 3 | Geometrie und Indizes · 444 Z., 37 K, 4 M | skimmed |
| `./libngui/libngui/layout/layout_utils.hpp` | 3 | Geometrie und Indizes · 232 Z., 26 K, 1 M | skimmed |
| `./libngui/libngui/layout/simple_layouter.cpp` | 3 | Geometrie und Indizes · 434 Z., 36 K, 5 M | skimmed |
| `./libngui/libngui/layout/split_layout.cpp` | 3 | Geometrie und Indizes · 1252 Z., 144 K, 1 I, 1 M | skimmed |
| `./libngui/libngui/layout/two_dimensional_layout.cpp` | 3 | Geometrie und Indizes · 1038 Z., 96 K, 2 I, 13 M | skimmed |
| `./libngui/libngui/locale/catalog.cpp` | 3 | Formatierung und Parsing · 332 Z., 43 K, 3 S, 7 I, 26 M · Lesen aus Dateistream | targeted |
| `./libngui/libngui/locale/catalog.hpp` | 3 | Formatierung und Parsing · 165 Z., 19 K, 6 I, 7 M | skimmed |
| `./libngui/libngui/locale/formats.cpp` | 3 | Formatierung und Parsing · 638 Z., 70 K, 29 M | skimmed |
| `./libngui/libngui/locale/locale_roster.cpp` | 3 | Formatierung und Parsing · 146 Z., 15 K, 5 S, 9 I, 4 M | skimmed |
| `./libngui/libngui/locale/locale_roster.hpp` | 3 | Formatierung und Parsing · 103 Z., 12 K, 2 S, 4 I, 3 M | skimmed |
| `./libngui/libngui/look/be/be_control_look.cpp` | 3 | Darstellung und Konvertierungen · 3131 Z., 176 K, 1 I | skimmed |
| `./libngui/libngui/look/be/be_decorator.cpp` | 3 | Darstellung und Konvertierungen · 729 Z., 44 K, 1 I, 3 M | skimmed |
| `./libngui/libngui/look/control_look.hpp` | 3 | Darstellung und Konvertierungen · 1768 Z., 191 K, 16 M | skimmed |
| `./libngui/libngui/look/decorator.cpp` | 3 | Darstellung und Konvertierungen · 652 Z., 64 K, 2 M | skimmed |
| `./libngui/libngui/look/flat/flat_control_look.cpp` | 3 | Darstellung und Konvertierungen · 2162 Z., 134 K | skimmed |
| `./libngui/libngui/look/flat/flat_decorator.cpp` | 3 | Darstellung und Konvertierungen · 587 Z., 41 K | skimmed |
| `./libngui/libngui/look/haiku/haiku_control_look.cpp` | 3 | Darstellung und Konvertierungen · 3990 Z., 267 K | skimmed |
| `./libngui/libngui/look/haiku/haiku_decorator.cpp` | 3 | Darstellung und Konvertierungen · 541 Z., 36 K | skimmed |
| `./libngui/libngui/look/haiku/private/haiku_control_look.hpp` | 3 | Darstellung und Konvertierungen · 526 Z., 2 K, 4 M | skimmed |
| `./libngui/libngui/look/look_plugins.cpp` | 3 | Darstellung und Konvertierungen · 217 Z., 22 K, 10 I, 9 M | skimmed |
| `./libngui/libngui/look/look_registry.cpp` | 3 | Darstellung und Konvertierungen · 206 Z., 16 K, 9 S, 4 M | skimmed |
| `./libngui/libngui/look/look_registry.hpp` | 3 | Darstellung und Konvertierungen · 205 Z., 28 K, 5 S, 5 I, 11 M | skimmed |
| `./libngui/libngui/look/palette.cpp` | 3 | Darstellung und Konvertierungen · 265 Z., 6 K, 5 S, 1 M | skimmed |
| `./libngui/libngui/look/private/ported_look.hpp` | 3 | Darstellung und Konvertierungen · 666 Z., 3 K, 5 M | skimmed |
| `./libngui/libngui/message.hpp` | 3 | Nachrichtenformat und Feldzugriffe · 1697 Z., 410 K, 1 I, 248 M · Feldsichten, Setter, Serialisierung, Antworten | targeted |
| `./libngui/libngui/mime_table.cpp` | 3 | API und lokale Logik · 1087 Z., 0 K | skimmed |
| `./libngui/libngui/mime_type.cpp` | 3 | API und lokale Logik · 209 Z., 24 K, 19 M | skimmed |
| `./libngui/libngui/mime_type.hpp` | 3 | API und lokale Logik · 148 Z., 26 K, 11 M | skimmed |
| `./libngui/libngui/notification.cpp` | 3 | API und lokale Logik · 243 Z., 15 K, 3 I, 13 M | skimmed |
| `./libngui/libngui/notification.hpp` | 3 | API und lokale Logik · 166 Z., 25 K, 5 I, 7 M | skimmed |
| `./libngui/libngui/platform/extension/platform.hpp` | 3 | Plattformzustand · 608 Z., 69 K, 2 I, 19 M | skimmed |
| `./libngui/libngui/platform/headless_platform.hpp` | 3 | Plattformzustand · 463 Z., 65 K, 3 S, 8 I, 15 M | skimmed |
| `./libngui/libngui/platform/platform_registry.cpp` | 3 | Plattformzustand · 115 Z., 10 K, 5 S, 4 M | skimmed |
| `./libngui/libngui/platform/platform_registry.hpp` | 3 | Plattformzustand · 96 Z., 10 K, 2 S, 11 M | skimmed |
| `./libngui/libngui/platform/sdl3/linux_input_shape.cpp` | 3 | Native Ressourcen und Ereignisse · 379 Z., 26 K, 1 M | skimmed |
| `./libngui/libngui/platform/sdl3/private/accesskit_bridge.hpp` | 3 | Native Ressourcen und Ereignisse · 97 Z., 4 K, 4 S, 4 M | skimmed |
| `./libngui/libngui/platform/sdl3/sdl_events.cpp` | 3 | Native Ressourcen und Ereignisse · 469 Z., 36 K, 9 M | skimmed |
| `./libngui/libngui/platform/sdl3/x11_drag_drop.cpp` | 3 | Native Ressourcen und Ereignisse · 1306 Z., 152 K, 10 I, 14 M | skimmed |
| `./libngui/libngui/print/cups_printers.cpp` | 3 | Ausgabe, Abbruch und Abschluss · 218 Z., 16 K, 3 S, 13 M | skimmed |
| `./libngui/libngui/print/print_job.hpp` | 3 | Ausgabe, Abbruch und Abschluss · 311 Z., 18 K, 15 M | skimmed |
| `./libngui/libngui/print/skia_print_service.hpp` | 3 | Ausgabe, Abbruch und Abschluss · 129 Z., 28 K, 10 M | skimmed |
| `./libngui/libngui/private/byte_view.hpp` | 3 | API und lokale Logik · 56 Z., 1 K, 1 I, 13 M | skimmed |
| `./libngui/libngui/private/cursor_state.hpp` | 3 | API und lokale Logik · 55 Z., 1 K, 2 S, 2 M | skimmed |
| `./libngui/libngui/private/utf8_path.hpp` | 3 | API und lokale Logik · 44 Z., 6 K, 5 I, 2 M | skimmed |
| `./libngui/libngui/process_info.cpp` | 3 | API und lokale Logik · 83 Z., 7 K, 6 I | skimmed |
| `./libngui/libngui/property_info.hpp` | 3 | API und lokale Logik · 136 Z., 15 K, 14 M | skimmed |
| `./libngui/libngui/remote/details/hey.cpp` | 3 | Protokoll, Wartezeiten und I/O · 710 Z., 84 K, 31 M | skimmed |
| `./libngui/libngui/remote/recording.hpp` | 3 | Protokoll, Wartezeiten und I/O · 109 Z., 10 K, 16 I, 2 M · Format, Laden und Speichern | targeted |
| `./libngui/libngui/remote/remote_control.hpp` | 3 | Protokoll, Wartezeiten und I/O · 155 Z., 21 K, 16 I, 4 M · Client und Timeouts | targeted |
| `./libngui/libngui/svg/icon_gamma.cpp` | 3 | API und lokale Logik · 310 Z., 50 K, 36 M | skimmed |
| `./libngui/libngui/svg/lunasvg_renderer.cpp` | 3 | API und lokale Logik · 407 Z., 54 K, 4 I, 23 M | skimmed |
| `./libngui/libngui/svg/lunasvg_renderer.hpp` | 3 | API und lokale Logik · 85 Z., 13 K, 4 I, 6 M | skimmed |
| `./libngui/libngui/svg/media_queries.cpp` | 3 | API und lokale Logik · 243 Z., 43 K, 19 M | skimmed |
| `./libngui/libngui/text/core_text_source.cpp` | 3 | Textdaten und Lebensdauer · 573 Z., 72 K, 5 S, 2 I, 5 M | skimmed |
| `./libngui/libngui/text/directwrite_source.cpp` | 3 | Textdaten und Lebensdauer · 404 Z., 43 K, 4 S, 5 M | skimmed |
| `./libngui/libngui/text/font.cpp` | 3 | Textdaten und Lebensdauer · 571 Z., 54 K, 2 I, 43 M · Familie und Face-Auflösung | targeted |
| `./libngui/libngui/text/font.hpp` | 3 | Textdaten und Lebensdauer · 359 Z., 43 K, 3 I, 24 M · FontMode und face | targeted |
| `./libngui/libngui/text/font_text_system.cpp` | 3 | Textdaten und Lebensdauer · 1341 Z., 148 K, 14 S, 10 I, 47 M | skimmed |
| `./libngui/libngui/text/font_text_system.hpp` | 3 | Textdaten und Lebensdauer · 281 Z., 20 K, 2 S, 4 I, 24 M | skimmed |
| `./libngui/libngui/text/fontconfig_source.cpp` | 3 | Textdaten und Lebensdauer · 362 Z., 32 K, 4 S, 2 I, 9 M | skimmed |
| `./libngui/libngui/text/text_system.cpp` | 3 | Textdaten und Lebensdauer · 505 Z., 35 K, 4 S, 2 I, 32 M | skimmed |
| `./libngui/libngui/text/text_system.hpp` | 3 | Textdaten und Lebensdauer · 521 Z., 46 K, 3 I, 35 M | skimmed |
| `./libngui/libngui/view.hpp` | 3 | Baumbesitz und Hooks · 1113 Z., 116 K, 31 M · Kindbesitz, Pulse und Layout-Hooks | targeted |
| `./libngui/libngui/widgets/abstract_spinner.hpp` | 3 | Wertebereich und Arithmetik · 265 Z., 26 K, 12 M | skimmed |
| `./libngui/libngui/widgets/alert.cpp` | 3 | Widgetzustand und Ereignisse · 626 Z., 61 K, 22 M | skimmed |
| `./libngui/libngui/widgets/alert.hpp` | 3 | Widgetzustand und Ereignisse · 216 Z., 23 K, 1 I, 18 M | skimmed |
| `./libngui/libngui/widgets/button.cpp` | 3 | Widgetzustand und Ereignisse · 518 Z., 54 K, 8 M | skimmed |
| `./libngui/libngui/widgets/channel_control.cpp` | 3 | Widgetzustand und Ereignisse · 548 Z., 53 K, 36 M · Aufruf, Werte, Größen und Grenzen Z. 185–545 | targeted |
| `./libngui/libngui/widgets/channel_control.hpp` | 3 | Widgetzustand und Ereignisse · 325 Z., 50 K, 3 I, 43 M · Wertevertrag und Zählparameter | targeted |
| `./libngui/libngui/widgets/channel_slider.cpp` | 3 | Widgetzustand und Ereignisse · 757 Z., 64 K, 1 I, 16 M · aktiver Kanal und Indexgrenzen | targeted |
| `./libngui/libngui/widgets/channel_slider.hpp` | 3 | Widgetzustand und Ereignisse · 244 Z., 28 K, 9 M · Konstruktoren und Kanalgrenze | targeted |
| `./libngui/libngui/widgets/check_box.cpp` | 3 | Widgetzustand und Ereignisse · 341 Z., 26 K, 7 M | skimmed |
| `./libngui/libngui/widgets/color_control.cpp` | 3 | Widgetzustand und Ereignisse · 929 Z., 72 K, 6 M | skimmed |
| `./libngui/libngui/widgets/color_well.cpp` | 3 | Widgetzustand und Ereignisse · 496 Z., 47 K, 3 M | skimmed |
| `./libngui/libngui/widgets/color_well.hpp` | 3 | Widgetzustand und Ereignisse · 199 Z., 29 K, 9 M | skimmed |
| `./libngui/libngui/widgets/column_list_view.hpp` | 3 | Widgetzustand und Ereignisse · 974 Z., 112 K, 2 I, 25 M | skimmed |
| `./libngui/libngui/widgets/column_list_view_views.cpp` | 3 | Widgetzustand und Ereignisse · 751 Z., 81 K | skimmed |
| `./libngui/libngui/widgets/column_types.cpp` | 3 | Widgetzustand und Ereignisse · 504 Z., 30 K, 13 M | skimmed |
| `./libngui/libngui/widgets/column_types.hpp` | 3 | Widgetzustand und Ereignisse · 516 Z., 62 K, 18 M | skimmed |
| `./libngui/libngui/widgets/control.cpp` | 3 | Widgetzustand und Ereignisse · 371 Z., 45 K, 1 I, 9 M · Basiswert | targeted |
| `./libngui/libngui/widgets/control.hpp` | 3 | Widgetzustand und Ereignisse · 216 Z., 35 K, 2 I, 16 M | skimmed |
| `./libngui/libngui/widgets/control_icon.cpp` | 3 | Widgetzustand und Ereignisse · 317 Z., 46 K, 21 M | skimmed |
| `./libngui/libngui/widgets/decimal_spinner.hpp` | 3 | Wertebereich und Arithmetik · 167 Z., 17 K, 13 M | skimmed |
| `./libngui/libngui/widgets/file_panel.hpp` | 3 | Dialogcallback und Besitz · 193 Z., 24 K, 3 S, 12 M | skimmed |
| `./libngui/libngui/widgets/group_box.cpp` | 3 | Widgetzustand und Ereignisse · 607 Z., 46 K, 5 M | skimmed |
| `./libngui/libngui/widgets/group_box.hpp` | 3 | Widgetzustand und Ereignisse · 190 Z., 19 K, 12 M | skimmed |
| `./libngui/libngui/widgets/label.cpp` | 3 | Widgetzustand und Ereignisse · 291 Z., 20 K, 13 M | skimmed |
| `./libngui/libngui/widgets/list_item.cpp` | 3 | Widgetzustand und Ereignisse · 82 Z., 0 K, 2 S | skimmed |
| `./libngui/libngui/widgets/list_view.hpp` | 3 | Widgetzustand und Ereignisse · 503 Z., 75 K, 2 I, 13 M | skimmed |
| `./libngui/libngui/widgets/menu.cpp` | 3 | Widgetzustand und Ereignisse · 1927 Z., 256 K, 8 M | skimmed |
| `./libngui/libngui/widgets/menu.hpp` | 3 | Widgetzustand und Ereignisse · 491 Z., 66 K, 14 M | skimmed |
| `./libngui/libngui/widgets/menu_bar.cpp` | 3 | Widgetzustand und Ereignisse · 384 Z., 35 K, 3 M | skimmed |
| `./libngui/libngui/widgets/menu_field.cpp` | 3 | Widgetzustand und Ereignisse · 912 Z., 77 K, 22 M | skimmed |
| `./libngui/libngui/widgets/menu_field.hpp` | 3 | Widgetzustand und Ereignisse · 254 Z., 29 K, 19 M | skimmed |
| `./libngui/libngui/widgets/menu_item.cpp` | 3 | Widgetzustand und Ereignisse · 720 Z., 75 K, 2 S, 1 I, 5 M | skimmed |
| `./libngui/libngui/widgets/menu_item.hpp` | 3 | Widgetzustand und Ereignisse · 216 Z., 27 K, 1 I, 9 M | skimmed |
| `./libngui/libngui/widgets/option_pop_up.hpp` | 3 | Widgetzustand und Ereignisse · 146 Z., 19 K, 12 M | skimmed |
| `./libngui/libngui/widgets/outline_list_view.hpp` | 3 | Widgetzustand und Ereignisse · 381 Z., 63 K, 6 M | skimmed |
| `./libngui/libngui/widgets/radio_button.cpp` | 3 | Widgetzustand und Ereignisse · 296 Z., 26 K, 7 M | skimmed |
| `./libngui/libngui/widgets/scroll_bar.hpp` | 3 | Widgetzustand und Ereignisse · 277 Z., 22 K, 14 M | skimmed |
| `./libngui/libngui/widgets/scroll_view.cpp` | 3 | Widgetzustand und Ereignisse · 724 Z., 92 K, 4 M | skimmed |
| `./libngui/libngui/widgets/separator.cpp` | 3 | Widgetzustand und Ereignisse · 414 Z., 33 K, 9 M | skimmed |
| `./libngui/libngui/widgets/slider.hpp` | 3 | Widgetzustand und Ereignisse · 390 Z., 44 K, 20 M | skimmed |
| `./libngui/libngui/widgets/status_bar.cpp` | 3 | Widgetzustand und Ereignisse · 458 Z., 28 K, 19 M | skimmed |
| `./libngui/libngui/widgets/status_bar.hpp` | 3 | Widgetzustand und Ereignisse · 169 Z., 23 K, 28 M | skimmed |
| `./libngui/libngui/widgets/switch.hpp` | 3 | Widgetzustand und Ereignisse · 125 Z., 28 K, 8 M | skimmed |
| `./libngui/libngui/widgets/tab_view.cpp` | 3 | Widgetzustand und Ereignisse · 1195 Z., 142 K, 7 M | skimmed |
| `./libngui/libngui/widgets/tab_view.hpp` | 3 | Widgetzustand und Ereignisse · 365 Z., 33 K, 19 M | skimmed |
| `./libngui/libngui/widgets/text_field.cpp` | 3 | Textindizes und Editieren · 1041 Z., 94 K, 25 M | skimmed |
| `./libngui/libngui/widgets/text_field.hpp` | 3 | Textindizes und Editieren · 251 Z., 32 K, 19 M | skimmed |
| `./libngui/libngui/widgets/text_view.hpp` | 3 | Textindizes und Editieren · 887 Z., 98 K, 1 I, 31 M · Textgültigkeit und Auswahleigenschaften | targeted |
| `./libngui/libngui/widgets/tool_tip.cpp` | 3 | Widgetzustand und Ereignisse · 530 Z., 48 K, 5 S, 5 M | skimmed |
| `./libngui/libngui/window.hpp` | 3 | Fensterdispatch, Hooks, Lebensdauer · 1131 Z., 122 K, 5 I, 30 M · Titel, Shortcuts und Snapshot | targeted |
| `./ngui_demo/ngui_demo/ngui_demo.cpp` | 3 | Protokoll, Wartezeiten und I/O · 1198 Z., 64 K, 4 I, 7 M | skimmed |
| `./libngui/libngui/accessibility/accessibility.hpp` | 2 | API und lokale Logik · 295 Z., 23 K, 3 M | skimmed |
| `./libngui/libngui/app_defs.hpp` | 2 | API und lokale Logik · 248 Z., 10 K, 1 M | skimmed |
| `./libngui/libngui/autolock.hpp` | 2 | API und lokale Logik · 72 Z., 7 K, 1 S, 4 M | skimmed |
| `./libngui/libngui/clipboard.hpp` | 2 | Sperren und geteilter Zustand · 125 Z., 15 K, 1 I, 6 M · Sperren, Zähler und Konflikte | targeted |
| `./libngui/libngui/compat/private/compat_view.hpp` | 2 | Darstellung und Konvertierungen · 160 Z., 2 K, 4 M | skimmed |
| `./libngui/libngui/compat/private/font.hpp` | 2 | Darstellung und Konvertierungen · 190 Z., 8 K, 7 M | skimmed |
| `./libngui/libngui/compat/private/interface_defs.hpp` | 2 | Darstellung und Konvertierungen · 175 Z., 5 K | skimmed |
| `./libngui/libngui/compat/private/layout_utils.hpp` | 2 | Darstellung und Konvertierungen · 103 Z., 4 K | skimmed |
| `./libngui/libngui/compat/private/rect.hpp` | 2 | Darstellung und Konvertierungen · 153 Z., 0 K | skimmed |
| `./libngui/libngui/compat/private/region.hpp` | 2 | Darstellung und Konvertierungen · 95 Z., 4 K | skimmed |
| `./libngui/libngui/compat/private/size.hpp` | 2 | Darstellung und Konvertierungen · 80 Z., 0 K | skimmed |
| `./libngui/libngui/compat/rect.cpp` | 2 | Darstellung und Konvertierungen · 197 Z., 1 K | skimmed |
| `./libngui/libngui/cursor.hpp` | 2 | API und lokale Logik · 140 Z., 15 K, 1 I, 6 M | skimmed |
| `./libngui/libngui/drag_data.cpp` | 2 | API und lokale Logik · 106 Z., 13 K, 9 M | skimmed |
| `./libngui/libngui/error.hpp` | 2 | API und lokale Logik · 81 Z., 7 K, 1 I | skimmed |
| `./libngui/libngui/flags.hpp` | 2 | API und lokale Logik · 219 Z., 11 K | skimmed |
| `./libngui/libngui/gfx/canvas.hpp` | 2 | Zeichnen und Datenrepräsentation · 239 Z., 4 K, 8 M | skimmed |
| `./libngui/libngui/gfx/color.hpp` | 2 | Zeichnen und Datenrepräsentation · 87 Z., 3 K, 1 M | skimmed |
| `./libngui/libngui/gfx/dump_backend.cpp` | 2 | Zeichnen und Datenrepräsentation · 126 Z., 7 K | skimmed |
| `./libngui/libngui/gfx/int_rect.hpp` | 2 | Zeichnen und Datenrepräsentation · 151 Z., 14 K | skimmed |
| `./libngui/libngui/gfx/linear_gradient.cpp` | 2 | Zeichnen und Datenrepräsentation · 111 Z., 11 K, 5 M | skimmed |
| `./libngui/libngui/gfx/linear_gradient.hpp` | 2 | Zeichnen und Datenrepräsentation · 93 Z., 3 K, 3 M | skimmed |
| `./libngui/libngui/gfx/path.cpp` | 2 | Zeichnen und Datenrepräsentation · 217 Z., 16 K, 4 M | skimmed |
| `./libngui/libngui/gfx/path.hpp` | 2 | Zeichnen und Datenrepräsentation · 144 Z., 16 K, 1 I, 5 M | skimmed |
| `./libngui/libngui/gfx/picture.hpp` | 2 | Zeichnen und Datenrepräsentation · 65 Z., 10 K | skimmed |
| `./libngui/libngui/gfx/png_writer.cpp` | 2 | Zeichnen und Datenrepräsentation · 136 Z., 11 K, 9 M | skimmed |
| `./libngui/libngui/gfx/point.hpp` | 2 | Zeichnen und Datenrepräsentation · 89 Z., 2 K | skimmed |
| `./libngui/libngui/gfx/polygon.cpp` | 2 | Zeichnen und Datenrepräsentation · 97 Z., 9 K, 4 M | skimmed |
| `./libngui/libngui/gfx/polygon.hpp` | 2 | Zeichnen und Datenrepräsentation · 83 Z., 4 K, 4 M | skimmed |
| `./libngui/libngui/gfx/private/region_support.hpp` | 2 | Zeichnen und Datenrepräsentation · 144 Z., 2 K | skimmed |
| `./libngui/libngui/gfx/rect.hpp` | 2 | Zeichnen und Datenrepräsentation · 251 Z., 17 K, 1 M | skimmed |
| `./libngui/libngui/gfx/region.hpp` | 2 | Zeichnen und Datenrepräsentation · 172 Z., 9 K, 2 M | skimmed |
| `./libngui/libngui/gfx/shape.hpp` | 2 | Zeichnen und Datenrepräsentation · 179 Z., 16 K, 9 M | skimmed |
| `./libngui/libngui/gfx/skia_backend.hpp` | 2 | Zeichnen und Datenrepräsentation · 177 Z., 25 K, 2 I, 10 M | skimmed |
| `./libngui/libngui/gfx/svg_export_backend.hpp` | 2 | Zeichnen und Datenrepräsentation · 81 Z., 9 K, 3 I | skimmed |
| `./libngui/libngui/handler.hpp` | 2 | Registrierung und Lebensdauer · 134 Z., 16 K, 10 M · Handler-Zuordnung und Lebensdauer | targeted |
| `./libngui/libngui/interface_defs.hpp` | 2 | API und lokale Logik · 201 Z., 3 K, 2 M | skimmed |
| `./libngui/libngui/layout/abstract_layout.cpp` | 2 | Geometrie und Indizes · 310 Z., 23 K, 4 M | skimmed |
| `./libngui/libngui/layout/abstract_layout.hpp` | 2 | Geometrie und Indizes · 108 Z., 5 K, 5 M | skimmed |
| `./libngui/libngui/layout/abstract_layout_item.cpp` | 2 | Geometrie und Indizes · 82 Z., 5 K | skimmed |
| `./libngui/libngui/layout/card_layout.cpp` | 2 | Geometrie und Indizes · 221 Z., 19 K | skimmed |
| `./libngui/libngui/layout/card_layout.hpp` | 2 | Geometrie und Indizes · 98 Z., 10 K, 1 M | skimmed |
| `./libngui/libngui/layout/group_layout.cpp` | 2 | Geometrie und Indizes · 186 Z., 15 K | skimmed |
| `./libngui/libngui/layout/group_layout.hpp` | 2 | Geometrie und Indizes · 144 Z., 16 K, 3 M | skimmed |
| `./libngui/libngui/layout/group_view.hpp` | 2 | Geometrie und Indizes · 55 Z., 9 K, 4 M | skimmed |
| `./libngui/libngui/layout/layout_item.cpp` | 2 | Geometrie und Indizes · 154 Z., 15 K | skimmed |
| `./libngui/libngui/layout/layout_item.hpp` | 2 | Geometrie und Indizes · 185 Z., 25 K, 5 M | skimmed |
| `./libngui/libngui/layout/layout_views.cpp` | 2 | Geometrie und Indizes · 97 Z., 3 K, 3 M | skimmed |
| `./libngui/libngui/layout/one_element_layouter.cpp` | 2 | Geometrie und Indizes · 84 Z., 0 K | skimmed |
| `./libngui/libngui/layout/private/complex_layouter.hpp` | 2 | Geometrie und Indizes · 89 Z., 0 K, 8 M | skimmed |
| `./libngui/libngui/layout/private/layout_optimizer.hpp` | 2 | Geometrie und Indizes · 87 Z., 0 K, 6 M | skimmed |
| `./libngui/libngui/layout/private/layouter.hpp` | 2 | Geometrie und Indizes · 81 Z., 0 K, 8 M | skimmed |
| `./libngui/libngui/layout/private/split_layout.hpp` | 2 | Geometrie und Indizes · 180 Z., 5 K, 4 M | skimmed |
| `./libngui/libngui/layout/space_layout_item.cpp` | 2 | Geometrie und Indizes · 134 Z., 6 K | skimmed |
| `./libngui/libngui/layout/space_layout_item.hpp` | 2 | Geometrie und Indizes · 121 Z., 9 K, 4 M | skimmed |
| `./libngui/libngui/layout/split_view.cpp` | 2 | Geometrie und Indizes · 223 Z., 9 K, 1 M | skimmed |
| `./libngui/libngui/layout/split_view.hpp` | 2 | Geometrie und Indizes · 216 Z., 19 K, 4 M | skimmed |
| `./libngui/libngui/layout/two_dimensional_layout.hpp` | 2 | Geometrie und Indizes · 195 Z., 14 K, 5 M | skimmed |
| `./libngui/libngui/layout/view_layout_item.cpp` | 2 | Geometrie und Indizes · 108 Z., 6 K | skimmed |
| `./libngui/libngui/locale/date_format.hpp` | 2 | Formatierung und Parsing · 99 Z., 5 K, 1 I, 3 M | skimmed |
| `./libngui/libngui/locale/languages.cpp` | 2 | Formatierung und Parsing · 168 Z., 20 K, 2 I, 9 M | skimmed |
| `./libngui/libngui/locale/number_format.hpp` | 2 | Formatierung und Parsing · 84 Z., 11 K, 3 I, 3 M | skimmed |
| `./libngui/libngui/locale/number_grouping.cpp` | 2 | Formatierung und Parsing · 91 Z., 12 K, 5 M | skimmed |
| `./libngui/libngui/look/be/private/be_control_look.hpp` | 2 | Darstellung und Konvertierungen · 396 Z., 3 K, 4 M | skimmed |
| `./libngui/libngui/look/control_look.cpp` | 2 | Darstellung und Konvertierungen · 451 Z., 17 K, 2 M | skimmed |
| `./libngui/libngui/look/extension/look_plugin.hpp` | 2 | Darstellung und Konvertierungen · 116 Z., 9 K, 4 M | skimmed |
| `./libngui/libngui/look/flat/private/flat_control_look.hpp` | 2 | Darstellung und Konvertierungen · 307 Z., 0 K, 4 M | skimmed |
| `./libngui/libngui/look/hsl.cpp` | 2 | Darstellung und Konvertierungen · 103 Z., 9 K | skimmed |
| `./libngui/libngui/look/palette.hpp` | 2 | Darstellung und Konvertierungen · 157 Z., 10 K, 1 I, 3 M | skimmed |
| `./libngui/libngui/look/private/decorator.hpp` | 2 | Darstellung und Konvertierungen · 224 Z., 4 K, 2 M | skimmed |
| `./libngui/libngui/look/window_decorator.cpp` | 2 | Darstellung und Konvertierungen · 139 Z., 9 K, 2 M | skimmed |
| `./libngui/libngui/look/window_decorator.hpp` | 2 | Darstellung und Konvertierungen · 259 Z., 17 K, 6 M | skimmed |
| `./libngui/libngui/message_filter.hpp` | 2 | Nachrichtenformat und Feldzugriffe · 137 Z., 9 K, 4 M | skimmed |
| `./libngui/libngui/platform/cpu_presenter.cpp` | 2 | Plattformzustand · 78 Z., 6 K, 4 M | skimmed |
| `./libngui/libngui/platform/sdl3/dbus.cpp` | 2 | Native Ressourcen und Ereignisse · 106 Z., 4 K, 2 I | skimmed |
| `./libngui/libngui/platform/sdl3/private/sdl_events.hpp` | 2 | Native Ressourcen und Ereignisse · 55 Z., 6 K, 2 M | skimmed |
| `./libngui/libngui/platform/sdl_platform.hpp` | 2 | Plattformzustand · 188 Z., 23 K, 11 M | skimmed |
| `./libngui/libngui/print/print_panels.cpp` | 2 | Ausgabe, Abbruch und Abschluss · 380 Z., 25 K, 8 M | skimmed |
| `./libngui/libngui/private/application_private.hpp` | 2 | API und lokale Logik · 60 Z., 5 K, 4 M | skimmed |
| `./libngui/libngui/private/environment.hpp` | 2 | API und lokale Logik · 69 Z., 11 K, 11 M | skimmed |
| `./libngui/libngui/private/screen_frame.hpp` | 2 | API und lokale Logik · 40 Z., 5 K | skimmed |
| `./libngui/libngui/property_info.cpp` | 2 | API und lokale Logik · 141 Z., 12 K, 7 M | skimmed |
| `./libngui/libngui/text/font_source.hpp` | 2 | Textdaten und Lebensdauer · 141 Z., 25 K, 2 I, 6 M | skimmed |
| `./libngui/libngui/text/text_layout.hpp` | 2 | Textdaten und Lebensdauer · 385 Z., 14 K, 6 M | skimmed |
| `./libngui/libngui/text/truncate_string.cpp` | 2 | Textdaten und Lebensdauer · 244 Z., 25 K, 10 M | skimmed |
| `./libngui/libngui/text/unicode_block.hpp` | 2 | Textdaten und Lebensdauer · 324 Z., 6 K | skimmed |
| `./libngui/libngui/widgets/button.hpp` | 2 | Widgetzustand und Ereignisse · 204 Z., 25 K, 1 I, 11 M | skimmed |
| `./libngui/libngui/widgets/check_box.hpp` | 2 | Widgetzustand und Ereignisse · 164 Z., 22 K, 9 M | skimmed |
| `./libngui/libngui/widgets/color_control.hpp` | 2 | Widgetzustand und Ereignisse · 247 Z., 22 K, 5 M | skimmed |
| `./libngui/libngui/widgets/label.hpp` | 2 | Widgetzustand und Ereignisse · 126 Z., 6 K, 9 M | skimmed |
| `./libngui/libngui/widgets/list_item.hpp` | 2 | Widgetzustand und Ereignisse · 147 Z., 7 K, 7 M | skimmed |
| `./libngui/libngui/widgets/menu_bar.hpp` | 2 | Widgetzustand und Ereignisse · 200 Z., 25 K, 1 I, 9 M | skimmed |
| `./libngui/libngui/widgets/menu_field_bar.cpp` | 2 | Widgetzustand und Ereignisse · 212 Z., 14 K | skimmed |
| `./libngui/libngui/widgets/menu_symbols.cpp` | 2 | Widgetzustand und Ereignisse · 264 Z., 5 K, 1 S, 2 M | skimmed |
| `./libngui/libngui/widgets/option_control.cpp` | 2 | Widgetzustand und Ereignisse · 102 Z., 7 K, 8 M | skimmed |
| `./libngui/libngui/widgets/option_control.hpp` | 2 | Widgetzustand und Ereignisse · 146 Z., 19 K, 11 M | skimmed |
| `./libngui/libngui/widgets/option_pop_up.cpp` | 2 | Widgetzustand und Ereignisse · 283 Z., 25 K, 10 M | skimmed |
| `./libngui/libngui/widgets/picture_button.cpp` | 2 | Widgetzustand und Ereignisse · 210 Z., 18 K, 4 M | skimmed |
| `./libngui/libngui/widgets/picture_button.hpp` | 2 | Widgetzustand und Ereignisse · 163 Z., 25 K, 6 M | skimmed |
| `./libngui/libngui/widgets/pop_up_menu.cpp` | 2 | Widgetzustand und Ereignisse · 146 Z., 15 K, 2 M | skimmed |
| `./libngui/libngui/widgets/pop_up_menu.hpp` | 2 | Widgetzustand und Ereignisse · 133 Z., 12 K, 1 I, 6 M | skimmed |
| `./libngui/libngui/widgets/private/column_list_view_private.hpp` | 2 | Widgetzustand und Ereignisse · 124 Z., 0 K | skimmed |
| `./libngui/libngui/widgets/private/menu_private.hpp` | 2 | Widgetzustand und Ereignisse · 123 Z., 5 K, 6 M | skimmed |
| `./libngui/libngui/widgets/private/menu_tracker.hpp` | 2 | Widgetzustand und Ereignisse · 164 Z., 5 K, 9 M | skimmed |
| `./libngui/libngui/widgets/private/text_style_buffer.hpp` | 2 | Widgetzustand und Ereignisse · 89 Z., 1 K | skimmed |
| `./libngui/libngui/widgets/private/tool_tip_popup.hpp` | 2 | Widgetzustand und Ereignisse · 90 Z., 3 K, 4 M | skimmed |
| `./libngui/libngui/widgets/radio_button.hpp` | 2 | Widgetzustand und Ereignisse · 126 Z., 14 K, 10 M | skimmed |
| `./libngui/libngui/widgets/scroll_view.hpp` | 2 | Widgetzustand und Ereignisse · 177 Z., 24 K, 8 M | skimmed |
| `./libngui/libngui/widgets/separator.hpp` | 2 | Widgetzustand und Ereignisse · 179 Z., 17 K, 9 M | skimmed |
| `./libngui/libngui/widgets/spinner.hpp` | 2 | Wertebereich und Arithmetik · 134 Z., 19 K, 1 I, 11 M | skimmed |
| `./libngui/libngui/widgets/string_item.cpp` | 2 | Widgetzustand und Ereignisse · 109 Z., 4 K, 3 M | skimmed |
| `./libngui/libngui/widgets/switch.cpp` | 2 | Widgetzustand und Ereignisse · 220 Z., 18 K, 7 M | skimmed |
| `./libngui/libngui/widgets/tool_tip.hpp` | 2 | Widgetzustand und Ereignisse · 172 Z., 10 K, 1 I, 11 M | skimmed |
| `./libngui/libngui/compat/point.cpp` | 1 | Darstellung und Konvertierungen · 69 Z., 0 K | skimmed |
| `./libngui/libngui/compat/private/bitmap.hpp` | 1 | Darstellung und Konvertierungen · 38 Z., 1 K | skimmed |
| `./libngui/libngui/compat/private/control_look.hpp` | 1 | Darstellung und Konvertierungen · 34 Z., 0 K | skimmed |
| `./libngui/libngui/compat/private/gradient.hpp` | 1 | Darstellung und Konvertierungen · 71 Z., 4 K | skimmed |
| `./libngui/libngui/compat/private/point.hpp` | 1 | Darstellung und Konvertierungen · 57 Z., 0 K | skimmed |
| `./libngui/libngui/compat/private/shape.hpp` | 1 | Darstellung und Konvertierungen · 59 Z., 4 K | skimmed |
| `./libngui/libngui/compat/private/string.hpp` | 1 | Darstellung und Konvertierungen · 24 Z., 0 K | skimmed |
| `./libngui/libngui/error.cpp` | 1 | API und lokale Logik · 41 Z., 1 K | skimmed |
| `./libngui/libngui/gfx/dump.hpp` | 1 | Zeichnen und Datenrepräsentation · 50 Z., 3 K, 2 I | skimmed |
| `./libngui/libngui/gfx/extension/backend.cpp` | 1 | Zeichnen und Datenrepräsentation · 64 Z., 2 K, 3 M | skimmed |
| `./libngui/libngui/gfx/extension/native_window.hpp` | 1 | Zeichnen und Datenrepräsentation · 48 Z., 2 K | skimmed |
| `./libngui/libngui/gfx/glyph_run.hpp` | 1 | Zeichnen und Datenrepräsentation · 52 Z., 1 K, 7 M | skimmed |
| `./libngui/libngui/gfx/insets.hpp` | 1 | Zeichnen und Datenrepräsentation · 38 Z., 1 K | skimmed |
| `./libngui/libngui/gfx/line.hpp` | 1 | Zeichnen und Datenrepräsentation · 33 Z., 0 K | skimmed |
| `./libngui/libngui/gfx/paint.hpp` | 1 | Zeichnen und Datenrepräsentation · 74 Z., 4 K | skimmed |
| `./libngui/libngui/gfx/picture.cpp` | 1 | Zeichnen und Datenrepräsentation · 51 Z., 2 K | skimmed |
| `./libngui/libngui/gfx/private/color_conversion.hpp` | 1 | Zeichnen und Datenrepräsentation · 39 Z., 3 K, 3 M | skimmed |
| `./libngui/libngui/gfx/private/display_list_builder.hpp` | 1 | Zeichnen und Datenrepräsentation · 70 Z., 1 K, 1 I, 5 M | skimmed |
| `./libngui/libngui/gfx/private/dump_number.hpp` | 1 | Zeichnen und Datenrepräsentation · 34 Z., 4 K, 1 I | skimmed |
| `./libngui/libngui/gfx/private/embedded_icons.hpp` | 1 | Zeichnen und Datenrepräsentation · 23 Z., 0 K, 8 M | skimmed |
| `./libngui/libngui/gfx/private/png_writer.hpp` | 1 | Zeichnen und Datenrepräsentation · 27 Z., 3 K, 3 M | skimmed |
| `./libngui/libngui/gfx/rrect.cpp` | 1 | Zeichnen und Datenrepräsentation · 64 Z., 4 K | skimmed |
| `./libngui/libngui/gfx/rrect.hpp` | 1 | Zeichnen und Datenrepräsentation · 64 Z., 1 K | skimmed |
| `./libngui/libngui/gfx/size.hpp` | 1 | Zeichnen und Datenrepräsentation · 53 Z., 3 K | skimmed |
| `./libngui/libngui/invoker.cpp` | 1 | API und lokale Logik · 66 Z., 1 K, 1 I | skimmed |
| `./libngui/libngui/layout/abstract_layout_item.hpp` | 1 | Geometrie und Indizes · 78 Z., 0 K | skimmed |
| `./libngui/libngui/layout/card_view.hpp` | 1 | Geometrie und Indizes · 42 Z., 3 K, 4 M | skimmed |
| `./libngui/libngui/layout/grid_view.hpp` | 1 | Geometrie und Indizes · 55 Z., 3 K, 3 M | skimmed |
| `./libngui/libngui/layout/layout_context.cpp` | 1 | Geometrie und Indizes · 53 Z., 4 K | skimmed |
| `./libngui/libngui/layout/layout_context.hpp` | 1 | Geometrie und Indizes · 64 Z., 1 K, 8 M | skimmed |
| `./libngui/libngui/layout/layouter.cpp` | 1 | Geometrie und Indizes · 71 Z., 4 K | skimmed |
| `./libngui/libngui/layout/private/collapsing_layouter.hpp` | 1 | Geometrie und Indizes · 68 Z., 1 K, 4 M | skimmed |
| `./libngui/libngui/layout/private/one_element_layouter.hpp` | 1 | Geometrie und Indizes · 44 Z., 0 K | skimmed |
| `./libngui/libngui/layout/private/simple_layouter.hpp` | 1 | Geometrie und Indizes · 71 Z., 0 K, 7 M | skimmed |
| `./libngui/libngui/layout/private/view_layout_item.hpp` | 1 | Geometrie und Indizes · 53 Z., 1 K | skimmed |
| `./libngui/libngui/locale/private/languages.hpp` | 1 | Formatierung und Parsing · 38 Z., 2 K, 7 M | skimmed |
| `./libngui/libngui/locale/private/number_grouping.hpp` | 1 | Formatierung und Parsing · 32 Z., 0 K, 3 M | skimmed |
| `./libngui/libngui/locale/private/plural_forms.hpp` | 1 | Formatierung und Parsing · 79 Z., 3 K, 2 M | skimmed |
| `./libngui/libngui/look/be/be_look.cpp` | 1 | Darstellung und Konvertierungen · 32 Z., 0 K | skimmed |
| `./libngui/libngui/look/be/private/be_decorator.hpp` | 1 | Darstellung und Konvertierungen · 53 Z., 0 K | skimmed |
| `./libngui/libngui/look/be_look.hpp` | 1 | Darstellung und Konvertierungen · 30 Z., 0 K, 1 M | skimmed |
| `./libngui/libngui/look/flat/flat_look.cpp` | 1 | Darstellung und Konvertierungen · 26 Z., 0 K | skimmed |
| `./libngui/libngui/look/flat/private/flat_decorator.hpp` | 1 | Darstellung und Konvertierungen · 51 Z., 1 K | skimmed |
| `./libngui/libngui/look/flat_look.hpp` | 1 | Darstellung und Konvertierungen · 34 Z., 1 K, 1 M | skimmed |
| `./libngui/libngui/look/haiku/haiku_look.cpp` | 1 | Darstellung und Konvertierungen · 26 Z., 0 K | skimmed |
| `./libngui/libngui/look/haiku/private/haiku_decorator.hpp` | 1 | Darstellung und Konvertierungen · 53 Z., 0 K | skimmed |
| `./libngui/libngui/look/haiku_look.hpp` | 1 | Darstellung und Konvertierungen · 28 Z., 1 K, 1 M | skimmed |
| `./libngui/libngui/look/material.hpp` | 1 | Darstellung und Konvertierungen · 25 Z., 1 K | skimmed |
| `./libngui/libngui/look/private/drawing_engine.hpp` | 1 | Darstellung und Konvertierungen · 45 Z., 0 K | skimmed |
| `./libngui/libngui/look/private/hsl.hpp` | 1 | Darstellung und Konvertierungen · 29 Z., 0 K | skimmed |
| `./libngui/libngui/message_filter.cpp` | 1 | Nachrichtenformat und Feldzugriffe · 66 Z., 2 K | skimmed |
| `./libngui/libngui/platform/cpu_presenter.hpp` | 1 | Plattformzustand · 48 Z., 3 K, 2 I, 4 M | skimmed |
| `./libngui/libngui/platform/sdl3/private/accesskit.hpp` | 1 | Native Ressourcen und Ereignisse · 38 Z., 3 K | skimmed |
| `./libngui/libngui/platform/sdl3/private/accesskit_tree.hpp` | 1 | Native Ressourcen und Ereignisse · 37 Z., 3 K | skimmed |
| `./libngui/libngui/platform/sdl3/private/dbus.hpp` | 1 | Native Ressourcen und Ereignisse · 64 Z., 0 K | skimmed |
| `./libngui/libngui/platform/sdl3/private/dbus_notifications.hpp` | 1 | Native Ressourcen und Ereignisse · 54 Z., 1 K, 7 M | skimmed |
| `./libngui/libngui/platform/sdl3/private/drop_payload.hpp` | 1 | Native Ressourcen und Ereignisse · 24 Z., 0 K | skimmed |
| `./libngui/libngui/platform/sdl3/private/frame_hit.hpp` | 1 | Native Ressourcen und Ereignisse · 53 Z., 4 K | skimmed |
| `./libngui/libngui/platform/sdl3/private/linux_input_shape.hpp` | 1 | Native Ressourcen und Ereignisse · 48 Z., 3 K | skimmed |
| `./libngui/libngui/platform/sdl3/private/system_accent.hpp` | 1 | Native Ressourcen und Ereignisse · 47 Z., 1 K, 4 M | skimmed |
| `./libngui/libngui/platform/sdl3/private/window_stacking.hpp` | 1 | Native Ressourcen und Ereignisse · 37 Z., 2 K | skimmed |
| `./libngui/libngui/platform/sdl3/private/x11_drag_drop.hpp` | 1 | Native Ressourcen und Ereignisse · 53 Z., 4 K | skimmed |
| `./libngui/libngui/print/private/print_panels.hpp` | 1 | Ausgabe, Abbruch und Abschluss · 38 Z., 2 K, 1 M | skimmed |
| `./libngui/libngui/print/private/system_printers.hpp` | 1 | Ausgabe, Abbruch und Abschluss · 62 Z., 3 K, 9 M | skimmed |
| `./libngui/libngui/private/drag_data.hpp` | 1 | API und lokale Logik · 25 Z., 0 K, 3 M | skimmed |
| `./libngui/libngui/private/frame_trace.hpp` | 1 | API und lokale Logik · 27 Z., 3 K, 1 I, 2 M | skimmed |
| `./libngui/libngui/private/function_symbol.hpp` | 1 | API und lokale Logik · 23 Z., 0 K, 1 M | skimmed |
| `./libngui/libngui/private/mime_table.hpp` | 1 | API und lokale Logik · 25 Z., 0 K, 5 M | skimmed |
| `./libngui/libngui/private/platform_event.hpp` | 1 | API und lokale Logik · 28 Z., 0 K | skimmed |
| `./libngui/libngui/private/process_info.hpp` | 1 | API und lokale Logik · 19 Z., 1 K, 2 I | skimmed |
| `./libngui/libngui/private/scripting_support.hpp` | 1 | API und lokale Logik · 47 Z., 2 K | skimmed |
| `./libngui/libngui/private/view_private.hpp` | 1 | API und lokale Logik · 31 Z., 1 K | skimmed |
| `./libngui/libngui/private/view_text.hpp` | 1 | API und lokale Logik · 54 Z., 1 K, 4 M | skimmed |
| `./libngui/libngui/private/window_list.hpp` | 1 | API und lokale Logik · 61 Z., 1 K | skimmed |
| `./libngui/libngui/remote/details/hey.hpp` | 1 | Protokoll, Wartezeiten und I/O · 67 Z., 2 K, 5 M | skimmed |
| `./libngui/libngui/svg/media_queries.hpp` | 1 | API und lokale Logik · 38 Z., 2 K, 2 M | skimmed |
| `./libngui/libngui/svg/private/icon_gamma.hpp` | 1 | API und lokale Logik · 38 Z., 0 K, 2 M | skimmed |
| `./libngui/libngui/text/font_source.cpp` | 1 | Textdaten und Lebensdauer · 31 Z., 4 K | skimmed |
| `./libngui/libngui/text/private/embedded_fonts.hpp` | 1 | Textdaten und Lebensdauer · 21 Z., 0 K, 7 M | skimmed |
| `./libngui/libngui/text/private/truncate_string.hpp` | 1 | Textdaten und Lebensdauer · 32 Z., 0 K, 4 M | skimmed |
| `./libngui/libngui/version.cpp` | 1 | API und lokale Logik · 13 Z., 0 K | skimmed |
| `./libngui/libngui/version.hpp.in` | 1 | API und lokale Logik · 38 Z., 1 K | skimmed |
| `./libngui/libngui/widgets/private/control_icon.hpp` | 1 | Widgetzustand und Ereignisse · 44 Z., 1 K | skimmed |
| `./libngui/libngui/widgets/private/menu_field_bar.hpp` | 1 | Widgetzustand und Ereignisse · 61 Z., 0 K | skimmed |
| `./libngui/libngui/widgets/private/menu_symbols.hpp` | 1 | Widgetzustand und Ereignisse · 39 Z., 0 K | skimmed |
| `./libngui/libngui/widgets/private/text_input.hpp` | 1 | Widgetzustand und Ereignisse · 55 Z., 0 K, 4 M | skimmed |
| `./libngui/libngui/widgets/separator_item.hpp` | 1 | Widgetzustand und Ereignisse · 39 Z., 0 K | skimmed |
| `./libngui/libngui/widgets/string_item.hpp` | 1 | Widgetzustand und Ereignisse · 70 Z., 4 K, 4 M | skimmed |

## 5. Findings as a checklist

Die Reihenfolge folgt der erwartbaren Auswirkung und der Häufigkeit des konkreten Auslösers. Die Testbelege in Abschnitt 1 sind über die laufende Nummer zugeordnet.

**Nachtrag zum Fix-Stand (19.12.2026, PR #461, Branch `fix/defects-2026-12-19`).** Alle 17 Befunde wurden am Code nachvollzogen und bestätigt; alle sind behoben, die offene Frage 18 ebenfalls. Kein Befund blieb ohne Fix. Die Einträge sind abgehakt und tragen je eine Zeile **Fix** mit Änderung und Test. Abweichungen vom vorgeschlagenen Vorgehen und bewusst nicht Geändertes sind dort und in Abschnitt 6 begründet.

- **Reproduktion.** Für Nr. 1 bis 15 und Nr. 18 gibt es je einen neuen oder erweiterten Test, der ohne den Fix fehlschlägt (Fehlerbild in der Fix-Zeile). Nr. 16 ändert die Erwartung zweier vorhandener Tests, Nr. 17 ist Dokumentation. Die Aussage »keine dynamisch bestätigten Befunde« in Abschnitt 3 beschreibt den Stand der Analyse, nicht den nach dem Fix.
- **Prüfung der Fixes, lokal unter Linux x86_64.** GCC 13 mit ASan und UBSan (1367 Tests), die Skia-Konfiguration (1579 Tests) und Clang 20 (1367 Tests) laufen ohne Fehlschlag; die neuen Tests zusätzlich unter Valgrind ohne Meldung. clang-tidy auf den geänderten Dateien, clang-format, Testkatalog, Layout- und SDL-Grenzprüfung sind sauber.
- **Windows und macOS.** Beide sind lokal nicht geprüft; das leistet die CI. Der Lauf von PR #461 zum Stand `ad8a6dff` (19.12.2026) war vollständig grün: Linux mit GCC 13/14 und Clang 19/20, Windows mit MSVC 2022 (statisch, DLLs, Skia), macOS mit Apple Clang (mit und ohne Skia), dazu der clang-tidy-Lauf über die ganze Bibliothek; die Protokolle enthalten keine Compiler-Warnung. Der Hardlink-Test zu Nr. 6 lief dabei nur unter POSIX; unter Windows läuft er erst seit PR #462.

### 🔴 Critical

- [x] 1. [./libngui/libngui/window.cpp:1734] {Critical} {Confidence: high} {Runtime defect} {lifetime & memory}
  - **Fix:** PR #461 (`fix/defects-2026-12-19`): Befund bestätigt. `Window::pulse()` listet die Views mit `pulse_needed` zuerst auf und ruft die Hooks erst danach auf (`visit_views_that_stay()`). Hat ein Hook Views aus dem Fenster gelöst (`views_detached_`), wird der Rest der Liste unter den Views gesucht, die das Fenster jetzt hat; gelöste oder zerstörte Views werden nicht mehr angefasst. Test `WindowPlacementTest.AViewMayEndItselfInItsPulse` (heap-use-after-free unter ASan ohne den Fix). Derselbe Ablauf bestand bei drei weiteren Durchläufen, siehe Abschnitt 6, Muster 1.
  - Ein Pulse kann auf eine bereits zerstörte View zugreifen. Der Baumdurchlauf verwendet denselben Zeiger nach dem virtuellen Aufruf weiter.
    - Violated contract/invariant: `./libngui/libngui/view.hpp:216-217` und `./libngui/libngui/view.hpp:275-283` übertragen beim Entfernen den Besitz. `./libngui/libngui/view.hpp:958-960` erlaubt einen Pulse-Hook. Ein Zugriff auf Mitglieder setzt ein lebendes Objekt voraus (C++23 [basic.life]).
    - Feasible path: Fenster mit aktivem Puls und angehängtem Kind mit `pulse_needed` → `./libngui/libngui/window.cpp:2004` → `./libngui/libngui/window.cpp:1807` → `./libngui/libngui/window.cpp:1732`. Das Kind beendet seine Anzeige im Hook durch `remove_self()` und lässt den zurückgegebenen Besitzer beim Verlassen des Hooks verfallen (`./libngui/libngui/view.cpp:131-159`). `./libngui/libngui/window.cpp:2447-2485` bereinigt Fensterreferenzen. Der lokale Zeiger bleibt stehen. Die verzögerte Bereinigung in `./libngui/libngui/window.cpp:1948-1961` umfasst diesen zurückgegebenen Besitzer nicht. Die Schleifenbedingung ruft darauf `count_children()` auf und liest den zerstörten Vektor (`./libngui/libngui/view.cpp:164-165`).
    - Triggering condition & premises: Reguläre, selbst auslaufende Anzeige im Fensterthread. Das Kind ist dynamisch angelegt, der Hook benutzt es nach der Entfernung nicht mehr. Kein Threadwechsel nötig.
    - Evidence status: static argument, Linux x86_64, GCC 13.3, RelWithDebInfo. Kein lokaler Reproduktionslauf.
    - Impact: Use-after-free, undefiniertes Verhalten bis zum Absturz im Ereignisthread.
  - Fix strategy: Den Durchlauf bei einer Änderung der Baumstruktur unterbrechen und nur über erneut geprüfte, lebende Knoten fortsetzen. Alternativ die Zerstörung bis nach dem Durchlauf aufschieben.

- [x] 2. [./libngui/libngui/view.cpp:1752] {Critical} {Confidence: high} {Runtime defect} {lifetime & memory}
  - **Fix:** PR #461 (`fix/defects-2026-12-19`): Befund bestätigt. `View::layout_tree()` läuft über eine Momentaufnahme der Kindzeiger und sucht jedes Kind vor dem Besuch in der aktuellen Liste (`for_each_child_still_there()`). Das ist die im Befund genannte Schutzlogik aus `resize_by()`, jetzt als gemeinsamer Helfer beider Funktionen. Test `ViewTest.ALayoutHookMayChangeTheSiblingsThatFollow` (der Hook entfernt ein Geschwister und fügt acht hinzu; heap-use-after-free unter ASan ohne den Fix).
  - Beim Layout kann der nächste Geschwisterzugriff freigegebenen Vektorspeicher lesen. Eine Schleife behält ihre Iteratoren über verändernde Hooks hinweg.
    - Violated contract/invariant: `./libngui/libngui/view.hpp:897-901` und `./libngui/libngui/view.hpp:1017-1018` beschreiben den rekursiven Durchlauf und den Abschluss-Hook. Für `children_` (`./libngui/libngui/view.hpp:1087`) invalidiert eine Reallokation sämtliche Iteratoren (C++23 [vector.modifiers]).
    - Feasible path: Ein Elternobjekt ohne Layoutmanager hat zwei sichtbare Kinder. `layout(true)` (`./libngui/libngui/view.cpp:1697`) betritt die Schleife `./libngui/libngui/view.cpp:1752-1755`. Das erste Kind fügt in `layout_changed()` (`./libngui/libngui/view.cpp:1758`) einmalig ein drittes Kind beim Elternobjekt ein. `add_child` → `./libngui/libngui/view.cpp:91-95` → `./libngui/libngui/view.cpp:122` verschiebt den Vektor. Beim Rücksprung wird der alte Iterator weitergeschaltet und der zweite Eintrag daraus gelesen.
    - Triggering condition & premises: Ein Thread, gültiger Neuzugang, gefüllte Kapazität. Bei libstdc++ 13 erreichen zwei aufeinanderfolgende Einfügungen in den leeren Vektor Größe und Kapazität zwei. Auch ein Einfügen vor dem aktuellen Kind invalidiert dessen Iterator.
    - Evidence status: static argument, Linux x86_64, GCC 13.3, RelWithDebInfo. Kein lokaler Reproduktionslauf.
    - Impact: Undefiniertes Verhalten beim dynamischen Umbau einer Oberfläche, möglicher Absturz.
  - Fix strategy: Änderungen während der Rekursion erfassen und den Durchlauf bei Bedarf neu aufsetzen. Vorhandene Schutzlogik für veränderliche Kindlisten in `./libngui/libngui/view.cpp:277-284` als Vergleich prüfen.

- [x] 3. [./libngui/libngui/clock.cpp:40] {Critical} {Confidence: high} {Runtime defect} {concurrency}
  - **Fix:** PR #461 (`fix/defects-2026-12-19`): Befund bestätigt, für `ManualClock` und `SystemClock`. `cancel()` löst den Timer unter dem Mutex aus der Sammlung und zerstört die Aktion erst nach der Freigabe; `run()` und `advance()` zerstören die ausgeführte Aktion vor dem erneuten Sperren; `~SystemClock` zerstört verbliebene Aktionen nach dem Ende seines Threads. `Clock::schedule()` sagt zu, dass die Aktion ohne Sperre zerstört wird. Test `ClockTest.AnActionMayCancelTimersWhenItIsDestroyed` (beide Uhren; ohne den Fix Selbstblockade, der Test bricht nach 10 s ab).
  - Das Abbestellen eines Timers kann den aufrufenden Thread dauerhaft blockieren. Der letzte Besitzer eines weiteren Timers wird unter dem Uhr-Mutex zerstört.
    - Violated contract/invariant: `cancel` soll einen ausstehenden Timer entfernen (`./libngui/libngui/clock.hpp:59-64`). Der Runner beendet sich im Destruktor (`./libngui/libngui/message_runner.hpp:44-50`). Einen selbst gehaltenen nicht rekursiven `std::mutex` erneut zu sperren verletzt [thread.mutex.requirements.mutex] und [thread.mutex.class].
    - Feasible path: Ein gültiger `MessageRunner` plant Timer A auf einer lebenden `ManualClock` (`./libngui/libngui/message_runner.cpp:101-112`, `./libngui/libngui/message_runner.cpp:68-74`). Die Aktion eines zweiten Timers B hält den letzten starken Verweis auf den Runner. `cancel(B)` sperrt `./libngui/libngui/clock.cpp:144-146` und löscht B in `./libngui/libngui/clock.cpp:40`. Die Freigabe der Aktion zerstört den Runner, dessen Destruktor `./libngui/libngui/message_runner.cpp:114-119` wiederum `cancel(A)` auf derselben Uhr aufruft.
    - Triggering condition & premises: Beide Timer stehen noch aus, positiver Takt, gültiger Empfänger. Ein Thread reicht. Der Verweis von A auf den Zustand ist schwach. Auch `SystemClock::cancel` benutzt denselben Löschpfad (`./libngui/libngui/clock.cpp:86-88`).
    - Evidence status: static argument, Linux x86_64, GCC 13.3, RelWithDebInfo. Kein lokaler Reproduktionslauf.
    - Impact: Selbstblockade mit dem üblichen Linux-Mutex, formal undefiniertes Verhalten. Bei der Systemuhr können weitere Timer stehen bleiben.
  - Fix strategy: Aktionen unter dem Mutex aus der Sammlung lösen und erst nach dessen Freigabe zerstören. Das gilt auch für abgelaufene Aktionen nach dem erneuten Sperren in `./libngui/libngui/clock.cpp:126` und `./libngui/libngui/clock.cpp:168`.

### 🟠 High

- [x] 4. [./libngui/libngui/message.cpp:1245] {High} {Confidence: high} {Runtime defect} {lifetime & memory}
  - **Fix:** PR #461 (`fix/defects-2026-12-19`): Befund bestätigt; `remove_data()` hatte denselben Ablauf (das geleerte Feld wurde über den Namen entfernt, den der letzte Wert trug). `set_strings()` ersetzt die Einträge des vorhandenen Feldes und behält dessen Identität; `remove_data()` löscht das geleerte Feld über seine Adresse. Test `MessageTest.ANameMayBeAViewIntoTheMessage` (heap-use-after-free unter ASan ohne den Fix).
  - `set_strings` kann beim Ersetzen eines Feldes seinen eigenen Feldnamen freigeben und danach aus dem freigegebenen Speicher kopieren.
    - Violated contract/invariant: `./libngui/libngui/message.hpp:130-131` begrenzt die Sicht auf den Zeitpunkt der Änderung. `./libngui/libngui/message.hpp:1469-1478` verlangt Ersatz unter dem übergebenen nichtleeren Namen. Die Implementierung benötigt den Namen über den Änderungszeitpunkt hinaus.
    - Feasible path: Ein einziges Stringfeld hat als Namen und als Wert dieselbe lange Zeichenfolge. `find_string` liefert eine Sicht auf den Wert (`./libngui/libngui/message.cpp:1025`, `./libngui/libngui/message.cpp:1106-1107`). Diese beim Eintritt gültige Sicht dient als Name für `set_strings` mit einer externen, nichtleeren Liste. `./libngui/libngui/message.cpp:1245` → `./libngui/libngui/message.cpp:919` zerstört das Feld samt Wert. `./libngui/libngui/message.cpp:1247` → `./libngui/libngui/message.cpp:1205-1209` → `./libngui/libngui/message.cpp:1042` → `./libngui/libngui/message.cpp:965` kopiert den alten Namen.
    - Triggering condition & premises: Seltene, zulässige Überlappung von Eingabe und internem Wert. 64 ASCII-Zeichen genügen für Heap-Speicher. Zwischen Lesen und Aufruf gibt es keine Veränderung durch den Aufrufer.
    - Evidence status: static argument, Linux x86_64, GCC 13.3, RelWithDebInfo. Kein lokaler Reproduktionslauf.
    - Impact: Use-after-free beim Kopieren, beschädigter Feldname oder Absturz.
  - Fix strategy: Den Namen vor jeder invalidierenden Mutation sichern oder das vorhandene Feld unter Beibehaltung seiner Identität ersetzen.

- [x] 5. [./libngui/libngui/clipboard.cpp:120] {High} {Confidence: high} {Runtime defect} {concurrency}
  - **Fix:** PR #461 (`fix/defects-2026-12-19`): Befund bestätigt. `commit()` hält für Vergleich und Veröffentlichung einen `Locker` des gemeinsamen Stores, sodass die Commits eines Namens nacheinander laufen; der zweite sieht die Version des ersten und meldet `conflict`. Der `Locker` bedient beim Warten die Arbeit des Hauptthreads wie die Sperre des Clipboards selbst. `clipboard.hpp` sagt die Reihenfolge zu. Test `ClipboardTest.OfTwoConditionalCommitsAtOnceOneSucceeds` (ohne den Fix meldeten in 1814 von 2000 Runden beide Commits Erfolg).
  - Zwei bedingte Veröffentlichungen können trotz derselben Ausgangsversion beide Erfolg melden. Vergleich und Schreiben verwenden getrennte kritische Abschnitte.
    - Violated contract/invariant: Gleiche Namen teilen ihren Inhalt (`./libngui/libngui/clipboard.hpp:30`). `commit(true)` muss eine Änderung seit dem Abruf mit `conflict` melden (`./libngui/libngui/clipboard.hpp:87-96`).
    - Feasible path: Zwei Instanzen mit demselben privaten Namen teilen den Store (`./libngui/libngui/clipboard.cpp:49-65`). A und B sperren jeweils ihre Instanz und laden Version 0 (`./libngui/libngui/clipboard.cpp:83-89`, `./libngui/libngui/clipboard.cpp:161-163`). Beide lesen in `./libngui/libngui/clipboard.cpp:78-80` unter dem Store-Mutex die 0 und bestehen `./libngui/libngui/clipboard.cpp:120`. A publiziert Version 1, dann B ohne erneuten Vergleich Version 2 (`./libngui/libngui/clipboard.cpp:186-190`).
    - Triggering condition & premises: Zwei Threads, verschiedene Inhalte, beide Prüfungen vor dem ersten Schreiben. Bereits ohne System-Clipboard und ohne Betriebssystemzugriff möglich. Die Einzelzugriffe sind synchronisiert.
    - Evidence status: static argument, Linux x86_64, GCC 13.3, RelWithDebInfo. Kein lokaler Reproduktionslauf.
    - Impact: Verlorene Änderung bei scheinbar erfolgreicher Konfliktprüfung. Eine logische Race Condition, kein belegtes C++-Datenrennen.
  - Fix strategy: Vergleich und Veröffentlichung pro Name gemeinsam serialisieren. Für externe Clipboard-Aufrufe eine Reservierung mit klar definiertem Fehlerfall vorsehen.

- [x] 6. [./libngui/libngui/remote/recording.cpp:514] {High} {Confidence: high} {Runtime defect} {persistence & I/O}
  - **Fix:** PR #461 (`fix/defects-2026-12-19`): Befund bestätigt. `save()` entfernt einen vorhandenen Zwischennamen und legt die Datei exklusiv neu an (`O_EXCL`; unter Windows darf der Name nicht existieren); im Fehlerfall entfernt es sie nur, wenn es sie selbst angelegt hat. Damit ist auch ein symbolischer Link unter dem Zwischennamen abgedeckt, dem `save()` zuvor folgte und den es anschließend über das Ziel umbenannte. Tests `RecordingTest.ASaveWritesAFileOfItsOwn` (Hardlink unter dem Zwischennamen, alle Plattformen; ohne den Fix war der alte Inhalt über den Hardlink überschrieben) und `RecordingTest.ASaveReplacesASymbolicLinkAtItsPartName` (POSIX; ohne den Fix war die Datei hinter dem symbolischen Link überschrieben, und das Ziel war selbst der Link). In PR #461 waren beide ein einziger POSIX-Test; PR #462 hat ihn geteilt, damit der Windows-Zweig nicht nur übersetzt, sondern auch ausgeführt wird. Unter Windows sind Prüfen und Anlegen zwei Schritte und nicht wie `O_EXCL` einer.
  - Ein fehlgeschlagener Speichervorgang kann die bisherige Aufnahme zerstören. Der feste Zwischenname wird ohne Prüfung der Dateiidentität abgeschnitten.
    - Violated contract/invariant: `./libngui/libngui/remote/recording.hpp:97-105` garantiert, dass bei `io_error` das alte Ziel unverändert bleibt.
    - Feasible path: `Recording::save` bildet `path.part` (`./libngui/libngui/remote/recording.cpp:502-514`). Existiert dieser Name als weiterer Hardlink auf die alte Zieldatei, kürzt `open_private` mit `O_TRUNC` (`./libngui/libngui/remote/recording.cpp:162`) bereits das Ziel. Ein kurzer Schreibvorgang oder Fehler beim Schließen führt über `./libngui/libngui/remote/recording.cpp:515-530` zum Entfernen des Zwischennamens und `io_error`. Der gemeinsame Inode bleibt gekürzt.
    - Triggering condition & premises: Seltener Linux-Dateisystemfall mit beschreibbaren Hardlinks und anschließendem Schreibfehler, etwa durch ein Dateigrößenlimit von acht Bytes bei größerer Aufnahme und behandeltem SIGXFSZ. Kein konkurrierender Prozess erforderlich.
    - Evidence status: static argument, Linux x86_64, GCC 13.3, RelWithDebInfo. Kein lokaler Reproduktionslauf.
    - Impact: Irreversibler Verlust der alten Aufnahme trotz gemeldetem Fehler. Die seltene Kombination begrenzt die Eintrittswahrscheinlichkeit.
  - Fix strategy: Eine eigene neue Datei im Zielverzeichnis exklusiv anlegen, vollständig schließen und erst danach umbenennen. Nur nachweislich selbst erzeugte Zwischendateien entfernen.

- [x] 7. [./libngui/libngui/gfx/skia/pdf_document.cpp:160] {High} {Confidence: high} {Runtime defect} {error handling}
  - **Fix:** PR #461 (`fix/defects-2026-12-19`): Befund bestätigt. `close()` fängt, was `write` und `flush` des fremden Streams werfen, und meldet `io_error` wie bei einem Stream, der nur seinen Zustand setzt; damit lässt auch der Destruktor nichts entweichen. `pdf_document.hpp` nennt den werfenden Stream. Test `PdfDocumentTest.AStreamThatThrowsIsAnErrorOfClose` (ohne den Fix `std::ios_base::failure` aus `close()` und `std::terminate` aus dem Destruktor).
  - Beim impliziten Abschluss eines PDF kann ein Schreibfehler den Prozess beenden. Die Statusprüfung nach dem Schreiben wird bei einer Stream-Ausnahme übersprungen.
    - Violated contract/invariant: `./libngui/libngui/gfx/pdf_document.hpp:78-88` erlaubt einen langlebigen Ausgabestream und verspricht automatischen Abschluss. `./libngui/libngui/gfx/pdf_document.hpp:125-130` nennt `io_error`. `./CONVENTION.md:267-268` schließt Ausnahmen über die API aus.
    - Feasible path: Ein `PdfDocument` mit lebendem Backend und Stream verlässt ohne explizites `close` seinen Gültigkeitsbereich. `./libngui/libngui/gfx/skia/pdf_document.cpp:81` → `./libngui/libngui/gfx/skia/pdf_document.cpp:146-163` schreibt selbst für ein leeres Dokument eine Seite. Liefert der Streambuffer weniger Bytes als verlangt, setzt `write` das Badbit. Die aktivierte Ausnahmemaske wirft vor der Prüfung in Zeile 163.
    - Triggering condition & premises: Skia aktiv, `exceptions` umfasst `badbit`, ein realer Schreibfehler oder ablehnender Streambuffer. Der implizit nichtwerfende Destruktor lässt die Ausnahme entweichen.
    - Evidence status: static argument, Linux x86_64, GCC 13.3, RelWithDebInfo. Kein lokaler Reproduktionslauf.
    - Impact: `std::terminate` beim Aufräumen. Auch explizites Schließen kann die zugesicherte Fehlerrückgabe umgehen.
  - Fix strategy: Fehler beim Schreiben und Flushen am Stream-Übergang in das API-Fehlermodell übersetzen. Den Destruktor auch bei fehlgeschlagenem Abschluss ausnahmesicher halten.

- [x] 8. [./libngui/libngui/remote/recording.cpp:476] {High} {Confidence: high} {Runtime defect} {persistence & I/O}
  - **Fix:** PR #461 (`fix/defects-2026-12-19`): Befund bestätigt. Neuer Helfer `details::read_file()` (`./libngui/libngui/private/read_file.hpp`): er liest mit `istream::read()`, das einen Fehler des Dateipuffers in das Badbit übersetzt, und weist ein Verzeichnis schon vor dem Öffnen ab. `Recording::load()` nutzt ihn und meldet `io_error`. Test `RecordingTest.TheFileIsFramesThatMayBeCutOff`, erweitert um ein Verzeichnis (ohne den Fix Ausnahme aus `basic_filebuf::underflow`). Die übrigen Nutzer des Musters siehe Abschnitt 6, Muster 3.
  - Ein Lesefehler nach erfolgreichem Öffnen kann `ngui-replay` abbrechen. Die Iteratoren lesen direkt aus dem Dateipuffer und umgehen die Zustandsprüfung des Streams.
    - Violated contract/invariant: `./libngui/libngui/remote/recording.hpp:86-91` und `./CONVENTION.md:267-268` fordern `io_error` für eine nicht lesbare Aufnahme. `./ngui_replay/ngui_replay/ngui_replay.cpp:55-60` sieht dafür Exitcode 1 vor.
    - Feasible path: `ngui-replay --dump .` → `./ngui_replay/ngui_replay/ngui_replay.cpp:108` → `./ngui_replay/ngui_replay/ngui_replay.cpp:55` → `./libngui/libngui/remote/recording.cpp:469-478`. Linux öffnet das lesbare Verzeichnis zum Lesen. Beim ersten Pufferfüllen meldet der Lesezugriff EISDIR. `basic_filebuf::underflow` wirft in libstdc++ 13 (Header `bits/fstream.tcc`, Funktion ab Zeile 354, Fehlerzweig um Zeile 473). Der Iteratoraufruf hat keinen Exception-Handler.
    - Triggering condition & premises: Linux mit untersuchter libstdc++ und erfolgreichem Öffnen eines Verzeichnisses, alternativ ein echter E/A-Fehler im Dateipuffer. Die Standard-Ausnahmemaske des Streams schützt direkte Pufferzugriffe nicht.
    - Evidence status: static argument, Linux x86_64, GCC 13.3, RelWithDebInfo. Kein lokaler Reproduktionslauf.
    - Impact: Unbehandelte Ausnahme im CLI bis zum Prozessabbruch, in Bibliotheksnutzung unerwartete Ausnahme.
  - Fix strategy: Den gesamten Lesevorgang einschließlich Pufferfehlern in die erwartete Fehlerbehandlung einbeziehen und echtes Dateiende von Lesefehlern trennen.

- [x] 9. [./libngui/libngui/remote/remote_control.cpp:249] {High} {Confidence: high} {Runtime defect} {correctness}
  - **Fix:** PR #461 (`fix/defects-2026-12-19`): Befund bestätigt. `socket_timeout()` liefert für `infinite_timeout` die größte Dauer, die `deadline_after()` als »nie« führt, statt −1 ms; eine echte Nulldauer bleibt null. Test `RemoteControlTest.WithoutATimeLimitAClientWaitsForTheAnswer` (`connect` und `send` gegen eine verzögert antwortende Anwendung; ohne den Fix sofort `timed_out`).
  - Unbegrenztes Warten wirkt wie ein sofortiger Timeout. Die Umwandlung erzeugt eine negative Dauer, die die Socket-Schicht als abgelaufen behandelt.
    - Violated contract/invariant: `./libngui/libngui/clock.hpp:83-89` und `./libngui/libngui/remote/remote_control.hpp:126-128` sowie `./libngui/libngui/remote/remote_control.hpp:136-142` definieren `infinite_timeout` als unbegrenzt.
    - Feasible path: Ein bereits verbundener Client sendet eine kleine Anfrage mit `infinite_timeout`. `./libngui/libngui/remote/remote_control.cpp:247-251` liefert −1 ms. `./libngui/libngui/remote/remote_control.cpp:313-317` → `./libngui/libngui/remote/local_socket.cpp:230-235` setzt die Frist auf jetzt, `./libngui/libngui/remote/local_socket.cpp:245-250` liefert 0. `read_frame` (`./libngui/libngui/remote/local_socket.cpp:580`) → `./libngui/libngui/remote/local_socket.cpp:484-490` → `./libngui/libngui/remote/local_socket.cpp:191` prüft sofort. Fehlt die Antwort, schließt der Fehlerpfad die Verbindung (`./libngui/libngui/remote/remote_control.cpp:321-324`).
    - Triggering condition & premises: Der Schreibvorgang gelingt unmittelbar, der Server antwortet erst im nächsten Zeitschritt. Bei dieser Option im normalen Prozesswechsel sehr wahrscheinlich. Auch `connect` verwendet die Umwandlung vor dem Welcome (`./libngui/libngui/remote/remote_control.cpp:275-287`).
    - Evidence status: static argument, Linux x86_64, GCC 13.3, RelWithDebInfo. Kein lokaler Reproduktionslauf.
    - Impact: `timed_out` und Verbindungsabbruch bei funktionierendem Server. Eine schon bearbeitete Anfrage kann ohne Ergebnis bleiben.
  - Fix strategy: Unbegrenzte Fristen in allen Schichten einheitlich darstellen und beim Ermitteln der Restzeit erhalten. Eine echte Nulldauer separat behandeln.

- [x] 10. [./libngui/libngui/widgets/channel_control.cpp:214] {High} {Confidence: high} {Runtime defect} {undefined behavior}
  - **Fix:** PR #461 (`fix/defects-2026-12-19`): Befund bestätigt. `invoke_channel()` vergleicht die Anzahl mit dem Rest ab dem bereits geprüften Start (`channel_count > count_channels() - from_channel`), ohne Summe. Die übrigen Summen des Musters 4 sind mitbehoben, siehe Abschnitt 6. Test `ChannelControlTest.InvokedMessagesCarryTheChannels`, erweitert um Start 1 mit Anzahl INT32_MAX (ohne den Fix »signed integer overflow« unter UBSan).
  - Beim Begrenzen einer übergroßen Kanalzahl kann bereits die Bereichsprüfung vorzeichenbehaftet überlaufen.
    - Violated contract/invariant: `./libngui/libngui/widgets/channel_control.hpp:116-132` erlaubt eine größere Anzahl als Restkanäle und verlangt dann alle verbleibenden Werte. Nicht darstellbare vorzeichenbehaftete Addition verletzt C++23 [expr.pre].
    - Feasible path: Öffentlicher `ChannelSlider` mit zwei Kanälen (`./libngui/libngui/widgets/channel_slider.hpp:55-58`), gültige Nachricht, `invoke_channel` ab Kanal 1 mit Anzahl 2147483647. `./libngui/libngui/widgets/channel_control.cpp:198-209` akzeptiert den Start. `./libngui/libngui/widgets/channel_control.cpp:214` wertet 1 + INT32_MAX vor dem Vergleich aus. Der spätere ungesicherte Indexzugriff liegt in `./libngui/libngui/widgets/channel_control.cpp:223`.
    - Triggering condition & premises: Extremwert des dokumentierten Zählparameters. Linux LP64 mit 32-Bit-int und ohne `-fwrapv`. Keine große Allokation und kein großer Eingabespan erforderlich.
    - Evidence status: static argument, Linux x86_64, GCC 13.3, RelWithDebInfo. Kein lokaler Reproduktionslauf.
    - Impact: Undefiniertes Verhalten, bei ausgebliebener Begrenzung ist ein Lesen außerhalb des Vektors möglich.
  - Fix strategy: Die Anzahl gegen die nach gültigem Start verbleibende Länge prüfen. Erst nach dieser Begrenzung Indizes bilden.

### 🟡 Medium

- [x] 11. [./libngui/libngui/widgets/channel_control.cpp:282] {Medium} {Confidence: high} {Runtime defect} {correctness}
  - **Fix:** PR #461 (`fix/defects-2026-12-19`): Befund bestätigt. `set_channel_count()` übernimmt beim Wegfall des aktuellen Kanals den Wert des neuen aktuellen Kanals in den Basiswert; ohne Kanäle bleibt der Wert wie bisher stehen. Test `ChannelControlTest.ChannelsAndLimitsOutOfRangeAreRefused`, erweitert (ohne den Fix `value()` 60 statt 20). Die dort bisher erwartete 60 nach Entfall aller Kanäle ist jetzt 20, weil der Wert schon bei der vorangehenden Reduktion folgt.
  - Nach dem Entfernen des aktiven Kanals kann `value()` dessen alten Wert liefern. Die Reduktion aktualisiert nur den Index.
    - Violated contract/invariant: `./libngui/libngui/widgets/channel_control.hpp:29-33` definiert den Wert des Controls als Wert des aktuellen Kanals. `./libngui/libngui/widgets/channel_control.hpp:151-159` erlaubt eine Reduktion auf einen Kanal.
    - Feasible path: Bei zwei Kanälen über `set_value_for` 10 und 80 setzen (`./libngui/libngui/widgets/channel_control.cpp:314-322`, `./libngui/libngui/widgets/channel_control.cpp:520-543`). `set_current_channel(1)` übernimmt 80 in den Basiswert (`./libngui/libngui/widgets/channel_control.cpp:248-258`). `set_channel_count(1)` schneidet den Vektor ab und setzt den Index auf 0 (`./libngui/libngui/widgets/channel_control.cpp:278-286`). `value_for(0)` liefert 10, `Control::value` (`./libngui/libngui/widgets/control.cpp:132`) weiterhin 80.
    - Triggering condition & premises: Deterministisch bei unterschiedlichen Werten und Wegfall des aktiven Kanals. Ein Kanal bleibt gültig. Das Verhalten ohne Kanäle wird hier nicht bewertet.
    - Evidence status: static argument, Linux x86_64, GCC 13.3, RelWithDebInfo. Kein lokaler Reproduktionslauf.
    - Impact: Inkonsistente Anzeige oder falscher Wert für Abnehmer der allgemeinen Control-API.
  - Fix strategy: Bei einer Änderung der Kanalzahl Index und Basiswert gemeinsam aus dem verbleibenden Zustand ableiten.

- [x] 12. [./libngui/libngui/messenger.cpp:181] {Medium} {Confidence: high} {Runtime defect} {correctness}
  - **Fix:** PR #461 (`fix/defects-2026-12-19`): Befund bestätigt. `Messenger` hat eigene Move-Operationen, die Seriennummer und Token der Quelle zurücksetzen: die Quelle ist danach ein ungültiger Messenger, gleich einem Standardobjekt und mit dessen Hash. Test `MessengerTest.AMessengerMovedFromIsAnInvalidOne` (Konstruktion und Zuweisung; ohne den Fix verschiedene Hashwerte bei Gleichheit).
  - Nach einer Verschiebung können zwei gleiche Messenger unterschiedliche Hashwerte haben. Portbesitz und gespeicherte Seriennummer entwickeln sich auseinander.
    - Violated contract/invariant: `./libngui/libngui/messenger.hpp:141-148` und `./libngui/libngui/messenger.hpp:168-174` garantieren gleiche Hashwerte für gleiche Schlüssel. Die Vergleichs- und Hashfunktionen haben keine Vorbedingung eines gültigen Ziels.
    - Feasible path: Vor dem Start eines Loopers einen Messenger für dessen bevorzugten Handler anlegen (`./libngui/libngui/messenger.hpp:45-53`, `./libngui/libngui/messenger.cpp:40-43`). Der erste Port hat Seriennummer 1 (`./libngui/libngui/private/looper_port.hpp:108-110`), Token 0. Der implizite Move verschiebt den schwachen Zeiger, die Skalare der Quelle bleiben erhalten (`./libngui/libngui/messenger.hpp:158-161`). Die Quelle besitzt nun wie ein Standardobjekt keinen Port und Token 0. `./libngui/libngui/messenger.cpp:177-178` meldet Gleichheit. `./libngui/libngui/messenger.cpp:181-184` hasht weiterhin die alte Seriennummer.
    - Triggering condition & premises: Vergleich der verschobenen Quelle mit einem Standardobjekt. `weak_ptr` ist nach Move leer. Unter libstdc++ auf x86_64 bildet der Hash für uint64_t die ungerade Konstante bei Seriennummer 1 unverändert ab, beim Standardobjekt 0.
    - Evidence status: static argument, Linux x86_64, GCC 13.3, RelWithDebInfo. Kein lokaler Reproduktionslauf.
    - Impact: Gleiche Schlüssel können in verschiedene Buckets gelangen. Abfragen und Deduplizierung können fehlschlagen.
  - Fix strategy: Nach einer Verschiebung den Zustand der Quelle konsistent halten oder die Hashbildung an dieselbe Identität wie die Gleichheit binden.

- [x] 13. [./libngui/libngui/message.cpp:802] {Medium} {Confidence: high} {Runtime defect} {correctness}
  - **Fix:** PR #461 (`fix/defects-2026-12-19`): Befund bestätigt. `send_reply()` prüft zuerst, ob das Antworttoken schon beantwortet ist (`ReplyToken::is_answered()`), und meldet dann `invalid_argument` wie der asynchrone Weg; erst danach die Erreichbarkeit des Empfängers. Test `MessengerTest.SynchronousSendWaitsForTheReply`, erweitert um die zweite Antwort (ohne den Fix `not_found`).
  - Die zweite Antwort auf eine synchron zugestellte Nachricht meldet `not_found`. Die Prüfung auf einen Empfänger verdeckt den bereits verbrauchten Antwortstatus.
    - Violated contract/invariant: `./libngui/libngui/message.hpp:227-234` nennt für eine bereits beantwortete Nachricht ausdrücklich `invalid_argument`.
    - Feasible path: Synchroner Versand an einen anderen laufenden Looper erzeugt ein Token mit Waiter und leerem Rückmessenger (`./libngui/libngui/messenger.cpp:142-152`). Die erste Antwort setzt `answered_` und liefert erfolgreich (`./libngui/libngui/message.cpp:805-821`, `./libngui/libngui/looper_port.cpp:499-504`). Die zweite Antwort auf dieselbe zugestellte Nachricht sieht wegen `answered_` kein Warten mehr (`./libngui/libngui/looper_port.cpp:497`). `./libngui/libngui/message.cpp:802-804` kehrt vor der Duplikatprüfung zurück.
    - Triggering condition & premises: Zwei Antworten im selben Handler, kein Timeout. Der Sender kann nach Zustellung der ersten Antwort noch vor seiner Wiederaufnahme stehen. Die zweite Antwort braucht keine abgelaufene Waiter-Lebensdauer.
    - Evidence status: static argument, Linux x86_64, GCC 13.3, RelWithDebInfo. Kein lokaler Reproduktionslauf.
    - Impact: Der Aufrufer kann eine doppelte Antwort mit einem verschwundenen Empfänger verwechseln.
  - Fix strategy: Den bereits beantworteten Zustand separat prüfen, bevor die aktuelle Erreichbarkeit ausgewertet wird.

- [x] 14. [./libngui/libngui/window.cpp:1295] {Medium} {Confidence: medium} {Runtime defect} {correctness}
  - **Fix:** PR #461 (`fix/defects-2026-12-19`): Befund bestätigt. `set_title()` reicht dem Plattformfenster die eigene Kopie `title_` weiter, wie schon dem Dekorator. Test `WindowMiscTest.ATitleMayBePartOfTheOldOne` (ohne den Fix nativer Titel `"C\0"` statt `"BC"`).
  - Interner und nativer Fenstertitel können voneinander abweichen. Die Plattform erhält eine Sicht auf bereits veränderte Zeichen.
    - Violated contract/invariant: `./libngui/libngui/window.hpp:450-455` beschreibt den neuen UTF-8-Titel. Das Fenster leitet ihn an das native Fenster weiter (`./libngui/libngui/window.cpp:1294-1296`).
    - Feasible path: Bei Titel ABC eine `string_view` auf den Suffix BC des von `title()` gelieferten Strings bilden (`./libngui/libngui/window.cpp:1281`). `set_title` weist diese Sicht zunächst dem eigenen String zu (`./libngui/libngui/window.cpp:1284`). In der untersuchten libstdc++ verschiebt die überlappende Zuweisung BC nach links und terminiert an Index 2. Die alte Sicht ab Index 1 enthält nun C und das Nullzeichen. `./libngui/libngui/platform/sdl3/sdl_platform.cpp:1422-1427` kopiert diese Sicht und übergibt C an SDL, während `./libngui/libngui/window.cpp:1291` intern BC speichert.
    - Triggering condition & premises: Lebendes SDL-Fenster, Änderung im Fensterthread, kurzer Titel mit überlappender Eingabe. Das konkrete Ergebnis hängt vom In-place-Verhalten der Standardbibliothek ab.
    - Evidence status: static argument, Linux x86_64, GCC 13.3, RelWithDebInfo. Kein lokaler Reproduktionslauf.
    - Impact: Abweichende Titelleiste und falscher nativer Suchname.
  - Fix strategy: Nach Übernahme des Titels alle weiteren Empfänger aus dem stabilen internen Wert bedienen.

- [x] 15. [./libngui/libngui/widgets/text_view.cpp:1099] {Medium} {Confidence: medium} {Runtime defect} {correctness}
  - **Fix:** PR #461 (`fix/defects-2026-12-19`): Befund bestätigt. `set_text()` kopiert einen Text, der im eigenen Speicher der View liegt, vor der ersten Änderung. Test `TextViewTest.TheTextMayBeSetFromItself` (ganzer Text und Teilstück; ohne den Fix Inhalt `"\0"` statt `"A"`).
  - `set_text` kann beim erneuten Setzen des eigenen Inhalts das erste Zeichen verlieren. Der bestehende Text wird vor der Übernahme der Sicht gelöscht.
    - Violated contract/invariant: `./libngui/libngui/widgets/text_view.hpp:212-216` verspricht Ersetzung durch den übergebenen Text. Die von `text()` gelieferte Sicht ist bis zur Änderung gültig (`./libngui/libngui/widgets/text_view.hpp:241-242`).
    - Feasible path: Eine normale TextView enthält das einzelne ASCII-Zeichen A. `text()` liefert in `./libngui/libngui/widgets/text_view.cpp:1177` eine Sicht auf den Speicher. `set_text` mit genau dieser Sicht ruft vor dem Einfügen `./libngui/libngui/widgets/text_view.cpp:1098-1104` → `./libngui/libngui/widgets/text_view.cpp:2399` auf. Das Löschen setzt in libstdc++ 13 das erste Byte auf null. `./libngui/libngui/widgets/text_view.cpp:2366` übernimmt über die alte Sicht ein Nullbyte statt A.
    - Triggering condition & premises: Keine laufende Eingabemethode, Standard-Hooks, kurzer String im lokalen Speicher. Zwischen Abruf und Übergabe wird der Text vom Aufrufer nicht verändert.
    - Evidence status: static argument, Linux x86_64, GCC 13.3, RelWithDebInfo. Kein lokaler Reproduktionslauf.
    - Impact: Verfälschter Textinhalt trotz inhaltlich identischer erneuter Zuweisung.
  - Fix strategy: Bei überlappender Eingabe den Text vor der ersten Änderung sichern, auch wenn lediglich Stile neu gesetzt werden.

- [x] 16. [./libngui/libngui/widgets/text_style_buffer.cpp:64] {Medium} {Confidence: high} {Runtime defect} {correctness}
  - **Fix:** PR #461 (`fix/defects-2026-12-19`): Befund bestätigt. Das Verhalten stammt aus Haikus `FixupMode()`, das `B_FONT_FACE` nie löscht; es widerspricht aber der Zusage des Headers, deshalb weicht NewGUI hier bewusst von Haiku ab. `fixup_mode()` vergleicht jetzt auch die Faces. Die Tests `TextStyleBufferTest.RangesSplitAndMerge` und `TextStyleBufferTest.WhatTheFirstRunsDoNotShareStaysCleared` erwarteten den Istzustand; sie erwarten nun das gelöschte Face-Bit bei fettem und regulärem Abschnitt und, neu, das gesetzte Bit bei zwei regulären Abschnitten.
  - Bei gemischten Schriftschnitten bleibt das Face-Bit der Auswahl gesetzt. Die Schnittmenge berücksichtigt nur Familie und Stilname, Größe und Farbe.
    - Violated contract/invariant: `./libngui/libngui/widgets/text_view.hpp:381-392` verspricht die gemeinsamen Eigenschaften der Auswahl. `./libngui/libngui/text/font.hpp:34-44` und `./libngui/libngui/text/font.hpp:53` führen `face` als eigene unterstützte Eigenschaft.
    - Feasible path: Eine formatierbare TextView mit zwei Zeichen erhält für das zweite einen fetten statt regulären Schnitt (`./libngui/libngui/widgets/text_view.cpp:1563-1589`, `./libngui/libngui/widgets/text_view.cpp:3207`, `./libngui/libngui/widgets/text_style_buffer.cpp:36-46`). Beide Zeichen auswählen und `get_font_and_color` aufrufen (`./libngui/libngui/widgets/text_view.cpp:1609-1615`). Die Maske beginnt mit allen Bits (`./libngui/libngui/widgets/text_style_buffer.cpp:329`), `fixup_mode` in `./libngui/libngui/widgets/text_style_buffer.cpp:64-87` entfernt nie `face`. `./libngui/libngui/widgets/text_style_buffer.cpp:348-354` gibt die Maske zurück.
    - Triggering condition & premises: Textsystem mit auflösbaren Schnitten Regular und Bold mit verschiedenen Face-Flags (`./libngui/libngui/text/font.cpp:178-182`) und zwei getrennten Stilabschnitten. Der Familien-/Stilname darf dabei verschieden sein.
    - Evidence status: static argument, Linux x86_64, GCC 13.3, RelWithDebInfo. Kein lokaler Reproduktionslauf.
    - Impact: Ein Editor kann die gesamte Auswahl fälschlich als einheitlich fett oder regulär darstellen.
  - Fix strategy: Die tatsächlichen Face-Flags aller Abschnitte unabhängig vom Vergleich der Stilnamen in die Schnittmenge einbeziehen.

### 🟢 Low

- [x] 17. [./libngui/libngui/application.hpp:118] {Low} {Confidence: high} {Maintainability risk} {maintainability}
  - **Fix:** PR #461 (`fix/defects-2026-12-19`): Befund bestätigt, reine Dokumentation. Die Klassenbeschreibung und `run()` in `application.hpp` nennen jetzt die Grenze von 10 s (ADR-004), die Rückkehr bei noch laufendem Thread, die verbleibende Verantwortung des Programms und das unbegrenzte Warten auf Plattformzugriffe; der Kommentar an der Stelle in `application.cpp` ebenso. Kein Test, da sich kein Verhalten ändert.
  - Die allgemeine Zusage über das Thread-Ende bei `run()` verschweigt die zeitlich begrenzte Wartephase für andere Looper.
    - Locations: `./libngui/libngui/application.hpp:115-122` und `./libngui/libngui/application.hpp:173-180` gegenüber `./docs/adr/004-application-ends-all-looper-threads.md:30-35`, `./libngui/libngui/application.cpp:201`, `./libngui/libngui/application.cpp:543-576` und `./libngui/libngui/looper_port.cpp:463-480`.
    - Mechanism: Die Klassenbeschreibung verspricht die abgeschlossene Zerstörung aller thread_local-Objekte. Die Methodenbeschreibung erwähnt nach zehn Sekunden eine Meldung. Laut ADR darf der Hauptthread dann zurückkehren. Bei einem blockierten Hintergrund-Looper und ohne aktive Plattformzugriffe kann `run()` tatsächlich 0 liefern, während der Thread noch registriert ist. Die Implementierung entspricht der ADR.
    - Evidence status: static argument, Abgleich von API, ADR und Rückkehrpfad.
    - Impact: Wer sich für die Freigabe gemeinsam genutzter Objekte auf den Header verlässt, kann das Ende laufender Arbeit falsch einschätzen. Ein konkreter Zugriff nach Freigabe ist hier nicht nachgewiesen.
  - Fix strategy: Die zeitliche Grenze und die verbleibende Verantwortung des Aufrufers einheitlich dokumentieren. Das gesonderte Warten auf Plattformzugriffe klar abgrenzen.

### ❔ Open questions

- [x] 18. [./libngui/libngui/window.cpp:5103] {Potential severity: High} {Confidence: medium} {Open question} {lifetime & memory}
  - **Fix:** PR #461 (`fix/defects-2026-12-19`): Frage entschieden: Ja, der Ablauf ist zulässig. `~Handler` meldet sich selbst vom Looper ab, und nirgends stand, dass zuvor die Shortcuts zu entfernen sind. Der Use-after-free ist damit bestätigt und behoben: der Shortcut merkt sich zusätzlich das Token des Ziels, und beim Tastendruck wird das Ziel über dieses Token unter den Handlern des Fensters gesucht; der gespeicherte Zeiger wird nur noch verglichen, nicht mehr verfolgt. Ein Ziel, das kein Handler des Fensters (mehr) ist, erhält nichts. `window.hpp` beschreibt das bei `add_shortcut()`. Test `WindowMiscTest.AShortcutOutlivesItsTargetHandler` (heap-use-after-free unter ASan ohne den Fix).
  - Ein Shortcut speichert einen nicht besitzenden Handler-Zeiger. Die automatische Entfernung ist für Views beschrieben.
    - Missing premise: Darf ein als Ziel registrierter gewöhnlicher Handler nach `remove_handler` zerstört werden, solange der Shortcut besteht? `./libngui/libngui/window.hpp:690-699` nennt nur das Verhalten für Views. `./libngui/libngui/window.cpp:2480-2485` entfernt deren Einträge. `./libngui/libngui/looper.cpp:514-528` löst die Handler-Zuordnung.
    - Missing evidence: Eine verbindliche Lebensdauerregel für sonstige Handler oder ein freigegebener Vertragstest mit Registrieren, Abmelden, Zerstören und anschließendem Tastendruck würde den zulässigen Ablauf klären. Ein isolierter ASan-Lauf könnte zusätzlich den Zugriff prüfen.
    - Potential impact if confirmed: Falls dieser Ablauf zulässig ist, übergibt `./libngui/libngui/window.cpp:5086-5103` den veralteten Zeiger an `./libngui/libngui/looper.cpp:492`, wo auf das frühere Objekt zugegriffen wird. Ein Use-after-free wäre möglich.
  - Fix strategy: Den Lebensdauervertrag festlegen. Bei erlaubter früher Zerstörung die Registrierung an eine überprüfbare Handler-Identität binden.

## 6. Systemic patterns

Zählbasis sind die 406 Dateien aus Abschnitt 4. Gezählt wird pro übereinstimmender Quellzeile einschließlich Kommentaren, ohne generierte Dateien oder Tests. Die Treffer bezeichnen Suchräume. Ein weiterer Treffer allein belegt keinen weiteren Defekt.

1. **Veränderliche Bäume in synchronen Aufrufen.** 19 Zeilen mit `for_each_view(` einschließlich Definition und Rekursion, etwa `./libngui/libngui/window.cpp:267-270` und `./libngui/libngui/window.cpp:1944-1945`. Neben diesem Helfer durchlaufen Pulse und Layout eigene Schleifen mit denselben Lebensdauerfragen. Nr. 1 und 2 belegen zwei unterschiedliche Invalidierungen, einmal des Objekts, einmal des Iterators.
   - **Stand nach PR #461:** Nr. 1 und 2 sind behoben. Die übrigen Aufrufe wurden durchgesehen. Drei weitere riefen wie der Pulse einen Hook jeder View aus dem Durchlauf heraus auf: `window_activated()` bei `msg_window_activated` sowie `message_received()` bei `msg_colors_updated` und `msg_look_changed`. Derselbe Use-after-free ist dort bestätigt und behoben; alle vier Durchläufe nutzen `Window::visit_views_that_stay()`. Test `WindowPlacementTest.AViewMayEndItselfWhenToldOfTheWindow` (heap-use-after-free unter ASan ohne den Fix). Die verbleibenden `for_each_view`-Aufrufe invalidieren oder vergleichen nur (`View::invalidate()` ist nicht virtuell) und führen keinen Programmcode aus: kein Fix nötig.
2. **Geliehene Eingaben beim Ändern des Eigentümers.** 1.299 Zeilen enthalten `std::string_view` als ganzes Wort. Priorität haben Funktionen, die zuerst den eigenen Speicher ändern und anschließend den Eingabeparameter erneut verwenden. Belegt in Nr. 4, 14 und 15 an `./libngui/libngui/message.cpp:1245`, `./libngui/libngui/window.cpp:1284` und `./libngui/libngui/widgets/text_view.cpp:1099`.
   - **Stand nach PR #461:** Nr. 4, 14 und 15 sind behoben, dazu der gleiche Ablauf in `Message::remove_data()`. Die 1.299 Trefferzeilen wurden nicht flächendeckend durchgesehen: der Suchraum ist für diesen PR zu groß, und ein Treffer allein belegt keinen Defekt. Das Muster bleibt als Prüfauftrag für eine gezielte Durchsicht der Setter offen, die erst den eigenen Speicher ändern und danach den Parameter lesen.
3. **Direkter Dateipufferzugriff.** Drei Initialisierungen mit `istreambuf_iterator<char>` und benanntem Argument, gezählt mit `istreambuf_iterator<char>\s*\(\w`. Beispiele sind `./libngui/libngui/remote/recording.cpp:476`, `./libngui/libngui/gfx/icon_utils.cpp:147` und `./libngui/libngui/locale/catalog.cpp:253`. Nr. 8 belegt den vollständigen Fehlerpfad bis zum CLI. Bei weiteren Nutzern ist vor allem die Übersetzung von Pufferfehlern in das jeweilige API-Ergebnis zu prüfen.
   - **Stand nach PR #461:** Alle drei Stellen nutzen `details::read_file()`: `Recording::load()` (Nr. 8), `Catalog::load()` (Test `CatalogTest.BrokenFilesAreRejected`, um ein Verzeichnis erweitert; ohne den Fix dieselbe Ausnahme) und der Icon-Leser in `icon_utils.cpp`. Zusätzlich die beiden Leser des Testkits außerhalb des Analyseumfangs, `test::read_png()` und der Textleser der Snapshots (Test `ImageTest.BadInputIsAnErrorNotACrash`, um ein Verzeichnis erweitert; ohne den Fix dieselbe Ausnahme). In `./libngui/libngui/` liest danach außerhalb der Tests keine Stelle mehr eine Datei über `istreambuf_iterator`. `read_token()` in `remote_control.cpp` las schon mit `istream::read()`: kein Fix nötig.
4. **Vorzeichenbehaftete Kanalgrenzen.** 13 Zeilen mit dem Literal `from_channel + `. `./libngui/libngui/widgets/channel_control.cpp:214`, `./libngui/libngui/widgets/channel_control.cpp:368` und `./libngui/libngui/widgets/channel_control.cpp:408` verwenden Summen bei der Bereichsprüfung. Nr. 10 ist bereits mit einem einzelnen öffentlichen Zahlenparameter erreichbar. Die übrigen Stellen hängen unter anderem von Span-Längen und bereits geprüften Grenzen ab.
   - **Stand nach PR #461:** Alle Bereichsprüfungen mit Summe sind ersetzt: `invoke_channel()` (Nr. 10), `set_range_for()`, `range_for()` und `stuff_values()` vergleichen Größen gegen den Rest ab dem geprüften Start, wobei auch die Umwandlung einer großen Span-Länge nach int32 entfällt; `set_limit_labels_for()` zählt in 64 Bit. Die verbleibenden Zeilen mit `from_channel + i` bilden Indizes erst nach dieser Begrenzung: kein Fix nötig.
