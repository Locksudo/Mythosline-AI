# Relay check (by hand)

This check plays the two-player example, `examples/v5_coterie`, through the relay, `engine-relay`,
in two browsers, one for each player, with no API key. It proves the stage-five condition "the page
is played by hand in two browsers against the relay running the same scripted test case, with no
API key". The relay runs `engine serve` with `--scripted` on the example's test case,
`examples/v5_coterie/scenes/tests/coterie.toml`, so the Storyteller's replies and the dice come from
the test case and no model is called: each page must show exactly what the list below says.
Nothing reaches the network beyond the local machine. It takes about fifteen minutes on each
platform.

The page is `relay/page.html`. The build copies it beside the relay, as `build/page.html`, and the
relay serves it at each player's link. No automated test looks at what the page shows; this check
is how it is checked. `LIVE_CHECK.md` part 5 plays the same example through the relay against the
Anthropic API.

## Before you start

- Build as the top-level `README.md` says, and check `ctest --test-dir build -L relay` passes. A
  build without libcurl (`-DENGINE_ANTHROPIC=OFF`) will do, since nothing here calls a model. The
  build makes `build/engine-relay` and `build/page.html`.
- Run every command from the repository root. You need two terminals there: the relay runs in the
  first and reads `/quit` from it; the other commands go in the second.
- You need two browsers that keep nothing in common, one for Wren and one for Ash: two different
  browsers, such as Firefox and Chrome, or one browser and a private window of it. Note each
  browser's name and version (in its About page).
- The check makes `/tmp/relay_check.log`, `/tmp/relay_check_2.log` and `/tmp/long_line.txt` on
  Linux, and the same files under `C:/Temp` on Windows, where `C:/Temp` must exist (`mkdir -p
  C:/Temp` in the UCRT64 shell). Delete them first if they are left from an earlier run.

## What each page shows

Written from what `engine serve --scripted` sends each player for this test case: every message is
in `tests/acceptance/expected_coterie_served.jsonl`, once for each `viewer`. "Wren's page" is the
page opened from the link printed for `character.wren`, and "Ash's page" the one for
`character.ash`.

How the page shows things:

- **The header**: the experience's name, then `You play wren. Players: wren, ash. A new session.`
  (or `You play ash. …`). A status line below it shows `Connecting to the relay…` until the stream
  opens, `Reconnecting to the relay…` while the browser reconnects, and why nothing more can be
  sent once the session is over.
- **A player's line**: a shaded box holding the speaker's name in bold, a colon and the line, such
  as `wren: I walk up to …`. Lines from the page's own player are shaded a little differently.
- **Narration**: plain text, shown as it arrives and replaced by the turn's whole narration when
  the turn ends. With the scripted test case each turn arrives at once.
- **An action**: a small line in brackets, in a fixed-width font, with its rolls, as the text
  client shows it, such as `[action.check: normal 7 2 9; hunger 6 4]`.
- **A notice**: a line in brackets in the same font, such as
  `[The Storyteller's reply was cut short.]`.
- **A whisper**: a box with a dashed border, headed `Whisper for wren (only you see this)`, with the
  whisper's text in italics below.
- **A refusal**: a line in brackets with a bar down its left side, such as
  `[The relay refused your line: The line is empty.]`.
- **The sheet**: `Your sheet (wren)`, every value of the player's own character, by name. It sits
  beside the log in a wide window and is folded above it in a narrow one (under 720 pixels wide;
  click its title to open it). A value that changes flashes yellow for a moment.
- **The line box** at the bottom, labelled `Your line, as wren`. Enter or **Send** sends the line;
  a line that was accepted is cleared from the box.

At the start, both pages show the header and one line in the log:

```
Playing V5 Coterie: Two at the Gate (scene.elysium_gate).
```

