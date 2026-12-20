# Code & Defect Analysis: NewGUI / libngui

1. Identification of the codebase
   - **Repository:** `https://github.com/dirkjink/NewGUI.git` (origin)
   - **Commit (full object ID, SHA-1 object format):** `ed888ddfba2b2537ef480e7a2f13ff155722c44e`
   - **Reference (branch/tag):** `refs/heads/fix/defects-2026-12-19b` bei Beginn am 19.12.2026 um 23:09 CET, kein Tag am Commit
   - **Working tree:** Zu Beginn im Scope sauber. Unversioniert außerhalb des Scope war `./docs/showcase-agent-prompt.md`. Während der Prüfung wurde `./libngui/libngui/gfx/int_rect.hpp` extern geändert und als `26fd930b804b5294c3e5bfdc2f2181a2e63178b0` eingecheckt. Bezugsstand bleibt der obige Anfangscommit, der Header wurde aus dessen Git-Objekt geprüft. Vor Erstellung des Berichts war der Arbeitsbaum gegenüber dem neuen HEAD im Scope sauber. Einzige unversionierte Datei blieb `./docs/showcase-agent-prompt.md`. Ein archivierter Snapshot einschließlich unversionierter Dateien fehlt. Der gesamte beobachtete Arbeitsstand ist deshalb nicht rekonstruierbar. Die Quellverweise beziehen sich auf den versionierten Anfangscommit.
2. Scope of the analysis
   - **Included:** `./libngui/libngui/` mit öffentlichen und privaten Headern, Implementierungen und Versionsvorlage, `./ngui_demo/ngui_demo/`, `./ngui_hey/ngui_hey/` und `./ngui_replay/ngui_replay/` für die Linux-Konfiguration. Vollständiges Dateiverzeichnis in Abschnitt 4.
   - **Excluded:** Windows- und Apple-spezifische Implementierungen, Testkit `./libngui/libngui/test/`, Benchmarks `./ngui_bench/`, Daten `./libngui/data/`, generierte und fremde Quellen in `./build/`, `./vcpkg-ports/`, Build- und CI-Skripte sowie Dokumentation als eigene Prüfgegenstände. Verträge und Konfiguration daraus dienen als Belege.
   - **Test-scope variant:** (b) – `./libngui/tests/`, `./libngui/libngui/**/*.test.cpp` und `./libngui/libngui/**/*.fuzz.cpp` ausschließlich als Abdeckungsnachweis. Keine Bewertung der Testqualität.
3. Analysis environment & tools
   - **Target environment:** x86_64-linux-gnu, Linux, little endian, System V AMD64, LP64, glibc 2.39-0ubuntu8.13. GCC 13.3.0 (Ubuntu 13.3.0-6ubuntu2~24.04.2), libstdc++ 13 (`__GLIBCXX__=20240904`, `_GLIBCXX_USE_CXX11_ABI=1`), GNU ld 2.42, `-std=c++23`.
   - **Build system:** CMake 4.5.1, Ninja 1.11.1, vcpkg (Toolstand 2026-11-30, Checkout `0e54c56a29db185d784a3afeb864b8ca822c1866`, Baseline `277978ad2eddc3b05ecf288dcd33071968cd2f79`, x64-linux, `./vcpkg.json`, `./vcpkg-ports/`, `./docs/TOOLSET.md:14`).
   - **Analyzed build configuration:** `skia`, statisch, RelWithDebInfo, `-O2 -g -DNDEBUG`, Exceptions und RTTI aktiv, kein LTO, Fast-Math, Wrapv, `-fno-strict-aliasing` oder Sanitizer. Weder `_GLIBCXX_DEBUG` noch `_GLIBCXX_ASSERTIONS` gesetzt. Ubuntu-Specs implizieren `_FORTIFY_SOURCE=3` bei dieser Optimierung. Kern mit PIC und eingeschränkter Symbolsichtbarkeit. Quellen sind `./build/skia/compile_commands.json`, `./build/skia/CMakeCache.txt`, `./build/skia/CMakeFiles/4.5.1/CMakeCXXCompiler.cmake`, lokale Compiler-Specs und libstdc++-Konfigurationsheader.
   - **Analysis tools used:** statische Quellprüfung, Git 2.43, ripgrep 16, Python 3.12.3 und JavaScript für Inventar und Zählungen. Vorhandene Warnoptionen `-Wall -Wextra -Wpedantic -Wconversion -Wdate-time -Werror`. Keine Neukompilierung. Commitgenaue Herkunft der vorhandenen Build- und CI-Laufprotokolle **[MISSING - please supply]**.
4. Placement & Output
   - **Working directory (workdir):** `/home/dirk/IdeaProjects/NewGUI` (absoluter Bezugspunkt)
   - **Report output path:** `./docs/assessment/DEFECT_ANALYSIS-2026-12-19T23-26-45.md` (Europe/Berlin)
   - **Scope root (relative to the workdir):** `./`, eingeschränkt auf die oben aufgeführten Teilbäume
   - **Path convention for finding locations:** `./<Datei>:<Zeile>`, Zeilen ab 1

## 1. Executive summary

Die statische Prüfung ergibt 18 Laufzeitdefekte, davon sieben mit sofortigem Handlungsbedarf. Fünf kritische Pfade betreffen Views, die ein zulässiger Hook zerstört. Die inneren Baumdurchläufe erkennen das Lebensdauerende bereits, während ihre Aufrufer gespeicherte Zeiger weiterverwenden. Bei parallelen Aufrufen für denselben PrintJob schützen die Sperren für die Einstellungen den Seiteninhalt nicht. Ein Looper kann aus einer endlichen Handlerkette beim Abmelden eines Handlers eine Endlosschleife erzeugen. Bei der Zwischenablage können zwei bedingte Veröffentlichungen trotz identischer Ausgangsdaten erfolgreich sein. Zuerst sollten die Rückkehrpfade aus Hooks, die Seitensynchronisation und das Ende der Handlerkette abgesichert werden. Die Befunde beruhen auf konkreten Ausführungsskizzen im angegebenen Build, ein aktueller dynamischer Nachweis fehlt.

**Testurteil, Variante b.** Die Tabelle nennt je Risiko den nächstliegenden Nachweis und dessen Sollwert. Für die genaue Auslösekombination jeder Zeile gilt „no test found within the searched scope“. Die Suche umfasste 277 Quelldateien und endete jeweils in `./libngui/tests/**/*.{cpp,hpp}` und `./libngui/libngui/**/*.{test,fuzz}.cpp` bei den angegebenen Symbolen, Testnamen und zugehörigen Hilfsfunktionen. Die Testqualität wurde nicht bewertet.

| Nr. | Suchbegriffe und Abgrenzung | Gefundener Test und geprüfter Sollwert |
|---|---|---|
| 1 | attached_to_window, remove_self, direktes Kind | `./libngui/tests/api/view_test.cpp:298` AnAttachHookMayEndItsView – im vorgebauten Teilbaum bleiben zwei Geschwister, A erhält kein all_attached. |
| 2 | detached_from_window, remove_child, Elternzerstörung | `./libngui/tests/api/view_test.cpp:510` AViewMayTakeItselfOutWhileItIsDetached – Kind entfernt sich einmal, äußerer Aufruf liefert nullptr. |
| 3 | set_font_size, layout_invalidated, Selbstzerstörung | `./libngui/tests/api/view_font_test.cpp:68` AViewHasThePlainFontUntilItSetsOne – Größe 24 und verdoppelte Breite. `./libngui/tests/api/view_test.cpp:747` ALayoutInvalidatedHookMayChangeTheSiblingsThatFollow – erstes und letztes Kind einmal, entnommenes Geschwister nie. |
| 4 | snapshot, record, draw, Zielverlust im Update | `./libngui/tests/api/window_snapshot_test.cpp:60` SnapshotsHaveTheirSizesAndErrors – View-Bitmap 50 × 30, ohne Fenster invalid_argument. `./libngui/tests/api/view_test.cpp:907` AViewMayEndItselfWhileItDraws – zwei Aufzeichnungen des Elternbaums stimmen überein. |
| 5 | draw_view, is_printing, Entnahme beim Drucken | `./libngui/tests/api/print_job_test.cpp:299` AViewKnowsThatItIsPrinted – beide Views zeichnen zuerst im Druckmodus, danach für den Bildschirm. |
| 6 | draw_list, PrintJob, thread, dieselbe Seite | `./libngui/tests/api/print_job_test.cpp:115` AJobHandsItsPagesToTheService – seriell drei Seiten und eine Platzierung auf der ersten. |
| 7 | set_next_handler, remove_handler, Looper als Vorgänger | `./libngui/libngui/looper.test.cpp:486` AnUnrunLooperManagesHandlersFiltersAndItsLock – zweiter Handler verweist nach Entnahme des ersten auf den Looper. |
| 8 | ManualClock, cancel, ausstehende Aktionen bei Destruktion | `./libngui/tests/api/clock_test.cpp:245` AnActionMayCancelTimersWhenItIsDestroyed – nach cancel und advance ist der andere Timer weg, Abbau mit ausstehender Aktion bei SystemClock. |
| 9 | Polygon, add_points, eigener Span | `./libngui/tests/api/shape_test.cpp:249` PointsFrameMappingAndPath – externer vierter Punkt und leere Eingabe ergeben vier geordnete Punkte. |
| 10 | Clipboard, commit, system, überlappender Abruf | `./libngui/tests/api/clipboard_test.cpp:103` OfTwoConditionalCommitsAtOnceOneSucceeds – nach beiden Abrufen bei „contest“ ein Erfolg und ein Konflikt pro Runde. |
| 11 | MessageRunner, Time::max, Erreichen der Grenze | `./libngui/tests/api/message_runner_test.cpp:291` AnIntervalBeyondTheClocksRangeNeverComes – nach 1000 s null Nachrichten, Zähler drei, Termin am Maximum. |
| 12 | ManualClock, advance, Überlauf | `./libngui/tests/api/clock_test.cpp:28` ManualClockRunsDueActionsInOrder – Reihenfolge 10, 15, 20, 30 ms, nach dem ersten Schritt 25 ms. |
| 13 | enable_remote_control, endpoint_path, Pfadalias | `./libngui/libngui/remote/remote_control.test.cpp:209` AFailedMoveKeepsWhatListens – gleicher Pfad erneut, nach zu langem Ziel verbindet sich der Client weiterhin. |
| 14 | close_popup, draw, bereits offener Nachfolger | `./libngui/tests/api/window_popup_test.cpp:503` ADrawHookMayCloseItsOwnPopup – entnommene View ohne Fenster, 40 neu geöffnete Popups gezeichnet. |
| 15 | do_layout, layout_changed, lebend entnommen | `./libngui/tests/api/view_test.cpp:1050` AViewMayEndItselfInLayoutChanged – erstes und letztes Kind einmal trotz Zerstörung im späteren Hook. |
| 16, 20 | start_recording, events, Zeitfolge, wartende Eingabe und zwei Fenster | `./libngui/libngui/remote/recording.test.cpp:305` AFormFilledInIsReplayedHeadless – nach Leerlauf zuerst moved und resized, Wiederholung mit aufgezeichneter Dauer. |
| 17 | drag_message, quit, fensterübergreifender Drop | `./libngui/tests/api/drag_test.cpp:444` ADragCrossesIntoAnotherWindow – Ziel erhält Drop bei (490, 150), Antwort erreicht Quelle. |
| 18 | rounded_from, 8388609, Halbwerte | `./libngui/tests/gfx/int_rect_test.cpp:78` RoundedFromFollowsTheClipRule – 0,5 wird 1, −0,5 wird 0, große Beträge werden begrenzt, NaN ergibt Leerrechteck. |
| 19 | Kombinationen aus Nr. 1–6 | Teilnachweise und Sollwerte wie oben, genaue Suchgrenze bei Nr. 19. |

## 2. Scope & methodology

### Abgrenzung und Tiefe

Die Kompilierdatenbank des lokalen Skia-Builds liefert die Konfiguration für 178 Produktionseinheiten mit C++23. Sie verteilen sich auf libngui (154), libngui_skia (4), libngui_text (5), libngui_svg (3), libngui_blend2d (1), libngui_sdl3_exposed (8) und je eine für ngui_demo, ngui_replay und ngui_hey. Die öffentlichen Header gehören einschließlich inline- und constexpr-Logik dazu. Der Quellumfang umfasst `./libngui/libngui/**/*.{cpp,hpp,hpp.in}` mit den Einschränkungen im Kopf sowie die drei Programme. Ausgenommen sind insbesondere `./libngui/libngui/platform/sdl3/{,private/}{cocoa_,win_,ole_}*`, Objective-C++, `./libngui/libngui/print/gdi_*` und Testquellen. Plattformübergreifend übersetzte Dateien wie `./libngui/libngui/text/directwrite_source.cpp` zählen nur mit ihrem Linux-Zweig. Die Dateiliste in Abschnitt 4 ist maßgeblich.

Das Inventar umfasst 410 Dateien mit 145.966 physischen Zeilen. Zuerst wurden Dateigröße, Kontrollfluss, Synchronisation, Besitzwechsel und Schnittstellen erfasst. Danach folgte die Prüfung absteigend nach Risiko, mit Sprüngen zu abhängigen Implementierungen und Verträgen. 42 Dateien wurden vollständig im Code gelesen (teilweise in verdichteter Darstellung, Kommentare selektiv), einschließlich aller 14 Dateien mit Wert 5 und aller 24 mit Wert 4. 19 Dateien wurden gezielt untersucht. Bei 349 Dateien blieb es beim Überfliegen durch Mustersuche und Sichtung ausgewählter Treffer. Diese Tiefe umfasst keine durchgängige manuelle Pfadanalyse dieser 349 Dateien. Keine Datei im Inventar blieb ohne Sichtung. Der Wert priorisiert die Lektüre, der konkrete Schaden und die Erreichbarkeit bestimmen den Schweregrad.

Für die Detailprüfung wurden Aufrufer und Rückkehrpfade, Besitz und Threadzugehörigkeit, Schutz durch Sperren oder Lebensdauerwächter sowie Sonderfälle bei Abbruch und Grenzwerten verfolgt. Die Ausführungsskizzen setzen durchgehend die unter Punkt 3 des Kopfes beschriebene Konfiguration voraus. Bei den View-Fällen läuft die gesamte Sequenz auf dem Fensterthread oder dem vor dem Start zulässigen Besitzerthread (`./libngui/docs/libngui.dox:38`). Für die Testvariante b wurden mit ripgrep die in Abschnitt 1 genannten Tests, API-Namen und benachbarten Hilfsfunktionen bis zu den konkreten Assertions verfolgt. Externe Anwendungen und Tests anderer Repositories waren außerhalb der Suche.

### Laufzeitmodell und Grenzen

- **Einstiege und Abhängigkeiten.** Die drei main-Funktionen führen in Demo, lokalen Skriptclient und Aufzeichnungswerkzeug. Weitere Einstiege sind öffentliche Bibliotheks-APIs, Plattformereignisse, Filter, virtuelle Hooks, Timer, Remote-Anfragen und Destruktoren. Klassische Header, C++23 mit `std::expected` (`__cpp_lib_expected=202211L` in den lokalen Headern). Keine Abhängigkeit der belegten Pfade von C++-Modulen, Coroutinen oder dynamisch geladenen C++-Plugins.
- **Plattform und Grafik.** Headless und SDL3, X11, Wayland, AccessKit und D-Bus. Skia mit CPU, GL und PDF, Blend2D, SVG über LunaSVG und Text über FreeType, HarfBuzz, SheenBidi und libunibreak. Übergänge zu C-APIs und plattformeigenen Handles sind vor allem bei Plattformlebensdauer und Fehlern relevant.
- **Nebenläufigkeit.** Die Anwendung bedient die Plattformereignisse, selbständige Looper und Fenster übernehmen ihren Besitz in getrennten Threads (`./libngui/libngui/looper.cpp:110`). Ports koordinieren FIFO, Weckfunktionen und Antworten. Synchrone Wartepfade können Plattformarbeit ausführen. Daneben laufen Zeitgeber, D-Bus und Remote-Server mit eigenem Shutdown und Join. Funktionslokale statische Register, atomare Standarddienste und threadlokale Wächter beeinflussen die Lebensdauer.
- **Besitz und Fehler.** Der View-Baum hält Kinder exklusiv, DisplayLists sind geteilt, Messenger nutzen schwache Verbindungen. Rohzeiger auf Views überleben stellenweise einen Hook im Aufrufer. Fehler kommen häufig als expected mit Error, daneben stehen Rückgabecodes und Ausnahmen. NDEBUG entfernt Assertions. Die Fälle unten benötigen keine verletzte Debug-Zusicherung.
- **I/O.** Dateisystem, lokale Stream-Sockets mit Framing und Wartefristen, serialisierte Messages, Aufzeichnungen, Druckdienst und Zwischenablage. Für die untersuchten Pfade sind weder Datenbanktransaktionen noch externe Nachrichtenbroker erkennbar.

