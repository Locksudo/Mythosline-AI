# TTRPG Engine

A small, headless C++20 engine for tabletop role-playing games run by an AI Storyteller. The
engine holds everything that must be exact: game state, rules and dice, saving and loading, and
the calls to the AI model. It draws nothing on screen: a front-end runs a session through
`engine serve` ([DESIGN.md](DESIGN.md) section 15), and a small text client is included. A
playable game (an *experience*) is a directory of TOML data files plus Lua scripts, so the engine
itself knows no ruleset. Vampire: The Masquerade 5th Edition is the reference system.

The design documents are the source of truth: [DESIGN.md](DESIGN.md) is the architecture and
staged build plan, [DECISIONS.md](DECISIONS.md) records every decision behind it, and
[Briefs/](Briefs/) holds the briefs that build each stage.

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

## Playing through the API

`engine serve` runs one session for a front-end, which starts it as a child process and sends and
receives JSON messages, one per line, on its standard input and output (DESIGN.md section 15).
With `--save`, the session is played against the Anthropic backend, with the API key in
`ANTHROPIC_API_KEY`, and saved in that directory; a save already there is continued:

```
./build/engine serve examples/v5_sample --save /tmp/v5_serve
```

With `--scripted`, it is played instead on a test case's dice and canned replies, with no network
and no key, so a front-end that sends the test case's player lines ends on the same state digest
as `engine test`:

```
./build/engine serve examples/v5_sample --scripted examples/v5_sample/scenes/tests/gate_guard.toml
```

`engine-client` is a small text client for it:

```
engine-client [--log <file>] <engine> <experience> [<serve argument>...]
```

It runs `<engine> serve <experience> <serve argument>...`, sends each line you type as a turn
(`/quit`, or the end of input, ends the session), shows the narration as it arrives, with the
engine's notices and each action's dice, and ends on the state digest; `--log` writes every line
it sends and receives to a file. It is a separate program, in [client/](client/), that includes
no engine header and links no engine library, and it is built with everything else, at
`build/engine-client`:

```
./build/engine-client ./build/engine examples/v5_sample --save /tmp/v5_serve
```

The `state` and `change` messages are provisional, unfiltered and unstable: they show every value,
secrets included, and stage four replaces or filters them, so a front-end must not rely on their
shape.
