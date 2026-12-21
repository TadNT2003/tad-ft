# Third-party dependencies

Libraries that Tad-FT uses or plans to use. All of them come from vcpkg and work with C++17.

Add each library to `vcpkg.json` when the phase that needs it starts, not earlier. Unused dependencies slow
down every uncached build. The phases are described in [PHASE.md](PHASE.md).

## Libraries

| Library | Purpose | Used by | First needed | Status |
|---|---|---|---|---|
| GoogleTest | Unit tests | All test executables | Phase 0 | In use |
| Asio (standalone, not Boost) | Async TCP/UDP, timers, event loop | `tad::net` | Phase 1 | Planned |
| CLI11 | Command-line parsing | CLI; startup options for server and agent | Phase 1 | Planned |
| spdlog (uses fmt) | Logging | Server, agent | Phase 1 | Planned |
| libsodium | Hashing (BLAKE2b), then encryption | `tad::crypto` | Phase 3 (hashes), Phase 5 (encryption) | Planned |
| toml++ | Config files | Server, agent | Phase 7 | Planned |
| utf8proc | Unicode normalization of filenames | `tad::transfer` | Phase 3 | Undecided |

## vcpkg and CMake names

Versions are the ones provided by the `builtin-baseline` in `vcpkg.json` at the time of writing
(`40e3fc79`, December 2026). They change when the baseline is updated.

| vcpkg port | Version | License | `find_package` name | Target to link |
|---|---|---|---|---|
| `gtest` | 1.18.0 | BSD-3-Clause | `GTest` | `GTest::gtest_main` |
| `asio` | 1.38.2 | BSL-1.0 | `asio` | `asio::asio` |
| `cli11` | 2.7.2 | BSD-3-Clause | `CLI11` | `CLI11::CLI11` |
| `spdlog` | 1.17.0 | MIT | `spdlog` | `spdlog::spdlog` |
| `libsodium` | 1.0.22 | ISC | `unofficial-sodium` | `unofficial-sodium::sodium` |
| `tomlplusplus` | 3.5.1 | MIT | `tomlplusplus` | `tomlplusplus::tomlplusplus` |

Call `find_package(<name> CONFIG REQUIRED)` in the lowest directory that covers every target using the
library. Targets created by `find_package` are only visible in that directory and below.

## Build tools for libsodium

On Windows, vcpkg builds libsodium with MSBuild, which comes with Visual Studio. On macOS and Linux it uses
autotools. Install these on each machine, and in the matching CI jobs, before adding libsodium:

```
brew install autoconf autoconf-archive automake libtool        # macOS
sudo apt install autoconf autoconf-archive automake libtool    # Debian, Ubuntu
```

## Rules

- `tad::protocol` and `tad::transport` use no third-party libraries outside their tests. Needing Asio in
  either one means network code is leaking into pure logic.
- Only `tad::crypto` includes `<sodium.h>`. It links libsodium `PRIVATE`, so other code uses the
  `tad::crypto` API instead.
