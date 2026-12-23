# Live checks (by hand)

The automated tests never reach a real model. These checks do: a person with an Anthropic API key plays
the three examples, and looks for what only a real model can show. They cost money, which Anthropic charges
to the key. `RELEASE_CHECK.md`, beside this file, says which of them a release needs, and in what order.

They are made on a **release's own archive**, unpacked, and not on a build. They are played once, on Windows;
the same commands work on Linux, for whoever wants them.

| Part | What it plays, and what it shows | Turns | Model calls | Cost, US dollars | Time |
|---|---|---|---|---|---|
| 1 | the one-player sample in `play`: saving, stopping, continuing, and text outside ASCII | 5 | 15 to 20 | 0.30 to 0.45 | 20 min |
| 2 | the same: the provider's cache, the ceiling on tokens, and the summary of old turns | 9 | 29 to 38 | 0.60 to 0.80 | 25 min |
| 3 | the same through the text client: narration that arrives as it is written | 5 | 15 to 20 | 0.30 to 0.45 | 25 min |
| 4 | the two-player example through the text client: whispers, and who sees what | 5 to 8 | 15 to 32 | 0.30 to 0.70 | 20 min |
| 5 | the same through the relay, in two browsers | 6 to 8 | 18 to 32 | 0.40 to 0.70 | 30 min |
| | **Parts 1 to 5 together** | **30 to 35** | **92 to 142** | **about 2.50 (1.90 to 3.00)** | **2 h** |
| 6, steps 1 to 7 | the V5 starter from a session zero. Passed in December 2026, before the first release; kept for later ones | about 35 | about 130 | about 3.50 | 2 h |
| 7 | a chronicle from an earlier version, carried over and played on | 10, one of them twice, and a closing | 45 to 55 | about 1.50 (1.25 to 1.80) | 1 h |
| 6, step 8 | a short session with Claude Fable 5.2 as the thinker | 4, an opening and a closing | 22 to 28 | about 1.40 (1.10 to 1.90) | 25 min |

"How the costs were worked out", at the end, has the working. They are estimates, not promises: what the
model writes decides the cost, and a step played again costs again. For parts 1 to 5, part 7 and step 8 of
part 6, about 5.40 dollars in all, have 10 dollars of credit on the account, so that nothing stops part-way.

## Setting up, for every part

1. **The archive.** Unpack the release's archive for your system, as `README.md` says under "Installing a
   release".

2. **The shell.** On Windows, use the "MSYS2 UCRT64" shell, whose `grep`, `awk` and `sed` the steps need. The
   programs are the archive's own, and need nothing of MSYS2's. On Linux, use bash.

3. **Three variables.** `BIN` is the archive's `bin`, `EXAMPLES` its examples, and `WORK` a directory for the
   saves and logs. Every command below uses them, so set them in each shell you open. On Windows, with the
   version you unpacked, where `README.md` puts it (`cygpath` writes your Windows directory with `/`):

   ```
   ARCHIVE=$(cygpath -m "$USERPROFILE")/Mythosline/mythosline-0.7.0-rc1-windows-x86_64
   BIN=$ARCHIVE/bin
   EXAMPLES=$ARCHIVE/share/mythosline/examples
   WORK=C:/Temp
   mkdir -p "$WORK"
   ```

   On Linux:

   ```
   ARCHIVE=$HOME/mythosline-0.7.0-rc1-linux-x86_64
   BIN=$ARCHIVE/bin
   EXAMPLES=$ARCHIVE/share/mythosline/examples
   WORK=/tmp
   ```

   Then `"$BIN/mythosline" --version` prints the version in the archive's name, such as
   `mythosline 0.7.0-rc1 (protocol 3, save format 4)`. Note it for the report.

4. **The key** goes only into the shell's environment, never on a command line, into a file, or into a
   report. This waits for you to paste it, shows nothing, and leaves it out of the shell's history:

   ```
   read -rs ANTHROPIC_API_KEY && export ANTHROPIC_API_KEY
   ```

   Paste the key and press Enter. Then ask whether it is accepted, which costs nothing:

   ```
   "$BIN/mythosline" check-key
   ```

   It must print `accepted`. `refused: …` gives the provider's reason, and
   `refused: ANTHROPIC_API_KEY is not set` means that the key did not reach the environment;
   `unreachable: …` means that the provider could not be asked. Go no further until it is accepted.

5. **When you stop**, at the end of any part, take the key out again: `unset ANTHROPIC_API_KEY`, and close the
   shell.

### What the programs print

- A line in `[brackets]` is the program's, not the Storyteller's. An action that every player may see shows
  as it is made, with its dice, such as `[action.check: normal 7 2 9; hunger 6 4]`; one that rolls no dice
  shows its name alone in the client and on the relay's page, and not at all in `play`. An action that no
  player may see, such as `action.spot`, shows nowhere.
- `[The Storyteller could not be reached: …]` gives the provider's reason. The line after it says that the
  turn was put back: everything it did is undone, and `/retry` plays it again with the same dice. Try that
  once, and note both lines whatever happens.
- `[The Storyteller's reply was cut short.]`, `[The Storyteller could not finish this turn.]` and
  `[The Storyteller could not continue this turn.]` are notices of a turn that went wrong. The turn stands. Note
  each one with its turn.
- `[For the host: turn <n>'s narration may reveal a secret: …]` and
  `[For the host: turn <n>'s narration names what is recorded nowhere: …]` are the engine's check of the
  narration. Note each with whether it was right. They are not failures.
- The run's last lines hold its model use, if it called the model:

  ```
  Model use: <calls> calls, <input> input tokens (<read> read from the cache, <written> written to it), <output> output tokens.
  ```

- `/quit`, or the end of input, stops the program and leaves the session open. A program that ended well has
  the exit code 0: `echo $?`.
- The two small examples, which parts 1 to 5 play, have no openings and closings: there `/close` only prints
  `[The session is closed.]` and stops, as `/quit` does.
- If the client or the relay says that it cannot start the engine, write `"$BIN/mythosline.exe"` for the
  engine in its command, and report that you had to.

## Part 1: saving, stopping and continuing

Part 1 plays the sample, stops, and continues the session. It proves the stage-one condition "a session played
with `play` against the Anthropic backend can be saved, the program stopped, and the session loaded and
continued". On Windows it also tries what no automated test can: text outside ASCII typed into a real Windows
console, and Ctrl+Z as the end of input.

### Before you start: the account