Wren's sheet holds these seventeen values, in this order: `attribute.charisma` 3,
`attribute.resolve` 2, `attribute.wits` 2, `clan` Toreador, `concept` A neonate courier carrying a
sealed letter that must reach the Prince tonight, `health_aggravated` 0, `health_max` 6,
`health_superficial` 0, `hunger` 2, `knows` fact.prince, `name` Wren Castell, `skill.awareness` 1,
`skill.intimidation` 1, `skill.persuasion` 2, `willpower_aggravated` 0, `willpower_max` 5,
`willpower_superficial` 0.

Ash's sheet holds the same names with Ash's values: `attribute.charisma` 2, `attribute.resolve` 2,
`attribute.wits` 3, `clan` Nosferatu, `concept` An informant who knows the city's back ways,
`health_aggravated` 0, `health_max` 7, `health_superficial` 0, `hunger` 1, `knows` fact.prince,
`name` Ash Mercer, `skill.awareness` 3, `skill.intimidation` 2, `skill.persuasion` 1,
`willpower_aggravated` 0, `willpower_max` 4, `willpower_superficial` 0.

Neither page shows the other character's clan, or anything about Marcus, anywhere.

Each turn adds these to the log, in this order:

**Turn 1**, typed on Wren's page:
`I walk up to the gatekeeper and show him the Prince's seal on my letter.`

- Both pages: `wren: I walk up to the gatekeeper and show him the Prince's seal on my letter.`;
  `[action.check: normal 7 2 9; hunger 6 4]`; the narration
  `Marcus turns the letter over and studies the seal under the lamp. Then he looks past Wren, to the shadows by the bins. "Your friend may come out too," he says. "I see well enough in the dark."`
