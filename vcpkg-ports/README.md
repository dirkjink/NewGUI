# Overlay-Ports

Dieses Verzeichnis enthält vcpkg-**Overlay-Ports**: Bauanleitungen für Bibliotheken, die NewGUI anders braucht, als
die vcpkg-Registry sie liefert. `vcpkg-configuration.json` stellt `vcpkg-ports/` vor die Registry. Ein Port hier ersetzt
deshalb den gleichnamigen Port der Registry in jedem Preset, in der CI und im Fuzz-Workflow.

Hier liegt **kein Quellcode der Bibliotheken**, nur `portfile.cmake`, `vcpkg.json` und gegebenenfalls Patches. vcpkg
lädt die Quellen beim Bauen vom Projekt herunter, festgenagelt per SHA512. So bleiben die Bibliotheken in der SBOM
und im Schwachstellen-Scan (ADR-099), und der Binär-Cache der CI greift (ADR-102). Alle Abhängigkeiten kommen über
vcpkg (ADR-095); Git-Submodule oder kopierte Quellen gibt es nicht.

| Port | Version | Grund | Patches | ADR |
|---|---|---|---|---|
| [`plutovg`](plutovg/README.md) | 1.3.3, Port-Version 3 | Fehlerbehebungen, upstream noch offen | 3 | ADR-001 |
| [`lunasvg`](lunasvg/README.md) | 3.5.0, Port-Version 1 | Fehlerbehebung, upstream noch offen | 1 | ADR-069 |
| [`accesskit-c`](accesskit-c/portfile.cmake) | 0.23.2, Port-Version 1 | kein Port in der Registry | keine | ADR-081 |
| [`libunibreak`](libunibreak/libunibreak-config.cmake.in) | 7.0, Port-Version 1 | CMake-Konfiguration korrigiert, upstream noch offen | keine | ADR-132 |

## `plutovg`

**Warum als Overlay:** plutovg ist der Rasterizer, mit dem lunasvg die SVG-Icons zeichnet. Icons kommen aus
Dateien, MIME-Daten und Ressourcen von Anwendungen und sind damit nicht vertrauenswürdig. Die Version der Registry
hat drei Fehler: zwei hat NewGUIs Defektanalyse vom 30.11.2026 gefunden (`docs/assessment/`), einen das Fuzz-Ziel
`libngui.svg.VectorIcon.fuzz`. Der Port ist der der Registry, ergänzt nur um die `PATCHES`-Liste.

**Patches:**

- **`far-coordinates.patch`** (Befund 18): Koordinaten weit außerhalb der Fläche, etwa in einem Clip-Pfad oder
  einer Maske, lassen den Rasterizer unter Windows hängen (32-Bit-`long`). Überall sind sie undefiniertes
  Verhalten. Schon ein Icon von ein paar hundert Bytes erreicht sie.
  - Der Patch begrenzt Koordinaten und Strichbreite vor der Festkomma-Umwandlung auf ±2^20 Pixel und den
    Miter-Grenzwert auf 2^14; NaN wird 0 bzw. 4.
  - Werte innerhalb der Grenzen ergeben dieselben Bits wie vorher.
- **`font-cache-lock.patch`** (offene Frage Q5): Ohne C11-Threads, also unter macOS, sperrte das Lock des
  Glyphen-Caches nichts; zwei Fenster-Threads konnten den Cache gleichzeitig beschädigen. Der Patch nimmt dort einen
  rekursiven `pthread_mutex_t`. Windows und Linux bleiben unverändert.
- **`bounded-dashes.patch`** (Fuzz-Ziel `VectorIcon`): plutovg macht jeden Strich einer gestrichelten Linie zu einem
  eigenen Pfad, bevor irgendetwas abgeschnitten wird. Ein winziges SVG kostet so Gigabytes und stürzt ab.
  - Der Patch strichelt nur, was sichtbar ist, und rechnet dabei in `double`. Bleiben mehr als 100 000 Striche,
    wird durchgezogen gezeichnet, wie bei Skia.
  - Die Pixel sind gleich oder genauer als vorher.
  - Bis zu diesem Patch hat `LunaSvgRenderer` alle gestrichelten Linien durchgezogen gezeichnet.

**Upstream:** in plutovg 1.3.3 und in `main` (Stand 1.12.2026) nicht behoben.