- **Credit.** The account that the key belongs to must have credit on it. It is bought in the
  [Claude Console](https://platform.claude.com/), and is not part of a Claude subscription. Without it the
  first turn is put back, with a reason about the credit.
- **Anthropic must be allowed to keep requests for 30 days.** Claude Opus 5.6, which these checks play on, and
  Claude Fable 5.2 are only offered on that condition. An account on Anthropic's standard terms already meets
  it; one that has arranged for less, such as zero data retention, does not. This is from
  [Anthropic's page on data retention](https://platform.claude.com/docs/en/manage-claude/api-and-data-retention),
  read on 23 December 2026, which also says where the setting is: in the Console, on the page "Data
  retention", as "Standard data retention" for the workspace that the key belongs to.
- **What a refusal over it looks like.** By that page, the provider answers with an error 400, so `play` would
  print

  ```
  [The Storyteller could not be reached: Anthropic API error 400: In order to access this model, your organization or workspace must have data retention enabled.]
  [That turn was put back. Type /retry to play it again, or type another line.]
  ```

  `check-key` asks only about the key and whether it may use the models, so it may say `accepted` even then:
  the first turn is the proof. Change the setting, and type `/retry`. Or play on Claude Opus 5.5, which does
  not ask for it and costs the same: add `--model claude-opus-5-5` to the end of the command, and say so in the
  report. A release is checked on the default, Claude Opus 5.6.

### Steps

1. **Set the key**, as "Setting up" says. `check-key` prints `accepted`.

2. **Play a new session.**

   ```
   rm -rf "$WORK/v5_save"
   "$BIN/mythosline" play "$EXAMPLES/v5_sample" --save "$WORK/v5_save"
   ```

   (A save directory that exists and holds anything but a save is refused, so each part clears its own first.)
   It prints `New session saved in <the directory>.`, then `scene.elysium_gate`, then the prompt `> `. Play three
   turns that call for a check:

   - `I show the gatekeeper the Prince's seal on my letter and ask him to let me through.`
   - `I glance back down the alley to see whether anyone followed me.`
   - `I tell him the letter came from the Café Lune and cannot wait.` (`é` is outside ASCII)

   Each check shows its dice as it is made, then comes the Storyteller's narration and a blank line. Then type
   `/quit`. A `Model use:` line shows, and `echo $?` prints `0`.

3. **Look at the save.** `ls "$WORK/v5_save"` shows six files:

   - `header.json`: `"format":4`, the experience's name (`V5 Sample: The Elysium Gate`), its `content_hash`
     and the `start_scene`, `scene.elysium_gate`.
   - `snapshot.json`: the whole state after the last turn, one value per line, and the state of the dice.
     `character.marcus`'s `attitude` is whatever the Storyteller last set (0 if it never did).
   - `snapshot_before.json`: the state before the last turn, from which a correction plays it again.
   - `snapshot_start.json`: the state the experience's files gave at the start, which `carry` compares with.
   - `log.jsonl`: one JSON object per line, in order. Each turn has a `"t":"player"` line (what you typed), a
     `"t":"usage"` line for each call to the model, a `"t":"brief"` line (what the thinker handed the narrator)
     and a `"t":"narration"` line. An action adds a `"t":"action"` line, with a `"t":"roll"` line for each kind of
     dice (`normal`, then `hunger`), and each change to the state a `"t":"op"` line.
   - `lock`: held by the program that is playing the save, so that no second one can open it. It stays when
     the program ends, and holds nothing.

   Check that the line outside ASCII arrived as UTF-8:

   ```
   grep -c 'Café' "$WORK/v5_save/log.jsonl"
   LC_ALL=C grep -o 'Caf..' "$WORK/v5_save/log.jsonl" | od -An -tx1
   ```

   The first counts the lines that hold it: your own, the brief that repeats your line, and any narration that
   says the word. The second shows its bytes, `43 61 66 c3 a9 0a` for each time it is written: `c3 a9` is `é` in
   UTF-8, and `0a` ends grep's line.

4. **Continue it.** Run the command again, without the `rm`:

   ```
   "$BIN/mythosline" play "$EXAMPLES/v5_sample" --save "$WORK/v5_save"
   ```

   It prints `Continuing the saved session.`, then `scene.elysium_gate` and the prompt. Play one more turn that
   leans on what came before: `Do you remember what I told you about my letter?` The reply should follow on from
   the earlier turns, and Marcus should treat the character as his `attitude` in `snapshot.json` says.

   On Linux, end this time with the end of input: press **Ctrl+D** at an empty prompt. The program ends with
   exit code 0. Run the command once more: it prints `Continuing the saved session.` again; type `/quit`, and no
   `Model use:` line shows, since no call was made. On Windows, type `/quit` here: whether the program sees a
   Windows console inside the UCRT64 shell's window depends on MSYS2, so step 6 tries the end of input in one
   for certain.

5. **Change the experience.** Add a comment line to one of the sample's files:

   ```
   echo '# live check' >> "$EXAMPLES/v5_sample/scenes/elysium_gate.toml"
   ```

   (Only the `.toml` and `.lua` files outside a `tests/` directory count. Changing a README or a test case
   refuses nothing.) Run the play command of step 4. It ends at once, with exit code 1 and the save unchanged:

   ```
   the experience has changed since this save was made (save <hash>, experience <hash>); 'mythosline carry' makes a new save from it
   ```

   Take the line out again, `sed -i '$d' "$EXAMPLES/v5_sample/scenes/elysium_gate.toml"`, and run the play
   command once more: it prints `Continuing the saved session.`; type `/quit`. This makes no call to the model.

### Windows only: a real Windows console

6. The UCRT64 shell's own window may not be a Windows console, so play once from `cmd.exe` too (or from a
   Command Prompt tab in Windows Terminal). There the engine reads the keyboard through the console's own
   interface, whatever the console's code page. With the version you unpacked:

   ```
   set ARCHIVE=%USERPROFILE%\Mythosline\mythosline-0.7.0-rc1-windows-x86_64
   set BIN=%ARCHIVE%\bin
   set EXAMPLES=%ARCHIVE%\share\mythosline\examples
   set /p ANTHROPIC_API_KEY=Paste the key, then press Enter:
   "%BIN%\mythosline.exe" play "%EXAMPLES%\v5_sample" --save C:\Temp\v5_console
   ```

   (The fourth line waits for the key, and shows it as you paste it: `cls` clears the window. If
   `C:\Temp\v5_console` is left from an earlier check, delete it first.)

   - Type `I order a café au lait from the doorman.` It must not come back as
     `[That line was not sent: …]`, and if the narration repeats the word, it shows as `café`, not as other
     characters. Then, in the UCRT64 shell,
     `LC_ALL=C grep -o 'caf..' "$WORK/v5_console/log.jsonl" | od -An -tx1` shows `63 61 66 c3 a9 0a` each time
     the word is written.
   - At an empty prompt press **Ctrl+Z**, then **Enter**. The program ends, and `echo %ERRORLEVEL%` prints `0`.
   - Run the play command again: it prints `Continuing the saved session.` Type `/quit`; `echo %ERRORLEVEL%`
     prints `0`.

   Take the key out of this window, `set ANTHROPIC_API_KEY=`, and close it.

Afterwards delete the saves: `rm -rf "$WORK/v5_save" "$WORK/v5_console"`. If you stop here,
`unset ANTHROPIC_API_KEY`.

### What to report

The version; a short transcript of steps 2, 4 and 5 (what you typed, the engine's lines, and the gist of the
narration); whether step 3 found the six files and `c3 a9`; the results of step 6; and every `Model use:` line.
Leave the key out.

## Part 2: the cache, the ceiling and the summary

Part 2 proves the stage-two condition "a session played against the Anthropic backend shows cached tokens in its
reported usage from the second call onwards". It shows with real figures what the scripted tests cannot: the
token counts the provider reports, the ceiling on tokens stopping a live session, and a summary of old turns
that the model writes.

### Before you start

- "Setting up", and the account as part 1 says.
- The provider keeps a cached part of a request for 5 minutes, and each use renews it. So play each step's
  turns without long pauses.
- **Start step 1 at least 5 minutes after the last turn of any earlier session of the sample** (part 1, or an
  earlier try of this step). Every session of the sample sends the same cached part, so within 5 minutes this
  step would read the earlier session's instead of writing its own.

### Steps

1. **Caching.** Play a new session:

   ```
   rm -rf "$WORK/v5_cache"
   "$BIN/mythosline" play "$EXAMPLES/v5_sample" --save "$WORK/v5_cache"
   ```

   Play three turns that call for a check:

   - `I show the gatekeeper the Prince's seal on my letter and ask him to let me through.`
   - `I glance back down the alley to see whether anyone followed me.`
   - `I watch his face while he looks at the seal, to see whether he believes me.`

   Then type `/quit`, and note the `Model use:` line. Count the thinker's calls, `<thinker>`, from the save:

   ```
   grep -c '"call":"turn"' "$WORK/v5_cache/log.jsonl"
   ```

   **It passes if `written to it` is above 0, and `read from the cache` is at least half of (`<thinker>` − 1) times
   `written to it`.** Each turn makes one or more calls to the thinker, which runs the game, and one to the
   narrator, which writes what you read. The thinker's first call writes the fixed part of the request (the system
   text and the tools, the same in every call of a session), and every later one reads it back; the first call of
   each later turn also adds the turn before to the cached part, a few hundred tokens beside the thousands of
   the fixed part. The narrator's calls neither read nor write, since their fixed part is shorter than the least
   the provider caches. So the tokens read come to about (`<thinker>` − 1) times the fixed part, and the tokens
   written to a little more than the fixed part once. A later call that missed the cache would write the fixed
   part again, which about doubles `written to it`, and the step fails. For example, 6 calls to the thinker (9 in
   all, with the narrator's 3) that wrote 4,000 tokens pass only if at least 10,000 were read.

   Then compare the line with the save:

   ```
   grep -c '"t":"usage"' "$WORK/v5_cache/log.jsonl"
   awk -F'"input":' '/"t":"usage"/ { split($2, n, ","); sum += n[1] } END { print sum }' "$WORK/v5_cache/log.jsonl"
   ```

   The first prints the number of calls, of every role, which must be `<calls>`; the second adds up their
   input, cached tokens included, which must come to `<input>`.

2. **The ceiling.** Continue the same save with a ceiling of 1 token:

   ```
   "$BIN/mythosline" play "$EXAMPLES/v5_sample" --save "$WORK/v5_cache" --session-tokens 1
   ```

   It prints `Continuing the saved session.`, `scene.elysium_gate` and the prompt. Type
   `I wait for him to answer.` It answers at once with

   ```
   [The session's model budget is spent: the Storyteller cannot be called again until the budget is raised.]
   ```

   Type `/quit`: no `Model use:` line shows, since no call was made. Then continue again without the option,
   under the sample's own ceiling of 2,000,000 tokens:

   ```
   "$BIN/mythosline" play "$EXAMPLES/v5_sample" --save "$WORK/v5_cache"
   ```

   Play one turn, which plays normally, and type `/quit`; the `Model use:` line counts this run's calls alone.

3. **A live summary.** Play a new session with the smallest context allowed:

   ```
   rm -rf "$WORK/v5_fold"
   "$BIN/mythosline" play "$EXAMPLES/v5_sample" --save "$WORK/v5_fold" --context-tokens 1000
   ```

   The fixed part of the sample alone is over 4,000 tokens by the engine's estimate, so from the fourth turn on
   each turn first folds the oldest earlier turn into the summary, and keeps the two most recent. Play five
   short turns: `I ask Marcus his name.`, `I ask him how long he has kept this door.`,
   `I ask who is inside tonight.`, `I ask what the Prince is like.` and `I thank him and wait.` Then type
   `/quit`, and

   ```
   grep -c '"t":"summary"' "$WORK/v5_fold/log.jsonl"
   grep '"t":"summary"' "$WORK/v5_fold/log.jsonl" | tail -n 1
   ```

   The first prints `2`, a summary for each of turns 4 and 5. The second shows the last,
   `{"t":"summary","folded":2,"text":"…"}`: its text should tell the story so far in a few sentences, without
   dice or numbers. If there is no such line, or a turn printed
   `[The story so far could not be summarised; earlier turns are sent in full this turn.]`, report it with the
   `Model use:` line.

If step 1 fails, report it with its figures. If `written to it` is 0, the first call found the part already
cached: wait 5 minutes and play the step again. If `read from the cache` is 0, the likeliest cause is a fixed
part shorter than the model's least for caching (512 tokens on Claude Opus 5.6), and the cure is outside this
check. If it is above 0 but too low, one of the thinker's calls missed the cache, most often after a pause of
more than 5 minutes: play the step again without pauses before you report it.

Afterwards delete the saves: `rm -rf "$WORK/v5_cache" "$WORK/v5_fold"`. If you stop here,
`unset ANTHROPIC_API_KEY`.

### What to report

The `Model use:` lines of step 1, of step 2's last run and of step 3; whether step 1 passed, with `<thinker>` and
the figure (`<thinker>` − 1) times `<written>`, halved; the two figures from the save beside the line's own;
whether step 2's first turn printed the notice, and no `Model use:` line; and the gist of the last summary.
Leave the key out.

## Part 3: the text client

Part 3 proves the stage-three condition "a session played through the client against the Anthropic backend
shows its narration as it arrives, and can be saved, stopped and continued through the API". It plays the
sample through `mythosline-client`, which starts `mythosline serve` as a child process and talks to it in the
API's messages.

### Before you start

- "Setting up", and the account as part 1 says. The client passes its environment on to the engine, so the key is
  never on a command line.
- The candidate's repository, for steps 6 and 7 alone. They need no key and no archive but this one: a small
  program from the repository stands in for the engine. In the UCRT64 shell, in a clone of the repository at the
  candidate's tag:

  ```
  git checkout v0.7.0-rc1
  cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
  cmake --build build --target client_fake_engine
  ```

### Steps

The UCRT64 shell's own window gives the client a pipe, not a Windows console, so the client cannot tell that
your Enter has already ended the line you typed: in that window an empty line shows after your line when what
follows it is a line in `[brackets]`, and after `/quit`. That is not a failure. Steps 5 and 6 show it in a
console, where there is no such line.

1. **Play a new session through the client.**

   ```
   rm -rf "$WORK/v5_serve"
   "$BIN/mythosline-client" --log "$WORK/v5_serve.log" "$BIN/mythosline" "$EXAMPLES/v5_sample" --save "$WORK/v5_serve"
   ```

   It prints `Playing V5 Sample: The Elysium Gate (scene.elysium_gate).` and the prompt `> `. Play the three
   turns of part 1's step 2. Watch each reply: after a wait, in which the thinker works and its checks show, the
   narration must appear a few words at a time, not all at once at the end. Each turn ends with an empty line
   and the prompt. `[Summarising N earlier turns.]` may show before a long session's turn, and
   `[The Storyteller's reply was withdrawn.]` when narration that had begun to show is dropped. A line that
   starts `[The engine` or `[The session failed` means that the session went wrong.

   Type `/quit`. The engine's `Model use:` line shows, then the client's last line, `State digest: ` and 16
   hexadecimal digits; note both. `echo $?` prints `0`.

2. **Look at the messages and the save.** The log holds every line the client sent, after `> `, and every line
   it received, after `< `.

   ```
   grep -c '^< {"type":"text"' "$WORK/v5_serve.log"
   grep -c '^< {"type":"turn_end"' "$WORK/v5_serve.log"
   head -n 1 "$WORK/v5_serve.log"
   grep '^< {"type":"turn_end"' "$WORK/v5_serve.log" | tail -n 1
   ```

   The second count is 3, and the first many times larger: each turn's narration arrived in many `text`
   messages. The first line of the log is `ready`, with `"protocol":3`, `"continued":false`, `"turn":0` and
   `"budget":{"used":0,"ceiling":2000000,"spent":false,"total":0}`. In the last `turn_end`, `digest` is the digest
   the client printed, and `used` is above 0; note `used`, for step 3.

   Then compare step 1's `Model use:` line with the save, before step 3 adds to it, and with the log:

   ```
   grep -c '"t":"usage"' "$WORK/v5_serve/log.jsonl"
   awk -F'[{}:,]' '/"t":"usage"/ { i = o = 0; for (k = 1; k < NF; k++) { if ($k == "\"input\"") i = $(k + 1); if ($k == "\"output\"") o = $(k + 1) } if (i > 0 && o > 0) above++; ins += i; outs += o } END { printf "%d %.0f %.0f\n", above, ins, outs }' "$WORK/v5_serve/log.jsonl"
   grep '^< {"type":"turn_end"' "$WORK/v5_serve.log" | tail -n 1 | sed 's/.*"used":\([0-9]*\).*/\1/'
   ```

   The first prints the number of calls, which must be `<calls>`. The second prints three figures: how many calls
   have both an input and an output above 0, which must be `<calls>` too; the sum of the inputs, which must be
   `<input>`; and the sum of the outputs, which must be `<output>`. The third prints the last `turn_end`'s
   `used`, which must be `<input>` plus `<output>`, since both count towards the session's ceiling. Here every
   figure came from the provider's stream.

   Part 2's step 1 has already checked the cache, and its result will do. If you did not play it, judge this
   line by its rule, with `grep -c '"call":"turn"' "$WORK/v5_serve/log.jsonl"` as `<thinker>`.

3. **Continue it.** Run step 1's client command again, without the `rm` (the log starts afresh). It prints
   `Continuing V5 Sample: The Elysium Gate (scene.elysium_gate).` Play one more turn that leans on what came
   before, such as `Do you remember what I told you about my letter?`: the reply should follow on from the
   earlier turns. On Linux, end with **Ctrl+D** at an empty prompt; on Windows, type `/quit` (step 5 tries the
   end of input in a console). The `Model use:` line counts this run's calls alone; then the client prints the
   digest, and `echo $?` prints `0`. In the new log, `head -n 1 "$WORK/v5_serve.log"` shows `ready` with
   `"continued":true`, `"turn":3`, and the `used` that you noted in step 2.

4. **The ceiling through the API.** This makes no call to the model. Part 2's step 2 has shown the ceiling
   itself; this shows that a front-end is told of it.

   ```
   grep -c '"t":"usage"' "$WORK/v5_serve/log.jsonl"
   "$BIN/mythosline-client" "$BIN/mythosline" "$EXAMPLES/v5_sample" --save "$WORK/v5_serve" --session-tokens 1
   ```

   It prints the `Continuing` line. Type `I wait for him to answer.` It answers at once with
   `[The session's model budget is spent: the Storyteller cannot be called again until the budget is raised.]`
   and no narration. Type `/quit`: no `Model use:` line shows. Then run the `grep -c` line again: it prints the
   same count as before.

### Windows only: a real Windows console

5. In `cmd.exe`, with `BIN`, `EXAMPLES` and the key set as in part 1's step 6:

   ```
   "%BIN%\mythosline-client.exe" "%BIN%\mythosline.exe" "%EXAMPLES%\v5_sample" --save C:\Temp\v5_serve_console
   ```

   (Delete `C:\Temp\v5_serve_console` first if it is left from an earlier check.) Type
   `I order a café au lait from the doorman.` It must not come back as `[The engine refused a line: …]`; what
   follows your line starts on the next line, with no empty line between; the narration appears a few words at a
   time here too, and if it repeats the word, it shows as `café`. At an empty prompt press **Ctrl+Z**, then
   **Enter**: the client prints the digest and ends, and `echo %ERRORLEVEL%` prints `0`. Then take the key out
   of this window: `set ANTHROPIC_API_KEY=`.

Steps 6 and 7 cost nothing. They play the client's own test scene against `client_fake_engine`, to check what no
automated test can drive, a real console. Run them in the same `cmd.exe` window, from the top of the repository,
with MSYS2's libraries on the path, since the stand-in is a program of your own build:

```
set PATH=C:\msys64\ucrt64\bin;%PATH%
cd client\tests
```

The stand-in checks every line the client sends, so type the scene's one line exactly:

```
I show Marcus the Prince's seal on my letter and ask him, politely, to let me through.
```

A line that differs ends the scene at once: a line that starts `fake_engine:` shows, then
`[The engine stopped in the middle of a turn.]`, `[The engine stopped with exit code 3.]` and
`State digest: 5d0c3a9e12b4f871`, and `echo %ERRORLEVEL%` prints `1`. Run the step again.

6. **Typing at the console.**

   ```
   "%BIN%\mythosline-client.exe" ..\..\build\client\tests\client_fake_engine.exe scripts/scene.txt
   ```

   It prints `Playing V5 Sample: The Elysium Gate (scene.elysium_gate).` and the prompt `> `. Type the scene's
   line, then **Enter**. The next line is `[action.check: normal 7 2 9; hunger 6 4]`, straight below yours, with
   no empty line between them; then `Marcus turns the letter over.`, an empty line and the prompt. At that empty
   prompt press **Ctrl+Z**, then **Enter**: the console shows `> ^Z`, and the next line, with no empty line
   before it, is `State digest: bcf28254bd24a009`. `echo %ERRORLEVEL%` prints `0`.

7. **Typing at the console, the output in a file.**

   ```
   "%BIN%\mythosline-client.exe" ..\..\build\client\tests\client_fake_engine.exe scripts/scene.txt > C:\Temp\client_scene.txt
   ```

   Nothing shows but what you type. Type the scene's line, then **Enter**; then **Ctrl+Z**, then **Enter**.
   `echo %ERRORLEVEL%` prints `0`. Then

   ```
   fc /b C:\Temp\client_scene.txt expected\scene.txt
   cd ..\..
   ```

   `fc` prints `FC: no differences encountered`: when its output is not a console, the client ends each prompt's
   line itself.

Afterwards close `cmd.exe`, and in the UCRT64 shell delete the saves and the logs:
`rm -rf "$WORK"/v5_serve "$WORK"/v5_serve.log "$WORK"/v5_serve_console "$WORK"/client_scene.txt`. If you stop here,
`unset ANTHROPIC_API_KEY`.

### What to report

A short transcript of steps 1, 3 and 4 (what you typed, the client's lines, and the gist of the narration);
whether the narration visibly arrived a few words at a time; step 1's `Model use:` line; step 2's two counts,
whether the last `turn_end`'s digest was the client's, and the figures from the save and the log beside the
line's own; whether step 3's `ready` said `"continued":true` with step 1's `used`; whether step 4 showed no
`Model use:` line and the same count twice; and on Windows the results of steps 5, 6 and 7. Leave the key out.

## Part 4: two players at one terminal

Part 4 proves the stage-four condition "a session played through the client against the Anthropic backend with
two players at one terminal can be saved, stopped and continued, and shows each whisper marked with its
player". It plays the two-player example, `v5_coterie` (Wren and Ash at the gate of Elysium), through the
client, one person typing for both players: each line begins with the name of the character who speaks it. The
engine sends each player their own copy of every message that player may see; the client shows each message
once, and marks what went to one player only.

### Before you start

"Setting up", and the account as part 1 says. In the UCRT64 shell's own window an empty line shows after the
line you typed when what follows it is a line in `[brackets]`, and after `/quit`, as in part 3. That is not a
failure.

### Steps

1. **Play a new two-player session.**

   ```
   rm -rf "$WORK/v5_coterie"
   "$BIN/mythosline-client" --log "$WORK/v5_coterie.log" "$BIN/mythosline" "$EXAMPLES/v5_coterie" --save "$WORK/v5_coterie"
   ```

   It prints `Playing V5 Coterie: Two at the Gate (scene.elysium_gate).`, then

   ```
   Players: wren, ash. Begin each line with a name and a colon, such as "wren: I look around."
   ```

   and the prompt `> `. A name is typed as that line shows it, `wren` or `ash`, or as the whole ID,
   `character.wren` or `character.ash`. First type `I wait.`: the client refuses it, sends nothing, and prompts
   again:

   ```
   [Begin the line with the name of the character who speaks it and a colon: wren or ash.]
   ```

   Then play, in turn, lines that invite each kind of secret:

   - `wren: I walk up to the gatekeeper and show him the Prince's seal.`
   - `ash: I stay in the shadows and use my Auspex to read Marcus.`
   - `wren: I ask Marcus, quietly, who he is really waiting for tonight.`

   **Part 4 needs at least one `[Whisper for …]` line.** If none has shown after these three turns, add
   `ash: I watch Marcus's eyes. What is he looking at?`, and if there is still none, up to two more, such as
   `ash: I use my Auspex again and listen to what Marcus mutters under his breath.` and
   `wren: I lean close to Ash and tell him, quietly, that we are being watched.` If no whisper has shown after
   those, carry on with steps 2 to 4 and say so in the report.

   What to watch for:

   - the narration arriving a few words at a time, and each turn ending with an empty line and the prompt;
   - each action shown once, as a line of its own. One that only one player may see ends ` (for ash)` or
     ` (for wren)`, such as `[action.sense: normal 9 6 3 8 2; hunger 5] (for ash)`, and one that no player may
     see, `action.spot` or `action.learn`, shows not at all. An action for Wren alone may appear only when the
     next message starts, since until then the client cannot tell that Ash has no copy;
   - each whisper as `[Whisper for ash: …]` or `[Whisper for wren: …]`, once.

   Type `/quit`. The `Model use:` line shows, then the client's `State digest:` line; note both. `echo $?` prints
   `0`.

2. **Look at the log and the save.** A message that the engine sent to both players is in the log twice, once for
   each `viewer`.

   ```
   grep -c '^> {"type":"turn"' "$WORK/v5_coterie.log"
   grep -c '^< {"type":"turn_end"' "$WORK/v5_coterie.log"
   grep '^< {"type":"whisper"' "$WORK/v5_coterie.log"
   ```

   The first counts the turns played; `I wait.` was never sent, so it is not among them. The second is twice the
   first. The third shows one line for each `[Whisper for …]` line the client showed, each with one `viewer`, the
   player the client named, as in `< {"type":"whisper","viewer":"character.ash","text":"…"}`.

   Then the state that each player was sent at the start, which holds their own character's clan and not the
   other's (Wren is Toreador, and Ash Nosferatu):

   ```
   grep '^< {"type":"state","viewer":"character.wren"' "$WORK/v5_coterie.log" | grep -c Nosferatu
   grep '^< {"type":"state","viewer":"character.ash"' "$WORK/v5_coterie.log" | grep -c Toreador
   grep '^< {"type":"state","viewer":"character.wren"' "$WORK/v5_coterie.log" | grep -c Toreador
   grep '^< {"type":"state","viewer":"character.ash"' "$WORK/v5_coterie.log" | grep -c Nosferatu
   ```

   They print `0`, `0`, `1` and `1` (one more in the last two for each turn that was put back, since the state is
   then sent again). Then the save:

   ```
   grep -c '"t":"whisper"' "$WORK/v5_coterie/log.jsonl"
   grep '"t":"player"' "$WORK/v5_coterie/log.jsonl"
   cat "$WORK/v5_coterie/header.json"
   ```

   The first counts the save's whispers, one for each whisper shown. The second shows one line for each turn, such
   as `{"t":"player","turn":1,"player":"character.wren","text":"…"}`, each naming the player whose name began the
   line you typed, with the rest of that line as its text. The third shows
   `{"format":4,"experience":"V5 Coterie: Two at the Gate",…}`.

3. **Continue it.** Run step 1's client command again, without the `rm` (the log starts afresh). It prints
   `Continuing V5 Coterie: Two at the Gate (scene.elysium_gate).` and the `Players:` line. Play one more turn by
   each player that leans on what came before:

   - `wren: I ask Marcus again whether he will let us in.`
   - `ash: I keep my eyes on the door behind Marcus.`

   The replies should follow on from the earlier turns, and what was whispered should not come back in the
   narration unless its player's character said it aloud. End with **Ctrl+D** on Linux, `/quit` on Windows; the
   `Model use:` line counts this run's calls, and `echo $?` prints `0`. In the new log,
   `grep '^< {"type":"ready"' "$WORK/v5_coterie.log"` shows two lines, for `character.wren` and then
   `character.ash`, each with `"continued":true`.

4. **A save from an earlier version.** This makes no call to the model, though the key must be set, since the
   engine looks for it first. Copy the save, write an earlier format's number in the copy's header, and run the
   client on it, once for format 3 and once for format 2:

   ```
   rm -rf "$WORK/v5_coterie_old"
   cp -r "$WORK/v5_coterie" "$WORK/v5_coterie_old"
   sed -i 's/"format":4/"format":3/' "$WORK/v5_coterie_old/header.json"
   "$BIN/mythosline-client" "$BIN/mythosline" "$EXAMPLES/v5_coterie" --save "$WORK/v5_coterie_old"; echo $?
   sed -i 's/"format":3/"format":2/' "$WORK/v5_coterie_old/header.json"
   "$BIN/mythosline-client" "$BIN/mythosline" "$EXAMPLES/v5_coterie" --save "$WORK/v5_coterie_old"; echo $?
   ```

   Each ends at once. It prints the engine's own line, then the client's two, then the exit code, `1`, and no
   `Playing`, `Players:` or `State digest:` line:

   ```
   header.json: save format 3 was made before stage seven; 'mythosline carry' makes a new save from it
   [The session failed: header.json: save format 3 was made before stage seven; 'mythosline carry' makes a new save from it]
   [The engine stopped with exit code 1.]
   1
   header.json: save format 2 was made before stage six; this engine reads only format 4
   [The session failed: header.json: save format 2 was made before stage six; this engine reads only format 4]
   [The engine stopped with exit code 1.]
   1
   ```

   Part 7 meets the first of these with a real save of format 3, and carries it over.

Afterwards delete the saves and the log:
`rm -rf "$WORK"/v5_coterie "$WORK"/v5_coterie_old "$WORK"/v5_coterie.log`. If you stop here,
`unset ANTHROPIC_API_KEY`.

### What to report

- A short transcript of steps 1 and 3: the lines typed, the client's lines in brackets (the refusal, every
  action, with its ` (for …)` where it has one, and every whisper) and the gist of the narration.
- How many whispers showed, and after how many turns. A run with none does not prove the whispers: report part 4
  as not passed for them.
- Step 2's counts (the turns, the `turn_end` lines, the whispers in the log and in the save, and the four clan
  counts), and whether the players that the `"t":"player"` lines name are the names you typed.
