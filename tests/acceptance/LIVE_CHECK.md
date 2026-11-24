# Live check of stage one (by hand)

The automated acceptance tests (`ctest -L acceptance`) never reach the network. This check is the
one that does: a person with an Anthropic API key plays the sample experience with `engine play`,
stops, and continues the session, on each platform. It proves the stage-one condition "a session
played with `play` against the Anthropic backend can be saved, the program stopped, and the session
loaded and continued". On Windows it also tries what BRIEF-S1-09 could not test without a person:
non-ASCII text typed into a real Windows console, and Ctrl+Z as the end of input.

It makes a dozen or so model calls, which are charged to the key.

## Before you start

- Build in Release with the Anthropic backend (the default; a build made with
  `-DENGINE_ANTHROPIC=OFF` cannot play), and check `ctest --test-dir build` passes.
- Run every command from the repository root.
- Your key goes only into the environment variable, never into a file, a commit or a transcript.
  Below it is written `<your key>`.
- Choose a save directory that does not exist yet: `/tmp/v5_save` on Linux, `C:/Temp/v5_save` on
  Windows (it is created). A directory that exists and is not empty is refused.

## Steps (Linux, and Windows in the MSYS2 UCRT64 shell)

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

## Windows only: a real Windows console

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

## What to report

For each platform: a short transcript of steps 2, 4 and 5 (what you typed, the engine's lines and
the gist of the narration), which of the four `log.jsonl` line types step 3 found, and on Windows
the results of step 6. Leave the key out.
