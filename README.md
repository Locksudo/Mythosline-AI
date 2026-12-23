# Mythosline-AI

Mythosline-AI is a small engine for tabletop role-playing games in which an AI runs the game, as
its *Storyteller*, for one player or a small group. The AI narrates, plays everyone the players
meet and judges what a situation calls for; the engine, a C++ program that draws nothing on screen,
holds everything that must be exact: the state of the game, its rules and dice, its saves and the
calls to the AI model. A playable game (an *experience*) is a directory of TOML data files plus Lua
scripts, so the engine itself knows no ruleset, and several AI agents can build one at once, each in
its own part. You play at a terminal or in a web browser, and the three examples are for Vampire:
The Masquerade 5th Edition (V5), the reference system.

- **This is version 0**, so anything about it may still change. There is no release yet: you build
  it from its source. One person runs the project, and promises no support.
- **Playing needs your own Anthropic API key, and costs you money:** Anthropic charges you for what
  you use. The tests and the scripted examples need no key and cost nothing.

## Trying it without a key

At the top of a clone of this repository, on Debian or Ubuntu (for Windows, see
[Building and testing](#building-and-testing)):

```
sudo apt update
sudo apt install g++ cmake ninja-build libcurl4-openssl-dev
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/mythosline-client ./build/mythosline examples/v5_sample --scripted examples/v5_sample/scenes/tests/gate_guard.toml
```

The last command plays one turn of a scene. Its dice and the Storyteller's replies were written in
advance, so the answer is the same whatever you type. At the `>`, type this line, then `/quit`:

```
I show Marcus the Prince's seal on my letter and ask him, politely, to let me through.
```

To play with the AI, see [Playing at the terminal](#playing-at-the-terminal).

## Licence

The engine and its own files are under the [MIT licence](LICENSE). It does not cover the third-party
code in [third_party/](third_party/), which carries its own licences, or the World of Darkness
material in the three examples and its copies in [tests/](tests/), which belongs to Paradox
Interactive AB, is used under its Dark Pack agreement, and may not be used commercially. This is not
official World of Darkness material: [examples/NOTICE.md](examples/NOTICE.md) has the notice.

## Design

The design documents are the source of truth: [DESIGN.md](DESIGN.md) is the architecture and
staged build plan, [DECISIONS.md](DECISIONS.md) records every decision behind it, and
[Briefs/](Briefs/) holds the briefs that build each stage.

[docs/storyteller-lessons.md](docs/storyteller-lessons.md) is input rather than a source of truth:
what a 58-session V5 chronicle played with an AI Storyteller taught, sorted into engine core, V5
pack and table, with the gaps it found and Kale's principles for the Storyteller. Stage six, the
Storyteller, was planned from it (DESIGN.md section 2).
[docs/storyteller-model-tests.md](docs/storyteller-model-tests.md), also input, gives small tests
of a Storyteller split into a thinker and a narrator, and which models suited each role.

## Building and testing

On **Linux** (Debian or Ubuntu package names; other distributions have equivalents), with GCC 11
or later or Clang 15 or later (Clang 14 builds the engine only against an older C++ standard
library, such as libstdc++ 11, and is not promised):

```
sudo apt install g++ cmake ninja-build libcurl4-openssl-dev
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

On **Windows**, in the "MSYS2 UCRT64" shell (not the plain MSYS shell):

```
pacman -S --needed mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-ninja mingw-w64-ucrt-x86_64-curl-winssl
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

`curl-winssl` is the libcurl that uses Windows' own security library and certificates, as a release does.
It takes the place of `mingw-w64-ucrt-x86_64-curl`: if you have that one, say yes when `pacman` asks whether
to remove it. The build works with either, but a release's archive, and so the test `packaging_archive`,
needs this one.

To build without libcurl (tests never need it), add `-DENGINE_ANTHROPIC=OFF` to the first `cmake`
line. To run only one part's tests, add `-L <label>` to `ctest` (for example `-L skeleton`). Each
engine part's tests carry the part's name; the client's carry `client`, the relay's `relay`, the
tests that run the built programs on the examples `acceptance`, the test that makes and proves a
release's archive `packaging`, and the tests of names outside the machine's code page, built on Windows
only, `windows`. On Linux the `packaging` test needs `curl` or `wget`, to fetch the relay's page.

`cmake --install build --prefix <directory>` puts the three programs in `<directory>/bin`, with the relay's
page, the examples and the licences in `<directory>/share/mythosline`. `--version` prints each program's
version, which is `dev` in any build but a release.

The only third-party code is toml++, Lua 5.5, nlohmann/json and cpp-httplib (used by the relay
alone), vendored in [third_party/](third_party/) (versions and hashes in
[third_party/VERSIONS.md](third_party/VERSIONS.md)), and libcurl from the system.

On Windows, every program (the engine, the client and the relay) declares UTF-8 as its active code
page in a manifest built into it, so a path in any script, Greek or Japanese as much as French, can
be named on its command line. This needs Windows 10 version 1903 (the May 2019 Update) or later; on
an earlier Windows such names work only within the machine's own code page. The relay needs
Windows 10 or later in any case.

## Playing at the terminal

The engine is one program, `mythosline`, with seven subcommands: `validate` and `test` check an
experience, `play` and `serve` run a session, `snapshot` and `owns` keep agents to their own parts,
and `corrections` lists what a save records of corrections; `mythosline --help` describes each. There
are three examples: [examples/v5_sample](examples/v5_sample/), one player at the gate of Elysium;
[examples/v5_coterie](examples/v5_coterie/), two players at the same gate; and
[examples/v5_starter](examples/v5_starter/), a blank V5 chronicle for one player that opens on a
session zero. `mythosline play` plays an experience with one player character at this console, against
the Anthropic API, with the key in `ANTHROPIC_API_KEY`, and saves it in a directory; a save already
there is continued:

```
./build/mythosline play examples/v5_starter --save /tmp/v5_starter
```

The Storyteller plays each turn in three roles (DESIGN.md section 10): the *thinker* plays the turn,
calling the actions and the engine's tools, and hands over a brief; the *narrator* writes what the
players read from that brief alone; and the *summary* folds older turns into the session's summary
when the context grows past its budget. `--model`, `--effort` and `--reply-tokens` set the model,
how deeply it reasons and its longest reply for every role, or, written `<role>=<value>`, for one:
`--model thinker=claude-fable-5-2` changes the thinker's model alone. The defaults are Claude Opus
5.6 for every role, effort medium for the thinker and the summary and low for the narrator.

At the prompt, `/quit` (or the end of input) stops playing and leaves the session open: the next
run carries on where it stopped. `/close` closes the session with its closing turn, and
`/correct [turn] <note>` corrects a turn, the latest if no number is given.

**Sessions.** An experience with a `[session]` table in `experience.toml` plays in sessions
(DESIGN.md section 16). Each opens with an opening turn, in which the engine runs the table's
`opening` action and the Storyteller opens the scene, recapping the last session from its record;
and each ends, at `/close`, with a closing turn, in which the engine runs the `closing` action and
the Storyteller marks what has ended to fade and makes the session's record, an entity of the
table's `record` kind. A save holds every session of a chronicle, one after another.

**Session zero.** The starter's first session is a session zero, played in the engine like any
other scene: the Storyteller and the player build the city, the character and the people around
them, and the Storyteller makes each as it is agreed, with the built-in tool `engine.create`, so the
world made in play lives in the save. [examples/v5_starter/README.md](examples/v5_starter/README.md)
says how to play it.

**Corrections.** A player who thinks the Storyteller got a turn wrong says so with `/correct` and a
note. A correction of the latest turn plays it again from the state before it, with the same dice,
the Storyteller told what was wrong; a correction of an earlier turn is recorded and told to the
Storyteller, and the turn stands. `mythosline corrections <save>` lists every correction a save
records, and every narration flag (the engine's check of each narration, for a name recorded nowhere
or a secret that may have slipped) as a candidate correction; it reads the save alone and needs no
key.

**Test cases** play a session with fixed dice and canned model replies (DESIGN.md section 12):
each turn's `model` replies are the thinker's, and its `narrator` key the narrator's. An
`[opening]` table plays a session's opening before the first `[[turn]]`; a turn with `close = true`
is a closing turn, and one with `open = true` the opening of the next session (after a closing,
with `resume = true`, on the save continued); and a turn with `correct = { turn = 3, note = "…" }`
is a correction, with the replay's replies when it corrects the latest turn.

## Playing through the API

`mythosline serve` runs one session for a front-end, which starts it as a child process and sends and
receives JSON messages, one per line, on its standard input and output (DESIGN.md section 15).
With `--save`, the session is played against the Anthropic backend, with the API key in
`ANTHROPIC_API_KEY`, and saved in that directory; a save already there is continued:

```
./build/mythosline serve examples/v5_sample --save /tmp/v5_serve
```

With `--scripted`, it is played instead on a test case's dice and canned replies, with no network
and no key, so a front-end that sends the test case's player lines ends on the same state digest
as `mythosline test`:

```
./build/mythosline serve examples/v5_sample --scripted examples/v5_sample/scenes/tests/gate_guard.toml
```

`mythosline-client` is a small text client for it:

```
mythosline-client [--log <file>] <engine> <experience> [<serve argument>...]
```

It runs `<engine> serve <experience> <serve argument>...`, sends each line you type as a turn
(`/quit`, or the end of input, stops playing and leaves the session open; `/close` closes it, with
its closing turn; `/correct [turn] <note>` corrects a turn, and `/correct <name>: [turn] <note>` in
a group), shows the narration as it arrives, with the engine's notices and each action's dice, and
ends on the state digest; `--log` writes every line it sends and receives to a file. It is a
separate program, in [client/](client/), that includes no engine header and links no engine library,
and it is built with everything else, at `build/mythosline-client`:

```
./build/mythosline-client ./build/mythosline examples/v5_sample --save /tmp/v5_serve
```

The messages are those of protocol 3, which `ready` names in its `protocol`. Every message but
`error` names its `viewer`, the player character it is for, and a message several players may see
comes once to each of them, in the order of the experience's players. `ready` lists the player
characters in `players`, each turn begins with a `turn_start` naming its player, and a `turn` sent
to the engine names its `player` when the experience has more than one. `state`, `change` and
`action` are filtered by audience: each player is sent only the values and actions they may see.
Protocol 3 adds the sessions and corrections: a session's `opening` and `closing` turns, `close` and
`correct` from the front-end, `correction` and `turn_replaced` for a corrected turn, each player's
status lines in `turn_end`, and a `flag`, for whoever runs the session, naming narration the
engine's check doubts.

## Group play

An experience lists its player characters in `players` in `experience.toml`, and each player is
named by the ID of their character. Every value and every action has an audience: `everyone` (the
default), `owner` (only the player whose character holds the value, or whose character the action's
`owner` parameter names) or `storyteller` (no player). The Storyteller sees everything, and tells
one player something privately with the built-in tool `engine.whisper`. `mythosline play` is for an
experience with one player character; `mythosline serve` plays any, sending each player only what they
may see ([DESIGN.md](DESIGN.md) sections 16 and 17).

[examples/v5_coterie](examples/v5_coterie/) is a two-player example, Wren and Ash at the gate, on
a copy of the sample's rules. The client plays both players at one terminal:

```
./build/mythosline-client ./build/mythosline examples/v5_coterie --save /tmp/v5_coterie
```

Begin each line with the name of the character who speaks it, `wren:` or `ash:`, as in
`ash: I stay in the shadows and watch Marcus.` The client shows each message once, marks an action
that went to one player only with that player's name, and shows a whisper as
`[Whisper for <name>: ...]`.

## Playing in a browser: the relay

`mythosline-relay` lets each player play their own seat from a web browser, on this machine or another
([DESIGN.md](DESIGN.md) section 19). Like the client, it is a separate program, in
[relay/](relay/), that includes no engine header and links no engine library; it is built at
`build/mythosline-relay`, with its page, [relay/page.html](relay/page.html), copied beside it.

```
mythosline-relay [--listen <address>] [--port <port>] [--url <base>] [--page <file>] [--log <file>] [--stats] <engine> <experience> [<serve argument>...]
```

It runs one session: it starts `<engine> serve <experience> <serve argument>...` and, once the
engine is ready, prints one join link per player character:

```
$ ./build/mythosline-relay ./build/mythosline examples/v5_coterie --save /tmp/v5_relay
character.wren http://127.0.0.1:8080/play/<32 hexadecimal digits>
character.ash http://127.0.0.1:8080/play/<32 hexadecimal digits>
```

Give each player their own link and no one else's: the key in it is all that lets them in. The keys
are new each time the relay starts, so continuing a saved session means handing out new links. A
player's page shows the narration as it arrives, the rolls, notices and whispers their character
may see, and a sheet of their character's visible values, and sends each line they type as their
character's turn. A player who closes the page or loses the connection comes back with the same
link and carries on where they stopped; no player can stop the session. The host ends it by typing
`/quit` at the relay, or ending its input; the engine then plays and saves any turns already sent.
With `--scripted` instead of `--save`, the relay plays a test case with no network and no key.

The relay listens on this machine only (`127.0.0.1`) unless `--listen` names another address, and
on port 8080 unless `--port` names another (0 picks a free one). It speaks plain HTTP, so keys and
lines would cross a network unencrypted. To let in players beyond this machine, put it behind a
reverse proxy (a web server that takes the players' HTTPS requests and passes them on to the
relay) that does not hold back the stream of messages until it ends (in nginx, `proxy_buffering
off`), and give the address the players use with `--url`: the printed links begin with it. A host
who listens on every address with `--listen 0.0.0.0` needs `--url` in any case, since the links
would otherwise show `0.0.0.0`. The relay warns on standard error whenever it listens beyond this
machine and `--url` does not begin with `https://`.

```
./build/mythosline-relay --listen 0.0.0.0 --url https://play.example.org ./build/mythosline examples/v5_coterie --save /tmp/v5_relay
```

## Building an experience with several agents

Several AI agents can build one experience at once, each owning entries at its top level
([DESIGN.md](DESIGN.md) section 18). The `[owners]` table in `experience.toml` names the owner of
each entry, a directory or a file. It names `experience.toml` too, so an agent that edits the table
to claim another's part is caught like any other change outside its own. `lint.toml` (below) is the
one other file allowed at the top level.

```toml
[owners]
"experience.toml" = "lead-agent"
"lint.toml" = "lead-agent"
rules = "rules-agent"
setting = "setting-agent"
scenes = "scenes-agent"
characters = "characters-agent"
```

**Checking that an agent stayed in its part.** `mythosline owns <experience> --as <owner>` prints a line
for each changed file outside that owner's part, naming its owner, then a count; it exits with
code 1 if there is any such file, 0 if there is none, and 2 for an owner the table does not name.
It reads the owners table as it stands now, and neither it nor `mythosline snapshot` reads version
control. It takes the changed paths in one of two ways. With `--since`, from a snapshot that
`mythosline snapshot` took before the agent began, kept outside the experience (a snapshot inside it
would itself show as a changed file):

```
$ ./build/mythosline snapshot my_experience > /tmp/before.txt
  (the rules agent works)
$ ./build/mythosline owns my_experience --as rules-agent --since /tmp/before.txt
scenes/elysium_gate.toml: owned by scenes-agent, not rules-agent
1 path outside rules-agent's part
```

Or on standard input, one path per line, each relative to the current directory or absolute, as
the experience is named; for example, for an agent whose work is committed on its own branch
(`core.quotepath=off` keeps git from quoting a name outside ASCII):

```
git -c core.quotepath=off diff --name-only main -- my_experience | ./build/mythosline owns my_experience --as rules-agent
```

A snapshot shows what changed in a directory, not who changed it. So `--since` names the right
agent when that agent worked alone on its copy of the experience: on its own branch or worktree (a
separate working copy of one repository), or with agents taking turns in one copy. When several
agents edit one working copy at the same time, give each agent's own list of the files it wrote
instead, such as the record its tool keeps.

**Checking one part while another is broken.** `validate` builds as much of an experience as it
can: a file with a problem is left out, and everything else is still checked, scripts included. A
check that needed a left-out file prints as a *note*, which is never a problem. With
`--only <directory>`, `validate` prints the problems, notes and warnings in that directory's files,
and exits with code 0 when they have no problem, however broken another agent's part is:

```
$ ./build/mythosline validate my_experience --only characters
characters/marcus.toml:8:1: note: could not check: depends on rules/schema/character.toml, which has problems
characters/player.toml:6:1: note: could not check: depends on rules/schema/character.toml, which has problems
no problems, 2 notes
```

A full `validate` is still the final word on the whole experience, and `test`, `play` and `serve`
still need an experience with no problem at all.

**Warnings and the rule file.** `validate` also prints *warnings*, as
`file:line:column: warning: message`, for what is probably a mistake but does not stop the
experience working. Seven are built in, each meaningful for any ruleset: an entity that nothing
refers to, a script that no action uses, an action that no test case calls, a text value written
empty, an entry at the top level that the owners table does not name, a text that names an entity
ID no file gives, and an entity of a kind with a `pronoun` that leaves it empty or out. Warnings do
not change the exit code unless `--strict` is given; then any warning printed fails the run with
code 1. All three examples pass `validate --strict`.

An experience may add warnings of its own, its house style, in `lint.toml`. Each rule covers the
files whose paths match its `files` pattern, and says one or more of: values each of them must set
(`require`), a pattern each file's name must match (`name`), and limits on the length of a text
value in characters (`max_length`) or on the items in a list (`max_items`). A `message` tells the
agent why. Patterns are simple wildcards, not regular expressions: `*` stands for any run of
characters within one name and `?` for any one character. `validate` checks the rule file itself,
so an unknown key or a value that no schema declares is a problem in `lint.toml`.

```toml
[[rule]]
files = "characters/*.toml"
require = ["knows"]
max_length = { concept = 100 }
message = "Every character says which facts it knows, and its concept is one line."
```

## Making a release

A release is made by pushing a **version tag**, `v` and a version number. Its run on GitHub makes the same
checks as every change does, and if every one passes, it publishes two archives as a release of this
repository: a Windows zip that is complete in itself, and a Linux tar.gz. A tag that goes on after the number,
such as `v0.7.0-rc1`, makes a *release candidate*, which GitHub shows as a pre-release. The text of each release
is [packaging/RELEASE_NOTES.md](packaging/RELEASE_NOTES.md), and the archives' own README is
[packaging/README.txt](packaging/README.txt).

Two scripts do the work, and anyone can run them on a build. On Linux:

```
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DENGINE_VERSION=0.7.0-try
cmake --build build
cmake -DBUILD=build -DOUT=build/archives -P packaging/make_archive.cmake
sh packaging/prove_archive.sh build/archives/mythosline-0.7.0-try-linux-x86_64.tar.gz
```

On Windows, the first three in the "MSYS2 UCRT64" shell, and the last in PowerShell:

```
powershell -NoProfile -ExecutionPolicy Bypass -File packaging\prove_archive.ps1 -Archive build\archives\mythosline-0.7.0-try-windows-x86_64.zip
```

The proof unpacks the archive into a clean directory, and there asks each program its version, checks and tests
the three examples, plays a scene through the client, fetches the relay's page, and asks Anthropic about a key
that is wrong on purpose, which costs nothing and shows that HTTPS works. `--offline` (`-Offline`) leaves out
that last step. Every pull request makes and proves both archives too, and its run keeps them for download.

The order of a release:

1. Merge everything that goes into it, and see that the run on `main` is green.
2. Put a candidate's tag on that commit and push it:
   `git tag v0.7.0-rc1 <commit>`, then `git push origin v0.7.0-rc1`.
3. Make the checks by hand (below) on the candidate's own archives. If one fails, mend it, tag a new candidate,
   and make that check again, with any other that the fix could have changed.
4. Once they have all passed, put the final tag, such as `v0.7.0`, on the same commit as the last candidate,
   and push it.

## Checks by hand

Two checks are made by a person rather than by `ctest`, both described step by step beside the
acceptance tests. [tests/acceptance/RELAY_CHECK.md](tests/acceptance/RELAY_CHECK.md) plays the
two-player example through the relay in two browsers, on a scripted test case, with no API key.
[tests/acceptance/LIVE_CHECK.md](tests/acceptance/LIVE_CHECK.md) plays against the Anthropic API,
with a key: part 1 to part 4 are stages one to four's, part 5 plays a two-player session through
the relay in two browsers, then saves, stops and continues it, and part 6 plays the starter's
session zero, a second session, a corrected turn and a closing.
