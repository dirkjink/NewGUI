# Contributing

Changes come as pull requests against `main`. The required check is the job
"Build" of the Build workflow, which passes only if the other jobs of that
workflow pass, apart from the dependency scan; for a while the macOS jobs
only warn.

**The rules** are on one page: [CONVENTION.md](CONVENTION.md). It sums up the
rules of the template
[cmake-canonical](https://dirkjink.github.io/cmake-canonical/spec/), cites
their IDs and lists NewGUI's deviations and its own rules. The decisions
behind them are the [ADRs](docs/adr/README.md).

**Before a pull request**, run at least:

```sh
cmake --workflow --preset ci                         # build and tests, warnings as errors
cmake --preset tidy && cmake --build --preset tidy   # clang-tidy, findings are errors
git ls-files -z '*.hpp' '*.cpp' '*.mm' ':!:vcpkg-ports/' |
  xargs -0 clang-format --dry-run --Werror           # clang-format 19 or newer
codespell
reuse lint                                           # copyright and license of every file
```

The supported tools and versions are in [docs/TOOLSET.md](docs/TOOLSET.md).
The pull request template lists what a reviewer checks. Every new test
carries a rationale block
([TEST-7](https://dirkjink.github.io/cmake-canonical/spec/testing/#test-7)).

**License:** by contributing, you agree that your contribution is under the
license of this project ([LICENSE](LICENSE)). You keep your copyright and may
add a line of your own to the header of the files you change; every new file
starts with such a header ([CONVENTION.md](CONVENTION.md), section N4). Code
from elsewhere keeps its holders, authors and license.

**Security problems** are not reported as issues: [SECURITY.md](SECURITY.md).