- `far-coordinates.patch`: gemeldet als [sammycage/plutovg#99](https://github.com/sammycage/plutovg/issues/99)
  (24.11.2026, offen), der Patch dort am 7.12.2026 als Lösung vorgeschlagen.
- `font-cache-lock.patch`: gemeldet als [sammycage/plutovg#100](https://github.com/sammycage/plutovg/issues/100)
  (7.12.2026, offen), mit dem Patch als Lösungsvorschlag.
- `bounded-dashes.patch`: gemeldet als [sammycage/plutovg#98](https://github.com/sammycage/plutovg/issues/98)
  (24.11.2026, offen), der Patch dort am 7.12.2026 als Lösung vorgeschlagen.

## `lunasvg`

**Warum als Overlay:** lunasvg parst und zeichnet die SVG-Icons. Das Fuzz-Ziel `libngui.svg.VectorIcon.fuzz` hat
mit Haikus Icons als Startkorpus einen Hänger gefunden. Der Port ist der der Registry, ergänzt nur um die
`PATCHES`-Liste.

**Patch:**

- **`unclosed-style-comment.patch`:** Ein nicht geschlossener CSS-Kommentar beim zweiten Zeichen eines Styles ließ
  `Document::loadFromData()` nie zurückkehren. Eine Icon-Datei von 30 Bytes blockiert so den Thread, der sie zeichnet.
  Der Patch lässt einen offenen Kommentar wie in CSS bis zum Textende laufen.

**Upstream:** in lunasvg 3.5.0 und in `master` (Stand 7.12.2026) nicht behoben. Gemeldet als
[sammycage/lunasvg#288](https://github.com/sammycage/lunasvg/issues/288) (7.12.2026, offen), mit dem Patch als
Lösungsvorschlag.

## `accesskit-c`

**Warum als Overlay:** AccessKit verbindet NewGUI mit Screenreadern: AT-SPI unter Linux, UI Automation unter
Windows, NSAccessibility unter macOS. Die vcpkg-Registry hat keinen Port dafür.

- **Fertige Bibliotheken:** AccessKit ist ein Rust-Projekt. Sein Release liefert die C-Bindings als fertige
  statische Bibliotheken je Plattform. Der Port lädt das Release-Archiv, prüft es per SHA512 (das Release
  veröffentlicht keine eigene Prüfsumme) und installiert Header und Bibliothek. So braucht NewGUI keine
  Rust-Toolchain.
- **CMake-Ziel:** `unofficial::accesskit-c::accesskit` (Datei `usage`), im vcpkg-Feature `accessibility`.

**Patches:** keine; die Bibliothek bleibt, wie das Release sie liefert.

## Pflege

- **Version und Prüfsumme von Hand:** Dependabot aktualisiert Overlay-Ports nicht. Eine neue Version heißt:
  `version` und `SHA512` von Hand ändern.
- **Beim Verschieben der vcpkg-Baseline:** Ein Overlay-Port ersetzt den Port der Registry ganz, also auch dessen
  neuere Version. Bei plutovg und lunasvg deshalb den `portfile.cmake` mit dem der neuen Baseline vergleichen und
  prüfen, ob die Patches noch gebraucht werden und noch passen.
- **Ausstieg:** Sobald upstream ein Release alle Patches eines Ports überflüssig macht und die Baseline dieses
  Release enthält, wird das Verzeichnis gelöscht. NewGUI nimmt dann wieder den Port der Registry.
- **Neuer Overlay-Port:**
  - die Bauanleitung der Registry plus `PATCHES`;
  - eine `port-version` über der der Registry, damit der Build die beiden unterscheiden kann;
  - eine README im Port-Verzeichnis, die je Patch Problem, Ursache, Lösung, Regressionstest und Upstream-Stand
    nennt;
  - eine ADR und ein Abschnitt in dieser Datei.

## `libunibreak`

**Warum als Overlay:** libunibreak liefert dem Text-Subsystem die Unicode-Grenzen (Zeilenumbruch, Grapheme, Wörter).
Die Konfigurationsdatei des Registry-Ports setzt `LIBUNIBREAK_LIBRARY`, `LIBUNIBREAK_LIBRARIES` und
`LIBUNIBREAK_INCLUDE_DIR` mit `PARENT_SCOPE`. Sie läuft aber im Scope des Aufrufers von `find_package()`. Auf der
obersten Ebene eines Projekts gibt es keinen übergeordneten Scope, und CMake warnt dreimal: „Cannot set …: current
scope has no parent“. Das trifft die Standalone-Builds von `libngui`, seinen Tests und den Werkzeugen. Im Workspace
ist `libngui` ein Unterverzeichnis; dort warnt nichts.

**Änderung:** In `libunibreak-config.cmake.in` entfällt bei den drei `set()`-Aufrufen `PARENT_SCOPE`. Alles andere
(Quellen, `fix_export.patch`, `CMakeLists.txt`, `portfile.cmake`) ist der Port der Registry. Einen Patch der Quellen
gibt es nicht.

**Upstream:** im Port der Registry für libunibreak 7.0 (Baseline) und 8.0.1 (vcpkg `master`, Stand 8.12.2026) nicht
behoben. Gemeldet als [microsoft/vcpkg#55564](https://github.com/microsoft/vcpkg/issues/55564) (8.12.2026, offen),
mit der Korrektur als Lösungsvorschlag.

**Eingeführt in:** [#364](https://github.com/dirkjink/NewGUI/pull/364).