- Whether step 3's `ready` lines said `"continued":true`, whether the replies followed on, and whether anything
  whispered came back in the narration.
- Step 4's lines and exit codes, and every `Model use:` line. Leave the key out.

## Part 5: two players in two browsers

Part 5 proves the stage-five condition "a live two-player session through the relay can be saved, stopped and
continued". It plays the two-player example through `mythosline-relay`, which starts the engine as the client
does, and prints one link for each player character; each player plays from their link, in a web browser. Here
one person plays both, in two browsers on one machine. The relay passes each player's copy of a message to that
player's page alone, so a whisper shows on its own player's page only.

`RELAY_CHECK.md` plays the same example with no key, and describes how the page shows each thing. Make it
first: part 5 assumes that you know the page.

### Before you start

- "Setting up", and the account as part 1 says. The relay passes its environment on to the engine, and the key
  never reaches a browser.
- Two browsers that keep nothing in common: Edge, and Firefox or Chrome. (One browser and a private window of
  it will do on Linux.)
- Two shells: the relay runs in the first, and reads `/quit` from it; the other commands go in the second. Set
  `BIN`, `EXAMPLES` and `WORK` in both, and the key in the first alone.
- The relay listens on port 8080 of this machine, and both of its runs below must use the same port, so that
  step 4 can show that the first run's links no longer work. If the relay stops at once with
  `mythosline-relay: cannot listen on 127.0.0.1:8080: …`, another program has that port: add `--port 8765`
  after `mythosline-relay"` in both of its commands.