### Verifikation und Werkzeuge

| Prüfung | Konfiguriert | Ausführung und Ergebnis im vorliegenden Material |
|---|---|---|
| Compiler und statische Analyse | Warnungen im Kopf, clang-tidy 20 laut `./.github/workflows/build.yml:319` und `./.clang-tidy:24`, u. a. bugprone und clang-analyzer | Kompilierbefehle vorhanden. Kein dem Prüfcommit zugeordnetes Ergebnis von tidy oder CI. |
| ASan und UBSan | Debug-Preset `./CMakePresets.json:137` und Build-Matrix `./.github/workflows/build.yml:319` | Lokaler CTest-Lauf laut `./build/asan/Testing/Temporary/LastTest.log` am 19.12. von 22:46 bis 22:48, vor dem Prüfcommit. 1.532 CTest-Markierungen „Test Passed“, keine „Test Failed“. Darunter 1.496 GoogleTest-Erfolge und 36 Korpusläufe. Neun GoogleTest-Skips separat. Weder ein neuer Lauf noch Nachweis für die hier gezeigten Abläufe oder deren Instrumentierung. |
| Fuzzing | `./.github/workflows/fuzz.yml:131` mit Clang, libFuzzer, ASan und UBSan, im Skia-Cache deaktiviert | Kein zuordenbares Fuzzing-Protokoll oder Ergebnis. Ein Korpuslauf belegt keinen Fuzzing-Lauf. |
| Coverage und weitere Instrumentierung | Coverage-Workflow `./.github/workflows/docs.yml:141`. Kein TSan- oder MSan-Lauf im untersuchten Material belegt. | Keine zweiggenaue Messung dieser Fälle und kein Nachweis zur Race-Erkennung. |

Die lokale Verifikation war rein statisch. Für zusätzliche Builds, Reproduktionen, Sanitizer und Archivierung lag keine ausdrückliche Freigabe vor. Das lokale `./build/skia/Testing/Temporary/LastTest.log` lieferte keinen Laufnachweis. Aus `./.github/workflows/release.yml:5` ergibt sich eine Quellveröffentlichung. Welche Optionen ein Verbraucher verwendet, bleibt offen. Aussagen über andere Compiler, Shared Builds, Windows, macOS, abweichende Optimierungen und fremde Bibliotheksimplementierungen lassen sich daraus nicht ableiten. Ausnutzbarkeit war kein Prüfgegenstand.

## 3. Statistics

| Finding type | Critical | High | Medium | Low | Summe |
|---|---:|---:|---:|---:|---:|
| Runtime defect | 7 | 4 | 7 | 0 | 18 |
| Build/link defect | 0 | 0 | 0 | 0 | 0 |
| Coverage gap | 0 | 0 | 1 | 0 | 1 |
| Maintainability risk | 0 | 0 | 0 | 0 | 0 |
| Convention deviation | 0 | 0 | 0 | 0 | 0 |
| **Gesamt** | **7** | **4** | **8** | **0** | **19** |

Eine offene Frage wird separat geführt. Drei systemische Muster sind in Abschnitt 6 beschrieben. Testdefekte liegen außerhalb von Variante b. Nr. 19 bündelt die Abdeckung mehrerer gefährlicher Rückkehr- und Parallelpfade und zählt einmal.

## 4. File-ranking table

Die Werte 5 und 4 folgen aus der Rolle im Ereignis-, Lebensdauer- und Threadmodell. Die übrigen Werte beruhen auf einem Textfilter. Z bezeichnet Zeilen, B Kontrollflusswörter (if, switch, while, for, catch), T ausgewählte Thread- und Sperrwörter (etwa mutex, thread, atomic, join), O ausgewählte Operationen mit Speicher, Sichten und Containern (etwa cast, delete, erase, data, span). Gezählt wurden Texttreffer nach Abschneiden von Zeilenkommentaren. Die Werte sind Näherungen und keine AST-Metriken. Wert 3 gilt ab B=8, T=2, O=12, mehr als 350 Zeilen oder bei einer cpp-Datei über 100 Zeilen. Für die übrigen gilt Wert 1 bei weniger als 80 Zeilen ohne B und mit O unter 3, sonst Wert 2.

