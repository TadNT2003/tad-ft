# Tad-FT

[![Build](https://github.com/TadNT2003/tad-ft/actions/workflows/debug-build-check.yml/badge.svg?branch=main)](https://github.com/TadNT2003/tad-ft/actions/workflows/debug-build-check.yml)

Tad-FT (Tad File Transfer) is a personal file transfer tool for moving files between machines that can't
reach each other directly, such as clients behind carrier-grade NAT (CGNAT). All traffic goes through a
relay server. It is written in C++17 for Windows, macOS and Linux.

> **Status: early development.** Tad-FT can't transfer files yet. The repository currently contains the
> build setup, CI and the first internal library. See the [phase plan](docs/PHASE.md) for progress.

## Planned design

| Program | Role |
|---|---|
| `tadft-server` | Publicly reachable server. Tracks connected agents and relays traffic between them. |
| `tadftd` | Agent that runs in the background on each client machine and performs the transfers. |
| `tadft` | Command-line tool that controls the local agent. |

```
tadft ──local IPC──► tadftd ◄──────► tadft-server ◄──────► tadftd ◄──local IPC── tadft
       machine A                        relay                        machine B
```

Each user runs their own server. Every device connected to it is trusted, so a file sent with
`tadft send <peer> <file>` is accepted automatically, as with `scp`. `tadft get <peer> <path>` works the other way
and fetches a file from the peer, but only from the one folder the peer has chosen to share. See
[the architecture notes](docs/ARCHITECTURE.md) for details.

Planned features:

- **End-to-end encryption** between agents, so the relay only handles encrypted file data
- **Resumable transfers** that continue after a disconnect or restart
- **A custom reliable transport over UDP** for slow or lossy connections, with TCP as a fallback

## Building

### Requirements

- CMake 3.25 or newer, and Ninja
- [vcpkg](https://github.com/microsoft/vcpkg), cloned with git, with the `VCPKG_ROOT` environment variable
  set to the clone's path
- A compiler for the platform:

| Platform | Compiler |
|---|---|
| Windows (x64) | clang-cl, from Visual Studio's "C++ Clang Compiler for Windows" component |
| macOS (Apple Silicon) | Apple Clang, from the Xcode Command Line Tools |
| Linux (x64) | GCC |

vcpkg downloads and builds the library dependencies during the configure step.

### Configure, build and test

Replace `<platform>` with `windows`, `macos` or `linux`:

```
cmake --preset <platform>-debug
cmake --build --preset <platform>-debug
ctest --preset <platform>-debug
```

Build output goes to `build/<platform>/debug`. For an optimized build, use the `<platform>-release`
configure and build presets.

**On Windows**, run these commands in the *x64 Native Tools Command Prompt for VS*. If Visual Studio's
"vcpkg package manager" component is installed, that prompt replaces `VCPKG_ROOT` with Visual Studio's own
copy. Either remove the component or set `VCPKG_ROOT` again inside the prompt.

## Repository layout

| Path | Contents |
|---|---|
| `libs/tad/` | Internal libraries, one folder each, headers next to sources (`common` so far) |
| `tests/` | GoogleTest unit tests, one executable per library |
| `docs/` | Architecture, phase plan and project notes |
| `.github/workflows/` | CI: build and test on Windows, macOS and Linux |
| `CMakePresets.json` | Build configurations for each platform |
| `vcpkg.json` | Dependencies and their pinned versions |
