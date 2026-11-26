# Live checks (by hand)

The automated acceptance tests (`ctest -L acceptance`) never reach the network. These checks are
the ones that do: a person with an Anthropic API key plays the sample experience, with
`engine play` in parts 1 and 2 and through `engine-client` in part 3, on each platform. Part 1 is
stage one's check, of saving, stopping and continuing a session; part 2 is stage two's, of
caching, the ceiling on tokens and folding; part 3 is stage three's, of playing through the client
and the front-end API.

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
   ./build/engine play examples/v5_sample --save /tmp/v5_save
   ```

   It prints `New session saved in /tmp/v5_save.`, then `scene.elysium_gate`, then the prompt `> `.
   Play two or three turns that call for a check, for example:

   - `I show the gatekeeper the Prince's seal on my letter and ask him to let me through.`
   - `I glance back down the alley to see whether anyone followed me.`
   - `I tell him the letter came from the Café Lune and cannot wait.` (non-ASCII: `é`)

   Each reply is the Storyteller's narration, then a blank line; a line in `[brackets]` is a
   notice from the engine. Then type `/quit`. The program ends with exit code 0 (`echo $?`).

3. **Look at the save.** `/tmp/v5_save` holds three files:

   - `header.json`: the experience's name (`V5 Sample: The Elysium Gate`), its `content_hash`
     and the `start_scene`, `scene.elysium_gate`.
   - `snapshot.json`: the whole state after the last turn, one value per line, and the dice
     state. `character.marcus`'s `attitude` is whatever the Storyteller last set (0 if it never
     did).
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
   ./build/engine play examples/v5_sample --save /tmp/v5_save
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
   build\engine.exe play examples/v5_sample --save C:/Temp/v5_console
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
   ./build/engine play examples/v5_sample --save /tmp/v5_cache
   ```

   Play three turns that each call for a check, for example:

   - `I show the gatekeeper the Prince's seal on my letter and ask him to let me through.`
   - `I glance back down the alley to see whether anyone followed me.`
   - `I watch his face while he looks at the seal, to see whether he believes me.`

   Then type `/quit`. The last line printed is the line of model use:

   ```
   Model use: <calls> calls, <input> input tokens (<read> read from the cache, <written> written to it), <output> output tokens.
   ```

   It passes if `written to it` is above 0 and `read from the cache` is at least (`<calls>` − 1)
   times `written to it`. The first call writes the cached part of the request (the system text
   and the tools, which are the same in every call of a session), and every later call reads all
   of it, so with caching working from the second call onwards the tokens read are (`<calls>` − 1)
   times the tokens written. A later call that missed the cache would write the part again, which
   raises `written to it` and lowers `read from the cache`, and the step fails. For example, 6 calls
   that wrote 3400 tokens pass only if at least 17000 were read. Note `<calls>`, `<read>` and
   `<written>` whether the step passes or fails. `<input>` is the whole prompt over the run, cached
   tokens included. Then compare the line with the save:

   ```
   grep -c '"t":"usage"' /tmp/v5_cache/log.jsonl
   awk -F'"input":' '/"t":"usage"/ { split($2, n, ","); sum += n[1] } END { print sum }' /tmp/v5_cache/log.jsonl
   ```

   The first prints the number of usage lines, one per model call, which must be `<calls>`; the
   second adds up their `input` figures, which must come to `<input>`.

2. **The ceiling.** Continue the same save with a ceiling of 1 token:

   ```
   ./build/engine play examples/v5_sample --save /tmp/v5_cache --session-tokens 1
   ```

   It prints `Continuing the saved session.`, then `scene.elysium_gate` and the prompt. Type a
   turn, such as `I wait for him to answer.`. It ends at once with

   ```
   [The session's model budget is spent: the Storyteller cannot be called again until the budget is raised.]
   ```

   Type `/quit`: no `Model use:` line is printed, since no call was made. Then continue again
   without the option, under the experience's own ceiling of 2000000 tokens:

   ```
   ./build/engine play examples/v5_sample --save /tmp/v5_cache
   ```

   Play one turn: it plays normally. Type `/quit`; the `Model use:` line counts this run's calls.