### Steps

1. **Start a new two-player session.** In the first shell:

   ```
   rm -rf "$WORK/v5_relay"
   "$BIN/mythosline-relay" --log "$WORK/v5_relay.log" "$BIN/mythosline" "$EXAMPLES/v5_coterie" --save "$WORK/v5_relay"
   ```

   It prints two links and waits, where each `<key>` is 32 hexadecimal digits, and has nothing to do with your
   API key:

   ```
   character.wren http://127.0.0.1:8080/play/<key>
   character.ash http://127.0.0.1:8080/play/<key>
   ```

   Open Wren's link in one browser and Ash's in the other. Each page's header shows
   `V5 Coterie: Two at the Gate` and `You play wren. Players: wren, ash. A new session.` (or `You play ash. …`);
   its log, `Playing V5 Coterie: Two at the Gate (scene.elysium_gate).`; and its sheet, that character's values,
   with its own clan (Wren Toreador, Ash Nosferatu) and not the other's.

2. **Play at least four turns**, each typed into its own player's box. A line needs no name in front: the page
   knows whose it is.

   - on Wren's page: `I walk up to the gatekeeper and show him the Prince's seal.`
   - on Ash's page: `I stay in the shadows and use my Auspex to read Marcus.`
   - on Wren's page: `I ask Marcus, quietly, who he is really waiting for tonight.`
   - on Ash's page: `I watch Marcus's eyes. What is he looking at?`

   **Part 5 needs at least one whisper before step 3.** If none has shown, play up to two more lines that invite
   one: `I use my Auspex again and listen to what Marcus mutters under his breath.` on Ash's page, and
   `I lean close to Ash and tell him, quietly, that we are being watched.` on Wren's. If there is still none,
   carry on and say so in the report.

   What to watch for:

   - each line shown on both pages as its speaker's, such as `ash: I stay in the shadows …`, under a heading with
     the turn's number, as soon as its turn begins;
   - the narration arriving a few words at a time on both pages together, and standing whole when the turn ends;
   - each action shown on the pages of those who may see it: `action.check` on both, `action.sense` only on the
     page of the character it names, and `action.spot` and `action.learn` on neither;
   - each whisper in a box with a dashed border headed `Whisper for ash (only you see this)`, or `wren`, on its
     player's page and not on the other: look at the other page each time one shows;
   - a value that changes, such as `hunger` or `willpower_superficial`, changing (and flashing) in the sheet on
     its own character's page;
   - a line sent while a turn is playing waiting for that turn to end, and then playing.

   A flag of the narration does not reach the pages: the relay prints it in its shell, as
   `flag: turn <n>: <kind>: <words>`. If a turn is put back, both pages say so, with a button, **Play it again**.

