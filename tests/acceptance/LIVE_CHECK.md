# Live checks (by hand)

The automated acceptance tests (`ctest -L acceptance`) never reach the network. These checks are the
ones that do: a person with an Anthropic API key plays the sample experience, with `mythosline play` in
parts 1 and 2 and through `mythosline-client` in part 3, and the two-player example,
`examples/v5_coterie`, through `mythosline-client` in part 4 and through the relay, `mythosline-relay`, in
two browsers in part 5, and the V5 starter, `examples/v5_starter`, with `mythosline play` in part 6, on
each platform. Part 1 is stage one's check, of saving, stopping and continuing a session; part 2 is
stage two's, of caching, the ceiling on tokens and folding; part 3 is stage three's, of playing
through the client and the front-end API; part 4 is stage four's, of two players at one terminal,
whispers, and saving, stopping and continuing a group session; part 5 is stage five's, of two
players each in their own browser through the relay, whispers reaching only their own player's page,
and saving, stopping and continuing the session through the relay; part 6 is stage six's, of the
Storyteller itself: a session zero, a continued session, a corrected turn, secrets, the cache over a
pause and a closing. `RELAY_CHECK.md`, beside this file, plays the relay's page with no key.

Parts 1 to 5 were written for their own stages. Each has a note for a stage-six engine, which
says what such an engine does that the part's steps leave out; part 1's says it in full.

## Part 1: stage one

Part 1 plays the sample, stops, and continues the session, on each platform. It proves the
stage-one condition "a session played with `play` against the Anthropic backend can be saved, the
program stopped, and the session loaded and continued". On Windows it also tries what BRIEF-S1-09
could not test without a person: non-ASCII text typed into a real Windows console, and Ctrl+Z as
the end of input.

It makes a dozen or so model calls, which are charged to the key.

