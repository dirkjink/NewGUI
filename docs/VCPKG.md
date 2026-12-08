# vcpkg

NewGUI bezieht alle Fremdbibliotheken über [vcpkg](https://learn.microsoft.com/vcpkg/) im Manifest-Modus (ADR-095). Das Preset `base` erbt das Preset `vcpkg`, jedes Preset bekommt damit vcpkgs Toolchain; `VCPKG_ROOT` muss überall gesetzt sein, wo der Workspace konfiguriert wird. Welche Bibliothek welches Feature braucht, steht in `vcpkg.json`, die Presets wählen die Features (`VCPKG_MANIFEST_FEATURES`).

## Einrichtung auf einem neuen Rechner

```sh
git clone --filter=blob:none https://github.com/microsoft/vcpkg.git ~/vcpkg
~/vcpkg/bootstrap-vcpkg.sh -disableMetrics
export VCPKG_ROOT=~/vcpkg PATH=~/vcpkg:$PATH
```

Unter Windows entsprechend `bootstrap-vcpkg.bat -disableMetrics`. `~/vcpkg` aktuell halten mit `git -C ~/vcpkg pull && ~/vcpkg/bootstrap-vcpkg.sh -disableMetrics`; die Baseline der Registry hängt nicht von diesem Checkout ab (Regel V2).

`-disableMetrics` schaltet vcpkgs Telemetrie ab, die sonst an ist; in der CI tut das die Umgebungsvariable `VCPKG_DISABLE_METRICS` ([vcpkg privacy](https://learn.microsoft.com/vcpkg/about/privacy)).

## Regeln

**V1. Ein Manifest, im Wurzelverzeichnis des Workspace.** Die Pakete haben kein eigenes. Neben den Abhängigkeiten nennt das Manifest den Workspace: `name`, `version-semver` (die Release-Version, gleich dem `project()` im obersten `CMakeLists.txt`, vom Release-Workflow geprüft, `CONVENTIONS.md` 8.4), `description`, `homepage` und `license`. *Warum:* Der Workspace verwendet so von jeder Abhängigkeit eine Version. Ein Paket, das für sich gebaut wird, nimmt dasselbe Manifest über `-DVCPKG_MANIFEST_DIR=<Wurzelverzeichnis>` und die Features über `-DVCPKG_MANIFEST_FEATURES=…` (Rezept unten).

**V2. Die Registry wird in `vcpkg-configuration.json` festgeschrieben, nicht mit `builtin-baseline`.** Die Baseline wird mit `vcpkg x-update-baseline` aktualisiert, in einem eigenen Commit; einzelne Versionen werden nur mit `overrides` in `vcpkg.json` festgelegt, wenn eine Abhängigkeit von der Baseline abweichen muss. *Warum:* Mit einer `git`-Registry holt vcpkg die Registry selbst, jeder vcpkg-Checkout funktioniert, auch ein flacher. `builtin-baseline` liest dagegen die Historie des Checkouts in `VCPKG_ROOT`; ein flacher Checkout scheitert dann mit „failed to `git show` versions/baseline.json“.

**V3. Pakete kennen nur `find_package` und Exportnamen.** Kein vcpkg-spezifischer CMake-Code in einem Paket. *Warum:* vcpkg bleibt eine Entscheidung des Workspace in `CMakePresets.json` und im Manifest; dasselbe Paket baut gegen Pakete der Distribution oder eine Installation. Abhängigkeiten kommen als importierte Ziele mit System-Include-Verzeichnissen, ihre Warnungen erreichen den Build nicht.

**V4. Eine exportierte Bibliothek, die eine vcpkg-Abhängigkeit linkt, ruft in der Paketkonfiguration `find_dependency` auf** (`libngui/cmake/libngui-config.cmake.in`, je installierter Bibliothek). Wer die Installation benutzt, braucht die Abhängigkeit selbst: aus seinem eigenen vcpkg oder über `CMAKE_PREFIX_PATH`.

**V5. `VCPKG_ROOT` kommt aus der Umgebung, nie aus `CMakePresets.json`.** Shell und CI exportieren es; eine IDE, die die Umgebung der Shell nicht erbt, bekommt es aus einem User-Preset (Rezept unten). *Warum:* Der Pfad ist auf jedem Rechner ein anderer. Ohne ihn bricht das Konfigurieren mit „Could not find toolchain file: /scripts/buildsystems/vcpkg.cmake“ ab.

**V6. Eigene oder angepasste Ports sind Overlay-Ports** in `vcpkg-ports/<Name>/`, eingetragen in `vcpkg-configuration.json` als `"overlay-ports": ["./vcpkg-ports"]` (plutovg, lunasvg und libunibreak, ADR-001, ADR-069 und ADR-132, sowie accesskit-c, ADR-081). Das `vcpkg.json` jedes Ports setzt `license`. *Warum:* Ein Overlay-Port hat Vorrang vor der Registry. Ohne `license` steht in der erzeugten SPDX-Datei `NOASSERTION`.

**V7. Die CI hält vcpkgs Caches zwischen den Läufen:** den Binärcache (`VCPKG_BINARY_SOURCES`) je Compiler und Feature-Satz (`.github/actions/setup-vcpkg` und `save-vcpkg`, ADR-102). *Warum:* Ein Lauf mit Cache stellt jede Abhängigkeit wieder her, statt sie zu bauen; Skia allein braucht sonst 10 bis 15 Minuten.

## Was sich im Workspace ändert

- **Vorübergehende Dateien** bleiben unter `build/`: Jedes Preset installiert seine Abhängigkeiten nach `build/<Preset>/vcpkg_installed/`. vcpkgs eigene Arbeitsverzeichnisse liegen in `VCPKG_ROOT`, seine Caches in `~/.cache/vcpkg/`. `/vcpkg_installed/` ist ignoriert, falls jemand `vcpkg install` von Hand im Wurzelverzeichnis aufruft.
- **Presets teilen sich die Binärpakete:** Ein weiteres Preset stellt die Abhängigkeiten aus dem Binärcache wieder her, statt sie erneut zu bauen.
- **Multi-Config** linkt in Debug die Debug-Bibliotheken und in Release die Release-Bibliotheken.
- **Sanitizer** erreichen die Abhängigkeiten nicht: vcpkg baut sie mit den Flags seines Triplets, nicht mit denen des Presets `asan`.
- **Bestand:** Die direkten Abhängigkeiten stehen in `vcpkg.json`, ihre Versionen folgen aus der Baseline. vcpkg schreibt für jeden installierten Port, auch für transitive, eine SPDX-Datei und das Copyright: `build/<Preset>/vcpkg_installed/<Triplet>/share/<Port>/vcpkg.spdx.json`.

## SBOM und Schwachstellen-Scan

`.github/scripts/vcpkg-sbom.py` fasst vcpkgs SPDX-Dateien zu einem SPDX-2.3-Dokument zusammen: Der Workspace (Version aus dem obersten `CMakeLists.txt`) enthält seine Pakete (jedes mit der Version seines `project()`) und hängt von jedem vcpkg-Port ab. vcpkgs Hilfsports (`vcpkg-cmake` …) und reine Host-Werkzeuge fehlen darin, ebenso die Features nur für Tests (`tests`, `bench`): Das Manifest wird mit den ausgelieferten Features installiert. Die SBOM ist deterministisch, derselbe Commit ergibt dieselben Bytes.

`.github/scripts/osv-scan.py` fragt die Datenbank [OSV](https://osv.dev/) nach der Upstream-Quelle jedes Ports (Git-Repository und Tag oder Commit, wie vcpkg sie festhält) und schlägt bei einer bekannten Schwachstelle fehl. Der Build-Workflow führt beides bei jedem PR, auf `main` und wöchentlich aus (Job „Dependency vulnerability scan“, außerhalb des Pflicht-Checks: Eine neue Meldung darf keine unabhängigen PRs blockieren, ADR-099); jedes Release bekommt die SBOM als Asset.

Eine Ausnahme kommt nur für eine Schwachstelle, die sich noch nicht beheben lässt und hier nachweislich nicht ausnutzbar ist, mit Begründung und Ablaufdatum in `osv-scanner.toml`; das Gate selbst wird nie entfernt.

```sh
vcpkg install --triplet x64-linux --x-feature=text --x-feature=svg --x-feature=skia \
	--x-feature=blend2d --x-feature=sdl3 --x-feature=accessibility \
	--x-install-root=build/sbom/vcpkg_installed
python3 .github/scripts/vcpkg-sbom.py build/sbom/vcpkg_installed/x64-linux build/sbom/newgui.spdx.json
python3 .github/scripts/osv-scan.py build/sbom/newgui.spdx.json
```

## Rezepte

**Eine Abhängigkeit hinzufügen:** den Port in `vcpkg.json` eintragen, im Feature der Bibliothek, die ihn braucht (ADR-094: der Kern bleibt ohne Fremdabhängigkeiten). Dann im Paket:

```cmake
if(NOT TARGET fmt::fmt)
	find_package(fmt CONFIG REQUIRED)
endif()
target_link_libraries(libngui_text PRIVATE fmt::fmt)
```

und in `libngui/cmake/libngui-config.cmake.in` das passende `find_dependency` (Regel V4).

**Die Baseline aktualisieren:**

```sh
vcpkg x-update-baseline
git add vcpkg-configuration.json
git commit -m "build: update vcpkg baseline"
```

Dependabot schlägt das wöchentlich vor.

**Ein Paket für sich bauen, dann seine Funktionstests gegen die Installation:**

```sh
TC=$VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake
cmake -S libngui -B build/libngui -G Ninja --toolchain $TC -DVCPKG_MANIFEST_DIR=$PWD \
	-DVCPKG_MANIFEST_FEATURES="tests;text;svg" -DLIBNGUI_WITH_TEXT=ON -DLIBNGUI_WITH_SVG=ON
cmake --build build/libngui && cmake --install build/libngui --prefix /opt/ngui
cmake -S libngui/tests -B build/libngui-tests -G Ninja --toolchain $TC -DVCPKG_MANIFEST_DIR=$PWD \
	-DVCPKG_MANIFEST_FEATURES="tests;text;svg" -DCMAKE_PREFIX_PATH=/opt/ngui
cmake --build build/libngui-tests && ctest --test-dir build/libngui-tests
```

Der Job `standalone` des Build-Workflows tut genau das, dazu baut er `ngui_hey` und `ngui_replay` gegen die Installation.

**`VCPKG_ROOT` für eine IDE** (`CMakeUserPresets.json`, nicht eingecheckt):

```json
{
  "version": 6,
  "configurePresets": [
    { "name": "dev-local", "inherits": "dev",
      "environment": { "VCPKG_ROOT": "/home/me/vcpkg" } }
  ]
}
```

## Verweise

- [vcpkg: CMake integration](https://learn.microsoft.com/vcpkg/users/buildsystems/cmake-integration)
- [vcpkg: manifest mode](https://learn.microsoft.com/vcpkg/concepts/manifest-mode)
- [vcpkg.json reference](https://learn.microsoft.com/vcpkg/reference/vcpkg-json)
- [vcpkg: privacy](https://learn.microsoft.com/vcpkg/about/privacy)