3. **Stop, and look at the log and the save.** In the first shell, type `/quit`. Both pages add
   `[The session is over.]`, grey out their line boxes and do not reconnect. The `Model use:` line shows in the
   first shell, and `echo $?` prints `0`. Then, in the second shell:

   ```
   grep -c '^> {"type":"turn"' "$WORK/v5_relay.log"
   grep -c '^< {"type":"turn_end"' "$WORK/v5_relay.log"
   grep '^< {"type":"whisper"' "$WORK/v5_relay.log"
   grep '^> ' "$WORK/v5_relay.log"
   ```

   The first counts the turns played, and the second is twice the first. The third shows one line for each
   whisper the pages showed, with one `viewer`, the player whose page showed it. The fourth shows each turn the
   relay sent, such as `> {"type":"turn","player":"character.ash","text":"…"}`: each names the player whose page
   the line was typed on. Then the save:

   ```
   grep -c '"t":"whisper"' "$WORK/v5_relay/log.jsonl"
   grep '"t":"player"' "$WORK/v5_relay/log.jsonl"
   cat "$WORK/v5_relay/header.json"
   ```

   The first counts the save's whispers, one for each whisper shown. The second shows one line for each turn, each
   naming the player whose page sent it. The third shows
   `{"format":4,"experience":"V5 Coterie: Two at the Gate",…}`.

   What each player was sent at the start is the engine's work, the same here as in part 4, and part 4's four
   clan counts will do. If you did not play part 4, make them here on `"$WORK/v5_relay.log"`.