3. **A live fold.** Play a new session with the smallest context budget allowed:

   ```
   rm -rf /tmp/v5_fold
   ./build/engine play examples/v5_sample --save /tmp/v5_fold --context-tokens 1000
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
If it is above 0 but less than (`<calls>` − 1) times `written to it`, a call after the first
missed the cache, most often after a pause of more than 5 minutes between turns: play the step
again in a new save, without pauses, before reporting it.

Afterwards close the shell (or `unset ANTHROPIC_API_KEY`) and delete the save directories.

### What to report

For each platform, and say which: the `Model use:` line of step 1, of step 2's last run and of
step 3; whether step 1 passed, with its `<calls>`, `<read>` and `<written>` and the figure
(`<calls>` − 1) times `<written>`; the two figures from step 1's `grep` and `awk` beside the line's
own; whether step 2's first turn printed the notice and no `Model use:` line; and the gist of the
last summary in step 3. Leave the key out.

## Part 3: stage three

Part 3 proves the stage-three condition "a session played through the client against the
Anthropic backend shows its narration as it arrives, and can be saved, stopped and continued
through the API". It plays the sample through `engine-client`, which starts `engine serve` as a
child process and talks to it in the API's messages; the narration comes from the provider's
stream, a few words at a time. It makes about as many model calls as part 1, charged to the key in
the same way.

### Before you start

- As for part 1: build in Release with the Anthropic backend, check `ctest --test-dir build`
  passes (the build makes `build/engine-client` too), run every command from the repository root,
  and put the key only into the environment variable (part 1's step 1). The client passes its
  environment on to the engine, so the key is never on a command line.
- Part 3 makes the save `/tmp/v5_serve` and the log `/tmp/v5_serve.log` on Linux, and
  `C:/Temp/v5_serve` and `C:/Temp/v5_serve.log` on Windows. On Windows `C:/Temp` must exist: the
  client opens its log before it starts the engine, and in a directory that does not exist it
  stops at once with `engine-client: cannot write 'C:/Temp/v5_serve.log': No such file or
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
   ./build/engine-client --log /tmp/v5_serve.log ./build/engine examples/v5_sample --save /tmp/v5_serve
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
   least (`<calls>` − 1) times `written to it`. Here every figure came from the provider's stream,
   so this shows that a streamed reply carries the cache's figures. Note `<calls>`, `<input>`,
   `<read>`, `<written>` and `<output>` whether the step passes or fails. Then compare the line
   with the save, before step 3 adds to it, and with the log:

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
   ./build/engine-client ./build/engine examples/v5_sample --save /tmp/v5_serve --session-tokens 1
   ```

   It prints the `Continuing` line. Type a turn, such as `I wait for him to answer.`. It ends at
   once with `[The session's model budget is spent: the Storyteller cannot be called again until
   the budget is raised.]` and no narration, and no model call is made. Type `/quit`: no
   `Model use:` line shows, since no call was made. Then run the `grep -c` line again: it prints
   the same count as before, since the save gains no usage line.

### Windows only: a real Windows console

5. In `cmd.exe`, from the repository root, with `PATH` and the key set as in part 1's step 6:

   ```
   build\engine-client.exe build/engine.exe examples/v5_sample --save C:/Temp/v5_serve_console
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
   ..\..\build\engine-client.exe ..\..\build\client\tests\client_fake_engine.exe scripts/scene.txt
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
   ..\..\build\engine-client.exe ..\..\build\client\tests\client_fake_engine.exe scripts/scene.txt > C:\Temp\client_scene.txt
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
client's lines and the gist of the narration); whether the narration visibly arrived a few words
at a time; step 2's two counts, and whether the last `turn_end`'s digest was the client's; step
1's `Model use:` line, and whether it passed, with `<calls>`, `<read>` and `<written>` and the
figure (`<calls>` − 1) times `<written>`; step 2's figures from the save beside the line's own,
and the last `turn_end`'s `used` beside `<input>` plus `<output>`; whether step 3's `ready` said
`"continued":true` with step 1's `used`; whether step 4 showed no `Model use:` line and its two
counts were the same; and on Windows the results of steps 5, 6 and 7. Leave the key out.