- Neither sheet changes. (The Storyteller sets Marcus's attitude, which no player is sent.)

**Turn 2**, typed on Ash's page:
`I stay in the shadows by the bins and let my senses open, watching Marcus.`

- Both pages: `ash: I stay in the shadows by the bins and let my senses open, watching Marcus.`
- Ash's page only, after that line: `[action.sense: normal 9 6 3 8 2; hunger 5]`, then the whisper
  `Whisper for ash (only you see this)` /
  `Under his calm, Marcus is afraid, and not of you: his eyes keep going to the door behind him.`
- Both pages: the narration `Ash studies the gatekeeper for a long moment, and says nothing.`
- On Wren's page nothing comes between Ash's line and the narration. Neither sheet changes.

**Turn 3**, typed on Wren's page:
`I ask Marcus, quietly, who he is really waiting for tonight.`

- Both pages: `wren: I ask Marcus, quietly, who he is really waiting for tonight.`
- Wren's page only, after that line: the whisper `Whisper for wren (only you see this)` /
  `A man in a long coat across the street has been watching you since you arrived.`; and in Wren's
  sheet, `knows` becomes `fact.prince, fact.marcus_debt` and flashes.
- Both pages: the narration, cut off part-way as the test case means it to be,
  `Marcus is quiet for a moment too long. "I wait for whoever the Prince`, then the notice
  `[The Storyteller's reply was cut short.]`
- No action line on either page: the two actions this turn calls are seen by no player. Ash's
  sheet does not change.

**Turn 4**, typed on Ash's page:
`I step out of the shadows and tell Wren, loudly, that we are leaving.`

- Both pages: `ash: I step out of the shadows and tell Wren, loudly, that we are leaving.`;
  `[action.contest: actor_normal 8 3 6; actor_hunger 4; target_normal 2; target_hunger 7 3]`; the
  narration
  `Wren starts to argue, but the long night is in her, and she gives way. Marcus watches the two of you go back up the alley, and does not call after you.`
- In Wren's sheet, `willpower_superficial` becomes `1` and flashes. Ash's sheet does not change:
  Ash's page is sent Wren's new value too, but the sheet shows only Ash's own.

## Steps (Linux, and Windows in the MSYS2 UCRT64 shell)

On Windows, use the "MSYS2 UCRT64" shell, the paths under `C:/Temp` wherever `/tmp/relay_check.log`,
`/tmp/relay_check_2.log` and `/tmp/long_line.txt` appear, and `./build/engine.exe` wherever the
relay's command line has `./build/engine`. Open Wren's page in Edge and Ash's in another browser,
such as Firefox or Chrome.

1. **Start the relay and join both seats.** In the first terminal:

   ```
   rm -f /tmp/relay_check.log
   ./build/engine-relay --port 0 --log /tmp/relay_check.log ./build/engine examples/v5_coterie --scripted examples/v5_coterie/scenes/tests/coterie.toml
   ```

   `--port 0` lets the system choose a free port. The relay prints two lines and waits:

   ```
   character.wren http://127.0.0.1:<port>/play/<key>
   character.ash http://127.0.0.1:<port>/play/<key>
   ```

   where each `<key>` is 32 hexadecimal digits. Open Wren's link in one browser and Ash's in the
   other. Each page shows what "At the start" says above, and the status line under the header is
   empty once the stream has opened. Make one of the two windows narrow (under 720 pixels): its
   sheet folds above the log, and opens when its title is clicked.

2. **Play the first two turns.** Type turn 1's line, word for word as the list gives it, into
   Wren's box and press Enter, then turn 2's into Ash's box. After each turn, compare both pages
   with the list. The box a line was typed in is empty again.

3. **Lines that are refused.**

   - In Wren's box, press Enter with the box empty, then type five spaces and press Enter: nothing
     is sent, nothing new shows on either page, and the spaces stay in the box. Clear it.
   - Make a line of 4,001 bytes in the second terminal:

     ```
     head -c 4001 /dev/zero | tr '\0' x > /tmp/long_line.txt
     ```

     Open it in Ash's browser (its address is `file:///tmp/long_line.txt`, or
     `file:///C:/Temp/long_line.txt` on Windows), select all of it, copy it, paste it into Ash's
     box and press Enter. Ash's page shows
     `[The relay refused your line: The line is longer than 4,000 bytes.]` and the line stays in
     the box; Wren's page shows nothing new. Clear Ash's box.
   - The page never sends an empty or blank line, so send two from the second terminal, with
     `curl` (Windows 10 and later include it), to see how a refusal reaches only its own page.
     First put Wren's link, as the relay printed it, in a variable:

     ```
     WREN=http://127.0.0.1:<port>/play/<key>
     curl -s -o /dev/null -w '%{http_code}\n' --data-binary '     ' "$WREN/line"
     curl -s -o /dev/null -w '%{http_code}\n' --data-binary '' "$WREN/line"
     ```

     The first prints `202`: the relay passes the line on and the engine refuses it, so Wren's
     page shows `[The engine refused a line: a turn's text is empty]`. The second prints `400`:
     the relay refuses it itself, and Wren's page shows
     `[The relay refused your line: The line is empty.]`. Ash's page shows neither.