4. **Continue it.** In the first shell, start the relay again on the same save, with a new log:

   ```
   "$BIN/mythosline-relay" --log "$WORK/v5_relay_2.log" "$BIN/mythosline" "$EXAMPLES/v5_coterie" --save "$WORK/v5_relay"
   ```

   It prints two new links, with new keys. Reload the two pages from step 1: the relay answers their old links
   with 404 Not Found, so each browser shows its own not-found page or a blank one, and nothing of the game. Open
   the new links. Each page's log starts afresh with
   `Continuing V5 Coterie: Two at the Gate (scene.elysium_gate).`, and its header ends `Continued from a save.`:
   the earlier turns are in the save, not on the page.

   Play one more turn on each page that leans on what came before:
   `I ask Marcus again whether he will let us in.` on Wren's, and `I keep my eyes on the door behind Marcus.` on
   Ash's. The replies should follow on, and nothing whispered should come back in the narration unless its
   player's character said it aloud. Stop with **Ctrl+C** in the first shell on Linux, `/quit` on Windows. Both
   pages show that the session is over, the `Model use:` line counts this run's calls, and `echo $?` prints `0`.
   Then

   ```
   grep '^< {"type":"ready"' "$WORK/v5_relay_2.log"
   grep -c '"t":"player"' "$WORK/v5_relay/log.jsonl"
   ```

   The first shows two lines, for `character.wren` and then `character.ash`, each with `"continued":true`. The
   second is step 3's count of turns plus 2.

Afterwards `unset ANTHROPIC_API_KEY` in the first shell, close the pages, and delete the save and the logs:
`rm -rf "$WORK"/v5_relay "$WORK"/v5_relay.log "$WORK"/v5_relay_2.log`.

### What to report

- The browser used for each page, with its version, and every `Model use:` line.
- A short transcript of steps 2 and 4: the lines typed on each page, each page's lines in brackets and its
  whispers, and the gist of the narration. Leave out the keys in the links.
- How many whispers showed, on which page and after how many turns, and whether any showed on the other player's
  page as well. A run with none does not prove the whispers: report part 5 as not passed for them.
- Step 3's counts (the turns, the `turn_end` lines, and the whispers in the log and in the save), and whether the
  players the `> ` lines and the `"t":"player"` lines name are those whose pages you typed on.
- Whether step 4's old links got 404, whether the new pages said `Continuing` and `Continued from a save`, whether
  its `ready` lines said `"continued":true`, whether the replies followed on, and whether anything whispered came
  back in the narration.
- The relay's exit code at the end of each run. Leave the key out.

## Part 6: a chronicle from its beginning

Part 6 plays the V5 starter, `v5_starter`: a session zero, in which the Storyteller and you build the world and
your character, then a second session in the world you made, with a corrected turn, a pause and a closing. It
checks by hand what only a live model can show: that the Storyteller, split into a thinker that calls the tools
and a narrator that writes from the thinker's brief alone, plays a chronicle well, and how long a player waits.

**Steps 1 to 7 passed in December 2026**, on Claude Opus 5.5 and an engine from before the first release. They
stay for later releases, and a release that does not play them plays part 7 instead. **Step 8 is played on every
release**, on the chronicle at hand: after part 7, on part 7's.

A bad result is a finding, not a failed check, so report what you saw even where a step went badly.

### Before you start

- "Setting up", and the account as part 1 says.
- The save is `"$WORK/v5_night"`. Allow two hours, in one sitting or several.
- Have a stopwatch (a phone's will do), and something to note the times and lines in.
- What `play` prints for each turn: each action with dice, as it is made; the narration, whole, once the narrator
  has finished; any `[For the host: …]` line; then the status line,
  `[Hunger: <n> | Nights played: <n> | Time: <hh:mm> | Place: <scene>]`, an empty line and the prompt.
- `/quit`, or the end of input, stops `play` and leaves the session open: the next run carries on where it
  stopped, with no opening. `/close` ends the session with a closing turn: the next run opens a new one.
- The ceiling is 2,000,000 tokens for a session, cached tokens included; a night uses about a quarter of it. If a
  turn prints `[The session's model budget is spent: …]`, `/quit` and carry on with `--session-tokens 4000000`
  added to the command, and say so in the report.

### Steps

1. **Session zero.** Play a new session:

   ```
   rm -rf "$WORK/v5_night"
   "$BIN/mythosline" play "$EXAMPLES/v5_starter" --save "$WORK/v5_night"
   ```

   It prints `New session saved in <the directory>.`, `scene.session_zero`, then the opening: the Storyteller opens
   session zero, asking rather than assuming where and when the chronicle is set and who your character is. The
   status line is `[Hunger: 1 | Nights played: 1 | Time: 19:00 | Place: Session zero]`. Then play at least eight
   turns building the world and the character with the Storyteller: the city and the year; who your character
   was in life and what they became; their sire; their haven; an ally or a rival; something they want and
   something they need; one to three Touchstones (living people who keep the vampire human) and as many
   Convictions (principles they hold to). When asked, choose a name, a concept, a clan, a pronoun, a voice and the
   ratings, or describe the character and let the Storyteller propose them:

   - attributes: one at 4, three at 3, one at 1, and the other four at 2;
   - skills, by one of three spreads: broad (one at 3, eight at 2, ten at 1), balanced (three at 3, five at 2,
     seven at 1) or specialist (one at 4, three at 3, three at 2, three at 1).

   `"$EXAMPLES/v5_starter/README.md"` has the list of both, under "The ratings". Once the character is made and the
   story has moved to the haven (the status line's `Place` changes), type `/close`. The closing turn prints as a
   turn, with `Nights played: 2` and `Time: 06:30`; then the `Model use:` line, and the exit code is 0. Then look
   at the save:

   ```
   grep '"op":"create"' "$WORK/v5_night/log.jsonl" | cut -c 1-160
   grep -c '"kind":"session_record"' "$WORK/v5_night/log.jsonl"
   grep '"value":"created"' "$WORK/v5_night/log.jsonl"
   ```

   The first shows a line for each entity the Storyteller made, such as
   `{"t":"op","op":"create","entity":"person.…","kind":"person","values":{…`: the sire, the ally or rival, the
   Touchstones and the haven (`"kind":"scene"`) at least. The second prints `1`: the session's record, made at the
   closing. The third shows
   `{"t":"op","op":"set","entity":"character.player","value":"created","arg":true}`: the character was made with
   `action.create_character`. Note the turn and the line of anything the Storyteller got wrong, such as a person
   told about but never made.

2. **The wait for the narration.** Do this in step 3's session, over its first ten turns after the opening (read
   step 3 first). For each turn, start the stopwatch as you press Enter and stop it when the narration appears,
   and write the time down. Since `play` prints the narration whole, the time runs to the whole narration; part 7
   measures the wait for its first word. After the ten turns, see which of them made tool calls:

   ```
   awk '/"t":"(player|opening|closing)"/ { if (t != "") print t, n; t = $0; sub(/.*"turn":/, "", t); sub(/[,}].*/, "", t); n = 0; first = 1 } /"t":"replaced"/ { first = 0 } /"call":"turn"/ && first { n++ } END { if (t != "") print t, n }' "$WORK/v5_night/log.jsonl"
   ```

   It prints each turn's number and its calls to the thinker, in the turn's first playing alone: what a corrected
   turn called when it was played again is not counted. One call means that the thinker handed over its brief at
   once; more, that it called tools first (an action, a look-up or a new entity). A turn that was put back and
   played again with `/retry` has a line for each playing. Note, for each of the ten turns, its time and its calls.

3. **A continued session.** Run the same command again, without the `rm`:

   ```
   "$BIN/mythosline" play "$EXAMPLES/v5_starter" --save "$WORK/v5_night"
   ```

   It prints `Continuing the saved session.`, the current scene's ID (the haven's, if session zero ended there),
   and the opening of the second night: `[action.wake: rouse <n>]`, the Rouse Check on waking, which raises Hunger
   by one on a 5 or less, then the narration, which recaps the last session from its record, so it should name
   what session zero settled. The status line shows `Nights played: 2` and `Time: 19:00`. Any Superficial damage to
   Willpower has healed on waking, up to the higher of Composure and Resolve.

   Play at least ten turns (step 2's ten), including at least one check, a move from the haven to somewhere new
   and back (or to the haven, if the story has left it), and a turn that brings up by name someone made at session
   zero who is not in the scene, such as the sire, so that the Storyteller must look them up. The sign of the
   look-up is that the narration gets right what session zero made of them. A check shows its dice as it is made,
   such as `[action.check: normal 4 2 10; hunger 10]`, before the narration. Don't type `/close` yet, unless dawn
   comes: the status line's `Time` then says so, and the Storyteller tells you.

4. **A corrected turn.** Straight after a turn with a check, type `/correct` with a note that names another
   difficulty, such as

   ```
   /correct The guard was half asleep: that should have been difficulty 2, not 4.
   ```

   It prints `[Turn <n> is played again.]` and the turn again, as any turn. The replay starts from the state before
   the turn, dice included, so the check's line shows the same faces as before (the first faces, at least, if the
   replay rolled a different pool). Then

   ```
   grep '"t":"roll"\|"t":"replaced"\|"t":"correction"' "$WORK/v5_night/log.jsonl" | tail -n 8
   "$BIN/mythosline" corrections "$WORK/v5_night"
   ```

   The first shows the same in the save: the turn's first `"t":"roll"` lines, then `"t":"replaced"` and
   `"t":"correction"` (with your note and `"rewrite":true`), then the replay's rolls. The second lists
   `turn <n>: correction by character.player, the turn played again: <your note>`, any flags of the narration so
   far, and a count, such as `1 correction, 2 flags`. Note whether the replay used the difficulty you asked for.

