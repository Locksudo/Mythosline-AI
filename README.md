# TTRPG Engine

A small, headless C++20 engine for tabletop role-playing games run by an AI Storyteller. The
engine holds everything that must be exact: game state, rules and dice, saving and loading, and
the calls to the AI model. It draws nothing on screen; front-ends attach to it later. A playable
game (an *experience*) is a directory of TOML data files plus Lua scripts, so the engine itself
knows no ruleset. Vampire: The Masquerade 5th Edition is the reference system.

The design documents are the source of truth: [DESIGN.md](DESIGN.md) is the architecture and
staged build plan, [DECISIONS.md](DECISIONS.md) records every decision behind it, and
[Briefs/](Briefs/) holds the briefs that build stage one.

## Building and testing

On **Linux** (Debian or Ubuntu package names; other distributions have equivalents), with GCC 11
or later or Clang 14 or later:

```
sudo apt install g++ cmake ninja-build libcurl4-openssl-dev
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

On **Windows**, in the "MSYS2 UCRT64" shell (not the plain MSYS shell):

```
pacman -S --needed mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-ninja mingw-w64-ucrt-x86_64-curl
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

To build without libcurl (tests never need it), add `-DENGINE_ANTHROPIC=OFF` to the first `cmake`
line. To run only one part's tests, add `-L <label>` to `ctest` (for example `-L skeleton`).

The only third-party code is toml++, Lua 5.5 and nlohmann/json, vendored in
[third_party/](third_party/) (versions and hashes in
[third_party/VERSIONS.md](third_party/VERSIONS.md)), and libcurl from the system.