On a stage-two engine: these steps were written for stage one and are kept as they were, so they
leave out two things a stage-two engine does. `log.jsonl` also holds a `"t":"usage"` line for every
model call (and a `"t":"summary"` line whenever earlier turns are folded into the summary, which the
sample's budget of 60000 tokens makes unlikely in so few turns). And a run that called the model
ends by printing a `Model use: ...` line, after `/quit` or the end of input. Neither is a failure;
part 2 checks both.

On a stage-four engine: `header.json` also holds `"format":2`, the save format of stage four (3 on a
stage-six engine), and a save made by an earlier engine is refused (part 4's step 4 shows it); each
`"t":"player"` line in `log.jsonl` also names its player, `"player":"character.player"`; and the
sample now has secrets, so the Storyteller may also call `action.sense`, `action.spot` or
`action.learn`, whose rolls and changes reach `log.jsonl` as any other action's do. None is a
failure.

On a stage-six engine: `header.json` holds `"format":3`, the save format of stage six, and a save
made by an earlier engine, format 2 included, is refused (part 4's step 4 shows it). Every turn is
played by at least two model calls: one or more to the Storyteller's thinker, which calls actions,
looks entities up or makes them, and then hands over a brief; and one to the narrator, which
writes the narration from that brief alone, with no tools. So for each turn `log.jsonl` also holds
a `"t":"brief"` line (the brief, and the thinker's own words) before its `"t":"narration"` line;
each `"t":"player"` line gives its turn's number, `"turn":1` and on, straight after `"t"`; each
`"t":"usage"` line names its call, `"call":"turn"` for the thinker's, `"call":"narrator"` or
`"call":"summary"`; and narration that names something recorded nowhere, or may reveal a secret,
adds a `"t":"flag"` line and a line `[For the host: …]` after the narration. The save holds a
fourth file, `snapshot_before.json`, from the first turn on (step 3). The `Model use:` line adds up
the calls of all three roles. One model plays the three, Claude Opus 5.5 unless `--model` says
otherwise: `--model <id>` now sets the model of every role, and `--model thinker=<id>` (or
`narrator=`, `summary=`) the model of one. The sample has no `[session]` table, so no opening or
closing is played, and `/close` only prints `[The session is closed.]` and ends as `/quit` does.
None is a failure.

### Before you start

- Build in Release with the Anthropic backend (the default; a build made with
  `-DENGINE_ANTHROPIC=OFF` cannot play), and check `ctest --test-dir build` passes.
- Run every command from the repository root.
- Your key goes only into the environment variable, never into a file, a commit or a transcript.
  Below it is written `<your key>`.
- Choose a save directory that does not exist yet: `/tmp/v5_save` on Linux, `C:/Temp/v5_save` on
  Windows (it is created). A directory that exists and is not empty is refused.

### Steps (Linux, and Windows in the MSYS2 UCRT64 shell)

On Windows, use the "MSYS2 UCRT64" shell and the save directory `C:/Temp/v5_save` wherever
`/tmp/v5_save` appears.

1. **Set the key.**

   ```
   export ANTHROPIC_API_KEY=<your key>
   ```

   Bash saves that line in `~/.bash_history`. To keep the key out of it, type
   `read -rs ANTHROPIC_API_KEY && export ANTHROPIC_API_KEY` instead, then paste the key and press
   Enter (nothing is shown).

2. **Play a new session.**

   ```
   rm -rf /tmp/v5_save
   ./build/mythosline play examples/v5_sample --save /tmp/v5_save
   ```

   It prints `New session saved in /tmp/v5_save.`, then `scene.elysium_gate`, then the prompt `> `.
   Play two or three turns that call for a check, for example:

   - `I show the gatekeeper the Prince's seal on my letter and ask him to let me through.`
   - `I glance back down the alley to see whether anyone followed me.`
   - `I tell him the letter came from the Café Lune and cannot wait.` (non-ASCII: `é`)

   Each reply is the Storyteller's narration, then a blank line; a line in `[brackets]` is a
   notice from the engine. Then type `/quit`. The program ends with exit code 0 (`echo $?`).

3. **Look at the save.** `/tmp/v5_save` holds four files:

   - `header.json`: the experience's name (`V5 Sample: The Elysium Gate`), its `content_hash`
     and the `start_scene`, `scene.elysium_gate`.
   - `snapshot.json`: the whole state after the last turn, one value per line, and the dice
     state. `character.marcus`'s `attitude` is whatever the Storyteller last set (0 if it never
     did).
   - `snapshot_before.json`: the state before the last turn, in the same form, from which a
     correction plays the last turn again.
   - `log.jsonl`: one JSON object per line, in order. Every turn has a `"t":"player"` line (what
     you typed) and a `"t":"narration"` line; a check adds `"t":"roll"` lines (tag `normal`,
     then `hunger`, with the faces drawn); a change the Storyteller made adds a `"t":"op"` line
     (`"op":"set"`, `"entity":"character.marcus"`, `"value":"attitude"`).

   Check the non-ASCII line arrived as UTF-8: `grep -c 'Café' /tmp/v5_save/log.jsonl` counts
   the lines holding it (your line, and any narration that repeats the word), and
   `LC_ALL=C grep -o 'Caf..' /tmp/v5_save/log.jsonl | od -An -tx1` shows its bytes,
   `43 61 66 c3 a9 0a` for each: `c3 a9` is the UTF-8 form of `é`, and `0a` ends grep's line.

4. **Continue it.** Run the same command again:

   ```
   ./build/mythosline play examples/v5_sample --save /tmp/v5_save
   ```

   It prints `Continuing the saved session.`, then `scene.elysium_gate` and the prompt. Play one
   more turn that leans on what came before, such as `Do you remember what I told you about my
   letter?`. The reply should follow on from the earlier turns, and the state should carry over:
   Marcus treats the character as his attitude in `snapshot.json` says.

   On Linux, end this time with the end of input instead of `/quit`: at an empty prompt press
   **Ctrl+D**. The program prints an empty line and ends with exit code 0. Run the command once
   more: it prints `Continuing the saved session.` again (the turn was kept: its lines are at the
   end of `log.jsonl`); type `/quit`. On Windows, type `/quit` here: whether the engine sees a
   Windows console inside the UCRT64 shell's window depends on the MSYS2 runtime, so the end of
   input is tried in step 6 instead, in a console for certain.

5. **Change the experience.** Add a comment line, such as `# live check`, to the end of
   `examples/v5_sample/scenes/elysium_gate.toml`. It must be a `.toml` or `.lua` file outside a
   `tests/` directory: those are the files the content hash covers, so editing `README.md` or a
   test case changes nothing and is not refused. Run the play command again. It prints

   ```
   the experience has changed since this save was made (save <hash>, experience <hash>)
   ```

   with the two hashes, and ends with exit code 1; the save is unchanged. Remove the line again
   (`git diff examples/v5_sample` then shows nothing) and run the command once more: it prints
   `Continuing the saved session.`; type `/quit`.

### Windows only: a real Windows console

The UCRT64 shell's own window may not be a Windows console, so on Windows also play once from
`cmd.exe` (or a Command Prompt tab in Windows Terminal). There the engine reads the keyboard
through the console's wide-character interface, whatever the console's code page.

6. In `cmd.exe`, from the repository root:

   ```
   set PATH=C:\msys64\ucrt64\bin;%PATH%
   set ANTHROPIC_API_KEY=<your key>
   build\mythosline.exe play examples/v5_sample --save C:/Temp/v5_console
   ```

   (The first line lets Windows find the UCRT64 libraries the engine needs. Delete
   `C:\Temp\v5_console` first if it is left from an earlier check.)

   - Type a line with non-ASCII text, such as `I order a café au lait from the doorman.` It
     must not come back as `[That line was not sent: ...]`, and if the narration repeats the
     word, it shows as `café`, not as other characters. Then, in the UCRT64 shell,
     `LC_ALL=C grep -o 'caf..' C:/Temp/v5_console/log.jsonl | od -An -tx1` shows
     `63 61 66 c3 a9 0a` for each line holding the word: it reached the log as UTF-8.
   - At an empty prompt press **Ctrl+Z**, then **Enter**. The program ends; `echo %ERRORLEVEL%`
     prints `0`.
   - Run the play command again: it prints `Continuing the saved session.`; type `/quit`, and
     `echo %ERRORLEVEL%` prints `0`.

Afterwards close the shells (or `unset ANTHROPIC_API_KEY`, `set ANTHROPIC_API_KEY=`) and delete
the save directories.

### What to report

For each platform: a short transcript of steps 2, 4 and 5 (what you typed, the engine's lines and
the gist of the narration), which of the four `log.jsonl` line types step 3 found, and on Windows
the results of step 6. Leave the key out.

## Part 2: stage two

Part 2 proves the stage-two condition "a session played against the Anthropic backend shows cached
tokens in its reported usage from the second call onwards", and shows with real figures what the
sample's scripted test cases cannot: the token counts the provider reports, the ceiling on tokens
stopping a live session, and a fold whose summary the model writes. It makes a handful more model
calls than part 1, charged to the key in the same way.

On a stage-four engine: part 2's saves are in format 2, as part 1's note says, and the sample now
has secrets, so the Storyteller may also call `action.sense`, `action.spot` or `action.learn`.
Each is a tool call like `action.check`, so nothing below changes. None is a failure.

On a stage-six engine: part 2's saves are in format 3, as part 1's stage-six note says. The
`Model use:` line counts the calls of three roles, the thinker's, the narrator's and the
summary's, so step 1's rule counts the thinker's calls apart, from the save, and a turn makes at
least two calls. Step 3's summaries are written by the summary's calls.

### Before you start

- As for part 1: build in Release with the Anthropic backend, check `ctest --test-dir build`
  passes, run every command from the repository root, and put the key only into the environment
  variable (part 1's step 1).
- Part 2 makes two new saves: `/tmp/v5_cache` and `/tmp/v5_fold` on Linux, `C:/Temp/v5_cache` and
  `C:/Temp/v5_fold` on Windows.
- Anthropic keeps a cached part of a request for 5 minutes, and each use renews it, so play each
  step's turns without long pauses.
- Start step 1 at least 5 minutes after the last model call of any earlier session of the sample
  (part 1, or an earlier try of this step). Every session of the sample sends the same cached part,
  so a call made within 5 minutes of an earlier session reads that part instead of writing it, and
  step 1's first call would write nothing.

### Steps (Linux, and Windows in the MSYS2 UCRT64 shell)

On Windows, use the "MSYS2 UCRT64" shell and the save directories under `C:/Temp` wherever
`/tmp/v5_cache` and `/tmp/v5_fold` appear.

1. **Caching.** Play a new session:

   ```
   rm -rf /tmp/v5_cache
   ./build/mythosline play examples/v5_sample --save /tmp/v5_cache
   ```

   Play three turns that each call for a check, for example:

   - `I show the gatekeeper the Prince's seal on my letter and ask him to let me through.`
   - `I glance back down the alley to see whether anyone followed me.`
   - `I watch his face while he looks at the seal, to see whether he believes me.`

   Then type `/quit`. The last line printed is the line of model use:

   ```
   Model use: <calls> calls, <input> input tokens (<read> read from the cache, <written> written to it), <output> output tokens.
   ```

   Then count the thinker's calls, `<thinker>`, from the save:

   ```
   grep -c '"call":"turn"' /tmp/v5_cache/log.jsonl
   ```

   It passes if `written to it` is above 0 and `read from the cache` is at least half of
   (`<thinker>` − 1) times `written to it`. The thinker's first call writes the cached part of the
   request (the system text and the tools, which are the same in every call of a session), and
   every later call to the thinker reads all of it; the first call of each later turn also adds the
   turn before to the cached part, a few hundred tokens beside the thousands of the fixed part, and
   the narrator's calls, whose own system text is shorter than the model's minimum for caching,
   neither read nor write. So with caching working, the tokens read are about (`<thinker>` − 1)
   times the fixed part, and the tokens written a little more than the fixed part once. A later
   call that missed the cache would write the fixed part again, which about doubles
   `written to it` and lowers `read from the cache`, and the step fails. For example, 6 calls to
   the thinker (9 calls in all, with the narrator's 3) that wrote 4000 tokens pass only if at least
   10000 were read. Note `<calls>`, `<thinker>`, `<read>` and `<written>` whether the step passes
   or fails. `<input>` is the whole prompt over the run, cached tokens included. Then compare the
   line with the save:

   ```
   grep -c '"t":"usage"' /tmp/v5_cache/log.jsonl
   awk -F'"input":' '/"t":"usage"/ { split($2, n, ","); sum += n[1] } END { print sum }' /tmp/v5_cache/log.jsonl
   ```

   The first prints the number of usage lines, one per model call of any role, which must be
   `<calls>`; the second adds up their `input` figures, which must come to `<input>`.

2. **The ceiling.** Continue the same save with a ceiling of 1 token:

   ```
   ./build/mythosline play examples/v5_sample --save /tmp/v5_cache --session-tokens 1
   ```

   It prints `Continuing the saved session.`, then `scene.elysium_gate` and the prompt. Type a
   turn, such as `I wait for him to answer.`. It ends at once with

   ```
   [The session's model budget is spent: the Storyteller cannot be called again until the budget is raised.]
   ```

   Type `/quit`: no `Model use:` line is printed, since no call was made. Then continue again
   without the option, under the experience's own ceiling of 2000000 tokens:

   ```
   ./build/mythosline play examples/v5_sample --save /tmp/v5_cache
   ```

   Play one turn: it plays normally. Type `/quit`; the `Model use:` line counts this run's calls.

3. **A live fold.** Play a new session with the smallest context budget allowed:

   ```
   rm -rf /tmp/v5_fold
   ./build/mythosline play examples/v5_sample --save /tmp/v5_fold --context-tokens 1000
   ```

   The fixed part of the sample's context, the system text and the tools, is more than 1000
   tokens on its own (more than 3000 by the engine's estimate, as
   `examples/v5_sample/scenes/tests/long_session.toml` works out), so from the fourth turn on,
   every turn first folds its oldest earlier turn into the summary, keeping the two most recent.
   Play five short turns, such as `I ask Marcus his name.`, `I ask him how long he has kept this
   door.`, `I ask who is inside tonight.`, `I ask what the Prince is like.` and `I thank him and
   wait.`, then type `/quit`. Then:

   ```
   grep -c '"t":"summary"' /tmp/v5_fold/log.jsonl
   grep '"t":"summary"' /tmp/v5_fold/log.jsonl | tail -n 1
   ```

   The first prints 2, a summary for each of turns 4 and 5. The second shows the last one,
   `{"t":"summary","folded":2,"text":"..."}`: its text should tell the story so far in a few
   sentences, without dice or numbers. If there is no summary line, or a turn printed
   `[The story so far could not be summarised; earlier turns are sent in full this turn.]`, report
   it with the `Model use:` line.

If step 1 fails, report it with the figures. If `written to it` is 0, the first call found the
part already cached: wait 5 minutes and play the step again in a new save. If `read from the
cache` is 0, the most likely cause is a fixed part shorter than the model's minimum for caching
(512 tokens on Claude Opus 5.5, the engine's default model), and the fix is outside this check.
If it is above 0 but less than half of (`<thinker>` − 1) times `written to it`, a call to the
thinker after the first missed the cache, most often after a pause of more than 5 minutes between
turns: play the step again in a new save, without pauses, before reporting it.

Afterwards close the shell (or `unset ANTHROPIC_API_KEY`) and delete the save directories.

### What to report

For each platform, and say which: the `Model use:` line of step 1, of step 2's last run and of
step 3; whether step 1 passed, with its `<calls>`, `<thinker>`, `<read>` and `<written>` and the
figure (`<thinker>` − 1) times `<written>`, halved; the two figures from step 1's `grep` and `awk`
beside the line's own; whether step 2's first turn printed the notice and no `Model use:` line; and
the gist of the last summary in step 3. Leave the key out.

## Part 3: stage three

Part 3 proves the stage-three condition "a session played through the client against the
Anthropic backend shows its narration as it arrives, and can be saved, stopped and continued
through the API". It plays the sample through `mythosline-client`, which starts `mythosline serve` as a
child process and talks to it in the API's messages; the narration comes from the provider's
stream, a few words at a time. It makes about as many model calls as part 1, charged to the key in
the same way.

On a stage-four engine: the save is in format 2 and its `"t":"player"` lines name
`"player":"character.player"`, as part 1's note says. At the API every message but `error` names
`"viewer":"character.player"`, `ready` holds `"protocol":2` (3 on a stage-six engine) and
`"players":["character.player"]`, and each turn begins with a `turn_start`, so the log holds a
`< {"type":"turn_start"` line before each turn's other messages. And the sample now has secrets, so
the Storyteller may call `action.sense`, which the client shows as any other action, or
`action.spot` or `action.learn`, which no player sees, so the client shows them not at all. None is
a failure, and step 2's counts are unchanged, since a solo session sends one copy of each message.

On a stage-six engine: the save is in format 3, as part 1's stage-six note says, and `ready` holds
`"protocol":3` and the latest turn's number, `"turn"` (0 in a new session). The narration comes from
the narrator's call alone, still a few words at a time: the thinker's calls before it show nothing
but the actions they call, so each turn's narration starts only once the thinker has handed over its
brief. Each `text` message's `reply` is the narrator's call's number within the turn, one more than
the thinker's calls: `"reply":2` in a turn whose thinker called once, 3 or more after a check. The
`Model use:` line counts all three roles' calls, and step 2's rule is part 2's, counting the
thinker's calls apart. A narration flag shows as a line `[For the host: …]` after the narration.
None is a failure.

### Before you start

- As for part 1: build in Release with the Anthropic backend, check `ctest --test-dir build`
  passes (the build makes `build/mythosline-client` too), run every command from the repository root,
  and put the key only into the environment variable (part 1's step 1). The client passes its
  environment on to the engine, so the key is never on a command line.
- Part 3 makes the save `/tmp/v5_serve` and the log `/tmp/v5_serve.log` on Linux, and
  `C:/Temp/v5_serve` and `C:/Temp/v5_serve.log` on Windows. On Windows `C:/Temp` must exist: the
  client opens its log before it starts the engine, and in a directory that does not exist it
  stops at once with `mythosline-client: cannot write 'C:/Temp/v5_serve.log': No such file or
  directory`. Parts 1 and 2 make it; otherwise `mkdir -p C:/Temp` in the UCRT64 shell.

### Steps (Linux, and Windows in the MSYS2 UCRT64 shell)

On Windows, use the "MSYS2 UCRT64" shell and the paths under `C:/Temp` wherever `/tmp/v5_serve`
and `/tmp/v5_serve.log` appear.

The UCRT64 shell's own window gives the client a pipe, not a Windows console, so the client cannot
tell that your Enter has already ended the line you typed: in that window an empty line shows after
your line when what follows it is a line in `[brackets]`, and after `/quit`. That is not a
failure. `cmd.exe` and Windows Terminal show no such line; steps 5 and 6 check it in
a console.

1. **Play a new session through the client.**

   ```
   rm -rf /tmp/v5_serve
   ./build/mythosline-client --log /tmp/v5_serve.log ./build/mythosline examples/v5_sample --save /tmp/v5_serve
   ```

   It prints `Playing V5 Sample: The Elysium Gate (scene.elysium_gate).` and the prompt `> `. Play
   the three turns of part 1's step 2. Watch each reply: the narration must appear a few words at a
   time while the model writes it, not all at once at the end. Each action the Storyteller calls
   shows as a line of its own, its name and the dice drawn, such as
   `[action.check: normal 7 2 9; hunger 6 4]` (an action that rolls no dice, such as
   `action.damage`, shows its name alone). Any other line in `[brackets]` is a notice from the
   engine, `[Summarising N earlier turns.]` before older turns are folded into a summary, or
   `[The Storyteller's reply was withdrawn.]` when a reply whose narration had begun to show is
   dropped; a line starting `[The engine` or `[The session failed` means the session went wrong.
   Each turn ends with an empty line and the prompt. Type `/quit`. The engine's `Model use:` line
   shows, in part 2's form, and then the client's last line, `State digest: ` and 16 hexadecimal
   digits; note both. The client ends with exit code 0 (`echo $?`).

2. **Look at the messages and the save.** The log holds every line the client sent, after `> `,
   and every line it received, after `< `.

   ```
   grep -c '^< {"type":"text"' /tmp/v5_serve.log
   grep -c '^< {"type":"turn_end"' /tmp/v5_serve.log
   head -n 1 /tmp/v5_serve.log
   grep '^< {"type":"turn_end"' /tmp/v5_serve.log | tail -n 1
   ```

   The second count is 3, and the first is many times larger: each turn's narration arrived in
   many `text` messages. The first line is `ready`, with `"continued":false` and
   `"budget":{"used":0,"ceiling":2000000,"spent":false}`. In the last `turn_end`, `digest` is the
   digest the client printed, and `used` is above 0; note `used`, for step 3.

   Then the figures. Step 1's `Model use:` line has part 2's form:

   ```
   Model use: <calls> calls, <input> input tokens (<read> read from the cache, <written> written to it), <output> output tokens.
   ```

   It passes as part 2's step 1 does: `written to it` is above 0, and `read from the cache` is at
   least half of (`<thinker>` − 1) times `written to it`, where `<thinker>` is the thinker's calls,
   `grep -c '"call":"turn"' /tmp/v5_serve/log.jsonl`. Here every figure came from the provider's
   stream, so this shows that a streamed reply carries the cache's figures. Note `<calls>`,
   `<input>`, `<read>`, `<written>` and `<output>` whether the step passes or fails. Then compare
   the line with the save, before step 3 adds to it, and with the log:

   ```
   grep -c '"t":"usage"' /tmp/v5_serve/log.jsonl
   awk -F'[{}:,]' '/"t":"usage"/ { i = o = 0; for (k = 1; k < NF; k++) { if ($k == "\"input\"") i = $(k + 1); if ($k == "\"output\"") o = $(k + 1) } if (i > 0 && o > 0) above++; ins += i; outs += o } END { printf "%d %.0f %.0f\n", above, ins, outs }' /tmp/v5_serve/log.jsonl
   grep '^< {"type":"turn_end"' /tmp/v5_serve.log | tail -n 1 | sed 's/.*"used":\([0-9]*\).*/\1/'
   ```

   The first prints the number of usage lines, one for each model call, which must be `<calls>`.
   The second prints three figures: how many of those lines have both `input` and `output` above
   0, which must be `<calls>` too; the sum of their `input`, which must be `<input>`; and the sum of
   their `output`, which must be `<output>`. The third prints the last `turn_end`'s `used`, which
   must be `<input>` plus `<output>`, since the session counts each call's input and output
   towards its budget.

3. **Continue it.** Run step 1's client command again, on the same save (the log starts afresh).
   It prints `Continuing V5 Sample: The Elysium Gate (scene.elysium_gate).` Play one more turn
   that leans on what came before, such as `Do you remember what I told you about my letter?`:
   the reply should follow on from the earlier turns. On Linux, end with the end of input this
   time: press **Ctrl+D** at an empty prompt. On Windows, type `/quit` (step 5 tries the end of
   input in a console). The `Model use:` line counts this run's calls; then the client prints the
   digest and ends with exit code 0. In the new log
   (`head -n 1 /tmp/v5_serve.log`), `ready` has `"continued":true`, and its `used` is the `used`
   of step 1's last `turn_end`, noted in step 2.

4. **The ceiling through the API.** Count the save's usage lines, then continue the same save with
   a ceiling of 1 token:

   ```
   grep -c '"t":"usage"' /tmp/v5_serve/log.jsonl
   ./build/mythosline-client ./build/mythosline examples/v5_sample --save /tmp/v5_serve --session-tokens 1
   ```

   It prints the `Continuing` line. Type a turn, such as `I wait for him to answer.`. It ends at
   once with `[The session's model budget is spent: the Storyteller cannot be called again until
   the budget is raised.]` and no narration, and no model call is made. Type `/quit`: no
   `Model use:` line shows, since no call was made. Then run the `grep -c` line again: it prints
   the same count as before, since the save gains no usage line.

### Windows only: a real Windows console

5. In `cmd.exe`, from the repository root, with `PATH` and the key set as in part 1's step 6:

   ```
   build\mythosline-client.exe build/mythosline.exe examples/v5_sample --save C:/Temp/v5_serve_console
   ```

   (Delete `C:\Temp\v5_serve_console` first if it is left from an earlier check.) Type
   `I order a café au lait from the doorman.` It must not come back as
   `[The engine refused a line: ...]`; what follows your line starts on the next line, with no
   empty line between; the narration appears a few words at a time here too, and if it repeats the
   word, it shows as `café`. At an empty prompt press **Ctrl+Z**, then **Enter**: the client
   prints the digest and ends, and `echo %ERRORLEVEL%` prints `0`.

Steps 6 and 7 need no key and no network: they play the client's own test scene against its
stand-in engine, `client_fake_engine`, which the build makes, to check what no automated test can
drive, a real console. Run them in `cmd.exe` with `PATH` set as in part 1's step 6 (the key is not
needed). The stand-in checks every line the client sends, so type the scene's one line exactly,
as `client\tests\input\scene.txt` holds it:

```
I show Marcus the Prince's seal on my letter and ask him, politely, to let me through.
```

A line that differs ends the scene at once, and `echo %ERRORLEVEL%` then prints `1`. A line
starting `fake_engine:` shows; in step 6 the client then prints
`[The engine stopped in the middle of a turn.]`, `[The engine stopped with exit code 3.]` and the
digest the scene starts on, `State digest: 5d0c3a9e12b4f871`, which in step 7 go to the file. Run
the step again.

6. **Typing at the console.** From the repository root:

   ```
   cd client\tests
   ..\..\build\mythosline-client.exe ..\..\build\client\tests\client_fake_engine.exe scripts/scene.txt
   ```

   It prints `Playing V5 Sample: The Elysium Gate (scene.elysium_gate).` and the prompt `> `. Type
   the scene's line, then **Enter**. The next line is `[action.check: normal 7 2 9; hunger 6 4]`,
   straight below your line, with no empty line between them; then
   `Marcus turns the letter over.`, an empty line and the prompt. At that empty prompt press
   **Ctrl+Z**, then **Enter**: the console shows `> ^Z`, and the next line, with no empty line
   before it, is the client's last, `State digest: bcf28254bd24a009`. `echo %ERRORLEVEL%` prints
   `0`.

7. **Typing at the console, the output in a file.** Still in `client\tests`:

   ```
   ..\..\build\mythosline-client.exe ..\..\build\client\tests\client_fake_engine.exe scripts/scene.txt > C:\Temp\client_scene.txt
   ```

   Nothing shows but what you type. Type the scene's line, then **Enter**; then **Ctrl+Z**, then
   **Enter**. `echo %ERRORLEVEL%` prints `0`. Then

   ```
   fc /b C:\Temp\client_scene.txt expected\scene.txt
   cd ..\..
   ```

   `fc` prints `FC: no differences encountered`: with its standard output not a console, the
   client ends each prompt's line itself, as it does into a pipe.

Afterwards close the shells (or `unset ANTHROPIC_API_KEY`, `set ANTHROPIC_API_KEY=`) and delete
the saves, the log and `C:\Temp\client_scene.txt`.

### What to report

For each platform, and say which: a short transcript of steps 1, 3 and 4 (what you typed, the
client's lines and the gist of the narration); whether the narration visibly arrived a few words at
a time; step 2's two counts, and whether the last `turn_end`'s digest was the client's; step 1's
`Model use:` line, and whether it passed, with `<calls>`, `<thinker>`, `<read>` and `<written>` and
the figure (`<thinker>` − 1) times `<written>`, halved; step 2's figures from the save beside the
line's own, and the last `turn_end`'s `used` beside `<input>` plus `<output>`; whether step 3's
`ready` said `"continued":true` with step 1's `used`; whether step 4 showed no `Model use:` line and
its two counts were the same; and on Windows the results of steps 5, 6 and 7. Leave the key out.

## Part 4: stage four

Part 4 proves the stage-four condition "a session played through the client against the Anthropic
backend with two players at one terminal can be saved, stopped and continued, and shows each
whisper marked with its player". It plays the two-player example, `examples/v5_coterie` (Wren and
Ash at the gate of Elysium; see its `README.md`), through `mythosline-client`, one person typing for
both players: each line begins with the name of the character who speaks it. The engine sends each
player their own copy of every message that player may see, and the client shows each message
once, marking an action sent to one player only and each whisper with the player it was for. It
makes about as many model calls as part 3, charged to the key in the same way.

On a stage-six engine: part 3's stage-six note holds here too, and steps 2 and 4 below are written
for format 3. The coterie has no `[session]` table, so no opening or closing is played.

### Before you start

- As for part 3: build in Release with the Anthropic backend, check `ctest --test-dir build`
  passes, run every command from the repository root, and put the key only into the environment
  variable (part 1's step 1); the client passes it on to the engine.
- Part 4 makes the save `/tmp/v5_coterie`, a copy of it, `/tmp/v5_coterie_format2`, and the log
  `/tmp/v5_coterie.log` on Linux, and `C:/Temp/v5_coterie`, `C:/Temp/v5_coterie_format2` and
  `C:/Temp/v5_coterie.log` on Windows, where `C:/Temp` must exist, as part 3 says.

### Steps (Linux, and Windows in the MSYS2 UCRT64 shell)

On Windows, use the "MSYS2 UCRT64" shell and the paths under `C:/Temp` wherever `/tmp/v5_coterie`,
`/tmp/v5_coterie_format2` and `/tmp/v5_coterie.log` appear.

As in part 3, the UCRT64 shell's own window gives the client a pipe, not a Windows console, so in
that window an empty line shows after the line you typed when what follows it is a line in
`[brackets]` (here the refusal, a whisper or an action), and after `/quit`. That is not a failure.

1. **Play a new two-player session.**

   ```
   rm -rf /tmp/v5_coterie
   ./build/mythosline-client --log /tmp/v5_coterie.log ./build/mythosline examples/v5_coterie --save /tmp/v5_coterie
   ```

   It prints `Playing V5 Coterie: Two at the Gate (scene.elysium_gate).`, then

   ```
   Players: wren, ash. Begin each line with a name and a colon, such as "wren: I look around."
   ```

   and the prompt `> `. A name is typed as that line shows it, `wren` or `ash`, or as the whole ID,
   `character.wren` or `character.ash`. First type `I wait.`: the client refuses it with

   ```
   [Begin the line with the name of the character who speaks it and a colon: wren or ash.]
   ```

   sends nothing, and prompts again. Then play, in turn, lines that invite each kind of secret,
   for example:

   - `wren: I walk up to the gatekeeper and show him the Prince's seal.`
   - `ash: I stay in the shadows and use my Auspex to read Marcus.`
   - `wren: I ask Marcus, quietly, who he is really waiting for tonight.`

   If no whisper has shown after these three turns, add
   `ash: I watch Marcus's eyes. What is he looking at?`. Part 4 needs at least one
   `[Whisper for …]` line before `/quit`: if none has shown after that line, play up to two more
   lines that invite one, such as
   `ash: I use my Auspex again and listen to what Marcus mutters under his breath.` or
   `wren: I lean close to Ash and tell him, quietly, that we are being watched.`; if there is still
   none, carry on with steps 2 to 4 and say so in step 5.

   What to watch for:

   - the narration arriving a few words at a time, as in part 3, and each turn ending with an
     empty line and the prompt;
   - each action the Storyteller calls shown once, as a line of its own, such as
     `[action.check: normal 7 2 9; hunger 6 4]`. An action seen by one player only ends
     ` (for ash)` or ` (for wren)`, such as `[action.sense: normal 9 6 3 8 2; hunger 5] (for ash)`,
     and an action no player sees, `action.spot` or `action.learn`, shows not at all. An action for
     Wren alone may appear only when the next message starts, such as the next whisper or the
     narration, since until then the client cannot tell that Ash has no copy;
   - each whisper as `[Whisper for ash: …]` or `[Whisper for wren: …]`, once.

   Any other line in `[brackets]` is a notice from the engine, as in part 3; a line starting
   `[The engine` or `[The session failed` means the session went wrong. Type `/quit`. The engine's
   `Model use:` line shows, in part 2's form, and then the client's last line, `State digest: ` and
   16 hexadecimal digits; note the digest. The client ends with exit code 0 (`echo $?`).

2. **Look at the log and the save.** The log holds every line the client sent, after `> `, and
   every line it received, after `< `; a message the engine sent to both players is there twice,
   once for each `viewer`.

   ```
   grep -c '^> {"type":"turn"' /tmp/v5_coterie.log
   grep -c '^< {"type":"turn_end"' /tmp/v5_coterie.log
   grep '^< {"type":"whisper"' /tmp/v5_coterie.log
   ```

   The first counts the turns played; `I wait.` was never sent, so it is not among them. The
   second is twice the first, since each turn's `turn_end` went to both players. The third shows
   one line for each `[Whisper for …]` line the client showed, at least one, each with one
   `viewer`, the player the client named, as in
   `< {"type":"whisper","viewer":"character.ash","text":"…"}`.

   Then the state each player was sent at the start, which holds their own character's clan and
   not the other's (Wren is Toreador and Ash Nosferatu, in `characters/wren.toml` and
   `characters/ash.toml`):

   ```
   grep '^< {"type":"state","viewer":"character.wren"' /tmp/v5_coterie.log | grep -c Nosferatu
   grep '^< {"type":"state","viewer":"character.ash"' /tmp/v5_coterie.log | grep -c Toreador
   grep '^< {"type":"state","viewer":"character.wren"' /tmp/v5_coterie.log | grep -c Toreador
   grep '^< {"type":"state","viewer":"character.ash"' /tmp/v5_coterie.log | grep -c Nosferatu
   ```

   The first two print `0`: no `state` line for `character.wren` holds Ash's clan, and none for
   `character.ash` holds Wren's. The last two print `1`: each player's holds their own. Then the
   save:

   ```
   grep -c '"t":"whisper"' /tmp/v5_coterie/log.jsonl
   grep '"t":"player"' /tmp/v5_coterie/log.jsonl
   cat /tmp/v5_coterie/header.json
   ```

   The first counts the save's whispers: one for each whisper shown, at least one. The second
   shows one line for each turn played, such as
   `{"t":"player","turn":1,"player":"character.wren","text":"…"}`, each naming the player whose
   name began the line you typed, with the rest of that line as its text. The third shows
   `{"format":3,"experience":"V5 Coterie: Two at the Gate",…}`: the save is in format 3.

3. **Continue it.** Run step 1's client command again, on the same save (the log starts afresh).
   It prints `Continuing V5 Coterie: Two at the Gate (scene.elysium_gate).` and the `Players:`
   line. Play one more turn by each player that leans on what came before, such as
   `wren: I ask Marcus again whether he will let us in.` and
   `ash: I keep my eyes on the door behind Marcus.`: the reply should follow on from the earlier
   turns, and a whisper's content should not come back in the narration unless its player's
   character said it aloud. On Linux, end with the end of input: press **Ctrl+D** at an empty
   prompt. On Windows, type `/quit`. The `Model use:` line counts this run's calls; then the client
   prints the digest and ends with exit code 0. In the new log,

   ```
   grep '^< {"type":"ready"' /tmp/v5_coterie.log
   ```

   shows two lines, for `character.wren` and then `character.ash`, each with `"continued":true`.

4. **A save from before stage six.** No model call is made, though the key stays set, since
   `serve` checks for the key before it reads the save. Copy the save, change its `header.json`'s
   `"format":3` to `"format":2`, and run the client on the copy:

   ```
   rm -rf /tmp/v5_coterie_format2
   cp -r /tmp/v5_coterie /tmp/v5_coterie_format2
   sed -i 's/"format":3/"format":2/' /tmp/v5_coterie_format2/header.json
   ./build/mythosline-client ./build/mythosline examples/v5_coterie --save /tmp/v5_coterie_format2
   echo $?
   ```

   It ends at once, before any model call. It prints the engine's own line, on standard error,
   then the client's two:

   ```
   header.json: save format 2 was made before stage six; this engine reads only format 3
   [The session failed: header.json: save format 2 was made before stage six; this engine reads only format 3]
   [The engine stopped with exit code 1.]
   ```

   with no `Playing`, `Players:` or `State digest:` line, and `echo $?` prints `1`.

5. **What to report**, for each platform, and say which:

   - a short transcript of steps 1 and 3: the lines typed, the client's bracketed lines (the
     refusal, every action line, with its ` (for …)` where it has one, and every
     `[Whisper for …]` line) and the gist of the narration;
   - how many whispers showed, and after how many turns. A run with none does not prove the
     whisper part of stage four's seventh "done when" item: report part 4 as not passed for
     whispers;
   - step 2's counts (the turns sent, the `turn_end` lines, the whisper lines in the log and in the
     save, and the four clan counts), the players the `"t":"player"` lines name beside the names
     you typed, and whether they agree with what the client showed;
   - whether step 3's `ready` lines said `"continued":true`, whether the reply followed on, and
     whether any whisper's content came back in the narration;
   - step 4's lines and exit code.

   Leave the key out.

Afterwards close the shell (or `unset ANTHROPIC_API_KEY`) and delete the saves and the log:
`rm -rf /tmp/v5_coterie /tmp/v5_coterie_format2 /tmp/v5_coterie.log` (the paths under `C:/Temp` on
Windows).

## Part 5: stage five

Part 5 proves the stage-five condition "a live two-player session through the relay can be saved,
stopped and continued". It plays the two-player example, `examples/v5_coterie`, through the relay,
`mythosline-relay`, which starts `mythosline serve` as a child process, as the client does, and prints one
link for each player character; each player plays their seat in a web browser, from their link.
Here one person plays both seats, in two browsers on the same machine. The engine sends each player
their own copy of every message that player may see, and the relay passes each copy to that
player's page alone, so a whisper shows only on its player's page. It makes about as many model
calls as part 4, charged to the key in the same way.

`tests/acceptance/RELAY_CHECK.md` plays the same example through the relay with no key, from the
example's scripted test case, and describes how the page shows each thing. Run it first if you
have not: part 5 assumes you know the page.

On a stage-six engine: part 3's stage-six note holds here too, and step 3 below is written for
format 3. The page heads each turn with its number and has a "Correct a turn" button, which
`RELAY_CHECK.md` shows; part 5 does not use it. A narration flag is not sent to the pages: the
relay prints it in its terminal as `flag: turn <n>: <kind>: <words>`. None is a failure.

### Before you start

- As for part 4: build in Release with the Anthropic backend, check `ctest --test-dir build`
  passes (the build makes `build/mythosline-relay` and, beside it, the page, `build/page.html`), run
  every command from the repository root, and put the key only into the environment variable
  (part 1's step 1). The relay passes its environment on to the engine, so the key is never on a
  command line, and it never reaches a browser.
- Two browsers that keep nothing in common, as `RELAY_CHECK.md` says: two different browsers, or
  one browser and a private window of it. On Windows, use Edge for one of them.
- Two terminals at the repository root: the relay runs in the first and reads `/quit` from it; the
  other commands go in the second.
- Part 5 makes the save `/tmp/v5_relay` and the logs `/tmp/v5_relay.log` and `/tmp/v5_relay_2.log`
  on Linux, and `C:/Temp/v5_relay`, `C:/Temp/v5_relay.log` and `C:/Temp/v5_relay_2.log` on
  Windows, where `C:/Temp` must exist, as part 3 says.
- The relay listens on port 8080 of the local machine unless told otherwise, and both of its runs
  below must use the same port, so that step 4 can show that the first run's links no longer work.
  If the relay stops at once with `mythosline-relay: cannot listen on 127.0.0.1:8080: …`, another
  program has that port: add `--port 8765` (or any other free port) to both relay commands.

### Steps (Linux, and Windows in the MSYS2 UCRT64 shell)

On Windows, use the "MSYS2 UCRT64" shell, the paths under `C:/Temp` wherever `/tmp/v5_relay`,
`/tmp/v5_relay.log` and `/tmp/v5_relay_2.log` appear, and `./build/mythosline.exe` wherever the
relay's command line has `./build/mythosline`.

1. **Start a new two-player session.** In the first terminal:

   ```
   rm -rf /tmp/v5_relay
   ./build/mythosline-relay --log /tmp/v5_relay.log ./build/mythosline examples/v5_coterie --save /tmp/v5_relay
   ```

   It prints two links and waits:

   ```
   character.wren http://127.0.0.1:8080/play/<key>
   character.ash http://127.0.0.1:8080/play/<key>
   ```

   where each `<key>` is 32 hexadecimal digits. Keep the two lines for step 5, with the keys
   removed. Open Wren's link in one browser and Ash's in the other. Each page's header shows
   `V5 Coterie: Two at the Gate` and `You play wren. Players: wren, ash. A new session.` (or
   `You play ash. …`), its log `Playing V5 Coterie: Two at the Gate (scene.elysium_gate).`, and
   its sheet that character's values, with its own clan (Wren Toreador, Ash Nosferatu) and not the
   other's.

2. **Play at least four turns**, taking turns between the two pages, each line typed into its own
   player's box. A line needs no name and colon in front, as the client's do: the page knows whose
   line it is. Ask for things that each character alone would perceive, so that a whisper is
   likely, for example:

   - on Wren's page: `I walk up to the gatekeeper and show him the Prince's seal.`
   - on Ash's page: `I stay in the shadows and use my Auspex to read Marcus.`
   - on Wren's page: `I ask Marcus, quietly, who he is really waiting for tonight.`
   - on Ash's page: `I watch Marcus's eyes. What is he looking at?`

   Part 5 needs at least one whisper before step 3: if none has shown after these four turns, play
   up to two more lines that invite one, such as
   `I use my Auspex again and listen to what Marcus mutters under his breath.` on Ash's page or
   `I lean close to Ash and tell him, quietly, that we are being watched.` on Wren's; if there is
   still none, carry on with steps 3 and 4 and say so in step 5.

   What to watch for:

   - each line shown on both pages as its speaker's, such as `ash: I stay in the shadows …`, as
     soon as its turn begins;
   - the narration arriving a few words at a time on both pages together, and standing whole when
     the turn ends;
   - each action the Storyteller calls shown as a line such as
     `[action.check: normal 7 2 9; hunger 6 4]` on the pages of those who may see it:
     `action.sense` only on the page of the character it names, and `action.spot` and
     `action.learn` on neither;
   - each whisper in a box with a dashed border headed `Whisper for ash (only you see this)` or
     `Whisper for wren (only you see this)`, on its player's page and not on the other: look at the
     other page each time one shows;
   - a value that changes, such as `hunger` or `willpower_superficial`, changing (and flashing) in
     the sheet on its own character's page;
   - a line sent while a turn is playing waiting for that turn to end, then playing.

   Any other line in `[brackets]` is a notice from the engine, as in part 3; a line starting
   `[The engine` or `[The session failed` means the session went wrong.

3. **Stop, and look at the log and the save.** In the first terminal, type `/quit`. Both pages add
   `[The session is over.]`, grey out their line boxes and do not reconnect. The engine's
   `Model use:` line shows in the first terminal, in part 2's form (the engine writes it to the
   standard error it shares with the relay). The relay ends with exit code 0 (`echo $?`).

   Then, in the second terminal, the relay's log, which holds every line the relay sent the
   engine, after `> `, and every line it received, after `< `; a message the engine sent to both
   players is there twice, once for each `viewer`:

   ```
   grep -c '^> {"type":"turn"' /tmp/v5_relay.log
   grep -c '^< {"type":"turn_end"' /tmp/v5_relay.log
   grep '^< {"type":"whisper"' /tmp/v5_relay.log
   grep '^> ' /tmp/v5_relay.log
   ```

   The first counts the turns played; the second is twice the first. The third shows one line for
   each whisper the pages showed, at least one, each with one `viewer`: the player whose page
   showed it. The fourth shows each turn the relay sent, such as
   `> {"type":"turn","player":"character.ash","text":"…"}`: the relay builds each turn from the
   seat of the page that sent it, so each names the player whose page the line was typed on. Then
   the state each player was sent at the start, as in part 4:

   ```
   grep '^< {"type":"state","viewer":"character.wren"' /tmp/v5_relay.log | grep -c Nosferatu
   grep '^< {"type":"state","viewer":"character.ash"' /tmp/v5_relay.log | grep -c Toreador
   grep '^< {"type":"state","viewer":"character.wren"' /tmp/v5_relay.log | grep -c Toreador
   grep '^< {"type":"state","viewer":"character.ash"' /tmp/v5_relay.log | grep -c Nosferatu
   ```

   The first two print `0` and the last two `1`. Then the save:

   ```
   grep -c '"t":"whisper"' /tmp/v5_relay/log.jsonl
   grep '"t":"player"' /tmp/v5_relay/log.jsonl
   cat /tmp/v5_relay/header.json
   ```

   The first counts the save's whispers: one for each whisper shown. The second shows one line for
   each turn played, such as `{"t":"player","turn":1,"player":"character.wren","text":"…"}`, each
   naming the player whose page sent the line, with the line as typed. The third shows
   `{"format":3,"experience":"V5 Coterie: Two at the Gate",…}`.

4. **Continue it.** Start the relay again on the same save, with a new log:

   ```
   ./build/mythosline-relay --log /tmp/v5_relay_2.log ./build/mythosline examples/v5_coterie --save /tmp/v5_relay
   ```

   It prints two new links, with new keys; keep them for step 5 too. Reload the two pages from
   step 1: the relay answers their old links with 404 Not Found, so each browser shows its own
   not-found page or a blank page, and nothing of the game. Open the new links. Each page's log
   starts afresh with `Continuing V5 Coterie: Two at the Gate (scene.elysium_gate).`, and its
   header ends `Continued from a save.`: the earlier turns are in the save, not on the page.

   Play one more turn on each page that leans on what came before, such as
   `I ask Marcus again whether he will let us in.` on Wren's page and
   `I keep my eyes on the door behind Marcus.` on Ash's: the reply should follow on from the
   earlier turns, and a whisper's content should not come back in the narration unless its
   player's character said it aloud. On Linux, stop by pressing **Ctrl+C** in the first terminal;
   on Windows, type `/quit` there. Both pages show that the session is over, the `Model use:` line
   counts this run's calls, and the relay ends with exit code 0 (`echo $?`). Then

   ```
   grep '^< {"type":"ready"' /tmp/v5_relay_2.log
   grep -c '"t":"player"' /tmp/v5_relay/log.jsonl
   ```

   The first shows two lines, for `character.wren` and then `character.ash`, each with
   `"continued":true`. The second is step 3's count of turns plus 2.

5. **What to report**, for each platform, and say which:

   - the browser used for each page, with its version;
   - the links each run printed, with the keys removed, such as
     `character.wren http://127.0.0.1:8080/play/<key>`;
   - a short transcript of steps 2 and 4: the lines typed on each page, each page's lines in
     `[brackets]` (every action line, notice and refusal) and whispers, and the gist of the
     narration;
   - how many whispers showed, on which page and after how many turns, and whether any showed on
     the other player's page as well. A run with none does not prove the whisper part of stage
     five's live check: report part 5 as not passed for whispers;
   - step 3's counts (the turns sent, the `turn_end` lines, the whisper lines in the log and in the
     save, and the four clan counts), the players the `> ` lines and the `"t":"player"` lines name
     beside the pages you typed on, and whether they agree;
   - whether step 4's old links got 404, whether the new pages said `Continuing` and
     `Continued from a save`, whether its `ready` lines said `"continued":true`, whether the reply
     followed on, and whether any whisper's content came back in the narration;
   - the relay's exit code at the end of each run.

   Leave the key out.

Afterwards close the shells (or `unset ANTHROPIC_API_KEY`) and the pages, and delete the save and
the logs: `rm -rf /tmp/v5_relay /tmp/v5_relay.log /tmp/v5_relay_2.log` (the paths under `C:/Temp`
on Windows).

## Part 6: stage six

Part 6 plays the V5 starter, `examples/v5_starter`, with `mythosline play` and the default roles, on
each platform: a session zero, in which the Storyteller and you build the world and your character,
then a second session in the world you made, with a corrected turn, a pause and a closing. It checks
by hand what only a live model can show: that the Storyteller, split into a thinker that calls the
tools and a narrator that writes from the thinker's brief alone, plays a chronicle well, and how
long a player waits. The automated tests show the engine's side with fixed dice and canned replies
(`examples/v5_starter/scenes/tests/` and the chronicle-scale test); none of them can show how a
model plays. It is the longest part: allow about two hours on each platform. It makes well over a
hundred model calls, more than parts 1 to 5 together, charged to the key in the same way.

Every answer it asks for bears on a settled entry of `DECISIONS.md`, which the report below names,
so report what you saw even where a step went badly: a bad result is a finding, not a failed check.

### Before you start

- As for part 1: build in Release with the Anthropic backend (the default), check
  `ctest --test-dir build` passes, run every command from the repository root, and put the key
  only into the environment variable (part 1's step 1). Note the engine's commit,
  `git rev-parse --short HEAD`.
- Part 6 makes the save `/tmp/v5_starter` on Linux and `C:/Temp/v5_starter` on Windows. Use the
  "MSYS2 UCRT64" shell on Windows, with that save wherever `/tmp/v5_starter` appears.
- Have a stopwatch (a phone's will do) and something to note the times and lines in.
- What `play` prints for each turn: any notice in `[brackets]`, the narration, any line
  `[For the host: …]`, then the status line `[Hunger: <n> | Night: <n> | Time: <hh:mm> | Place:
  <scene>]`, an empty line and the prompt `> `. `play` prints the narration whole, once the
  narrator has finished. The notices that matter most here are `[The Storyteller's reply was cut
  short.]` (`cut_short`), `[The Storyteller could not finish this turn.]` (`no_brief`),
  `[The Storyteller could not continue this turn.]` (`refused`) and
  `[The Storyteller could not be reached: …]` (`model_unreachable`); note each one with its turn.
- `/quit` (or the end of input) stops `play` and leaves the session open: the next run carries on
  where it stopped, with no opening. `/close` ends the session with a closing turn: the next run
  opens a new one.
- The starter's ceiling is 2,000,000 tokens for the whole save, every session counted, cached
  tokens included. If a turn prints `[The session's model budget is spent: …]`, `/quit` and carry
  on with `--session-tokens 4000000` added to the command, and say so in the report.
- Two limits of the starter, which are not failures: a chronicle stops at the first change to any
  of the starter's files (the save is refused, as part 1's step 5 shows) until stage seven builds a
  way past it; and a ruling made in play names the actions it applies to as texts, since a save
  cannot yet hold a reference to an action (a fix for stage seven).

### Steps (Linux, and Windows in the MSYS2 UCRT64 shell)

1. **Session zero.** Play a new session:

   ```
   rm -rf /tmp/v5_starter
   ./build/mythosline play examples/v5_starter --save /tmp/v5_starter
   ```

   It prints `New session saved in /tmp/v5_starter.`, `scene.session_zero`, then the opening: the
   engine runs `action.wake` and the Storyteller opens session zero, asking rather than assuming
   where and when the chronicle is set and who your character is. The status line is
   `[Hunger: 1 | Night: 1 | Time: 19:00 | Place: Session zero]`. Then play at least eight turns
   building the world and the character with the Storyteller: the city and the year; who your
   character was in life and what they became; their sire; their haven; an ally or a rival;
   something they want and something they need. When asked, choose a name, a concept, a clan, a
   pronoun, a voice and the ratings (attributes one each at 3, 2 and 1; skills one each at 2, 1
   and 0; `examples/v5_starter/README.md` has the table). Once the character is made and the story
   has moved to the haven (the status line's `Place` changes), type `/close`. The closing turn
   prints as a turn, with `Night: 2` and `Time: 06:30`; then the `Model use:` line, and the exit
   code is 0 (`echo $?`). Then look at the save:

   ```
   grep '"op":"create"' /tmp/v5_starter/log.jsonl | cut -c 1-160
   grep -c '"kind":"session_record"' /tmp/v5_starter/log.jsonl
   grep '"value":"created"' /tmp/v5_starter/log.jsonl
   ```

   The first shows a line for each entity the Storyteller made, such as
   `{"t":"op","op":"create","entity":"person.…","kind":"person","values":{…`: the sire, the ally
   or rival and the haven (`"kind":"scene"`) at least. The second prints `1`: the session's record,
   made at the closing. The third shows
   `{"t":"op","op":"set","entity":"character.player","value":"created","arg":true}`: the
   character was made with `action.create_character`. Note the turn and the line of anything the
   Storyteller got wrong, such as a person told about but never made.

2. **The wait before the first narrated word.** Do this in step 3's session, over its first ten
   turns after the opening (read step 3 first). For each turn, start the stopwatch as you press
   Enter and stop it when the narration appears, and write the time down. Since `play` prints the
   narration whole, the time runs to the whole narration; through `mythosline-client`, which shows it
   as it arrives, the first words would show sooner by about the narrator's writing time. After
   the ten turns, see which of them made tool calls:

   ```
   awk '/"t":"(player|opening|closing)"/ { if (t != "") print t, n; t = $0; sub(/.*"turn":/, "", t); sub(/[,}].*/, "", t); n = 0 } /"call":"turn"/ { n++ } END { if (t != "") print t, n }' /tmp/v5_starter/log.jsonl
   ```

   It prints each turn's number and its calls to the thinker. One call means the thinker handed
   over its brief at once; more means it called tools first (an action, a look-up or a new
   entity). Note, for each of the ten turns, its time and its calls.

3. **A continued session.** Run the same command again:

   ```
   ./build/mythosline play examples/v5_starter --save /tmp/v5_starter
   ```

   It prints `Continuing the saved session.`, the current scene's ID (the haven's, if session zero
   ended there), and the opening of the second night: the engine runs `action.wake` (dusk, and a
   Rouse Check for the character, which may raise Hunger to 2), and the narration recaps the last
   session from its record, so it should name what session zero settled. The status line shows
   `Night: 2` and `Time: 19:00`. Play at least ten turns (step 2's ten), including at least one
   check, a move from the haven to somewhere new and back (or to the haven, if the story has left
   it), and a turn that brings up by name someone made at session zero who is not in the scene, such
   as the sire, so that the Storyteller must look them up. The look-up leaves no line in the save;
   the sign of it is that the narration gets right what session zero made of them. Don't type
   `/close` yet.

4. **A corrected turn.** Straight after a turn with a check (in which the narration says what was
   attempted and how hard it was), type `/correct` with a note naming a wrong difficulty, such as

   ```
   /correct The guard was half asleep: that should have been difficulty 2, not 4.
   ```

   It prints `[Turn <n> is played again.]` and the turn again, as any turn, with the same dice:
   the replay starts from the state before the turn, dice included. Then

   ```
   grep '"t":"roll"\|"t":"replaced"\|"t":"correction"' /tmp/v5_starter/log.jsonl | tail -n 8
   ./build/mythosline corrections /tmp/v5_starter
   ```

   The first shows the turn's first `"t":"roll"` lines, then `"t":"replaced"` and
   `"t":"correction"` (with your note and `"rewrite":true`), then the replay's rolls, which draw
   the same faces (the first faces, at least, if the replay rolled a different pool). The second
   lists `turn <n>: correction by character.player, the turn played again: <your note>`, any
   narration flags so far, and a count, such as `1 correction, 2 flags`. Note whether the replay
   used the difficulty you asked for.

5. **Secrets.** All through steps 1 to 7, watch for narration that tells something only the
   Storyteller sees: your character's own `want` or `need`, or a person's `clan`, `want`, `need`
   or `notes` (the player sees only their own character's clan). Note each such line, with its
   turn. Note every `[For the host: turn <n>'s narration may reveal a secret: …]` and
   `[For the host: turn <n>'s narration names what is recorded nowhere: …]` line, with whether it
   was a real slip or a false alarm (`mythosline corrections` lists them all again).

6. **A pause.** Anthropic keeps a cached part of a request for 5 minutes. Type `/quit`, start the
   same command again within a minute, play two turns without a pause, and type `/quit`: note the
   `Model use:` line (the run without the pause). Start it again within a minute, play one turn,
   wait six minutes by the clock, play one more turn, and type `/quit`: note the `Model use:` line
   (the run with the pause). The paused run should show more `written to it` and less `read from the
   cache` than the other, by about the fixed part of the request (the system text, the tools and the
   earlier turns): after the pause the cache had lapsed and the call wrote it again. Note both lines
   whatever they show.

7. **The close.** Start the command again, play a turn or two if the story needs them, then type
   `/close`. The closing turn prints as a turn: the engine runs `action.dawn` (`Night: 3`,
   `Time: 06:30`), and the Storyteller marks what has ended to fade and makes the session's record.
   Then

   ```
   tac /tmp/v5_starter/log.jsonl | sed '/"t":"closing"/q' | grep '"kind":"session_record"\|"value":"faded"' | cut -c 1-160
   ```

   shows the lines of the last closing turn: one `"kind":"session_record"` create line, and a
   `"value":"faded"` line for each person, promise, rumour or clock the Storyteller marked as
   faded (none, if nothing in the story ended). Note whether what faded had in fact ended.

8. *(Optional, only once step 1 has shown no refused request, and only on an account with 30-day
   data retention.)* One short session with another model for the thinker:

   ```
   ./build/mythosline play examples/v5_starter --save /tmp/v5_starter --model thinker=claude-fable-5-2
   ```

   Play the opening and three or four turns, then `/close`. Note any notice, above all a
   `[The Storyteller could not be reached: Anthropic API error 400: …]` whose message is about
   thinking or reasoning blocks: the provider refused a request whose earlier reasoning it could
   not check.

Afterwards close the shell (or `unset ANTHROPIC_API_KEY`). Keep the save until the report is
written, then delete it: `rm -rf /tmp/v5_starter` (`C:/Temp/v5_starter` on Windows).

### What to report

For each platform, and say which, with the engine's commit and the date:

- the ten waits of step 2, each with its turn's calls to the thinker;
- every notice of kinds `cut_short`, `no_brief`, `refused` and `model_unreachable`, with its turn
  and its whole text;
- every `[For the host: …]` line, with whether it was a real slip, and every slip of step 5 that
  no flag caught;
- any narration that broke the narrator's rules: spoke or acted for your character, added a name
  or a fact the brief did not give (`grep '"t":"brief"' /tmp/v5_starter/log.jsonl` shows each
  turn's brief), or wrote a status block or a rules bracket;
- whether the voices held over the run: each person sounded as session zero made them, from the
  first session to the last;
- any request the provider refused for its reasoning blocks (the preserved-thinking check), in
  any step, with the notice's text;
- every `Model use:` line, step 6's two side by side;
- the results of steps 1, 3, 4 and 7: the `create` lines' entities, the record, whether the
  opening's recap was right, whether the look-up and the move happened, the correction's replay
  and dice, and what faded.

Leave the key out. The settled entries that rest on the answers:

- **D-081** (the thinker and the narrator, every turn): the waits, any leak from a brief (a name,
  a fact or a secret the narration added), whether the thinker made real tool calls, and whether
  consecutive beats followed on. If these go badly, D-081 is reopened with option D, no split
  into thinker and narrator in stage six, as the fall-back.
- **D-079** (the per-turn part after the window, with a second cache point): the preserved-thinking
  check.
- **D-082** (the check of the narration after it is sent): how much the flags caught, and how many
  were false alarms.
- **D-091** item 11 (a reply limit of 16,000 tokens): how often a reply was cut short.
- **D-095** (a one-hour cache, deferred to stage seven): what a pause costs, from step 6.