5. **Secrets.** All through steps 1 to 7, watch for narration that tells something only the Storyteller sees: your
   character's own `want` or `need`, or a person's `clan`, `want`, `need` or `notes` (you see only your own
   character's clan). Note each such line, with its turn. Note every `[For the host: …]` line, with whether it was
   a real slip or a false alarm (`mythosline corrections` lists them all again), and any roll that shows for
   `action.spot` or `action.learn`, which are the Storyteller's alone.

6. **A pause.** Anthropic keeps a cached part of a request for 5 minutes. If dawn has already come, make step 7
   first, and take this step in the session after it: play that session's opening before the two runs below, in a
   run of its own.

   Type `/quit`, start the same command again within a minute, play two turns without a pause, and type `/quit`:
   note the `Model use:` line (the run without the pause). Start it again within a minute, play one turn, wait six
   minutes by the clock, play one more turn, and type `/quit`: note the `Model use:` line (the run with the pause).
   The paused run should show more `written to it` and less `read from the cache` than the other, by about the
   fixed part of the request (the system text, the tools and the earlier turns): after the pause the cache had
   lapsed, and the call wrote it again. Note both lines whatever they show.

7. **The close.** Start the command again if it is not running, play a turn or two if the story needs them, then
   type `/close`. The closing turn prints as a turn: `Nights played` goes up by one and `Time` is `06:30`, and the
   Storyteller marks what has ended to fade and makes the session's record. Then

   ```
   tac "$WORK/v5_night/log.jsonl" | sed '/"t":"closing"/q' | grep '"kind":"session_record"\|"value":"faded"' | cut -c 1-160
   ```

   shows the lines of the last closing turn: one `"kind":"session_record"` create line, and a `"value":"faded"`
   line for each person, promise, rumour or clock the Storyteller marked as faded (none, if nothing in the story
   ended). Note whether what faded had in fact ended.

8. **Claude Fable 5.2 as the thinker.** One short session on the chronicle at hand, whose last session has been
   closed: part 7's, `"$WORK/v5_live"`, or this part's, `"$WORK/v5_night"`. Claude Fable 5.2 also needs the
   30 days of part 1, and its tokens cost twice as much as Claude Opus 5.6's, but for those read from the cache.

   ```
   "$BIN/mythosline" play "$EXAMPLES/v5_starter" --save "$WORK/v5_live" --model thinker=claude-fable-5-2
   ```

   Play the opening and four turns, one of them with a check, then `/close`. Note any notice, above all a
   `[The Storyteller could not be reached: Anthropic API error 400: …]` whose message is about thinking or
   reasoning blocks: the provider refused a request whose earlier reasoning it could not check. Note too whether
   the story goes on as before: the people, their voices, and what was last at stake. Then

   ```
   grep -o '"call":"[a-z]*","model":"[a-z0-9-]*"' "$WORK/v5_live/log.jsonl" | sort | uniq -c
   ```

   counts the save's calls by role and model: `"call":"turn"` with `claude-fable-5-2`, and `"call":"narrator"` with
   `claude-opus-5-6`, are this session's.

Afterwards `unset ANTHROPIC_API_KEY`, and close the shell. Keep the save until the report is written, then delete
it: `rm -rf "$WORK/v5_night"`.

### What to report

With the version and the date:

- the ten waits of step 2, each with its turn's calls to the thinker;
- every notice, with its turn and its whole text (leave out a message about the account's credit), and whether
  `/retry` played the turn again;
- every `[For the host: …]` line, with whether it was a real slip, and every slip of step 5 that no flag caught;
- any narration that broke the narrator's rules: spoke or acted for your character, added a name or a fact the
  brief did not give (`grep '"t":"brief"' "$WORK/v5_night/log.jsonl"` shows each turn's brief), or wrote a status
  block or a rules bracket;
- whether the voices held over the run: each person sounded as session zero made them, from the first session to
  the last;
- any request the provider refused for its reasoning blocks (the preserved-thinking check), in any step, with the
  notice's text;
- every `Model use:` line, step 6's two side by side;
- the results of steps 1, 3, 4 and 7: the entities made, the record, whether the opening's recap was right, whether
  the look-up and the move happened, the correction's replay and dice, and what faded;
- for step 8, its notices, its `Model use:` line, and whether the story went on as before.

Leave the key out. The entries of `DECISIONS.md` that rest on the answers are D-079 (the preserved-thinking
check), D-081 (the thinker and the narrator, every turn), D-082 (the check of the narration), D-091 item 11 (the
limit on a reply) and D-095 (what a pause costs).

## Part 7: a chronicle carried over

Part 7 takes a chronicle played on an earlier version, carries it over with `mythosline carry`, and plays it on:
about ten turns, one correction, and the closing. It shows what no new save can: that a chronicle outlives a
change of engine and of its experience's files, that the Storyteller still knows its people, and how the engine
does on a long story. For the first release the chronicle is the live test's of December 2026, a save of format 3
that also lacks the ratings and the lists the starter's sheet has gained since.

### Before you start

- "Setting up", and the account as part 1 says.
- **The old save is evidence, and is only ever read.** Step 1 copies it, and every later step uses the copy. If
  you have no such save, the repository holds a small one, played on the same engine: copy
  `tests/carry/saves/starter_stage_six` in step 1, from a clone at the candidate's tag. It proves the carrying
  over, but it is too short to show whether the Storyteller remembers.
- Know the chronicle: read your notes of it, or the end of its log, so that you can tell when the narration gets
  a person wrong.
- Allow an hour, and have a stopwatch.
- A chronicle is its player's own. The report says what worked and what did not; it goes in the project's private
  notes, not in the public repository.

### Steps

1. **Copy the old save.** On the owner's machine:

   ```
   rm -rf "$WORK/v5_live_old" "$WORK/v5_live"
   cp -r C:/Temp/v5_starter "$WORK/v5_live_old"
   cat "$WORK/v5_live_old/header.json"
   ```

   The last shows `{"format":3,"experience":"V5 Starter",…}`, or a later number for a later release's check.

2. **Try to play it as it is.** This makes no call to the model, though the key must be set:

   ```
   "$BIN/mythosline" play "$EXAMPLES/v5_starter" --save "$WORK/v5_live_old"; echo $?
   ```

   It refuses, and points to `carry`:

   ```
   header.json: save format 3 was made before stage seven; 'mythosline carry' makes a new save from it
   1
   ```

3. **See what `carry` would do.** Without `--to` it only prints its report, and writes nothing:

   ```
   "$BIN/mythosline" carry "$EXAMPLES/v5_starter" --from "$WORK/v5_live_old"; echo $?
   ```

   Its lines begin

   - `kept: `, for a value changed in play whose starting value in the files is now another, with both;
   - `left out: `, for something from play that the files no longer allow, with why;
   - `missing: `, for something the chronicle cannot do without. There must be none.

   The last line is the count, `can be carried over: <n> values changed in play, <n> entities made in play; <n> left
   out`, and the exit code is 0. A save of format 3 did not keep the files' starting values, so its `kept` lines
   name every value from play that differs from the files. For the live test's chronicle, expect a `kept` line for
   nearly everything settled about its character, and nothing left out. Read each `left out` line, and note whether the chronicle
   can do without it.

   If it says `cannot be carried over: <n> missing`, stop here: that is a failed check.

4. **Carry it over**, into a directory of its own:

   ```
   "$BIN/mythosline" carry "$EXAMPLES/v5_starter" --from "$WORK/v5_live_old" --to "$WORK/v5_live"; echo $?
   ```

   It prints the same report, and its last line now begins `carried over to <the directory>: `. Check that the copy
   it read is as it was, and that the new save's story is the old one's:

   ```
   cat "$WORK/v5_live_old/header.json" "$WORK/v5_live/header.json"
   "$BIN/mythosline" chronicle "$EXAMPLES/v5_starter" "$WORK/v5_live" | tail -n 5 | cut -c 1-300
   ```

   The first header still says `"format":3`, and the second `"format":4`. The second command prints the last lines
   of the story, as the engine's messages: your last line, its turn's narration, and any corrections after it.

5. **Play on.** Through the client this time, which shows the narration as it is written, so that you can time its
   first word:

   ```
   "$BIN/mythosline-client" --log "$WORK/v5_live.log" "$BIN/mythosline" "$EXAMPLES/v5_starter" --save "$WORK/v5_live"
   ```

   It prints `Continuing V5 Starter …`, then the status line. If the last session of the old save was closed, the
   opening of a new night plays first. If it was left open, as `/quit` leaves it, the next thing is the prompt, and
   the story goes on from its last turn.

   Play about ten turns. Among them:

   - **The ratings the new sheet added.** The character was rated on the old sheet, nine attributes and a few
     skills; the new one adds skills, and lists of Touchstones and Convictions. The starter tells the Storyteller
     to ask for the rest at an opening, so if no opening has played it may not ask by itself. Note whether it
     does. If it has not after your second turn, ask in a line of your own, out of character:
     `(My sheet is not finished: can we settle the rest of my ratings, my Touchstones and my Convictions now?)`.
     Settle them, with what you had kept as it was, and see that they were made:

     ```
     grep '"value":"full_sheet"' "$WORK/v5_live/log.jsonl"
     ```

     It prints `{"t":"op","op":"set","entity":"character.player","value":"full_sheet","arg":true}`.
   - **Someone from an earlier session**, brought up by name, who is not in the scene.
   - **A check**, with a roll.
   - **One correction**, straight after the check: `/correct` with a note that names another difficulty. It prints
     `[Turn <n> is played again, corrected by player: <your note>]`, and the check's line shows the same faces. (The
     last turn of the old save cannot be played again, only corrected, since the state before it belongs to the
     old files. Any new turn can.)

   For each turn, note the time from Enter to the first word of the narration, and to its last. A check's dice show
   before it, and are not narration.

6. **Close the session.** Type `/close`. It prints `[The session closes.]`, then the closing turn, with
   `Nights played` one higher and `Time: 06:30`, the `Model use:` line and the `State digest:` line, and `echo $?`
   prints `0`.

7. **Look at the save.**

   ```
   "$BIN/mythosline" corrections "$WORK/v5_live"
   grep -c '"t":"flag"' "$WORK/v5_live/log.jsonl"
   awk '/"t":"(player|opening|closing)"/ { t = $0; sub(/.*"turn":/, "", t); sub(/[,}].*/, "", t) } /"name":"action\.(spot|learn)"/ { print t }' "$WORK/v5_live/log.jsonl"
   ```

   The first lists every correction and flag of the whole chronicle, the old save's too, each with its turn. The
   second counts the flags. The third prints the number of each turn, from this session on, in which the
   Storyteller made a roll of its own: look at what the client printed for those turns, which must show nothing of
   it, neither a line in brackets nor a number or a result in the narration.

8. **Then play part 6's step 8** on this save, with Claude Fable 5.2 as the thinker. Its opening is where the
   Storyteller asks for whatever the sheet still lacks.

Afterwards `unset ANTHROPIC_API_KEY`, and close the shell. Keep `"$WORK/v5_live"` if you mean to go on with the
chronicle. Delete the copy and the log: `rm -rf "$WORK"/v5_live_old "$WORK"/v5_live.log`.

### What to look for, and to report

- **What `carry` reported:** how many values and entities it kept, every `left out` line, and whether the new save
  played on without a hitch.
- **The new sheet:** whether the Storyteller asked for the ratings the new sheet added by itself, or only when you
  did; whether it kept the old ones; and whether `full_sheet` was set.
- **The people:** whether the narration still knows who the chronicle's people are, how they speak and what they
  are to the character, and any person or fact it got wrong.
- **The flags:** how many `[For the host: …]` lines this session gave, and how many of them were right.
- **Hidden rolls:** whether a roll of the Storyteller's own ever showed, as a line or in the narration's words.
- **The wait:** each turn's time to the first word and to the last. In December 2026, on Claude Opus 5.5, the
  whole narration took from 24 to 45 seconds, and 33 on average.
- The correction: whether the dice were the same, and whether the replay did as the note asked.
- Every notice, with its text (leave out a message about the account's credit), and whether `/retry` played the
  turn again.
- Every `Model use:` line. Leave the key out.

## How the costs were worked out

At the prices on [Anthropic's page](https://platform.claude.com/docs/en/about-claude/pricing), read on
23 December 2026, in US dollars for a million tokens:

| Model | Input | Written to the cache | Read from the cache | Output |
|---|---|---|---|---|
| Claude Opus 5.6, and Claude Opus 5.5 | 4 | 5 | 0.20 | 20 |
| Claude Fable 5.2 | 8 | 10 | 0.20 | 40 |

Two figures bound a turn of parts 1 to 5:

- **From above, about 8 cents:** what the live test of December 2026 paid a turn on Claude Opus 5.5, in a chronicle
  far larger than the sample.
- **From the sizes, 5.5 to 7.8 cents.** The engine counts a token for every three bytes. By that rule the fixed
  part of the sample's request is 4,495 tokens and the two-player example's 4,919, written to the cache once for
  about 2 cents, and again after any pause of more than 5 minutes; the rest of a thinker's first call is about 700;
  the narrator's whole request about 480. The live test's calls wrote 671 tokens each, on average, which is where
  most of the money goes: 1.3 cents a call. A turn makes two or three calls to the thinker, each of which sends
  what the ones before it said, and one to the narrator.

| Part | Turns | Calls: 3 or 4 a turn | Fixed part written | At 5.5 to 7.8 cents a turn | At 8 cents |
|---|---|---|---|---|---|
| 1 | 5 | 15 to 20 | twice | 0.32 to 0.44 | 0.40 |
| 2 | 9 | 27 to 36, and 2 summaries | three times | 0.58 to 0.79 | 0.72 |
| 3 | 5 | 15 to 20 | twice | 0.32 to 0.44 | 0.40 |
| 4 | 5 to 8 | 15 to 32 | twice | 0.32 to 0.68 | 0.40 to 0.64 |
| 5 | 6 to 8 | 18 to 32 | twice | 0.38 to 0.68 | 0.48 to 0.64 |
| **1 to 5** | **30 to 35** | **92 to 142** | | **1.91 to 3.01** | **2.40 to 2.80** |

The longer parts rest on the live test's own token counts, at today's prices:

- **Part 6, steps 1 to 7:** the December run came to about 3.30 dollars.
- **Part 7:** ten turns and a replay at 8 to 12 cents, the closing at 17, and 5 cents to write the chronicle's
  larger fixed part: 1.25 to 1.80.
- **Part 6, step 8:** an opening, four turns and a closing. With Claude Fable 5.2 as the thinker, and the narrator
  still on Claude Opus 5.6, a turn is 19 to 23 cents: 1.10 to 1.90. No live figure stands behind this one.
