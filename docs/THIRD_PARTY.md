# Third-party and external sources

Where third-party libraries come from, and the rules for code that this
workspace builds from source as git submodules: code of other projects under
`third_party/`, repositories of our own under `external/`.

## Choosing a source

Packages refer to a dependency only through its export name, found with
`if(NOT TARGET <ns>::<name>) find_package(...)` (rule 8). That form works with
every source below, so the choice is a workspace decision and can change
without touching a package *(tested with a submodule and with vcpkg)*.

| Source | Use when | Rules |
| --- | --- | --- |
| Installed packages (distribution, SDK) | The platforms are known and their package versions fit | None: `find_package` finds them |
| vcpkg (enabled) | Several dependencies, transitive ones, several platforms, or exact versions | [VCPKG.md](VCPKG.md) |
| Git submodule | Few dependencies that already have install rules, or code that must be built from a reviewed commit | This file |
| FetchContent | Only where neither of the above fits | *When not to use a submodule*, below |

## Own repositories: `external/`

A repository of our own organization that this workspace uses at a released
version, but does not develop, goes to `external/<name>`, not to
`third_party/<name>`. The name follows the
[Pitchfork layout](https://github.com/vector-of-bool/pitchfork), whose
`external/` holds embedded projects that are "used by the project, but not
edited as part of the project". Every rule below applies to both
directories; only this differs:

| | `third_party/<name>` | `external/<name>` |
| --- | --- | --- |
| Maintained by | another project | our organization, in its own repository |
| Conventions | the upstream style | [CONVENTION.md](https://github.com/dirkjink/NewGUI/blob/main/CONVENTION.md), checked by the CI of its own repository |
| Inventory, *License* | the upstream license | the license of the own repository |
| URL (rule 3) | usually absolute, HTTPS | usually relative: same server |
| A fix (rule 6) | upstream, or into a fork | in its own repository, then an update here |

The tools of this workspace skip both directories the same way: code that is
not edited here must not fail this build when a new compiler warns about
it. Its own CI checks it against the conventions.

**Not a submodule: a repository developed together with this one.** If
changes regularly go into both repositories at once, the other one is not an
external dependency but a package of this workspace. As a submodule, each of
these changes means a commit and push there and a pin update here, and
rule 6 forbids changing it here at all. Move such a package into this
repository next to the others (`lib<name>/`), or give it releases and use it
from `external/`.

**Submodule code and the conventions.** This workspace does not check
`third_party/` and `external/` against
[CONVENTION.md](https://github.com/dirkjink/NewGUI/blob/main/CONVENTION.md). Compiler warnings and clang-tidy skip them (rule 7), codespell
through `.codespellrc`, and the formatting check because `git ls-files` does
not list files inside submodules *(all tested)*. Sanitizers still instrument
them: the `asan` preset compiles their sources with `-fsanitize` *(tested)*.

**What the superproject stores.** For a submodule, git records a *gitlink*:
a tree entry of mode `160000` with a commit SHA, nothing else. The commit
itself lives only in the submodule's own repository. Every git command that
does not explicitly descend into submodules sees only that SHA:

| Situation | Without care | Covered by |
| --- | --- | --- |
| Clone without `--recurse-submodules`, new `git worktree` | `third_party/<name>` is empty | Rule 5, the check of rule 7, recipe *Worktree* |
| `git switch`, `git pull` | The old commit stays checked out and is built; only `git status` shows ` M third_party/<name>` | Rule 5, the warning of rule 7 |
| `git ls-files` | Lists the submodule's path only | Wanted: the formatting check skips third-party code |
| `git archive`, GitHub's download archives | The submodule is an empty directory | The check of rule 7, recipe *Source archive* |
| `git diff`, the diff of a pull request | `Subproject commit <old>` and `<new>`, no commits | Recipe *Update* |
| Merge of two branches with different pins | A submodule conflict, if the submodule is shallow | Recipe *Merge*, the warning of rule 7 |
| A repository cloned into `third_party/` or `external/` and committed | Not a submodule; clones stay empty without an error | Rule 1 |

Each row was tested.

## Inventory

Update this table in the same commit that adds, updates or removes a
submodule.

| Path | Version | Commit | License | Upstream | Linked by |
| --- | --- | --- | --- | --- | --- |
| – | – | – | – | – | – |

**NewGUI has no submodules.** Its dependencies come from vcpkg, some of
them through the overlay ports in `vcpkg-ports/` (their README names each
port's reason and upstream issue). Code taken over from Haiku, and through
Haiku from X11 (`RegionSupport`), lies in `libngui/` itself with its origin,
commit and notices in the file header (CONVENTION.md, section N4); bundled
fonts and icons in `libngui/data/` carry their licenses there.

<!--
Example row:
| third_party/warny | v1.2.0 | 88616f50df94fe4b963466d1e4c89cf0d37a9b3e | MIT | https://git.example.org/libs/warny.git | libngui (PRIVATE) |
-->

*Commit* is the full SHA that `git submodule status` shows. *Linked by* names
the packages that link the dependency; if one of them is an exported library,
rule 9 applies. If a dependency brings submodules of its own, list them too:
their licenses apply as well.

## Rules

### Git

1. **One directory per dependency:** `third_party/<name>`, or
   `external/<name>` for a repository of our own, in the workspace root,
   added with `git submodule add` only. *Why:* the workspace builds
   exactly one version of each dependency, and no package needs to know the
   path (rule 8). A repository cloned there and committed
   becomes a gitlink without an entry in `.gitmodules`: git only warns
   ("adding embedded git repository"), and a clone with
   `--recurse-submodules` leaves its directory empty and still exits with 0
   *(tested)*. `.github/scripts/check-gitlinks.sh` compares the gitlinks with
   `.gitmodules` and fails the build check on a gitlink without an entry, an
   entry without a URL and an entry without a gitlink *(each tested)*.
2. **Pin the commit of a release tag, never a branch.** `.gitmodules` has no
   `branch` key; an update is a commit of its own. *Why:* the superproject
   records a commit SHA anyway; `branch` only matters for
   `git submodule update --remote`, which would move the version without a
   review. Tagged commits also keep rule 4 working with every server.
3. **URL:** relative (`../<name>.git`) when the dependency lives on the same
   server as this repository, otherwise an absolute HTTPS URL. *Why:* a
   relative URL is resolved against the superproject's own remote, so forks,
   mirrors and SSH or HTTPS clones need no change to `.gitmodules`.
4. **`shallow = true`.** *Why:* a clone fetches the pinned commit only, at
   depth 1 *(tested, also with a pin that is neither the first commit nor the
   branch tip)*. This relies on rule 2: a server always hands out the commit
   a tag points to, lightweight or annotated *(both tested with protocol
   v0)*. An untagged pin fails with servers that speak only Git
   protocol v0 ("Server does not allow request for unadvertised object") and
   leaves the submodule at the branch tip *(tested)*. *Price:* the
   submodule holds a single commit and no history. `git diff
   --submodule=log` then lists the old pin as removed instead of the
   commits added since, and a merge of two branches with different pins
   stops with a submodule conflict even when one pin descends from the
   other *(both tested)*. Whoever updates or merges fetches the history
   first (recipes *Update* and *Merge*); clones and CI stay shallow.
5. **Clone and pull with submodules:** `git clone --recurse-submodules`, and
   once per clone `git config submodule.recurse true`, so that `git pull`,
   `git switch` and other commands that change the work tree also move the
   submodules to the recorded commit *(both tested)*. *Why:* otherwise
   `third_party/<name>` stays empty after a clone, and the configure step
   stops with the message from rule 7 *(tested)*. After a switch, the old
   commit stays checked out and is built; only `git status` shows
   ` M third_party/<name>` *(tested)*. CI checks out with submodules:
   together with the first submodule, add `submodules: recursive` to each
   `actions/checkout` step in `.github/workflows/` that configures or
   archives the workspace.
6. **Never change code inside a submodule.** Patches go upstream, or into a
   fork that the URL then points to. Leave `ignore` unset. *Why:* the
   superproject records only a commit; local changes would be lost on the
   next update. With the default, they show up in `git status` as
   `m third_party/<name>` *(tested)*.

### CMake

7. **Only the workspace root adds a submodule**, before the packages:

   ```cmake
   # Once for all submodules: "+" in front means checked out at another
   # commit than this checkout records, "U" a merge conflict. A warning, not
   # an error: during an update (docs/THIRD_PARTY.md) that is intended.
   find_package(Git QUIET)
   if(Git_FOUND AND EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/.git)
     execute_process(COMMAND ${GIT_EXECUTABLE} submodule status --recursive
                     WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
                     OUTPUT_VARIABLE submodule_status ERROR_QUIET)
     if(submodule_status MATCHES "(^|\n)[+U]")
       message(WARNING "A submodule is not at the recorded commit:\n"
                       "${submodule_status}Unless you are updating it, run: "
                       "git submodule update --init --recursive")
     endif()
   endif()
   if(NOT EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/third_party/warny/CMakeLists.txt)
     if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/.git)
       message(FATAL_ERROR "Submodule third_party/warny is missing. "
                           "Run: git submodule update --init --recursive")
     else()
       message(FATAL_ERROR "third_party/warny is empty: this source tree is no git "
                           "checkout but an archive made without submodules. Use "
                           "a clone or a complete archive (docs/THIRD_PARTY.md).")
     endif()
   endif()
   block()
     set(CMAKE_COMPILE_WARNING_AS_ERROR OFF)
     set(CMAKE_CXX_CLANG_TIDY "")
     string(APPEND CMAKE_CXX_FLAGS " -w")
     add_subdirectory(third_party/warny EXCLUDE_FROM_ALL SYSTEM)
   endblock()
   if(NOT TARGET warny::warny)  # only if the dependency defines no such alias
     add_library(warny::warny ALIAS warny)
   endif()
   ```

   *Why, line by line (each tested with a dependency that warns in its sources
   and headers):*
   - The warning: configuring builds what is checked out, not what the
     commit records; after `git switch` without `submodule.recurse`, a
     worktree moved by hand or a merge conflict, that is a different
     commit *(each tested)*. It only reports and changes nothing: a
     configure step that ran `git submodule update` would silently undo an
     update before `git add` *(tested)*. It needs no network, but it runs
     only when CMake configures, not on every build: a switch alone does
     not configure again *(tested)*. Rule 5 stays the actual fix.
   - The check for a missing submodule: `.git`, a directory in a clone and
     a file in a worktree, tells a checkout without submodules from a
     source archive made without them, where `git submodule update` cannot
     help *(all three tested)*.
   - ` -w` and `CMAKE_COMPILE_WARNING_AS_ERROR OFF`: its sources do not fail
     the `ci` preset.
   - `CMAKE_CXX_CLANG_TIDY ""`: the `tidy` preset does not analyze its
     sources; without it, the build fails on the dependency's findings.
   - `SYSTEM`: its headers are system headers for our targets, so neither
     the compiler nor clang-tidy reports findings in them while compiling our
     code; without it, `tidy` fails on a header of the dependency.
   - `EXCLUDE_FROM_ALL`: it is built only when a target links it, and its
     install rules are not part of the workspace install (rule 10).
   - `block()`: none of these settings reach our packages.
8. **Packages refer to the export name only**, exactly like a sibling
   package:

   ```cmake
   if(NOT TARGET warny::warny)
     find_package(warny 1.2 CONFIG REQUIRED)
   endif()
   target_link_libraries(libngui PRIVATE warny::warny)
   ```

   *Why:* the package still builds on its own against an installed
   dependency *(tested)*.
9. **An exported library links only dependencies with install rules of their
   own:** `install(EXPORT)` and a version file. Its package config calls
   `find_dependency(<name> <version>)`. *Why:* without `install(EXPORT)` in
   the dependency, configuring fails in static and shared builds ("requires
   target ... that is not in any export set"); without a version file,
   `find_dependency` with a version fails *(both tested)*. If a dependency
   has no install rules, use it only in programs and tests, or maintain a
   fork that adds them.
10. **Install the dependency separately**, into the same prefix:

    ```sh
    cmake --install build/ci --prefix /opt/newgui
    cmake --install build/ci/third_party/warny --prefix /opt/newgui
    ```

    *Why:* `EXCLUDE_FROM_ALL` keeps it out of the workspace install; without
    the second command, `find_package(libngui)` against that prefix fails at
    `find_dependency(warny)` *(tested)*.

## Recipes

Each recipe was run against a test server with Git 2.43
([TOOLSET.md](TOOLSET.md#build-tools)). Update the inventory in the same
commit. For `external/<name>`, use that path; nothing else changes.

**Add** (`../warny.git` resolves against this repository's `origin`):

```sh
git submodule add ../warny.git third_party/warny
git -C third_party/warny checkout --detach v1.2.0
git config --file .gitmodules submodule.third_party/warny.shallow true
git add .gitmodules third_party/warny
git commit -m "build: add warny v1.2.0 as submodule"
```

**Update.** A shallow submodule has neither the new tag nor the history
between the pins. `--depth=2147483647` fetches the whole history; unlike
`--unshallow`, it also works when the history is already complete
*(tested)*. The commit message carries the commits since the old pin,
because the diff of a pull request shows only the two SHAs:

```sh
git -C third_party/warny fetch --depth=2147483647 origin tag v1.3.0
git -C third_party/warny checkout --detach v1.3.0
git add third_party/warny
git commit -m "build: update warny to v1.3.0" \
  -m "$(git diff --cached --submodule=log third_party/warny)"
```

**Merge** of two branches that pin different commits. With the history, git
takes the pin that descends from the other ("Fast-forwarding submodule"),
but even with `submodule.recurse` the work tree keeps the old commit until
`git submodule update` *(tested)*:

```sh
git -C third_party/warny fetch --depth=2147483647 origin
git merge <branch>
git submodule update --init --recursive
```

If the merge has already stopped with a submodule conflict, or neither pin
descends from the other, check out the wanted tag and mark it resolved
*(tested)*:

```sh
git -C third_party/warny fetch --depth=2147483647 origin tag v1.3.0
git -C third_party/warny checkout --detach v1.3.0
git add third_party/warny
git commit --no-edit
```

**Remove** (`git rm` also removes the section from `.gitmodules`):

```sh
git rm third_party/warny
rm -rf .git/modules/third_party/warny
git commit -m "build: remove warny"
```

**Clone:**

```sh
git clone --recurse-submodules <url>
git config submodule.recurse true
```

**Worktree** (a new worktree has no submodules; the check of rule 7 reports
it, *tested*):

```sh
git worktree add ../newgui-fix fix-branch
git -C ../newgui-fix submodule update --init --recursive
```

**Source archive.** `git archive`, and with it GitHub's download archives,
leaves each submodule an empty directory. The script archives the
superproject and every submodule at its recorded commit under one prefix,
and stops if a submodule is missing or at another commit:

```sh
.github/scripts/source-archive.sh hello-0.1.0 hello-0.1.0.tar.gz
```

The archive is reproducible, and `cmake --workflow --preset ci` passes from
it *(both tested)*. Without submodules, its bytes equal those of
`git archive` *(tested)*. NewGUI has no submodules and no copy of the
script yet: its release workflow calls `git archive` directly
([RELEASE.md](RELEASE.md)).

## When not to use a submodule

- A package manager provides the dependency: use `find_package`, with
  distribution packages or vcpkg ([VCPKG.md](VCPKG.md)).
- An exported library needs a dependency without install rules (rule 9).
- A repository of our own that is developed together with this one: it is a
  package of this workspace (*Own repositories*, above).
- FetchContent is the CMake-level alternative: same `block()` as rule 7
  around `FetchContent_MakeAvailable`, `SYSTEM` in `FetchContent_Declare`,
  and a commit SHA as `GIT_TAG`. It needs network access at configure time
  and keeps a separate `_deps/` per preset.