| File | Score | Rationale | Review depth |
|---|---:|---|---|
| `./libngui/libngui/application.cpp` | 5 | Start, Plattformzugriff und Shutdown | full |
| `./libngui/libngui/application.hpp` | 5 | Thread- und Lebensdauerverträge | full |
| `./libngui/libngui/clock.cpp` | 5 | Timerliste und Worker-Ende | full |
| `./libngui/libngui/clock.hpp` | 5 | Aktionsbesitz und Memberreihenfolge | full |
| `./libngui/libngui/looper_port.cpp` | 5 | Queue, Waiter und Threadregister | full |
| `./libngui/libngui/looper.cpp` | 5 | Threadübergabe, Filter, Dispatch | full |
| `./libngui/libngui/looper.hpp` | 5 | Verträge, Thread- und Handlerzustand | full |
| `./libngui/libngui/message_runner.cpp` | 5 | Perioden, Generationen und Abbruch | full |
| `./libngui/libngui/message_runner.hpp` | 5 | Timervertrag und geteilter Zustand | full |
| `./libngui/libngui/messenger.cpp` | 5 | Zielauflösung, Antwort und Timeout | full |
| `./libngui/libngui/messenger.hpp` | 5 | Move, Adressidentität, Gültigkeit | full |
| `./libngui/libngui/private/looper_port.hpp` | 5 | Warteprädikate und Sperrfolge | full |
| `./libngui/libngui/window.cpp` | 5 | Fensterregister, Hooks, Popups und Rendering | full |
| `./libngui/libngui/window.hpp` | 5 | Besitz, asynchrone Fenster-API | full |
| `./libngui/libngui/clipboard.cpp` | 4 | Versionsprüfung und Plattformtransfer | full |
| `./libngui/libngui/clipboard.hpp` | 4 | Versionsprüfung und Plattformtransfer | full |
| `./libngui/libngui/handler.cpp` | 4 | Verkettung und Abmeldung | full |
| `./libngui/libngui/handler.hpp` | 4 | Verkettung und Abmeldung | full |
| `./libngui/libngui/invoker.cpp` | 4 | Nachrichtenbesitz und Antwortziel | full |
| `./libngui/libngui/invoker.hpp` | 4 | Nachrichtenbesitz und Antwortziel | full |
| `./libngui/libngui/locker.cpp` | 4 | Rekursion, Timeout und Freigabe | full |
| `./libngui/libngui/locker.hpp` | 4 | Rekursion, Timeout und Freigabe | full |
| `./libngui/libngui/message_filter.cpp` | 4 | Callback, Filterbesitz und Zielwechsel | full |
| `./libngui/libngui/message_filter.hpp` | 4 | Callback, Filterbesitz und Zielwechsel | full |
| `./libngui/libngui/platform/sdl3/dbus_accent.cpp` | 4 | Signalverarbeitung und Worker-Ende | full |
| `./libngui/libngui/platform/sdl3/dbus_notifications.cpp` | 4 | Warteschlange und D-Bus-Worker | full |
| `./libngui/libngui/print/print_job.cpp` | 4 | Seitenspeicher, Panel und Threads | full |
| `./libngui/libngui/print/print_job.hpp` | 4 | Seitenspeicher, Panel und Threads | full |
| `./libngui/libngui/remote/local_socket.cpp` | 4 | Framing, Ressourcen und Fristen | full |
| `./libngui/libngui/remote/private/local_socket.hpp` | 4 | Socketbesitz, Fristen | full |
| `./libngui/libngui/remote/private/recorder.hpp` | 4 | Ereignis- und Dateivertrag | full |
| `./libngui/libngui/remote/private/remote_server.hpp` | 4 | Worker, Socket und Stoppsignal | full |
| `./libngui/libngui/remote/recorder.cpp` | 4 | Dateilebensdauer und Ereignisfolge | full |
| `./libngui/libngui/remote/remote_control.cpp` | 4 | Endpunktwechsel und Anfragen | full |
| `./libngui/libngui/view.cpp` | 4 | Reentranz, Baum und Layout | full |
| `./libngui/libngui/view.hpp` | 4 | Reentranz, Baum und Layout | full |
| `./libngui/libngui/widgets/file_panel.cpp` | 4 | Dialogabschluss und geteilte Daten | full |
| `./libngui/libngui/widgets/file_panel.hpp` | 4 | Dialogabschluss und geteilte Daten | full |
| `./libngui/libngui/accessibility/accessibility.cpp` | 3 | Z 299, B 30, T 0, O 27 | skimmed |
| `./libngui/libngui/compat/compat_view.cpp` | 3 | Z 447, B 29, T 6, O 12 | skimmed |
| `./libngui/libngui/compat/private/compat_view.hpp` | 3 | Z 161, B 0, T 2, O 4 | skimmed |
| `./libngui/libngui/compat/private/shape.hpp` | 3 | Z 59, B 4, T 0, O 15 | skimmed |
| `./libngui/libngui/compat/rect.cpp` | 3 | Z 197, B 1, T 0, O 0 | skimmed |
| `./libngui/libngui/cursor.cpp` | 3 | Z 289, B 24, T 1, O 32 | skimmed |
| `./libngui/libngui/drag_data.cpp` | 3 | Z 116, B 13, T 0, O 16 | skimmed |
| `./libngui/libngui/environment.cpp` | 3 | Z 140, B 11, T 2, O 19 | skimmed |
| `./libngui/libngui/frame_trace.cpp` | 3 | Z 34, B 1, T 2, O 2 | skimmed |
| `./libngui/libngui/gfx/backend_registry.cpp` | 3 | Factory außerhalb der Sperre Z. 44–79 | targeted |
| `./libngui/libngui/gfx/backend_registry.hpp` | 3 | Z 100, B 0, T 2, O 7 | skimmed |
| `./libngui/libngui/gfx/bitmap.cpp` | 3 | Z 351, B 32, T 0, O 47 | skimmed |
| `./libngui/libngui/gfx/blend2d/blend2d_backend.cpp` | 3 | Z 1067, B 81, T 6, O 101 | skimmed |
| `./libngui/libngui/gfx/canvas.cpp` | 3 | Z 490, B 46, T 0, O 23 | skimmed |
| `./libngui/libngui/gfx/color_conversion.cpp` | 3 | Z 805, B 40, T 0, O 61 | skimmed |
| `./libngui/libngui/gfx/display_list_builder.cpp` | 3 | Z 347, B 11, T 4, O 70 | skimmed |
| `./libngui/libngui/gfx/display_list.cpp` | 3 | Z 1019, B 98, T 1, O 146 | skimmed |
| `./libngui/libngui/gfx/display_list.hpp` | 3 | Z 550, B 0, T 1, O 26 | skimmed |
| `./libngui/libngui/gfx/dump_backend.cpp` | 3 | Z 126, B 7, T 0, O 7 | skimmed |
| `./libngui/libngui/gfx/dump_backend.hpp` | 3 | Z 128, B 0, T 2, O 5 | skimmed |
| `./libngui/libngui/gfx/dump.cpp` | 3 | Z 738, B 59, T 7, O 34 | skimmed |
| `./libngui/libngui/gfx/extension/backend.hpp` | 3 | Z 267, B 0, T 0, O 15 | skimmed |
| `./libngui/libngui/gfx/icon_utils.cpp` | 3 | Z 325, B 34, T 6, O 31 | skimmed |
| `./libngui/libngui/gfx/icon_utils.hpp` | 3 | Z 172, B 0, T 0, O 14 | skimmed |
| `./libngui/libngui/gfx/image_registry.cpp` | 3 | Z 159, B 14, T 1, O 12 | skimmed |
| `./libngui/libngui/gfx/image_registry.hpp` | 3 | Z 128, B 0, T 2, O 5 | skimmed |
| `./libngui/libngui/gfx/linear_gradient.cpp` | 3 | Z 111, B 10, T 0, O 17 | skimmed |
| `./libngui/libngui/gfx/paint.hpp` | 3 | Z 76, B 0, T 2, O 0 | skimmed |
| `./libngui/libngui/gfx/path.cpp` | 3 | Z 217, B 15, T 0, O 34 | skimmed |
| `./libngui/libngui/gfx/png_writer.cpp` | 3 | Z 136, B 10, T 0, O 47 | skimmed |
| `./libngui/libngui/gfx/polygon.cpp` | 3 | Span und Vektoreinfügung | full |
| `./libngui/libngui/gfx/region_support.cpp` | 3 | Z 1079, B 122, T 0, O 5 | skimmed |
| `./libngui/libngui/gfx/region.cpp` | 3 | Z 414, B 32, T 0, O 15 | skimmed |
| `./libngui/libngui/gfx/shape.cpp` | 3 | Selbstreferenz Z. 334–346 | targeted |
| `./libngui/libngui/gfx/skia/pdf_document.cpp` | 3 | Z 264, B 25, T 0, O 13 | skimmed |
| `./libngui/libngui/gfx/skia/skia_backend.cpp` | 3 | Z 1176, B 87, T 8, O 71 | skimmed |
| `./libngui/libngui/gfx/svg_export_backend.cpp` | 3 | Z 1021, B 88, T 8, O 48 | skimmed |
| `./libngui/libngui/layout/abstract_layout.cpp` | 3 | Z 311, B 22, T 0, O 6 | skimmed |
| `./libngui/libngui/layout/card_layout.cpp` | 3 | Z 221, B 18, T 0, O 0 | skimmed |
| `./libngui/libngui/layout/collapsing_layouter.cpp` | 3 | Z 297, B 29, T 0, O 25 | skimmed |
| `./libngui/libngui/layout/complex_layouter.cpp` | 3 | Z 582, B 43, T 0, O 51 | skimmed |
| `./libngui/libngui/layout/grid_layout.cpp` | 3 | Z 488, B 56, T 0, O 7 | skimmed |
| `./libngui/libngui/layout/group_layout.cpp` | 3 | Z 186, B 15, T 0, O 4 | skimmed |
| `./libngui/libngui/layout/layout_builder.hpp` | 3 | Z 1927, B 89, T 0, O 6 | skimmed |
| `./libngui/libngui/layout/layout_item.cpp` | 3 | Z 154, B 12, T 0, O 3 | skimmed |
| `./libngui/libngui/layout/layout_optimizer.cpp` | 3 | Z 865, B 96, T 0, O 86 | skimmed |
| `./libngui/libngui/layout/layout_utils.cpp` | 3 | Z 426, B 34, T 0, O 8 | skimmed |
| `./libngui/libngui/layout/layout.cpp` | 3 | Z 499, B 57, T 0, O 9 | skimmed |
| `./libngui/libngui/layout/simple_layouter.cpp` | 3 | Z 440, B 35, T 0, O 45 | skimmed |
| `./libngui/libngui/layout/space_layout_item.cpp` | 3 | Z 134, B 6, T 0, O 0 | skimmed |
| `./libngui/libngui/layout/split_layout.cpp` | 3 | Z 1324, B 114, T 0, O 25 | skimmed |
| `./libngui/libngui/layout/split_view.cpp` | 3 | Z 223, B 9, T 0, O 1 | skimmed |
| `./libngui/libngui/layout/two_dimensional_layout.cpp` | 3 | Z 1048, B 71, T 0, O 21 | skimmed |
| `./libngui/libngui/layout/view_layout_item.cpp` | 3 | Z 109, B 6, T 0, O 0 | skimmed |
| `./libngui/libngui/locale/catalog.cpp` | 3 | Z 339, B 41, T 2, O 59 | skimmed |
| `./libngui/libngui/locale/formats.cpp` | 3 | Z 653, B 60, T 0, O 118 | skimmed |
| `./libngui/libngui/locale/languages.cpp` | 3 | Z 168, B 19, T 0, O 23 | skimmed |
| `./libngui/libngui/locale/locale_roster.cpp` | 3 | Z 146, B 14, T 1, O 5 | skimmed |
| `./libngui/libngui/locale/locale_roster.hpp` | 3 | Z 104, B 0, T 2, O 2 | skimmed |
| `./libngui/libngui/locale/number_grouping.cpp` | 3 | Z 91, B 12, T 0, O 10 | skimmed |
| `./libngui/libngui/locale/plural_forms.cpp` | 3 | Z 381, B 50, T 0, O 22 | skimmed |
| `./libngui/libngui/look/be/be_control_look.cpp` | 3 | Z 3134, B 157, T 0, O 10 | skimmed |
| `./libngui/libngui/look/be/be_decorator.cpp` | 3 | Z 729, B 42, T 0, O 34 | skimmed |
| `./libngui/libngui/look/be/private/be_control_look.hpp` | 3 | Z 398, B 1, T 0, O 4 | skimmed |
| `./libngui/libngui/look/control_look.cpp` | 3 | Z 454, B 15, T 0, O 4 | skimmed |
| `./libngui/libngui/look/control_look.hpp` | 3 | Z 1750, B 0, T 0, O 14 | skimmed |
| `./libngui/libngui/look/decorator.cpp` | 3 | Z 655, B 53, T 0, O 24 | skimmed |
| `./libngui/libngui/look/flat/flat_control_look.cpp` | 3 | Z 2161, B 123, T 0, O 8 | skimmed |
| `./libngui/libngui/look/flat/flat_decorator.cpp` | 3 | Z 587, B 40, T 0, O 28 | skimmed |
| `./libngui/libngui/look/haiku/haiku_control_look.cpp` | 3 | Z 3992, B 255, T 0, O 18 | skimmed |
| `./libngui/libngui/look/haiku/haiku_decorator.cpp` | 3 | Z 539, B 35, T 0, O 33 | skimmed |
| `./libngui/libngui/look/haiku/private/haiku_control_look.hpp` | 3 | Z 525, B 0, T 0, O 4 | skimmed |
| `./libngui/libngui/look/hsl.cpp` | 3 | Z 106, B 9, T 0, O 1 | skimmed |
| `./libngui/libngui/look/look_plugins.cpp` | 3 | Z 217, B 19, T 0, O 14 | skimmed |
| `./libngui/libngui/look/look_registry.cpp` | 3 | Factory, Sperren, Look-Wechsel | full |
| `./libngui/libngui/look/look_registry.hpp` | 3 | Sperrvertrag Z. 56–105 | targeted |
| `./libngui/libngui/look/palette.cpp` | 3 | Z 280, B 7, T 3, O 6 | skimmed |
| `./libngui/libngui/look/private/ported_look.hpp` | 3 | Z 668, B 1, T 0, O 6 | skimmed |
| `./libngui/libngui/look/window_decorator.cpp` | 3 | Z 139, B 9, T 0, O 2 | skimmed |
| `./libngui/libngui/message.cpp` | 3 | Feldbesitz und Aliasing Z. 978–1384 | targeted |
| `./libngui/libngui/message.hpp` | 3 | Z 1724, B 0, T 0, O 195 | skimmed |
| `./libngui/libngui/mime_table.cpp` | 3 | Z 1087, B 0, T 0, O 0 | skimmed |
| `./libngui/libngui/mime_type.cpp` | 3 | Z 209, B 23, T 0, O 28 | skimmed |
| `./ngui_demo/ngui_demo/ngui_demo.cpp` | 3 | Start und Lebensdauer Z. 1125–1169 | targeted |
| `./ngui_hey/ngui_hey/ngui_hey.cpp` | 3 | Argumente und Start Z. 176–205 | targeted |
| `./ngui_replay/ngui_replay/ngui_replay.cpp` | 3 | Einstieg Z. 108 | targeted |
| `./libngui/libngui/notification.cpp` | 3 | Versand Z. 216–254 | targeted |
| `./libngui/libngui/platform/cpu_presenter.cpp` | 3 | Z 78, B 6, T 0, O 14 | skimmed |
| `./libngui/libngui/platform/extension/platform.cpp` | 3 | Z 142, B 1, T 0, O 2 | skimmed |
| `./libngui/libngui/platform/extension/platform.hpp` | 3 | Threadregeln und Rückgaben Z. 222, 299, 613–664 | targeted |
| `./libngui/libngui/platform/headless_platform.cpp` | 3 | Erzeugen, Senden und Zwischenablage Z. 107–152, 443–475, 534–545 | targeted |
| `./libngui/libngui/platform/headless_platform.hpp` | 3 | Nachrichtenversand Z. 212 | targeted |
| `./libngui/libngui/platform/platform_registry.cpp` | 3 | Factory außerhalb der Sperre Z. 42–80 | targeted |
| `./libngui/libngui/platform/platform_registry.hpp` | 3 | Z 96, B 0, T 2, O 7 | skimmed |
| `./libngui/libngui/platform/sdl3/accesskit_bridge.cpp` | 3 | Z 729, B 76, T 3, O 37 | skimmed |
| `./libngui/libngui/platform/sdl3/dbus.cpp` | 3 | Z 106, B 4, T 0, O 0 | skimmed |
| `./libngui/libngui/platform/sdl3/linux_input_shape.cpp` | 3 | Z 379, B 21, T 0, O 30 | skimmed |
| `./libngui/libngui/platform/sdl3/private/accesskit_bridge.hpp` | 3 | Z 100, B 2, T 4, O 4 | skimmed |
| `./libngui/libngui/platform/sdl3/sdl_events.cpp` | 3 | Z 540, B 40, T 0, O 61 | skimmed |
| `./libngui/libngui/platform/sdl3/sdl_platform.cpp` | 3 | Hauptthread Z. 742–766, 1521–1554, 1759–1767, 2594–2613 | targeted |
| `./libngui/libngui/platform/sdl3/x11_drag_drop.cpp` | 3 | Z 1317, B 123, T 0, O 109 | skimmed |
| `./libngui/libngui/print/cups_printers.cpp` | 3 | Z 221, B 14, T 2, O 18 | skimmed |
| `./libngui/libngui/print/print_panels.cpp` | 3 | Z 383, B 21, T 0, O 21 | skimmed |
| `./libngui/libngui/print/skia_print_service.cpp` | 3 | Z 306, B 33, T 2, O 25 | skimmed |
| `./libngui/libngui/private/byte_view.hpp` | 3 | Z 56, B 0, T 0, O 15 | skimmed |
| `./libngui/libngui/private/cursor_state.hpp` | 3 | Z 55, B 0, T 2, O 0 | skimmed |
| `./libngui/libngui/private/utf8_text.hpp` | 3 | Z 97, B 12, T 0, O 8 | skimmed |
| `./libngui/libngui/property_info.cpp` | 3 | Z 141, B 12, T 0, O 15 | skimmed |
| `./libngui/libngui/property_info.hpp` | 3 | Z 136, B 0, T 0, O 13 | skimmed |
| `./libngui/libngui/remote/details/hey.cpp` | 3 | Z 708, B 83, T 0, O 71 | skimmed |
| `./libngui/libngui/remote/recording.cpp` | 3 | Ereignisformat Z. 199–298 | targeted |
| `./libngui/libngui/svg/icon_gamma.cpp` | 3 | Z 310, B 45, T 0, O 59 | skimmed |
| `./libngui/libngui/svg/lunasvg_renderer.cpp` | 3 | Z 408, B 48, T 0, O 44 | skimmed |
| `./libngui/libngui/svg/media_queries.cpp` | 3 | Z 245, B 39, T 0, O 42 | skimmed |
| `./libngui/libngui/text/core_text_source.cpp` | 3 | Z 573, B 56, T 2, O 30 | skimmed |
| `./libngui/libngui/text/directwrite_source.cpp` | 3 | Z 404, B 38, T 2, O 36 | skimmed |
| `./libngui/libngui/text/font_text_system.cpp` | 3 | Z 1435, B 131, T 2, O 179 | skimmed |
| `./libngui/libngui/text/font_text_system.hpp` | 3 | Z 294, B 0, T 2, O 25 | skimmed |
| `./libngui/libngui/text/font.cpp` | 3 | Z 569, B 54, T 0, O 60 | skimmed |
| `./libngui/libngui/text/font.hpp` | 3 | Z 360, B 0, T 0, O 23 | skimmed |
| `./libngui/libngui/text/fontconfig_source.cpp` | 3 | Z 362, B 28, T 2, O 12 | skimmed |
| `./libngui/libngui/text/text_layout.cpp` | 3 | Z 1281, B 145, T 0, O 163 | skimmed |
| `./libngui/libngui/text/text_layout.hpp` | 3 | Z 386, B 0, T 0, O 9 | skimmed |
| `./libngui/libngui/text/text_system.cpp` | 3 | Z 513, B 35, T 4, O 49 | skimmed |
| `./libngui/libngui/text/text_system.hpp` | 3 | Z 547, B 0, T 0, O 36 | skimmed |
| `./libngui/libngui/text/truncate_string.cpp` | 3 | Z 244, B 19, T 0, O 20 | skimmed |
| `./libngui/libngui/widgets/abstract_spinner.cpp` | 3 | Z 1379, B 107, T 0, O 35 | skimmed |
| `./libngui/libngui/widgets/abstract_spinner.hpp` | 3 | Z 270, B 0, T 0, O 12 | skimmed |
| `./libngui/libngui/widgets/alert.cpp` | 3 | Z 622, B 53, T 0, O 34 | skimmed |
| `./libngui/libngui/widgets/alert.hpp` | 3 | Z 221, B 0, T 0, O 18 | skimmed |
| `./libngui/libngui/widgets/button.cpp` | 3 | Z 516, B 53, T 0, O 8 | skimmed |
| `./libngui/libngui/widgets/channel_control.cpp` | 3 | Z 587, B 52, T 0, O 81 | skimmed |
| `./libngui/libngui/widgets/channel_control.hpp` | 3 | Z 327, B 0, T 0, O 28 | skimmed |
| `./libngui/libngui/widgets/channel_slider.cpp` | 3 | Z 771, B 63, T 0, O 58 | skimmed |
| `./libngui/libngui/widgets/check_box.cpp` | 3 | Z 341, B 24, T 0, O 7 | skimmed |
| `./libngui/libngui/widgets/color_control.cpp` | 3 | Z 963, B 71, T 0, O 74 | skimmed |
| `./libngui/libngui/widgets/color_well.cpp` | 3 | Z 496, B 44, T 0, O 19 | skimmed |
| `./libngui/libngui/widgets/column_list_view_views.cpp` | 3 | Z 772, B 79, T 0, O 7 | skimmed |
| `./libngui/libngui/widgets/column_list_view.cpp` | 3 | Z 2241, B 242, T 0, O 118 | skimmed |
| `./libngui/libngui/widgets/column_list_view.hpp` | 3 | Z 1023, B 0, T 0, O 23 | skimmed |
| `./libngui/libngui/widgets/column_types.cpp` | 3 | Z 480, B 28, T 0, O 17 | skimmed |
| `./libngui/libngui/widgets/column_types.hpp` | 3 | Z 522, B 0, T 0, O 12 | skimmed |
| `./libngui/libngui/widgets/control_icon.cpp` | 3 | Z 342, B 38, T 0, O 48 | skimmed |
| `./libngui/libngui/widgets/control.cpp` | 3 | Z 374, B 44, T 0, O 22 | skimmed |
| `./libngui/libngui/widgets/control.hpp` | 3 | Z 219, B 0, T 0, O 15 | skimmed |
| `./libngui/libngui/widgets/decimal_spinner.cpp` | 3 | Z 402, B 35, T 0, O 19 | skimmed |
| `./libngui/libngui/widgets/group_box.cpp` | 3 | Z 619, B 43, T 0, O 9 | skimmed |
| `./libngui/libngui/widgets/label.cpp` | 3 | Z 288, B 17, T 0, O 19 | skimmed |
| `./libngui/libngui/widgets/list_item.cpp` | 3 | Z 82, B 0, T 2, O 0 | skimmed |
| `./libngui/libngui/widgets/list_view.cpp` | 3 | Z 1971, B 243, T 0, O 60 | skimmed |
| `./libngui/libngui/widgets/list_view.hpp` | 3 | Z 535, B 0, T 0, O 11 | skimmed |
| `./libngui/libngui/widgets/menu_bar.cpp` | 3 | Z 386, B 31, T 0, O 11 | skimmed |
| `./libngui/libngui/widgets/menu_field_bar.cpp` | 3 | Z 211, B 13, T 0, O 1 | skimmed |
| `./libngui/libngui/widgets/menu_field.cpp` | 3 | Z 902, B 72, T 1, O 24 | skimmed |
| `./libngui/libngui/widgets/menu_field.hpp` | 3 | Z 255, B 0, T 0, O 18 | skimmed |
| `./libngui/libngui/widgets/menu_item.cpp` | 3 | Z 713, B 69, T 2, O 27 | skimmed |
| `./libngui/libngui/widgets/menu_symbols.cpp` | 3 | Z 264, B 3, T 1, O 9 | skimmed |
| `./libngui/libngui/widgets/menu_tracker.cpp` | 3 | Z 1107, B 139, T 1, O 25 | skimmed |
| `./libngui/libngui/widgets/menu.cpp` | 3 | Z 1912, B 238, T 0, O 40 | skimmed |
| `./libngui/libngui/widgets/menu.hpp` | 3 | Z 496, B 0, T 0, O 10 | skimmed |
| `./libngui/libngui/widgets/option_pop_up.cpp` | 3 | Z 284, B 25, T 0, O 10 | skimmed |
| `./libngui/libngui/widgets/outline_list_view.cpp` | 3 | Z 1184, B 129, T 0, O 73 | skimmed |
| `./libngui/libngui/widgets/outline_list_view.hpp` | 3 | Z 400, B 0, T 0, O 6 | skimmed |
| `./libngui/libngui/widgets/picture_button.cpp` | 3 | Z 213, B 18, T 0, O 4 | skimmed |
| `./libngui/libngui/widgets/pop_up_menu.cpp` | 3 | Z 146, B 13, T 2, O 2 | skimmed |
| `./libngui/libngui/widgets/radio_button.cpp` | 3 | Z 297, B 25, T 0, O 7 | skimmed |
| `./libngui/libngui/widgets/scroll_bar.cpp` | 3 | Z 1357, B 125, T 6, O 13 | skimmed |
| `./libngui/libngui/widgets/scroll_view.cpp` | 3 | Z 741, B 89, T 0, O 10 | skimmed |
| `./libngui/libngui/widgets/separator.cpp` | 3 | Z 417, B 30, T 0, O 9 | skimmed |
| `./libngui/libngui/widgets/slider.cpp` | 3 | Z 1244, B 106, T 0, O 20 | skimmed |
| `./libngui/libngui/widgets/slider.hpp` | 3 | Z 396, B 0, T 0, O 13 | skimmed |
| `./libngui/libngui/widgets/spinner.cpp` | 3 | Grenzwerte Z. 174–237 | targeted |
| `./libngui/libngui/widgets/status_bar.cpp` | 3 | Z 471, B 29, T 0, O 22 | skimmed |
| `./libngui/libngui/widgets/status_bar.hpp` | 3 | Z 170, B 0, T 0, O 17 | skimmed |
| `./libngui/libngui/widgets/string_item.cpp` | 3 | Z 109, B 4, T 0, O 3 | skimmed |
| `./libngui/libngui/widgets/switch.cpp` | 3 | Z 220, B 17, T 0, O 7 | skimmed |
| `./libngui/libngui/widgets/tab_view.cpp` | 3 | Z 1247, B 148, T 0, O 15 | skimmed |
| `./libngui/libngui/widgets/tab_view.hpp` | 3 | Z 377, B 0, T 0, O 15 | skimmed |
| `./libngui/libngui/widgets/text_field.cpp` | 3 | Z 1027, B 91, T 0, O 35 | skimmed |
| `./libngui/libngui/widgets/text_field.hpp` | 3 | Z 254, B 0, T 0, O 20 | skimmed |
| `./libngui/libngui/widgets/text_input.cpp` | 3 | Z 180, B 15, T 0, O 5 | skimmed |
| `./libngui/libngui/widgets/text_style_buffer.cpp` | 3 | Z 413, B 50, T 0, O 28 | skimmed |
| `./libngui/libngui/widgets/text_view.cpp` | 3 | Offset-Konvertierungen Z. 447–604, 3594–3759 | targeted |
| `./libngui/libngui/widgets/text_view.hpp` | 3 | Z 1002, B 0, T 0, O 33 | skimmed |
| `./libngui/libngui/widgets/tool_tip.cpp` | 3 | Z 565, B 41, T 8, O 5 | skimmed |
| `./libngui/libngui/accessibility/accessibility.hpp` | 2 | Z 299, B 0, T 0, O 3 | skimmed |
| `./libngui/libngui/app_defs.hpp` | 2 | Z 260, B 0, T 0, O 2 | skimmed |
| `./libngui/libngui/autolock.hpp` | 2 | Z 72, B 1, T 0, O 4 | skimmed |
| `./libngui/libngui/compat/private/bitmap.hpp` | 2 | Z 38, B 1, T 0, O 0 | skimmed |
| `./libngui/libngui/compat/private/font.hpp` | 2 | Z 190, B 7, T 0, O 7 | skimmed |
| `./libngui/libngui/compat/private/gradient.hpp` | 2 | Z 71, B 3, T 0, O 7 | skimmed |
| `./libngui/libngui/compat/private/interface_defs.hpp` | 2 | Z 177, B 0, T 0, O 8 | skimmed |
| `./libngui/libngui/compat/private/layout_utils.hpp` | 2 | Z 103, B 4, T 0, O 0 | skimmed |
| `./libngui/libngui/compat/private/rect.hpp` | 2 | Z 153, B 0, T 0, O 0 | skimmed |
| `./libngui/libngui/compat/private/region.hpp` | 2 | Z 96, B 3, T 0, O 10 | skimmed |
| `./libngui/libngui/compat/private/size.hpp` | 2 | Z 80, B 0, T 0, O 0 | skimmed |
| `./libngui/libngui/cursor.hpp` | 2 | Z 140, B 0, T 0, O 5 | skimmed |
| `./libngui/libngui/error.cpp` | 2 | Z 41, B 1, T 0, O 0 | skimmed |
| `./libngui/libngui/error.hpp` | 2 | Z 81, B 0, T 0, O 0 | skimmed |
| `./libngui/libngui/flags.hpp` | 2 | Z 219, B 1, T 0, O 11 | skimmed |
| `./libngui/libngui/gfx/bitmap.hpp` | 2 | Z 229, B 0, T 0, O 9 | skimmed |
| `./libngui/libngui/gfx/blend2d_backend.hpp` | 2 | Z 146, B 0, T 0, O 9 | skimmed |
| `./libngui/libngui/gfx/canvas.hpp` | 2 | Z 244, B 0, T 0, O 8 | skimmed |
| `./libngui/libngui/gfx/color.hpp` | 2 | Z 103, B 1, T 0, O 4 | skimmed |
| `./libngui/libngui/gfx/export_backend.hpp` | 2 | Z 74, B 0, T 0, O 4 | skimmed |
| `./libngui/libngui/gfx/extension/backend.cpp` | 2 | Z 64, B 2, T 0, O 7 | skimmed |
| `./libngui/libngui/gfx/glyph_run.hpp` | 2 | Z 52, B 0, T 0, O 6 | skimmed |
| `./libngui/libngui/gfx/int_rect.hpp` | 2 | Rundung und Sättigung Z. 35–103 | targeted |
| `./libngui/libngui/gfx/linear_gradient.hpp` | 2 | Z 93, B 0, T 0, O 4 | skimmed |
| `./libngui/libngui/gfx/path.hpp` | 2 | Z 145, B 0, T 0, O 5 | skimmed |
| `./libngui/libngui/gfx/pdf_document.hpp` | 2 | Z 210, B 0, T 0, O 8 | skimmed |
| `./libngui/libngui/gfx/picture.cpp` | 2 | Z 51, B 2, T 0, O 0 | skimmed |
| `./libngui/libngui/gfx/point.hpp` | 2 | Z 89, B 0, T 0, O 0 | skimmed |
| `./libngui/libngui/gfx/polygon.hpp` | 2 | Span und Vektoreinfügung | full |
| `./libngui/libngui/gfx/private/color_conversion.hpp` | 2 | Z 39, B 0, T 0, O 3 | skimmed |
| `./libngui/libngui/gfx/private/display_list_builder.hpp` | 2 | Z 77, B 0, T 0, O 6 | skimmed |
| `./libngui/libngui/gfx/private/dump_number.hpp` | 2 | Z 34, B 4, T 0, O 4 | skimmed |
| `./libngui/libngui/gfx/private/embedded_icons.hpp` | 2 | Z 23, B 0, T 0, O 8 | skimmed |
| `./libngui/libngui/gfx/private/png_writer.hpp` | 2 | Z 27, B 0, T 0, O 3 | skimmed |
| `./libngui/libngui/gfx/private/region_support.hpp` | 2 | Z 167, B 3, T 0, O 0 | skimmed |
| `./libngui/libngui/gfx/rect.hpp` | 2 | Z 251, B 3, T 0, O 0 | skimmed |
| `./libngui/libngui/gfx/region.hpp` | 2 | Z 174, B 0, T 0, O 0 | skimmed |
| `./libngui/libngui/gfx/rrect.cpp` | 2 | Z 64, B 3, T 0, O 2 | skimmed |
| `./libngui/libngui/gfx/shape.hpp` | 2 | Z 180, B 0, T 0, O 9 | skimmed |
| `./libngui/libngui/gfx/skia_backend.hpp` | 2 | Z 181, B 0, T 0, O 9 | skimmed |
| `./libngui/libngui/gfx/svg_export_backend.hpp` | 2 | Z 82, B 0, T 0, O 0 | skimmed |
| `./libngui/libngui/interface_defs.hpp` | 2 | Z 204, B 0, T 0, O 1 | skimmed |
| `./libngui/libngui/layout/abstract_layout_item.cpp` | 2 | Z 82, B 4, T 0, O 0 | skimmed |
| `./libngui/libngui/layout/abstract_layout.hpp` | 2 | Z 108, B 0, T 0, O 4 | skimmed |
| `./libngui/libngui/layout/card_layout.hpp` | 2 | Z 100, B 0, T 0, O 0 | skimmed |
| `./libngui/libngui/layout/grid_layout.hpp` | 2 | Z 256, B 0, T 0, O 1 | skimmed |
| `./libngui/libngui/layout/group_layout.hpp` | 2 | Z 145, B 0, T 0, O 0 | skimmed |
| `./libngui/libngui/layout/layout_context.cpp` | 2 | Z 45, B 4, T 0, O 2 | skimmed |
| `./libngui/libngui/layout/layout_context.hpp` | 2 | Z 64, B 0, T 0, O 8 | skimmed |
| `./libngui/libngui/layout/layout_item.hpp` | 2 | Z 185, B 0, T 0, O 5 | skimmed |
| `./libngui/libngui/layout/layout_utils.hpp` | 2 | Z 240, B 0, T 0, O 1 | skimmed |
| `./libngui/libngui/layout/layout_views.cpp` | 2 | Z 93, B 3, T 0, O 3 | skimmed |
| `./libngui/libngui/layout/layout.hpp` | 2 | Z 263, B 0, T 0, O 4 | skimmed |
| `./libngui/libngui/layout/layouter.cpp` | 2 | Z 62, B 4, T 0, O 0 | skimmed |
| `./libngui/libngui/layout/private/collapsing_layouter.hpp` | 2 | Z 69, B 1, T 0, O 4 | skimmed |
| `./libngui/libngui/layout/private/complex_layouter.hpp` | 2 | Z 91, B 0, T 0, O 8 | skimmed |
| `./libngui/libngui/layout/private/layout_optimizer.hpp` | 2 | Z 89, B 0, T 0, O 6 | skimmed |
| `./libngui/libngui/layout/private/layouter.hpp` | 2 | Z 82, B 0, T 0, O 8 | skimmed |
| `./libngui/libngui/layout/private/simple_layouter.hpp` | 2 | Z 73, B 0, T 0, O 7 | skimmed |
| `./libngui/libngui/layout/private/split_layout.hpp` | 2 | Z 190, B 0, T 0, O 4 | skimmed |
| `./libngui/libngui/layout/private/view_layout_item.hpp` | 2 | Z 53, B 1, T 0, O 0 | skimmed |
| `./libngui/libngui/layout/space_layout_item.hpp` | 2 | Z 124, B 0, T 0, O 0 | skimmed |
| `./libngui/libngui/layout/split_view.hpp` | 2 | Z 219, B 0, T 0, O 1 | skimmed |
| `./libngui/libngui/layout/two_dimensional_layout.hpp` | 2 | Z 197, B 0, T 0, O 4 | skimmed |
| `./libngui/libngui/locale/catalog.hpp` | 2 | Z 169, B 0, T 0, O 8 | skimmed |
| `./libngui/libngui/locale/date_format.hpp` | 2 | Z 99, B 0, T 0, O 3 | skimmed |
| `./libngui/libngui/locale/number_format.hpp` | 2 | Z 84, B 0, T 0, O 3 | skimmed |
| `./libngui/libngui/locale/private/languages.hpp` | 2 | Z 38, B 0, T 0, O 7 | skimmed |
| `./libngui/libngui/locale/private/number_grouping.hpp` | 2 | Z 32, B 0, T 0, O 3 | skimmed |
| `./libngui/libngui/look/extension/look_plugin.hpp` | 2 | Z 116, B 7, T 0, O 0 | skimmed |
| `./libngui/libngui/look/flat/private/flat_control_look.hpp` | 2 | Z 309, B 0, T 0, O 4 | skimmed |
| `./libngui/libngui/look/palette.hpp` | 2 | Z 163, B 0, T 0, O 1 | skimmed |
| `./libngui/libngui/look/private/decorator.hpp` | 2 | Z 238, B 0, T 0, O 3 | skimmed |
| `./libngui/libngui/look/window_decorator.hpp` | 2 | Z 259, B 0, T 0, O 6 | skimmed |
| `./libngui/libngui/mime_type.hpp` | 2 | Z 148, B 0, T 0, O 10 | skimmed |
| `./libngui/libngui/notification.hpp` | 2 | Z 168, B 0, T 0, O 5 | skimmed |
| `./libngui/libngui/platform/cpu_presenter.hpp` | 2 | Z 48, B 0, T 0, O 3 | skimmed |
| `./libngui/libngui/platform/sdl_platform.hpp` | 2 | Z 195, B 0, T 0, O 8 | skimmed |
| `./libngui/libngui/platform/sdl3/private/accesskit.hpp` | 2 | Z 38, B 2, T 0, O 0 | skimmed |
| `./libngui/libngui/platform/sdl3/private/dbus_notifications.hpp` | 2 | Z 54, B 0, T 0, O 6 | skimmed |
| `./libngui/libngui/platform/sdl3/private/frame_hit.hpp` | 2 | Z 53, B 3, T 0, O 0 | skimmed |
| `./libngui/libngui/platform/sdl3/private/system_accent.hpp` | 2 | Z 47, B 0, T 0, O 4 | skimmed |
| `./libngui/libngui/print/private/system_printers.hpp` | 2 | Z 67, B 0, T 0, O 9 | skimmed |
| `./libngui/libngui/print/skia_print_service.hpp` | 2 | Z 132, B 0, T 0, O 10 | skimmed |
| `./libngui/libngui/private/application_private.hpp` | 2 | Z 73, B 0, T 0, O 4 | skimmed |
| `./libngui/libngui/private/drag_data.hpp` | 2 | Z 39, B 0, T 0, O 3 | skimmed |
| `./libngui/libngui/private/environment.hpp` | 2 | Z 69, B 0, T 0, O 11 | skimmed |
| `./libngui/libngui/private/mime_table.hpp` | 2 | Z 25, B 0, T 0, O 5 | skimmed |
| `./libngui/libngui/private/read_file.hpp` | 2 | Z 65, B 5, T 0, O 5 | skimmed |
| `./libngui/libngui/private/screen_frame.hpp` | 2 | Z 40, B 4, T 0, O 1 | skimmed |
| `./libngui/libngui/private/scripting_support.hpp` | 2 | Z 47, B 2, T 0, O 0 | skimmed |
| `./libngui/libngui/private/utf8_path.hpp` | 2 | Z 44, B 2, T 0, O 2 | skimmed |
| `./libngui/libngui/private/view_private.hpp` | 2 | Wächter für Lebensdauer und Nachrichten | full |
| `./libngui/libngui/private/view_text.hpp` | 2 | Z 54, B 0, T 0, O 4 | skimmed |
| `./libngui/libngui/process_info.cpp` | 2 | Z 83, B 7, T 0, O 8 | skimmed |
| `./libngui/libngui/remote/details/hey.hpp` | 2 | Z 68, B 0, T 0, O 4 | skimmed |
| `./libngui/libngui/remote/recording.hpp` | 2 | Zeit, Reihenfolge und Geometrie Z. 31–87 | targeted |
| `./libngui/libngui/remote/remote_control.hpp` | 2 | Endpunktwechsel und Anfragen | targeted |
| `./libngui/libngui/svg/lunasvg_renderer.hpp` | 2 | Z 85, B 0, T 0, O 6 | skimmed |
| `./libngui/libngui/text/font_source.cpp` | 2 | Z 31, B 3, T 0, O 0 | skimmed |
| `./libngui/libngui/text/font_source.hpp` | 2 | Z 141, B 0, T 0, O 6 | skimmed |
| `./libngui/libngui/text/private/embedded_fonts.hpp` | 2 | Z 21, B 0, T 0, O 7 | skimmed |
| `./libngui/libngui/text/private/truncate_string.hpp` | 2 | Z 32, B 0, T 0, O 4 | skimmed |
| `./libngui/libngui/text/unicode_block.hpp` | 2 | Z 324, B 0, T 0, O 1 | skimmed |
| `./libngui/libngui/widgets/button.hpp` | 2 | Z 209, B 0, T 0, O 8 | skimmed |
| `./libngui/libngui/widgets/channel_slider.hpp` | 2 | Z 248, B 0, T 0, O 11 | skimmed |
| `./libngui/libngui/widgets/check_box.hpp` | 2 | Z 166, B 0, T 0, O 7 | skimmed |
| `./libngui/libngui/widgets/color_control.hpp` | 2 | Z 251, B 0, T 0, O 5 | skimmed |
| `./libngui/libngui/widgets/color_well.hpp` | 2 | Z 202, B 0, T 0, O 9 | skimmed |
| `./libngui/libngui/widgets/decimal_spinner.hpp` | 2 | Z 176, B 0, T 0, O 7 | skimmed |
| `./libngui/libngui/widgets/group_box.hpp` | 2 | Z 199, B 0, T 0, O 8 | skimmed |
| `./libngui/libngui/widgets/label.hpp` | 2 | Z 126, B 0, T 0, O 7 | skimmed |
| `./libngui/libngui/widgets/list_item.hpp` | 2 | Z 151, B 0, T 0, O 4 | skimmed |
| `./libngui/libngui/widgets/menu_bar.hpp` | 2 | Z 202, B 0, T 0, O 8 | skimmed |
| `./libngui/libngui/widgets/menu_item.hpp` | 2 | Z 220, B 0, T 0, O 7 | skimmed |
| `./libngui/libngui/widgets/option_control.cpp` | 2 | Z 99, B 7, T 0, O 8 | skimmed |
| `./libngui/libngui/widgets/option_control.hpp` | 2 | Z 146, B 0, T 0, O 9 | skimmed |
| `./libngui/libngui/widgets/option_pop_up.hpp` | 2 | Z 148, B 0, T 0, O 10 | skimmed |
| `./libngui/libngui/widgets/picture_button.hpp` | 2 | Z 165, B 0, T 0, O 4 | skimmed |
| `./libngui/libngui/widgets/pop_up_menu.hpp` | 2 | Z 133, B 0, T 0, O 6 | skimmed |
| `./libngui/libngui/widgets/private/column_list_view_private.hpp` | 2 | Z 129, B 0, T 0, O 0 | skimmed |
| `./libngui/libngui/widgets/private/menu_private.hpp` | 2 | Z 124, B 0, T 0, O 6 | skimmed |
| `./libngui/libngui/widgets/private/menu_tracker.hpp` | 2 | Z 166, B 0, T 0, O 9 | skimmed |
| `./libngui/libngui/widgets/private/text_input.hpp` | 2 | Z 56, B 0, T 0, O 4 | skimmed |
| `./libngui/libngui/widgets/private/text_style_buffer.hpp` | 2 | Z 90, B 0, T 0, O 0 | skimmed |
| `./libngui/libngui/widgets/private/tool_tip_popup.hpp` | 2 | Z 95, B 0, T 0, O 4 | skimmed |
| `./libngui/libngui/widgets/radio_button.hpp` | 2 | Z 128, B 0, T 0, O 7 | skimmed |
| `./libngui/libngui/widgets/scroll_bar.hpp` | 2 | Z 290, B 0, T 0, O 9 | skimmed |
| `./libngui/libngui/widgets/scroll_view.hpp` | 2 | Z 190, B 0, T 0, O 3 | skimmed |
| `./libngui/libngui/widgets/separator.hpp` | 2 | Z 187, B 0, T 0, O 7 | skimmed |
| `./libngui/libngui/widgets/spinner.hpp` | 2 | Z 139, B 0, T 0, O 6 | skimmed |
| `./libngui/libngui/widgets/string_item.hpp` | 2 | Z 72, B 0, T 0, O 3 | skimmed |
| `./libngui/libngui/widgets/switch.hpp` | 2 | Z 126, B 0, T 0, O 7 | skimmed |
| `./libngui/libngui/widgets/tool_tip.hpp` | 2 | Z 176, B 0, T 0, O 7 | skimmed |
| `./libngui/libngui/compat/point.cpp` | 1 | Z 69, B 0, T 0, O 0 | skimmed |
| `./libngui/libngui/compat/private/control_look.hpp` | 1 | Z 34, B 0, T 0, O 0 | skimmed |
| `./libngui/libngui/compat/private/point.hpp` | 1 | Z 57, B 0, T 0, O 0 | skimmed |
| `./libngui/libngui/compat/private/string.hpp` | 1 | Z 24, B 0, T 0, O 0 | skimmed |
| `./libngui/libngui/gfx/dump.hpp` | 1 | Z 50, B 0, T 0, O 0 | skimmed |
| `./libngui/libngui/gfx/extension/native_window.hpp` | 1 | Z 48, B 0, T 0, O 0 | skimmed |
| `./libngui/libngui/gfx/insets.hpp` | 1 | Z 38, B 0, T 0, O 0 | skimmed |
| `./libngui/libngui/gfx/line.hpp` | 1 | Z 33, B 0, T 0, O 0 | skimmed |
| `./libngui/libngui/gfx/picture.hpp` | 1 | Z 65, B 0, T 0, O 0 | skimmed |
| `./libngui/libngui/gfx/rrect.hpp` | 1 | Z 64, B 0, T 0, O 0 | skimmed |
| `./libngui/libngui/gfx/size.hpp` | 1 | Z 53, B 0, T 0, O 0 | skimmed |
| `./libngui/libngui/layout/abstract_layout_item.hpp` | 1 | Z 78, B 0, T 0, O 0 | skimmed |
| `./libngui/libngui/layout/card_view.hpp` | 1 | Z 42, B 0, T 0, O 2 | skimmed |
| `./libngui/libngui/layout/grid_view.hpp` | 1 | Z 55, B 0, T 0, O 2 | skimmed |
| `./libngui/libngui/layout/group_view.hpp` | 1 | Z 55, B 0, T 0, O 2 | skimmed |
| `./libngui/libngui/layout/one_element_layouter.cpp` | 1 | Z 75, B 0, T 0, O 0 | skimmed |
| `./libngui/libngui/layout/private/one_element_layouter.hpp` | 1 | Z 45, B 0, T 0, O 0 | skimmed |
| `./libngui/libngui/locale/private/plural_forms.hpp` | 1 | Z 79, B 0, T 0, O 2 | skimmed |
| `./libngui/libngui/look/be_look.hpp` | 1 | Z 30, B 0, T 0, O 0 | skimmed |
| `./libngui/libngui/look/be/be_look.cpp` | 1 | Z 32, B 0, T 0, O 0 | skimmed |
| `./libngui/libngui/look/be/private/be_decorator.hpp` | 1 | Z 53, B 0, T 0, O 0 | skimmed |
| `./libngui/libngui/look/flat_look.hpp` | 1 | Z 34, B 0, T 0, O 0 | skimmed |
| `./libngui/libngui/look/flat/flat_look.cpp` | 1 | Z 26, B 0, T 0, O 0 | skimmed |
| `./libngui/libngui/look/flat/private/flat_decorator.hpp` | 1 | Z 51, B 0, T 0, O 0 | skimmed |
| `./libngui/libngui/look/haiku_look.hpp` | 1 | Z 28, B 0, T 0, O 0 | skimmed |
| `./libngui/libngui/look/haiku/haiku_look.cpp` | 1 | Z 26, B 0, T 0, O 0 | skimmed |
| `./libngui/libngui/look/haiku/private/haiku_decorator.hpp` | 1 | Z 53, B 0, T 0, O 0 | skimmed |
| `./libngui/libngui/look/material.hpp` | 1 | Z 25, B 0, T 0, O 0 | skimmed |
| `./libngui/libngui/look/private/drawing_engine.hpp` | 1 | Z 45, B 0, T 0, O 0 | skimmed |
| `./libngui/libngui/look/private/hsl.hpp` | 1 | Z 29, B 0, T 0, O 0 | skimmed |
| `./libngui/libngui/platform/sdl3/private/accesskit_tree.hpp` | 1 | Z 37, B 0, T 0, O 0 | skimmed |
| `./libngui/libngui/platform/sdl3/private/dbus.hpp` | 1 | Z 64, B 0, T 0, O 0 | skimmed |
| `./libngui/libngui/platform/sdl3/private/drop_payload.hpp` | 1 | Z 35, B 0, T 0, O 0 | skimmed |
| `./libngui/libngui/platform/sdl3/private/linux_input_shape.hpp` | 1 | Z 48, B 0, T 0, O 0 | skimmed |
| `./libngui/libngui/platform/sdl3/private/sdl_events.hpp` | 1 | Z 74, B 0, T 0, O 2 | skimmed |
| `./libngui/libngui/platform/sdl3/private/window_stacking.hpp` | 1 | Z 37, B 0, T 0, O 0 | skimmed |
| `./libngui/libngui/platform/sdl3/private/x11_drag_drop.hpp` | 1 | Z 53, B 0, T 0, O 0 | skimmed |
| `./libngui/libngui/print/private/print_panels.hpp` | 1 | Z 38, B 0, T 0, O 0 | skimmed |
| `./libngui/libngui/private/frame_trace.hpp` | 1 | Z 27, B 0, T 0, O 2 | skimmed |
| `./libngui/libngui/private/function_symbol.hpp` | 1 | Z 23, B 0, T 0, O 1 | skimmed |
| `./libngui/libngui/private/platform_event.hpp` | 1 | Z 28, B 0, T 0, O 0 | skimmed |
| `./libngui/libngui/private/process_info.hpp` | 1 | Z 19, B 0, T 0, O 0 | skimmed |
| `./libngui/libngui/private/window_list.hpp` | 1 | Z 62, B 0, T 0, O 0 | skimmed |
| `./libngui/libngui/remote/private/remote_source.hpp` | 1 | Z 34, B 0, T 0, O 0 | skimmed |
| `./libngui/libngui/svg/media_queries.hpp` | 1 | Z 38, B 0, T 0, O 2 | skimmed |
| `./libngui/libngui/svg/private/icon_gamma.hpp` | 1 | Z 38, B 0, T 0, O 2 | skimmed |
| `./libngui/libngui/version.cpp` | 1 | Z 13, B 0, T 0, O 0 | skimmed |
| `./libngui/libngui/version.hpp.in` | 1 | Z 38, B 0, T 0, O 0 | skimmed |
| `./libngui/libngui/widgets/private/control_icon.hpp` | 1 | Z 50, B 0, T 0, O 0 | skimmed |
| `./libngui/libngui/widgets/private/menu_field_bar.hpp` | 1 | Z 61, B 0, T 0, O 0 | skimmed |
| `./libngui/libngui/widgets/private/menu_symbols.hpp` | 1 | Z 39, B 0, T 0, O 0 | skimmed |
| `./libngui/libngui/widgets/range.hpp` | 1 | Z 29, B 0, T 0, O 0 | skimmed |
| `./libngui/libngui/widgets/separator_item.hpp` | 1 | Z 39, B 0, T 0, O 0 | skimmed |

