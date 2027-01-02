# vcpkg

NewGUI obtains all third-party libraries through [vcpkg](https://learn.microsoft.com/vcpkg/) in manifest mode (ADR-095). The preset `base` inherits the preset `vcpkg`, so every preset gets vcpkg's toolchain; `VCPKG_ROOT` must be set wherever the workspace is configured. Which library needs which feature is stated in `vcpkg.json`; the presets select the features (`VCPKG_MANIFEST_FEATURES`).

## Setup on a new machine

```sh
git clone --filter=blob:none https://github.com/microsoft/vcpkg.git ~/vcpkg
~/vcpkg/bootstrap-vcpkg.sh -disableMetrics
export VCPKG_ROOT=~/vcpkg PATH=~/vcpkg:$PATH
```

On Windows, use `bootstrap-vcpkg.bat -disableMetrics` accordingly. Keep `~/vcpkg` up to date with `git -C ~/vcpkg pull && ~/vcpkg/bootstrap-vcpkg.sh -disableMetrics`; the registry baseline does not depend on this checkout (rule V2).

`-disableMetrics` turns off vcpkg's telemetry, which is on otherwise; in CI the environment variable `VCPKG_DISABLE_METRICS` does this ([vcpkg privacy](https://learn.microsoft.com/vcpkg/about/privacy)).

## Rules

**V1. One manifest, in the root directory of the workspace.** The packages have none of their own. Besides the dependencies, the manifest names the workspace: `name`, `version-semver` (the release version, equal to the `project()` in the top-level `CMakeLists.txt`, checked by the release workflow, `docs/RELEASE.md), `description`, `homepage` and `license`. *Why:* This way the workspace uses one version of every dependency. A package built on its own takes the same manifest via `-DVCPKG_MANIFEST_DIR=<root directory>` and the features via `-DVCPKG_MANIFEST_FEATURES=…` (recipe below).

**V2. The registry is pinned in `vcpkg-configuration.json`, not with `builtin-baseline`.** The baseline is updated with `vcpkg x-update-baseline`, in a commit of its own; individual versions are pinned with `overrides` in `vcpkg.json` only when a dependency has to deviate from the baseline. *Why:* With a `git` registry, vcpkg fetches the registry itself, and every vcpkg checkout works, even a shallow one. `builtin-baseline`, by contrast, reads the history of the checkout in `VCPKG_ROOT`; a shallow checkout then fails with "failed to `git show` versions/baseline.json".

**V3. Packages know only `find_package` and export names.** No vcpkg-specific CMake code in a package. *Why:* vcpkg stays a decision of the workspace in `CMakePresets.json` and in the manifest; the same package builds against distribution packages or an installation. Dependencies come as imported targets with system include directories; their warnings do not reach the build.

**V4. An exported library that links a vcpkg dependency calls `find_dependency` in the package configuration** if whoever links the library needs the dependency: always for a static library, for a shared one only if the dependency is shared too. `libngui_needs_package()` in `libngui/cmake/libngui-install.cmake` decides it, per installed library. They get the dependency from their own vcpkg or via `CMAKE_PREFIX_PATH`.

**V5. `VCPKG_ROOT` comes from the environment, never from `CMakePresets.json`.** The shell and CI export it; an IDE that does not inherit the shell's environment gets it from a user preset (recipe below). *Why:* The path is different on every machine. Without it, configuring aborts with "Could not find toolchain file: /scripts/buildsystems/vcpkg.cmake".

**V6. Own or adapted ports are overlay ports** in `vcpkg-ports/<name>/`, registered in `vcpkg-configuration.json` as `"overlay-ports": ["./vcpkg-ports"]` (plutovg, lunasvg and libunibreak, ADR-001, ADR-069 and ADR-132, as well as accesskit-c, ADR-081). The `vcpkg.json` of every port sets `license`. *Why:* An overlay port takes precedence over the registry. Without `license`, the generated SPDX file says `NOASSERTION`.

**V7. CI keeps vcpkg's caches between runs:** the binary cache (`VCPKG_BINARY_SOURCES`) per compiler and feature set (`.github/actions/setup-vcpkg` and `save-vcpkg`, ADR-102). *Why:* A run with a cache restores every dependency instead of building it; otherwise Skia alone takes 10 to 15 minutes.

## What changes in the workspace

- **Temporary files** stay under `build/`: every preset installs its dependencies into `build/<preset>/vcpkg_installed/`. vcpkg's own working directories are in `VCPKG_ROOT`, its caches in `~/.cache/vcpkg/`. `/vcpkg_installed/` is ignored in case someone runs `vcpkg install` by hand in the root directory.
- **Presets share the binary packages:** another preset restores the dependencies from the binary cache instead of building them again.
- **Multi-config** links the debug libraries in Debug and the release libraries in Release.
- **Sanitizers** do not reach the dependencies: vcpkg builds them with the flags of its triplet, not with those of the preset `asan`.
- **Inventory:** The direct dependencies are listed in `vcpkg.json`; their versions follow from the baseline. vcpkg writes an SPDX file and the copyright for every installed port, transitive ones included: `build/<preset>/vcpkg_installed/<triplet>/share/<port>/vcpkg.spdx.json`.

## SBOM and vulnerability scan

`.github/scripts/vcpkg-sbom.py` merges vcpkg's SPDX files into one SPDX 2.3 document: the workspace (version from the top-level `CMakeLists.txt`) contains its packages (each with the version of its `project()`) and depends on every vcpkg port. vcpkg's helper ports (`vcpkg-cmake` …) and pure host tools are missing from it, as are the test-only features (`tests`, `bench`): the manifest is installed with the shipped features. The script is given the same features (`--feature <name>`) and fails when a port they request is missing from the installed tree: a wrong triplet directory or a failed install would otherwise give an SBOM without ports, and the scan would pass with nothing to scan. The SBOM is deterministic; the same commit yields the same bytes.

`.github/scripts/osv-scan.py` queries the [OSV](https://osv.dev/) database for the upstream source of every port (Git repository and tag or commit, as vcpkg records them) and fails on a known vulnerability. The build workflow runs both on every PR, in the night after a change of `main` and weekly (job "Dependency vulnerability scan", outside the required check: a new report must not block unrelated PRs, ADR-099); every release gets the SBOM as an asset.

An exception is made only for a vulnerability that cannot be fixed yet and is demonstrably not exploitable here, with a rationale and an expiry date in `osv-scanner.toml`; the gate itself is never removed.

```sh
vcpkg install --triplet x64-linux --x-feature=text --x-feature=svg --x-feature=skia \
	--x-feature=blend2d --x-feature=sdl3 --x-feature=accessibility \
	--x-install-root=build/sbom/vcpkg_installed
python3 .github/scripts/vcpkg-sbom.py build/sbom/vcpkg_installed/x64-linux build/sbom/newgui.spdx.json \
	--feature text --feature svg --feature skia --feature blend2d --feature sdl3 --feature accessibility
python3 .github/scripts/osv-scan.py build/sbom/newgui.spdx.json
```

## Recipes

**Adding a dependency:** add the port to `vcpkg.json`, in the feature of the library that needs it (ADR-094: the core stays free of third-party dependencies). Then in the package:

```cmake
if(NOT TARGET fmt::fmt)
	find_package(fmt CONFIG REQUIRED)
endif()
target_link_libraries(libngui_text PRIVATE fmt::fmt)
```

and the matching `libngui_needs_package()` in `libngui/cmake/libngui-install.cmake` (rule V4).

**Updating the baseline:**

```sh
vcpkg x-update-baseline
git add vcpkg-configuration.json
git commit -m "build: update vcpkg baseline"
```

Dependabot proposes this weekly.

**Building a package on its own, then its functional tests against the installation:**

```sh
TC=$VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake
cmake -S libngui -B build/libngui -G Ninja --toolchain $TC -DVCPKG_MANIFEST_DIR=$PWD \
	-DLIBNGUI_WITH_TEXT=ON -DLIBNGUI_WITH_SVG=ON
cmake --build build/libngui && cmake --install build/libngui --prefix /opt/ngui
cmake -S libngui/tests -B build/libngui-tests -G Ninja --toolchain $TC -DVCPKG_MANIFEST_DIR=$PWD \
	-DVCPKG_MANIFEST_FEATURES="tests;text;svg" -DCMAKE_PREFIX_PATH=/opt/ngui
cmake --build build/libngui-tests && ctest --test-dir build/libngui-tests
```

The options choose the vcpkg features (`libngui/cmake/NguiVcpkgFeatures.cmake`); the tests, which use an installation, name the features it needs. The build workflow's job `standalone` does exactly this; in addition it builds `ngui_hey` and `ngui_replay` against the installation.

**`VCPKG_ROOT` for an IDE** (`CMakeUserPresets.json`, not checked in):

```json
{
  "version": 6,
  "configurePresets": [
    { "name": "dev-local", "inherits": "dev",
      "environment": { "VCPKG_ROOT": "/home/me/vcpkg" } }
  ]
}
```

## References

- [vcpkg: CMake integration](https://learn.microsoft.com/vcpkg/users/buildsystems/cmake-integration)
- [vcpkg: manifest mode](https://learn.microsoft.com/vcpkg/concepts/manifest-mode)
- [vcpkg.json reference](https://learn.microsoft.com/vcpkg/reference/vcpkg-json)
- [vcpkg: privacy](https://learn.microsoft.com/vcpkg/about/privacy)
