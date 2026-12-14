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

[docs/storyteller-lessons.md](docs/storyteller-lessons.md) is input rather than a source of truth:
what a 58-session V5 chronicle played with an AI Storyteller taught, sorted into engine core, V5
pack and table, with the gaps it found. Read it before planning stage five.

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

The messages are those of protocol 2, which `ready` names in its `protocol`. Every message but
`error` names its `viewer`, the player character it is for, and a message several players may see
comes once to each of them, in the order of the experience's players. `ready` lists the player
characters in `players`, each turn begins with a `turn_start` naming its player, and a `turn` sent
to the engine names its `player` when the experience has more than one. `state`, `change` and
`action` are filtered by audience: each player is sent only the values and actions they may see.

## Group play

An experience lists its player characters in `players` in `experience.toml`, and each player is
named by the ID of their character. Every value and every action has an audience: `everyone` (the
default), `owner` (only the player whose character holds the value, or whose character the action's
`owner` parameter names) or `storyteller` (no player). The Storyteller sees everything, and tells
one player something privately with the built-in tool `engine.whisper`. `engine play` is for an
experience with one player character; `engine serve` plays any, sending each player only what they
may see ([DESIGN.md](DESIGN.md) sections 16 and 17).

[examples/v5_coterie](examples/v5_coterie/) is a two-player example, Wren and Ash at the gate, on
a copy of the sample's rules. The client plays both players at one terminal:

```
./build/engine-client ./build/engine examples/v5_coterie --save /tmp/v5_coterie
```

Begin each line with the name of the character who speaks it, `wren:` or `ash:`, as in
`ash: I stay in the shadows and watch Marcus.` The client shows each message once, marks an action
that went to one player only with that player's name, and shows a whisper as
`[Whisper for <name>: ...]`.