## 5. Findings

**Addendum on the fix status (2026-12-20, PR #464, branch `fix/defects-2026-12-19b`).** All 18 findings were checked against the code and confirmed; all are fixed. The coverage gap 19 is closed by the tests of findings 1 to 6, and the open question 20 is decided and settled by a change. Every entry is ticked and carries a line **Fix** with the change and its test. The status of the systemic patterns is in section 6. The fix lines and this addendum are in US English, as the project's documents are (ADR-133); the report itself is left as it was written.

- **Reproduction.** Each test was written first and seen failing against the unfixed code (commit `26fd930b`) in the preset `asan`; the fix lines name the failure: a heap-use-after-free or a SEGV reported by AddressSanitizer for findings 1 to 6 and 8, a signed overflow reported by UndefinedBehaviorSanitizer for finding 12, a failed expectation for the others. Two exceptions, as the fix lines say: the test of finding 9 guards the result only (it passes without the fix, as the finding predicted for this libstdc++), and finding 17 has no test of its own (the leaked entry was not observable through the API). 19 tests are new.
- **Checks run on the final state** (GCC 13.3 and Clang 20 on Linux): the presets `ci` (release build, warnings as errors) and `asan` (AddressSanitizer and UndefinedBehaviorSanitizer) build without a warning and pass 1560 of 1560 tests each (5 and 9 of them skip themselves: other systems, a locale the machine lacks, tests that do not run under the sanitizers); Clang 20 with the flags of `ci` builds without a warning and passes 1560 of 1560; the preset `skia` (Skia, SDL3, Blend2D, AccessKit) passes 1782 of 1782, 20 of which skip themselves (other systems, and the D-Bus and X11 tests, which this work does not touch); clang-tidy 20 over the whole tree of the preset `tidy` reports nothing; clang-format 20, the test catalog (1820 tests), the layout check, the SDL boundary check and codespell are clean. The 19 new tests run under valgrind (memcheck) without a report, and the three that use threads (`PrintJobTest.ListsDrawnFromSeveralThreadsAllReachThePage`, `ClipboardTest.AFetchThatACommitPassedIsMadeAgain`, `RecordingTest.TheTimesOfARecordingNeverGoBack`) run under Helgrind without a data race; Helgrind's only remark concerns `LooperPort::push()`, which notifies a condition variable without holding its lock; that is allowed and was so before.
- **Not verified locally:** MSVC and Apple Clang; CI builds and tests both. ThreadSanitizer was not run: the project has no preset for it, Helgrind stood in for it. The intermediate commits were not built one by one; only the final state was.

**Behavior an application can notice.**

- *Views:* `View::add_child()` and `Window::add_child()` return `nullptr` when an attach hook took the new child out again (finding 1); before, they returned a pointer to a view that was no child any more or was gone. `View::remove_child()` returns `nullptr` when a detach hook destroyed the parent (2). `View::set_font()` marks the view for drawing before `layout_invalidated()` runs, not after (3). A view that takes itself out in `do_layout()` hears no `layout_changed()`, its children are not laid out in that pass, and its layout stays invalid (15).
- *Export and printing:* a snapshot, record or export of a view that left its window while the pending frame was drawn or the view was laid out fails with `invalid_argument` (4). `PrintJob::draw_list()` may be called from several threads at once; one that overlaps `commit_job()` or `cancel_job()` reports a job that is not begun (6).
- *Handlers:* a looper whose next handler is removed has no next handler afterwards (7). `Handler::set_next_handler()` refuses a next handler that would close a circle: an assertion in a debug build, ignored otherwise (7).
- *Clocks and runners:* `ManualClock::advance()` stops at `Clock::Time::max()` (12). A `MessageRunner` whose next time lies beyond the clock's range sends nothing more, also on a `ManualClock` that reaches the end of its range (11). `ManualClock` destroys its pending actions before its timers end (8).
- *Clipboard:* `Clipboard::lock()` on the system clipboard may ask the platform more than once when a commit of another clipboard object passes its fetch (10).
- *Remote control and recording:* `Application::enable_remote_control()` with another name of the directory it already listens in starts anew there, like the same name (13). A recording's first events of a window are its frame and scale also when input waited in the window's queue as the recording began (16). The time of a recorded event is the time it is written, under the recorder's lock, and never earlier than the time before it; the windows encode their events one after the other (20).
- *Popups:* a popup behind one that closes itself in a hook is visited in the same walk; above all it is drawn in the same frame (14).
- *Geometry:* `IntRect::rounded_from()` keeps whole edges from 2^23 on where they are (18). `Polygon::add_points()` accepts a span of the polygon's own points (9).

**New names.** None in the public API. Internal: `details::ViewWatch::left_parent()` and `ViewWatch::view_left_parent()`, `Window::next_popup()`, `details::WindowAccess::scale()`. `ManualClock` declares its destructor and deletes copying and moving, which its mutex excluded already.

**Deviations from the proposed strategies.**

- Finding 3: the order of the two steps was changed instead of watching the view.
- Finding 5: a subtree that was taken out and lives on is still invalidated after printing; only a destroyed one is left alone.
- Finding 13: only the first half was done (the identity of the directory before the switch). The destructor of the server still removes socket and token by name.
- Finding 17: the registry was removed instead of cleaned up when a queued drop is discarded.
- Finding 19: Helgrind in place of ThreadSanitizer.

**Left to the maintainer.**

- Whether the server's destructor should remove socket and token only if they are still its own (finding 13, second half). No path is known any more on which two servers of one application share a socket.
- Whether the rule of question 20 (the order of the stream is the order of the times) belongs in ADR-084, and whether encoding under the recorder's lock is acceptable for very large events; the alternative is to take the time under the lock and to reserve the place in the stream there, which needs a queue of pending frames.
- The language of this report: its text is German, against ADR-133. It was not translated, since the report is a record of its analysis.

### 🔴 Critical

- [x] 1. [./libngui/libngui/view.cpp:202] {Critical} {Confidence: high} {Runtime defect} {lifetime & memory} **Direktes Einhängen greift nach dem Hook auf ein zerstörtes Kind zu**
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. `View::attach_child()` watches itself and the new child (`details::ViewWatch`) across `attach()`. If an attach hook destroyed the parent or took the child out of it again, it returns `nullptr` and touches neither: no damage from the child's frame, no layout invalidation, no pointer to a view the caller no longer has in this parent. To tell a child that left its parent and lives on from one that stayed, `ViewWatch` learned `left_parent()`, which `View::remove_child()` reports (`ViewWatch::view_left_parent()`); a child that a hook took out and added to the same parent once more counts as taken, since whoever took it has it. `View::add_child()` documents the new `nullptr`. Test: `ViewTest.AViewAddedToAnAttachedParentMayEndInItsAttachHook` (without the fix: AddressSanitizer heap-use-after-free in `View::attach_child()`, `view.cpp:202`).
  - attach beendet den inneren Durchlauf korrekt. attach_child liest anschließend über den alten Zeiger den Rahmen.
    - Violated contract/invariant: `./libngui/libngui/view.hpp:236–245` erlaubt Selbstzerstörung in attached_to_window und untersagt jeden weiteren Zugriff. Der Besitz geht bei remove_child zurück an den Aufrufer (`./libngui/libngui/view.cpp:228–235`).
    - Feasible path: Window::add_child (`./libngui/libngui/window.cpp:737`) → `./libngui/libngui/view.cpp:168–201` → attach und attached_to_window (`./libngui/libngui/view.cpp:1470–1484`). Der Hook ruft remove_self auf und lässt den zurückgegebenen Besitzer enden (`./libngui/libngui/view.cpp:238`, `./libngui/libngui/view.cpp:143`). Der innere Wächter bricht ab. Danach liest frame in `./libngui/libngui/view.cpp:298` das freigegebene frame_.
    - Triggering condition & premises: Ein sichtbares oder noch nicht angezeigtes Fenster mit bereits angehängter Wurzel genügt. Das neue Kind entfernt sich direkt beim Attach. Deterministisch, ohne weiteren Thread.
    - Evidence status: static argument
    - Impact: Use-after-free mit undefiniertem Verhalten, möglichem Absturz und ungültigem Rückgabewert.
  - Fix strategy: Kind und Empfänger über den gesamten Aufruf beobachten. Nach einer Entnahme die Zugehörigkeit prüfen und weder Geometrie noch Layout noch Rückgabewert auf den alten Zeiger stützen.

- [x] 2. [./libngui/libngui/view.cpp:224] {Critical} {Confidence: high} {Runtime defect} {lifetime & memory} **Beim Entfernen eines Kindes kann der Elternknoten vor der zweiten Suche sterben**
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. `View::remove_child()` watches itself across `child->detach()` and returns `nullptr` when a detach hook destroyed it: the child went with it, so there is nothing to hand back, and the second search in `children_` is not made. The `\return` of `remove_child()` says so. Test: `ViewTest.ADetachHookMayEndTheParentThatRemovesItsView` (without the fix: heap-use-after-free in `View::remove_child()`, `view.cpp:224`).
  - Die erneute Suche toleriert geänderte Geschwister, setzt aber ein lebendes Elternobjekt voraus.
    - Violated contract/invariant: `./libngui/libngui/view.hpp:236–245` gestattet die Zerstörung anderer Views in detached_from_window. Die Zerstörung des Elternknotens beendet auch den Besitz seines Kindervektors (`./libngui/libngui/view.cpp:143–166`).
    - Feasible path: Ein angehängter Elternknoten P entfernt sein Kind C (`./libngui/libngui/view.cpp:208–222`). In `./libngui/libngui/view.cpp:1527` lässt C den über P.remove_self zurückgegebenen Besitzer enden. P überspringt das bereits im Detach befindliche C (`./libngui/libngui/view.cpp:1538`). Beim Abbau von P stirbt auch C. Dessen Wächter kehrt bei `./libngui/libngui/view.cpp:1528` zurück. Die äußere Suche in `./libngui/libngui/view.cpp:224` liest nun den zerstörten Vektor von P.
    - Triggering condition & premises: P ist selbst ein entnehmbares Kind, P und C haben keine weiteren Hooks mit Seiteneffekten. Die Entnahme durch C ist seltener als eine Selbstentnahme, aber regulär zulässig und reproduzierbar.
    - Evidence status: static argument
    - Impact: Use-after-free, bei weiterer Verarbeitung auch Speicherbeschädigung möglich.
  - Fix strategy: Die Lebensdauer des Empfängers über detach überwachen und vor der erneuten Suche aussteigen, wenn dieser zerstört wurde.

- [x] 3. [./libngui/libngui/view.cpp:978] {Critical} {Confidence: high} {Runtime defect} {lifetime & memory} **Schriftänderung invalidiert eine bereits zerstörte View**
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. `View::set_font()` calls `invalidate()` before the layout notification, which is now its last statement, so nothing touches the view after the hook `layout_invalidated()`. Deviation from the proposed strategy (watch the view and skip the rest): the order was changed instead, which needs no watch on either branch; an application sees the view marked for drawing before `layout_invalidated()` runs, not after. Test: `ViewTest.AViewMayEndItselfWhenItsFontChanges` (without the fix: heap-use-after-free in `View::set_font()`, `view.cpp:978`).
  - set_font führt nach dem Layout-Hook bedingungslos die grafische Invalidierung aus.
    - Violated contract/invariant: `./libngui/libngui/view.hpp:236–245` schließt weitere Zugriffe nach Selbstzerstörung in layout_invalidated aus. invalidate verändert die beiden gespeicherten Listen (`./libngui/libngui/view.cpp:891–895`).
    - Feasible path: Ein frisches Kind im Baum eines einfachen Elternknotens erhält set_font_size mit 24 (`./libngui/libngui/view.cpp:991`). Die erste eigene Schrift wird gesetzt. Bei anfänglich gültigem Größenstatus (`./libngui/libngui/view.hpp:1224`) ruft `./libngui/libngui/view.cpp:974` die Layout-Invalidierung auf. Der Hook bei `./libngui/libngui/view.cpp:1888` entnimmt und zerstört das Kind. Nur der innere Aufruf endet bei Zeile 1889. Zeile 978 ruft invalidate auf dem toten Objekt auf.
    - Triggering condition & premises: Keine laufende oder gesperrte Layoutphase, ein tatsächlicher Schriftwechsel und ein selbstentfernender Hook genügen. Auch ohne Fenster möglich.
    - Evidence status: static argument
    - Impact: Undefiniertes Verhalten beim Zurücksetzen bereits zerstörter Smartpointer, einschließlich möglicher Heap-Schäden.
  - Fix strategy: Die Lebensdauer über beide Varianten der Layout-Benachrichtigung überwachen und Folgearbeiten bei Zerstörung auslassen.

- [x] 4. [./libngui/libngui/window.cpp:4979] {Critical} {Confidence: high} {Runtime defect} {lifetime & memory} **Ein ausstehender Frame kann das Exportziel zerstören**
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. `Window::record_display_list()` watches the target across `update_if_needed()` and across the target's `layout()`. A view that was destroyed or no longer belongs to the window ends the export with `ErrorCode::invalid_argument` ("the view left its window"), which `View::snapshot()`, `View::record()` and the exports of a view return. Test: `WindowSnapshotTest.TheFrameBeforeAnExportMayEndItsView` (without the fix: heap-use-after-free in `Window::record_display_list()`, `window.cpp:4979`).
  - Der Export speichert eine View über update_if_needed hinweg und fragt anschließend deren Layoutzustand ab.
    - Violated contract/invariant: `./libngui/libngui/view.hpp:643–662` sieht Snapshot und Aufzeichnung nach anstehendem Zeichnen vor. draw darf die View zerstören (`./libngui/libngui/view.hpp:236–245`).
    - Feasible path: View::record (`./libngui/libngui/view.cpp:1226`) → `./libngui/libngui/window.cpp:5037–5053` → `./libngui/libngui/window.cpp:4978` → update_if_needed (`./libngui/libngui/window.cpp:1785`). Das CPU-Rendering zeichnet den Baum (`./libngui/libngui/window.cpp:4624`, `./libngui/libngui/window.cpp:4590`). Das Ziel entnimmt und zerstört sich in draw (`./libngui/libngui/view.cpp:1173–1183`). record_tree kehrt über seinen Wächter zurück (`./libngui/libngui/view.cpp:1266–1277`). Die Layoutabfrage in Zeile 4979 liest layout_valid_ (`./libngui/libngui/view.cpp:1928`). View::snapshot gelangt über `./libngui/libngui/window.cpp:5096` an dieselbe Stelle.
    - Triggering condition & premises: Angezeigtes Fenster mit funktionierendem Backend, anstehendem Hauptframe und sichtbarem, invalidiertem Kind mit will_draw. Der Hook wird beim nächsten Zeichnen aktiv. Kein paralleler Aufruf erforderlich.
    - Evidence status: static argument
    - Impact: Use-after-free im Export oder Screenshot, möglicher Absturz und Zugriff auf fremde Geometrie.
  - Fix strategy: Das Ziel über Update und Layout beobachten und die Zugehörigkeit zum Fenster erneut prüfen. Bei Zielverlust den Export definiert beenden.

- [x] 5. [./libngui/libngui/window.cpp:5065] {Critical} {Confidence: high} {Runtime defect} {lifetime & memory} **Drucknachbereitung durchläuft eine zerstörte Teilbaumwurzel**
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. `Window::record_for_print()` watches the root of the printed subtree and invalidates it for the screen afterwards only if it was not destroyed. A subtree that was taken out and lives on is invalidated like one that stayed, which drops what it drew for the job; the proposed limit to a subtree that still belongs to the window was not taken over for that reason. Test: `PrintJobTest.AViewMayEndItselfWhileItIsPrinted` (without the fix: heap-use-after-free in the second walk of `Window::record_for_print()`, `window.cpp:5065`).
  - record_for_print verwendet nach der Aufzeichnung erneut den vorab gespeicherten Wurzelzeiger.
    - Violated contract/invariant: `./libngui/libngui/print/print_job.hpp:234–244` erlaubt draw_view für ein angehängtes Ziel. Die Zusage zu draw in `./libngui/libngui/view.hpp:236–245` gilt auch im Druckmodus (`./libngui/libngui/view.cpp:883`).
    - Feasible path: Nach begin_job ruft der Fensterthread draw_view auf (`./libngui/libngui/print/print_job.cpp:195–210`). Updates sind vorübergehend zurückgestellt (`./libngui/libngui/window.cpp:1791`, `./libngui/libngui/window.cpp:4641–4646`). Der Export zeichnet die invalidierte Wurzel direkt über record_tree (`./libngui/libngui/window.cpp:5004`). Sie entnimmt und zerstört sich in draw bei aktivem is_printing. `./libngui/libngui/view.cpp:1274–1276` liefert die Liste zurück. Der zweite Durchlauf in `./libngui/libngui/window.cpp:5065` übergibt die tote Wurzel an invalidate (`./libngui/libngui/window.cpp:294–297`, `./libngui/libngui/view.cpp:891`).
    - Triggering condition & premises: Gültiger Druckdienst, positive Fläche, vorhandenes Backend und Kind mit will_draw. Der zurückgestellte Bildschirmframe isoliert den Fehler von Nr. 4.
    - Evidence status: static argument
    - Impact: Undefiniertes Verhalten und mögliche Speicherbeschädigung nach einer bis dahin erfolgreichen Aufzeichnung.
  - Fix strategy: Die Druckwurzel bis zum Abschluss beobachten. Nur einen weiterhin gültigen und zum Fenster gehörenden Teilbaum für den Bildschirm invalidieren.

- [x] 6. [./libngui/libngui/print/print_job.cpp:233] {Critical} {Confidence: high} {Runtime defect} {concurrency} **Parallele draw_list-Aufrufe schreiben in denselben Vektor**
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. `PrintJob::Data` has a mutex `state` for the pages and the flags `begun` and `page_open`. `draw_list()` reads the settings first (their own lock), then chooses the page and places the list in one step under `state`; `begin_job()`, `spool_page()`, `commit_job()`, `cancel_job()`, `can_continue()` and `spooled_pages()` take it as well. No call leaves the job while it is held: `commit_job()` takes the pages over under the lock and hands them to the print service without it, `draw_view()` records the view without it, and the pages that `begin_job()` and `cancel_job()` drop are destroyed without it. A `draw_list()` that overlaps the end of the job finds a job that is not begun. Test: `PrintJobTest.ListsDrawnFromSeveralThreadsAllReachThePage` (four threads, 5000 lists each, all 20000 placements on the page; without the fix: AddressSanitizer reports a SEGV). ThreadSanitizer was not run: the project has no preset for it.
  - Die Einstellungen sind geschützt. Der Seitenzustand und die Liste der Platzierungen können gleichzeitig geändert werden.
    - Violated contract/invariant: `./libngui/libngui/print/print_job.hpp:245` verspricht „from any thread“. `./libngui/docs/libngui.dox:30–37` schließt gleichzeitige Aufrufe am selben Objekt ausdrücklich ein. Konfligierende Zugriffe ohne Happens-before verletzen C++23 [intro.races].
    - Feasible path: Nach erfolgreichem begin_job (`./libngui/libngui/print/print_job.cpp:189`) öffnet eine erste Platzierung eine Seite. Zwei Threads rufen anschließend draw_list mit getrennten gültigen Listen auf. Beide erhalten über current_page (`./libngui/libngui/print/print_job.cpp:88–94`) dieselbe Seite. Beide können die letzte settings-Kopie unter der Sperre (`./libngui/libngui/print/print_job.cpp:278`) abschließen, bevor einer push_back ausführt. Dann schreiben beide ohne gemeinsame Sperre auf das Vektorende (`./libngui/libngui/print/print_job.cpp:232–236`).
    - Triggering condition & premises: Ein lebender PrintJob, eine offene Seite, endliche Koordinaten und überlappende Aufrufe. Kein gleichzeitiges Umblättern oder Beenden nötig. Das Zeitfenster wächst mit paralleler Seitenerzeugung.
    - Evidence status: static argument
    - Impact: Datenrennen mit undefiniertem Verhalten bis zur Beschädigung der Allokation und Verlust von Druckinhalten.
  - Fix strategy: Alle Zugriffe auf Jobzustand, Seitenwahl und Platzierung einheitlich synchronisieren. Fremdaufrufe und das Zeichnen von Views außerhalb der Zustandssperre halten.

- [x] 7. [./libngui/libngui/looper.cpp:557] {Critical} {Confidence: high} {Runtime defect} {correctness} **Abmelden macht den Looper zu seinem eigenen Nachfolger**
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. `Looper::remove_handler()` lets the handlers that passed on to the removed one pass on to the looper, and the looper itself to nobody: it is the end of the chain then. The second half of the strategy (keep the chain free of circles on every change) is in `Handler::set_next_handler()`: a next handler that passes on to this handler, directly or through others, and the handler itself are refused as a programming error (asserted, then ignored, ADR-138). The chain is followed only inside a looper, where the links are kept valid; outside one only the handler itself is told. `handler.hpp` documents the rule and how to let a looper pass on to one of its handlers (give that handler another next handler first). Tests: `LooperTest.ALooperWhoseNextHandlerLeavesIsTheEndOfTheChain` (without the fix: the looper is its own next handler) and `LooperTest.ANextHandlerThatClosesACircleIsAProgrammingError` (without the fix: the circle is accepted).
  - Beim Ersetzen eines entfernten Nachfolgers wird auch für den Looper selbst der Looper als Ziel gesetzt.
    - Violated contract/invariant: `./libngui/libngui/handler.hpp:99–108` gestattet einen Nachfolger im selben Looper oder nullptr und verspricht die Pflege der Kette. Unbehandelte Nachrichten werden bis zum Ende weitergereicht (`./libngui/libngui/handler.cpp:109–115`).
    - Feasible path: Vor dem Start enthält L sich selbst (`./libngui/libngui/looper.cpp:89–93`). L nimmt H auf. Erst erhält H keinen Nachfolger, dann L den Nachfolger H (`./libngui/libngui/handler.cpp:200–209`). Damit ist L → H → Ende azyklisch. remove_handler(H) setzt bei L den Nachfolger auf L (`./libngui/libngui/looper.cpp:539–558`). Nach run sendet der Aufrufer eine gewöhnliche unbehandelte Nachricht an L. `./libngui/libngui/looper.cpp:407–425` und `./libngui/libngui/handler.cpp:111–112` rufen sich ohne Fortschritt erneut auf.
    - Triggering condition & premises: Ein normaler Looper ohne abfangenden Filter reicht. Die besondere Verkettung ist zulässig. Nach dieser Abmeldung genügt deterministisch die erste unbehandelte Nachricht.
    - Evidence status: static argument
    - Impact: Der Looper verarbeitet keine weiteren Nachrichten. Je nach erzeugtem Code drohen Stacküberlauf und Prozessabbruch oder eine Endlosschleife.
  - Fix strategy: Beim Reparieren den Looper als Kettenende behandeln, wenn sein eigener Nachfolger ausscheidet. Die Zyklusfreiheit bei Änderungen konsistent erhalten.

### 🟠 High

- [x] 8. [./libngui/libngui/clock.hpp:189] {High} {Confidence: high} {Runtime defect} {lifetime & memory} **Abbau der ManualClock kann auf freigegebene Timer zugreifen**
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. `ManualClock` has a destructor: it takes the timers out of the clock under the lock and destroys their actions without it, round by round until none is left, so that what an action owns finds an empty, consistent clock when it cancels a timer (or schedules one, which the next round drops). This is what `SystemClock` did already. Test: `ClockTest.AManualClockEndsWithActionsThatCancelEachOther` (without the fix: heap-use-after-free in `take()`, `clock.cpp:40`, called from `ManualClock::cancel()` during the map's destruction).
  - Ein von einer ausstehenden Aktion gehaltener Destruktor kann während des impliziten Containerabbaus erneut cancel aufrufen.
    - Violated contract/invariant: `./libngui/libngui/clock.hpp:54–58` erlaubt den Besitzobjekten einer endenden Aktion den Zugriff auf die Uhr. `./libngui/libngui/clock.cpp:32–44` berücksichtigt ausdrücklich das Abbrechen eines weiteren Timers. Die SystemClock trennt ausstehende Aktionen vor dem Abbau ab (`./libngui/libngui/clock.cpp:58–67`).
    - Feasible path: Auf einer lokalen ManualClock drei zukünftige Aktionen A, B, C mit aufsteigenden Terminen registrieren (`./libngui/libngui/clock.cpp:146`). B hält als letzter Besitzer ein Objekt, das beim Abbau die inzwischen extern gespeicherte ID von C storniert. Beim Verlassen des Gültigkeitsbereichs hat der libstdc++-Baum B als Wurzel, A links und C rechts. _Rb_tree::_M_erase gibt C vor B frei, ohne den rechten Link zu lösen (`./../../../../usr/include/c++/13/bits/stl_tree.h:1931–1941`). Beim Abbau von B läuft cancel über take (`./libngui/libngui/clock.cpp:153–158`, `./libngui/libngui/clock.cpp:38–44`) von A über B zum freigegebenen C.
    - Triggering condition & premises: libstdc++ 13 mit dieser Abbaureihenfolge, drei noch ausstehende Timer, ID-Speicher länger lebend als die Uhr. Der Mutex lebt wegen der Memberreihenfolge noch. Seltenes Zusammentreffen beim Shutdown, keine parallele Nutzung erforderlich.
    - Evidence status: static argument
    - Impact: Undefiniertes Verhalten bei der Traversierung eines teilweise zerstörten Baums, möglicher Absturz während des Abbaus.
  - Fix strategy: Den aktiven Timerbestand vor der Zerstörung seiner Aktionen vollständig abtrennen. Rückrufe während des Abbaus müssen eine konsistente, leere Uhr vorfinden.

- [x] 9. [./libngui/libngui/gfx/polygon.cpp:64] {High} {Confidence: high} {Runtime defect} {undefined behavior} **Anhängen eigener Polygonpunkte verletzt die Einfügebedingungen**
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. `Polygon::add_points()` tells a span that begins inside the polygon's own points (compared with `std::less`, which orders unrelated pointers) and copies it into a vector of its own before it inserts; the size check is unchanged. Test: `PolygonTest.APolygonMayAppendItsOwnPoints`. The test guards the result only: it passes without the fix too, since libstdc++ 13 happens to copy correctly, as the finding expected.
  - Ein öffentlicher Span auf eigene Punkte wird unverändert als Eingabebereich des Zielvektors benutzt.
    - Violated contract/invariant: `./libngui/libngui/gfx/polygon.hpp:47–58` verspricht eine geordnete Kopie bis zur Punktgrenze. C++23 [sequence.reqmts] schließt für die Bereichsüberladung von insert Iteratoren in die Zielsequenz aus. Eine Vorbedingungsverletzung fällt unter [structure.specifications].
    - Feasible path: Bei einem Polygon mit drei Punkten liefert points (`./libngui/libngui/gfx/polygon.cpp:71`) eine Sicht auf points_. Der Aufrufer übergibt die ersten zwei Punkte dieser Sicht an add_points. Beide Bereichsgrenzen liegen im Ziel. `./libngui/libngui/gfx/polygon.cpp:59–64` prüft nur Größe und Leere und reicht beide an insert weiter.
    - Triggering condition & premises: Nichtleerer Eigenbereich unter dem Größenlimit. Spezieller, aber zulässiger Kopierfall, etwa beim Wiederholen eines Teilzugs. Die Vorbedingung gilt auch bei ausreichender Kapazität.
    - Evidence status: static argument
    - Impact: Undefiniertes Verhalten auf Bibliotheksvertragsebene. Ein bestimmter Kopierfehler oder Absturz ist für diese libstdc++-Version nicht vorausgesagt.
  - Fix strategy: Überlappende Eingaben vor der Vektoränderung in unabhängigen Speicher kopieren und die Größenprüfung beibehalten.

- [x] 10. [./libngui/libngui/clipboard.cpp:169] {High} {Confidence: high} {Runtime defect} {concurrency} **Ein alter Plattformabruf kann die aktuelle Commit-Nummer erhalten**
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. `Clipboard::download_from_system()` takes content and count as one state: it reads the store's count, asks the platform without the store's lock (the platform may answer on the main thread), and under the lock stores and takes over what it fetched only if the count is still the same; if a commit passed the fetch, it fetches again. The locks are taken in the same order as before, and none is held across the platform call. Test: `ClipboardTest.AFetchThatACommitPassedIsMadeAgain` (a platform that lets a commit of a second clipboard pass its fetch; without the fix: the first clipboard holds the old text under the new count).
  - Ein Abruf veröffentlicht eine veraltete Kopie im gemeinsamen Speicher und versieht sie mit dem Zähler eines neueren Commits.
    - Violated contract/invariant: `./libngui/libngui/clipboard.hpp:40–44` erlaubt mehrere Instanzen namens system. `./libngui/libngui/clipboard.hpp:55–62` und `./libngui/libngui/clipboard.hpp:87–96` binden den Zähler an den abgerufenen Inhalt und verlangen bei zwei bedingten Commits auf derselben Basis einen Konflikt.
    - Feasible path: Instanz B hat O mit Stand k geladen. A liest über lock und download_from_system (`./libngui/libngui/clipboard.cpp:91–105`, `./libngui/libngui/clipboard.cpp:157–169`) dieselbe Plattformkopie O (`./libngui/libngui/platform/headless_platform.cpp:541`) und pausiert. B veröffentlicht N mit commit(true), aktualisiert Plattform und Speicher auf k+1 (`./libngui/libngui/clipboard.cpp:123–134`, `./libngui/libngui/clipboard.cpp:193–203`). A schreibt O zurück in den Speicher, übernimmt k+1 (`./libngui/libngui/clipboard.cpp:168–175`) und kann auf Grundlage von O eine Änderung ohne Konflikt über N schreiben.
    - Triggering condition & premises: Zwei Threads mit je einer eigenen Instanz, laufende HeadlessPlatform, erfolgreicher MIME-Transfer. Die Instanzsperren sind verschieden, PlatformUse zählt nur Nutzer (`./libngui/libngui/application.cpp:898–920`). Die Commit-Sperre umfasst den Abruf nicht. Kurzes Zeitfenster, bei großen Kopien länger.
    - Evidence status: static argument
    - Impact: Verlorenes Update trotz angeforderter Konflikterkennung. Es handelt sich um einen logischen Wettlauf zwischen einzeln geschützten Schritten.
  - Fix strategy: Plattforminhalt und Version als konsistenten Stand übernehmen. Bei konkurrierendem Commit den Abruf wiederholen und die mögliche Hauptthread-Vermittlung bei der Sperrfolge berücksichtigen.

- [x] 11. [./libngui/libngui/message_runner.cpp:94] {High} {Confidence: high} {Runtime defect} {async & coroutines} **Periodischer Versand kommt am Zeitmaximum nicht mehr voran**
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. `MessageRunner` tells a next time beyond the clock's range from a real last time: the action that stands for the unreachable time waits at `Clock::Time::max()` as before (`next_timer()` unchanged), but is marked, and if a clock gets there it sends nothing and the runner rests with the messages it still had to send. A message that is really due at the largest time is still sent. Test: `MessageRunnerTest.ARunnerRestsAtTheEndOfTheClocksRange` (without the fix, with a count of three: all three messages at the same instant; with an endless count `advance()` would not return).
  - Die Sättigung setzt den nächsten Termin immer wieder auf den gerade abgearbeiteten Zeitpunkt.
    - Violated contract/invariant: `./libngui/libngui/message_runner.hpp:34–45` verlangt positive Abstände und erlaubt unbegrenzte Wiederholung. `./libngui/libngui/clock.hpp:179–184` lässt advance die bis zum Endzeitpunkt fälligen Aktionen abarbeiten.
    - Feasible path: ManualClock startet eine Mikrosekunde vor Time::max. Ein lebender MessageRunner mit Intervall 1 µs und Zähler −1 adressiert einen gültigen, noch nicht gestarteten Looper. advance um 1 µs erreicht exakt das Maximum (`./libngui/libngui/clock.cpp:173–183`). fire stellt erfolgreich zu und plant wieder (`./libngui/libngui/message_runner.cpp:79–94`). Die Sättigung in `./libngui/libngui/message_runner.cpp:59–75` setzt den Termin erneut auf das Maximum. Er bleibt sofort fällig und der offene Port reiht jede Kopie ein (`./libngui/libngui/looper_port.cpp:208–218`).
    - Triggering condition & premises: Explizit gewählter Zeitgrenzwert bei virtueller Zeit, dauerhaft erreichbares Ziel. Deterministisch und ohne arithmetischen Überlauf in advance. Die reale Systemzeit muss diesen Wert nie erreichen.
    - Evidence status: static argument
    - Impact: advance kehrt regulär nicht zurück. Ohne Verbraucher wächst die Nachrichtenqueue bis zur Speichererschöpfung.
  - Fix strategy: Bei fehlendem darstellbarem Folgetermin den Versand in einen ruhenden Zustand überführen. Einen echten letzten Termin und einen unerreichbaren Folgetermin getrennt behandeln.

### 🟡 Medium

- [x] 12. [./libngui/libngui/clock.cpp:173] {Medium} {Confidence: high} {Runtime defect} {undefined behavior} **Virtuelle Zeit kann bei advance überlaufen**
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. `ManualClock::advance()` stops at `Clock::Time::max()`: the end of the step is computed without the sum when the remaining range is shorter than the duration. `clock.hpp` states the rule; with finding 11 a runner then rests there. Test: `ClockTest.AManualClockStopsAtTheEndOfItsRange` (without the fix: UndefinedBehaviorSanitizer signed integer overflow in `std::chrono`'s `operator+`).
  - Die Begrenzung negativer Dauern schützt die Addition am oberen Rand nicht.
    - Violated contract/invariant: `./libngui/libngui/clock.hpp:38–39` definiert Mikrosekunden, `./libngui/libngui/clock.hpp:156–158` erlaubt einen frei gewählten Start und `./libngui/libngui/clock.hpp:179–184` verlangt eine nichtnegative Dauer. Die vorzeichenbehaftete Repräsentation darf bei der Addition nicht überlaufen (C++23 [expr.pre], [time.duration.nonmember]).
    - Feasible path: ManualClock mit Time::max als Start erzeugen und ohne Timer um 1 µs voranschreiten. Schon die Berechnung von end in `./libngui/libngui/clock.cpp:173` addiert eins zum maximalen vorzeichenbehafteten Zähler.
    - Triggering condition & premises: Extremwert aus dem zulässigen Bereich, libstdc++ 13 mit 64-Bit-Zähler und ohne -fwrapv. Deterministisch, unabhängig von Nr. 11.
    - Evidence status: static argument
    - Impact: Undefiniertes Verhalten, etwa ein Zeitsprung rückwärts und falsch behandelte Fälligkeiten.
  - Fix strategy: Vor der Addition die verbleibende Reichweite prüfen und das Verhalten bei Überschreitung explizit festlegen. Mit der Behandlung des letzten Termins aus Nr. 11 abstimmen.

- [x] 13. [./libngui/libngui/application.cpp:1079] {Medium} {Confidence: high} {Runtime defect} {resources} **Erneutes Aktivieren kann den neuen Remote-Endpunkt entfernen**
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. `Application::enable_remote_control()` takes two endpoints for the same one also when their file names are equal and their directories are the same directory (`std::filesystem::equivalent()`, so `dir/.`, a relative name and a symbolic link to the directory count); the old server then goes before the new one starts, as for the same text. The directories are compared, not the sockets: `equivalent()` does not compare sockets. Partly deviating from the strategy: the second half (the server's destructor removes socket and token only if they are still its own) was not done; with the identity check no second server for the same socket exists any more. Test: `RemoteControlTest.AnotherNameOfTheSameDirectoryStartsAnew` (without the fix: the call succeeds and the client cannot connect).
  - Zwei Schreibweisen desselben Verzeichnisses führen zum parallelen Lebenszyklus zweier Server für denselben Socketnamen.
    - Violated contract/invariant: `./libngui/libngui/application.hpp:452–464` verspricht nach erfolgreichem Neustart einen lauschenden Socket mit neuem Token auch im selben Verzeichnis.
    - Feasible path: Zuerst enable_remote_control mit einem vorhandenen Verzeichnis D aufrufen, dann mit D und angehängter Punktkomponente. endpoint_path hängt den Namen unverändert an (`./libngui/libngui/remote/remote_control.cpp:181–187`). Der lexikalische Vergleich in `./libngui/libngui/application.cpp:1079` scheitert. Der neue Server ersetzt Token und Socket (`./libngui/libngui/remote/remote_control.cpp:366`, `./libngui/libngui/remote/remote_control.cpp:438–452`, `./libngui/libngui/remote/local_socket.cpp:284–304`). Durch die Zuweisung bei `./libngui/libngui/application.cpp:1086` entfernt der alte Destruktor beide neuen Einträge (`./libngui/libngui/remote/remote_control.cpp:469–477`).
    - Triggering condition & premises: Linux, beschreibbares privates Verzeichnis, beide Pfade kurz genug für AF_UNIX, erfolgreiche Threadstarts. Bei diesem Alias deterministisch, ohne fremden Prozess.
    - Evidence status: static argument
    - Impact: Erfolgsmeldung mit unerreichbarem Endpunkt. Der laufende Server kann keine neuen Verbindungen über den zurückgegebenen Pfad annehmen.
  - Fix strategy: Die Identität des Zielverzeichnisses vor dem Wechsel prüfen und beim Aufräumen die Zugehörigkeit von Socket und Token zur jeweiligen Instanz sichern.

- [x] 14. [./libngui/libngui/window.cpp:4680] {Medium} {Confidence: high} {Runtime defect} {correctness} **Selbstschließendes Popup überspringt das nachfolgende Popup**
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. The walks over the popups whose steps run hooks no longer go by index: `Window::next_popup(visited)` returns the first open popup that the walk has not been to, told by its handler token, so each popup that is open when its turn comes is visited once, also the one behind a popup that closed itself and those opened meanwhile. The frame's drawing walk (the finding) and six siblings use it (systemic pattern 2). Test: `WindowPopupTest.APopupBehindOneThatClosesItselfIsStillDrawn` (without the fix: the second popup is not drawn in that frame).
  - Das Schließen im Zeichen-Hook verschiebt den Nachfolger auf den bereits bearbeiteten Index.
    - Violated contract/invariant: Nach `./libngui/libngui/window.hpp:769–785` wird ein geöffnetes Popup im Fensterthread gezeichnet. `./libngui/libngui/window.cpp:4742–4754` berücksichtigt das Schließen aus draw ausdrücklich.
    - Feasible path: Nach dem ersten Hauptframe zwei eigene Popups A und B öffnen. Die Anforderungen verschmelzen zu einem Update (`./libngui/libngui/window.cpp:2502–2508`, `./libngui/libngui/window.cpp:2370–2376`). Beim Zeichnen schließt A sich selbst und gibt die View an einen externen Besitzer. `./libngui/libngui/window.cpp:2539` verschiebt B auf Index 0. Der Tokencheck beendet update_popup für A. Die Schleife erhöht auf 1 und endet. Das Pending-Flag wurde schon bei `./libngui/libngui/window.cpp:4640` gelöscht.
    - Triggering condition & premises: Beide Popups sind neu, A öffnet keinen Ersatz. Stabiles Fenster ohne weitere Invalidierung und ohne zusätzliche Plattformereignisse, etwa mit lokalem CPU-Backend. Nach dieser Folge ist das Überspringen deterministisch.
    - Evidence status: static argument
    - Impact: B kann bis zum nächsten unabhängigen Update ohne ersten Bildinhalt bleiben.
  - Fix strategy: Über eine stabile Folge von Popup-Identitäten iterieren und vor jedem Aufruf die Existenz prüfen. Neue oder noch ausstehende Zeichenarbeit zuverlässig neu einplanen.

- [x] 15. [./libngui/libngui/view.cpp:2008] {Medium} {Confidence: high} {Runtime defect} {correctness} **Eine entnommene View erhält noch layout_changed**
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. `View::layout_tree()` tells a view that was taken out during the pass and lives on (`ViewWatch::left_parent()`, or `left_window()` for a view taken out with the subtree it is in) from one that stayed: after `do_layout()` and after the children it gets no further hook of the pass, its children are not laid out, the layout context of the pass is put back and its layout stays invalid for the next pass it is part of. Test: `ViewTest.AViewTakenOutInDoLayoutHearsNoLayoutChanged` (without the fix: `layout_changed()` runs for the view and its child is laid out).
  - Der Layoutdurchlauf prüft nur die Zerstörung. Ein außerhalb des Baums aufbewahrtes Objekt erhält einen weiteren Hook.
    - Violated contract/invariant: `./libngui/libngui/view.hpp:236–245` verbietet nach der Entnahme weitere Hooks desselben Durchlaufs mit der ausdrücklich genannten Ausnahme all_detached.
    - Feasible path: Ein Fensterkind erhält layout(true) (`./libngui/libngui/view.cpp:1934`). In do_layout bei `./libngui/libngui/view.cpp:1985` entnimmt es sich über remove_self (`./libngui/libngui/view.cpp:238`) und speichert den Besitzer extern. Die Prüfungen in `./libngui/libngui/view.cpp:1986` und `./libngui/libngui/view.cpp:2004` melden keine Zerstörung. Zeile 2008 ruft layout_changed am inzwischen abgehängten Kind auf.
    - Triggering condition & premises: Ein Blatt ohne Layoutmanager reicht. Der externe Besitzer hält es über den Funktionsaufruf hinaus am Leben. Der Ablauf ist deterministisch.
    - Evidence status: static argument
    - Impact: Vertragswidriger Callback nach dem Detach, mögliche Folgeänderungen mit fehlendem Fensterbezug.
  - Fix strategy: Bei der Fortsetzung zusätzlich die Entnahme erkennen und den temporären Layoutzustand eines weiterlebenden Objekts ohne weitere Hooks zurücksetzen.

- [x] 16. [./libngui/libngui/remote/recorder.cpp:249] {Medium} {Confidence: high} {Runtime defect} {persistence & I/O} **Eine Eingabe kann vor der Anfangsgeometrie in der Aufzeichnung stehen**
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. The recorder keeps, for each window of the start, whether its frame and scale are recorded (under its lock). `record_platform_event()` records them before the first event of such a window if the request for them is still behind that event in the window's queue (second alternative of the strategy: the first dispatch of the window captures the initial state; nothing is buffered), and `record_window_state()` records them once only. The scale comes through the new internal accessor `details::WindowAccess::scale()`. Test: `RecordingTest.AWindowsFirstEventsAreItsFrameAndScale` (without the fix: the mouse event stands before `msg_window_moved` and `msg_window_resized`).
  - Der Recorder wird sichtbar, bevor die Fenster ihre Zustandsnachricht verarbeiten.
    - Violated contract/invariant: `./libngui/libngui/remote/recording.hpp:31–33` und `./docs/adr/084-record-and-replay.md:36` verlangen als erste Ereignisse des Fensters Position, Größe und Skalierung.
    - Feasible path: Ein bestehender Fenster-Looper bearbeitet noch eine Nachricht. HeadlessWindow::send stellt eine markierte Mauseingabe ein (`./libngui/libngui/platform/headless_platform.cpp:443–447`). Die Anwendung startet die Aufnahme (`./libngui/libngui/application.cpp:1096–1105`). `./libngui/libngui/remote/recorder.cpp:240–250` aktiviert die Erfassung und reiht die Zustandsanfrage hinter der Eingabe ein. FIFO (`./libngui/libngui/looper_port.cpp:208–216`, `./libngui/libngui/looper_port.cpp:244–250`) liefert zuerst die Eingabe, die `./libngui/libngui/looper.cpp:221` über `./libngui/libngui/remote/recorder.cpp:282–301` schreibt. Erst danach schreibt `./libngui/libngui/window.cpp:2293–2296` über `./libngui/libngui/remote/recorder.cpp:304–323` die Geometrie.
    - Triggering condition & premises: Aufnahmestart bei beschäftigtem Fenster und schon eingereihter Plattformnachricht, erfolgreicher Dateizugriff. Unter Last wahrscheinlicher. Das Fenster darf zwischen beiden Zustellungen bestehen bleiben.
    - Evidence status: static argument
    - Impact: Eine formal lesbare Datei kann beim Replay Eingaben mit der falschen Ausgangsgeometrie verarbeiten.
  - Fix strategy: Pro Fenster die Anfangsgeometrie vor der ersten Eingabe sicherstellen. Frühe Ereignisse bis dahin puffern oder den Anfangszustand im ersten Dispatch desselben Fensters erfassen.

- [x] 17. [./libngui/libngui/window.cpp:3124] {Medium} {Confidence: high} {Runtime defect} {resources} **Verworfener Drop hinterlässt einen dauerhaften Eintrag im Antwortregister**
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. The registry is gone, and with it the entry that could stay: where the replies to a drop go travels with the message of the drop as its reply address (`Messenger::send_message(message, reply_to)`, read through `Message::return_address()` by the window of the drop), so it ends with that message, also when the window quits before it gets there. This binds the release to the lifetime of the delivery, as proposed, without a cleanup on the discard path. A reply address makes nobody wait: a discarded drop sends nothing to it (`msg_no_reply` goes to waiting senders only). The drag keeps a number only to tell itself from a drag that a hook started in its place. No test of its own: the leak was not observable through the API, and nothing is left to observe; `DragTest.ADragCrossesIntoAnotherWindow` (the reply to a drop in another window reaches the source) and the other drag tests pass unchanged.
  - Die Quelle übergibt die Bereinigung an den Empfänger, sobald der Port gültig erscheint. Eine eingereihte Nachricht kann jedoch noch verworfen werden.
    - Violated contract/invariant: Ein Eintrag des statischen Registers gehört zu genau einem Drag (`./libngui/libngui/window.cpp:171–194`, `./libngui/libngui/window.cpp:3046`). Bei Ende oder Übernahme wird er entfernt (`./libngui/libngui/window.cpp:3141`, `./libngui/libngui/window.cpp:3202`). Gültigkeit sichert nur einen offenen Port (`./libngui/libngui/messenger.cpp:79–82`).
    - Feasible path: View::drag_message (`./libngui/libngui/view.cpp:1234`) startet den Drag. Im noch sichtbaren Zielfenster wartet eine akzeptierte Quit-Anforderung hinter dem laufenden Handler. Beim Loslassen (`./libngui/libngui/window.cpp:3419`) reiht die Quelle den Drop ein (`./libngui/libngui/window.cpp:3080–3087`, `./libngui/libngui/window.cpp:3114–3127`). Der Port ist noch offen, die Quelle setzt die Nummer auf null und end_drag überspringt die Löschung. Das Ziel verarbeitet Quit, beendet die Schleife (`./libngui/libngui/looper.cpp:193–203`) und verwirft den Drop (`./libngui/libngui/looper_port.cpp:274–282`). drag_track erreicht die zweite Löschstelle nie.
    - Triggering condition & premises: Zwei Fenster auf getrennten Threads, reguläres Beenden vor Zustellung und nach beiden Gültigkeitsprüfungen. Seltenes Zeitfenster, bei wiederholtem Öffnen und Schließen kumulativ.
    - Evidence status: static argument
    - Impact: Ein Map-Knoten mit Messenger bleibt pro solcher Abfolge bis zum Prozessende erhalten. Der schwache Verweis hält das Fenster selbst nicht am Leben.
  - Fix strategy: Die Freigabe an die Lebensdauer der Zustellung binden. Auch das Verwerfen einer eingereihten Nachricht muss die ausstehende Antwortzuordnung auflösen.

- [x] 18. [./libngui/libngui/gfx/int_rect.hpp:98] {Medium} {Confidence: high} {Runtime defect} {correctness} **Ganzzahlige Kante verschiebt sich bei der Rundung um ein Pixel**
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. `IntRect::rounded_from()` adds the half in `double`, which holds the sum for every `float` within the limit exactly, and clamps after `floor()`; whole edges from 2^23 on stay where they are. Test: `IntRectTest.RoundedFromKeepsWholeEdgesBeyondFloatsHalves` (without the fix: 8388609 becomes 8388610 and -8388609 becomes -8388608, so a rectangle one pixel wide becomes empty).
  - Die Addition der halben Einheit wird vor floor bereits auf den nächsten darstellbaren float gerundet.
    - Violated contract/invariant: `./libngui/libngui/gfx/int_rect.hpp:35–42` legt die mathematische Rundung floor(v + 0,5) und eine Begrenzung auf ±2³⁰ fest. Eine ganze Koordinate innerhalb dieses Bereichs bleibt damit unverändert.
    - Feasible path: IntRect::rounded_from auf ein Rechteck mit horizontalen Kanten 8.388.609 und 8.388.610 und Höhe eins anwenden (`./libngui/libngui/gfx/int_rect.hpp:95–103`). Beide Kanten sind exakt darstellbar. Bei Schrittweite eins rundet 8.388.609,5 auf die gerade 8.388.610 und 8.388.610,5 ebenfalls auf 8.388.610. floor erhält bereits zwei gleiche Zahlen.
    - Triggering condition & premises: x86-64 mit IEEE-754 binary32 und Standardrundung zur nächsten geraden Mantisse. Selten bei gewöhnlichen Fenstergrößen, deterministisch bei diesen Koordinaten.
    - Evidence status: static argument
    - Impact: Ein ein Pixel breites Rechteck wird leer. Eine Clipregion kann dadurch Inhalt verlieren.
  - Fix strategy: Die halbe Einheit in ausreichend hoher Präzision addieren und nach dem Runden begrenzen. Exakt darstellbare ganze Kanten an den Präzisionsgrenzen gesondert absichern.

- [x] 19. [./libngui/libngui/view.cpp:202] {Medium} {Confidence: high} {Coverage gap} {test quality} **Lebensdauer beim Verlassen von Hooks und parallele Druckplatzierung**
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Gap confirmed and closed by the tests of findings 1 to 6: `ViewTest.AViewAddedToAnAttachedParentMayEndInItsAttachHook`, `ViewTest.ADetachHookMayEndTheParentThatRemovesItsView`, `ViewTest.AViewMayEndItselfWhenItsFontChanges`, `WindowSnapshotTest.TheFrameBeforeAnExportMayEndItsView`, `PrintJobTest.AViewMayEndItselfWhileItIsPrinted` and `PrintJobTest.ListsDrawnFromSeveralThreadsAllReachThePage`. Each ran against the unfixed code first and failed there under AddressSanitizer; the print test checks the full content of the page (every placement of every thread). ThreadSanitizer was not run (no preset).
  - Die in Abschnitt 1 genannten Tests belegen benachbarte Abläufe. Für die Kombinationen aus Nr. 1–6 fehlt im Suchbereich ein direkter Nachweis.
    - Risk path: Direktes Attach (`./libngui/libngui/view.cpp:202`), Elternverlust beim Detach (`./libngui/libngui/view.cpp:224`), Schriftwechsel (`./libngui/libngui/view.cpp:978`), Export und Druck mit Zielverlust (`./libngui/libngui/window.cpp:4979`, `./libngui/libngui/window.cpp:5065`) sowie gleichzeitige Platzierung auf derselben Druckseite (`./libngui/libngui/print/print_job.cpp:233`).
    - Search scope: `./libngui/tests/**/*.{cpp,hpp}` und `./libngui/libngui/**/*.{test,fuzz}.cpp` mit attached_to_window, detached_from_window, remove_self, remove_child, layout_invalidated, set_font_size, snapshot, record, draw_view, draw_list, is_printing und thread. Suche bis zu den in Abschnitt 1 unter Nr. 1–6 aufgeführten Tests und deren Hilfsobjekten.
    - Result: no test found within the searched scope
    - Evidence status: static argument
    - Impact: Für diese konkreten Lebensdauergrenzen und die konkurrierende Vektormutation fehlt ein belegter Regressionsnachweis.
  - Fix strategy: Die fünf Rückkehrpfade mit gezielter Zerstörung und ASan absichern. Parallele Platzierungen auf derselben Seite unter TSan prüfen und den vollständigen Seiteninhalt kontrollieren.

### 🟢 Low

Keine eigenständigen Befunde.

### ❔ Open questions

- [x] 20. [./libngui/libngui/remote/recorder.cpp:130] {Potential severity: Medium} {Confidence: medium} {Open question} {persistence & I/O} **Welche Reihenfolge gilt bei gleichzeitigem Dispatch in mehreren Fenstern?**
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Question decided: the order of the stream is the order of the times, and a time is never earlier than the one before it. `write()` takes the time and encodes the event with the recorder's lock held, so the moment an event gets its place in the file is the moment it gets its time; within one window that is the order of dispatch, across windows the order in which the recording took the events. `Recording::events` (`recording.hpp`) states the rule. The cost: the windows encode one after the other, so a very large event (a drop of megabytes) holds the others' recording for the time of its encoding. The replay contract is unchanged: `test::Driver::replay()` follows the order of the file and advances the clock only for a later time, so recordings written before read as before. Whether the rule belongs in ADR-084 is left to the maintainer. Test: `RecordingTest.TheTimesOfARecordingNeverGoBack` (an event of 8 MiB on one thread, small ones on another; without the fix: a time earlier than the one before it, in both of two runs).
  - `./libngui/libngui/remote/recorder.cpp:289` nimmt die Zeit vor der Kodierung. Erst danach serialisiert die Sperre das Schreiben (`./libngui/libngui/remote/recorder.cpp:129–145`). Ein früher gestartetes, langsam kodiertes Ereignis kann hinter einem späteren Ereignis im Strom stehen.
    - Missing premise: `./libngui/libngui/remote/recording.hpp:79` verlangt Dispatch-Reihenfolge. Für überlappende Aufrufe in zwei Loopern ist unklar, ob Zeitnahme, Eintritt ins Schreiben oder ein anderer Zeitpunkt die globale Reihenfolge bestimmt.
    - Missing evidence: Eine verbindliche Ordnungsregel für solche Überlappungen und ein Zwei-Fenster-Beispiel mit gestaffelter Zeitnahme, umgekehrtem Schreibabschluss und festgelegtem Replay-Sollverhalten.
    - Potential impact if confirmed: Rückläufige Zeitstempel im Dateistrom und eine von der Anwendung abweichende zeitliche Wiedergabe.
  - Fix strategy: Die Ordnungsregel mit dem Replay-Vertrag abstimmen und bei geforderter Monotonie Zeitnahme und Platzvergabe gemeinsam ordnen.

## 6. Systemic patterns

1. **Lebensdauer über Hook-Grenzen.** Mindestens fünf belegte Rückkehrstellen, gezählt durch manuelles Verfolgen der Aufrufer von attach, detach, Layout-Invalidierung, Update und Aufzeichnung in `./libngui/libngui/view.cpp` und `./libngui/libngui/window.cpp`. Beispiele sind `./libngui/libngui/view.cpp:202`, `./libngui/libngui/view.cpp:224`, `./libngui/libngui/view.cpp:978`, `./libngui/libngui/window.cpp:4979` und `./libngui/libngui/window.cpp:5065` (Nr. 1–5). Die innere Prüfung reicht jeweils nur bis zur Rückkehr. Nr. 15 zeigt den verwandten Unterschied zwischen Zerstörung und Entnahme.
   - **Status after PR #464:** Findings 1 to 5 and 15 are fixed, each at its place: the caller of the hook now watches the view (`details::ViewWatch`) or does nothing with it after the hook (finding 3). `ViewWatch` learned `left_parent()` for a view that was taken out of its parent and lives on, the difference that finding 15 shows; `View::remove_child()` reports it. The remedy is still applied place by place: the other callers of attach, detach, layout invalidation, update and recording were not swept beyond the five return sites that the report followed.
2. **Indexdurchläufe über die veränderliche Popup-Liste.** Acht Schleifen in `./libngui/libngui/window.cpp` bei der Textsuche nach aufsteigenden size_t-Indizes mit Obergrenze popups_.size(), einschließlich des qualifizierten Zugriffs bei `./libngui/libngui/window.cpp:3957`. Beispiele sind `./libngui/libngui/window.cpp:847`, `./libngui/libngui/window.cpp:4634`, `./libngui/libngui/window.cpp:4680` und `./libngui/libngui/window.cpp:5009`. Das Weiterrücken nach einer Löschung ist bei Nr. 14 belegt. Reine Lesezugriffe haben andere Voraussetzungen.
   - **Status after PR #464:** Finding 14 is fixed, and with it the walks of the same kind: the seven loops whose steps run hooks of the views (drawing and layout of a frame, the export with popups, the pulse, the messages to the views, the changes of look and command key) use `Window::next_popup()`, which goes by the popups' handler tokens. The eighth loop, the qualified access in `details::WindowAccess::popup_index()`, only reads and compares and stays a walk by index, as do the two accessors that take an index from the caller.
3. **Verworfene Ergebnisse beim Befüllen von Nachrichten und anderen Objekten.** Rund 178 Texttreffer für `(void)` gefolgt von einem einfachen Objektnamen und einer add_-Methode in den 410 inventarisierten Quellen nach Abschneiden von Zeilenkommentaren. Beispiele sind `./libngui/libngui/handler.cpp:100`, `./libngui/libngui/window.cpp:3090` und `./libngui/libngui/looper.cpp:419`. Ob ein Fehler bei den jeweils zulässigen Daten eintreten kann, hängt von der Methode und den Eingabegrenzen ab. Aus der Trefferzahl ergibt sich kein zusätzlicher Laufzeitbefund.
   - **Status after PR #464:** No change. The pattern states no finding, and none was added: the discarded results of the `add_` calls were not examined.