4. **Reload, leave and come back.**

   - Reload Wren's page. It shows the whole session again from the start: the same lines in the
     same order, the two refusals from step 3 included, and the same sheet.
   - Close Ash's browser altogether (or its private window). Type turn 3's line into Wren's box and
     press Enter: Wren's page shows turn 3 as the list says.
   - Open Ash's link again in that browser. Ash's page shows everything from the start: turns 1 to
     3 as the list says, with Ash's refusal of the 4,001-byte line between turns 2 and 3.
   - Type turn 4's line into Ash's box and press Enter, and compare both pages with the list.

   Then, in the second terminal, the relay's log:

   ```
   grep -c '^> ' /tmp/relay_check.log
   grep -c '^< {"type":"turn_end"' /tmp/relay_check.log
   grep -c '"kind":"bad_message"' /tmp/relay_check.log
   grep -o '"digest":"[0-9a-f]*"' /tmp/relay_check.log | tail -1
   ```

   They print `5` (the four turns and the line of spaces; the lines the relay refused itself never
   reached the engine), `8` (each turn's end, once for each player), `1`, and
   `"digest":"b9a48922b76b1a43"`, the state digest `./build/engine test examples/v5_coterie` prints
   for `scenes/tests/coterie.toml`.

5. **A key the relay did not make.** Copy Wren's link and change the last character of its key,
   such as a `0` to a `1`, and open it. The browser shows the relay's 404 Not Found, which has no
   content: Chrome and Edge show their own "HTTP ERROR 404" page, Firefox a blank page. Nothing of
   the game shows.

6. **End the session with `/quit`.** In the first terminal, type `/quit` and press Enter. Both
   pages add `[The session is over.]` to the log, the status line says `The session is over.`, and
   the box and **Send** are greyed out. Wait ten seconds: the status line does not change to
   `Reconnecting to the relay…`. The relay prints nothing more and ends; `echo $?` prints `0`.

7. **End it with Ctrl+C.** Start the relay again with a new log, and open the two new links (the
   pages from step 6 belong to the session that ended):

   ```
   rm -f /tmp/relay_check_2.log
   ./build/engine-relay --port 0 --log /tmp/relay_check_2.log ./build/engine examples/v5_coterie --scripted examples/v5_coterie/scenes/tests/coterie.toml
   ```

   Play turns 1 and 2 as in step 2, then press **Ctrl+C** in the first terminal. The same as in
   step 6: both pages show that the session is over and do not reconnect, and `echo $?` prints `0`.
   Then

   ```
   grep -c '^> ' /tmp/relay_check_2.log
   grep -c '^< {"type":"turn_end"' /tmp/relay_check_2.log
   ```

   print `2` and `4`: the engine played every line already sent, each to its end.

### Windows only: a real Windows console

The UCRT64 shell's own window may not be a Windows console, and Ctrl+C reaches a program
differently in one, so on Windows also end a session from `cmd.exe` (or a Command Prompt tab in
Windows Terminal).

8. In `cmd.exe`, from the repository root:

   ```
   set PATH=C:\msys64\ucrt64\bin;%PATH%
   build\engine-relay.exe --port 0 --log C:/Temp/relay_check_3.log build/engine.exe examples/v5_coterie --scripted examples/v5_coterie/scenes/tests/coterie.toml
   ```

   (The first line lets Windows find the UCRT64 libraries the programs need.) Open the two links,
   play turns 1 and 2, and press **Ctrl+C**. The same as in step 7: both pages show that the
   session is over, and `echo %ERRORLEVEL%` prints `0`. Then, in the UCRT64 shell,

   ```
   grep -c '^> ' C:/Temp/relay_check_3.log
   grep -c '^< {"type":"turn_end"' C:/Temp/relay_check_3.log
   ```

   print `2` and `4`.

   Then run it once more, play turn 1, and press **Ctrl+Break** instead. The design expects the
   same ending as Ctrl+C. When the relay was built it was noted, but not tried on a console, that
   Ctrl+Break, unlike Ctrl+C, also reaches the engine itself and ends it at once: if so, the pages
   still show that the session is over, but `echo %ERRORLEVEL%` prints a large negative number,
   such as `-1073741510`, in place of `0`. Report which you see.

Afterwards stop any relay still running and delete the logs and `/tmp/long_line.txt` (the files
under `C:/Temp` on Windows, `relay_check_3.log` among them).

## What to report

For each platform, and say which:

- the browsers used for each page, with their versions (on Windows, Edge and the other one);
- each step's result, and any difference from the list in "What each page shows": a line, action,
  whisper, notice or sheet value missing from a page, shown on the wrong page, or in a different
  order;
- step 4's four lines, and step 7's two;
- the exit codes of steps 6 and 7, and on Windows step 8's, for Ctrl+C and for Ctrl+Break;
- anything the page showed that the list does not mention, such as a message in the status line.
