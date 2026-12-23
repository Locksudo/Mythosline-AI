# Relay check (by hand)

This check plays the two-player example, `v5_coterie`, through the relay, `mythosline-relay`, in two browsers,
one for each player, **with no API key and at no cost**. The relay runs `mythosline serve` with `--scripted` on
the example's test case, `scenes/tests/coterie.toml`, so the Storyteller's replies and the dice come from the
test case and no model is called: each page must show exactly what the list below says. Nothing reaches the
network beyond the local machine.

It has four parts: the example's test case (steps 1 to 8); its test case of corrections,
`scenes/tests/corrections.toml`, with a correction recorded only, a turn played again, and the host closing the
session at the relay's terminal (steps 9 to 12); the status box, shown with a small fixture that has status
lines (step 13); and a small two-player experience, `night_ferry`, in which the Storyteller cannot be reached
three times: the opening, a player's turn and the closing are each put back, and each played again (steps 14 to
18). It takes about 40 minutes.

It is made on a **release's own archive**, unpacked, and not on a build. `RELEASE_CHECK.md`, beside this file, says
when a release needs it: once, on Windows. The same commands work on Linux. No automated test looks at what the
page shows; this check is how it is checked. `LIVE_CHECK.md` part 5 plays the same example through the relay
with a real model.

## Before you start

- **The archive.** Unpack the release's archive for your system, as the top-level `README.md` says under
  "Installing a release". The relay finds its page, `page.html`, in the archive by itself.
- **Two terminals.** The relay runs in the first and reads `/quit` from it; the other commands go in the second. On
  Windows, use the "MSYS2 UCRT64" shell, whose `grep` and `curl` the steps need; the programs are the archive's own.
- **Three variables**, in both terminals: `BIN` is the archive's `bin`, `EXAMPLES` its examples, and `WORK` a
  directory for the logs. On Windows, with the version you unpacked, where `README.md` puts it (`cygpath` writes
  your Windows directory with `/`):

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

  Then `"$BIN/mythosline-relay" --version` prints the version in the archive's name. Note it for the report.
- **No key.** Nothing here needs one, so take it out of the first terminal if it is there:
  `unset ANTHROPIC_API_KEY`.
- **The repository, for steps 13 to 18 alone.** They play two small experiences that the archive does not hold.
  In a clone of the repository, check out the candidate's tag, `git checkout v0.7.0-rc1`, and run the relay's
  commands of those steps from the clone's top directory. Nothing is built.
- **Two browsers** that keep nothing in common, one for Wren and one for Ash. On Windows, Wren's is Edge, and
  Ash's another, such as Firefox or Chrome. On Linux, any two, or one browser and a private window of it. Note
  each browser's name and version (in its About page).
- The check makes `relay_check.log`, `relay_check_2.log`, `relay_check_3.log`, `relay_check_4.log`,
  `relay_check_5.log` and `long_line.txt` in `$WORK`. Delete them first if they are left from an earlier run.

If the relay says that it cannot start the engine, write `"$BIN/mythosline.exe"` for the engine in its command, and
report that you had to.

## What each page shows

Written from what `mythosline serve --scripted` sends each player for this test case. "Wren's page" is the
page opened from the link printed for `character.wren`, and "Ash's page" the one for
`character.ash`.

How the page shows things:

- **The header**: the experience's name, then `You play wren. Players: wren, ash. A new session.`
  (or `You play ash. …`). A status line below it shows `Connecting to the relay…` until the stream
  opens, `Reconnecting to the relay…` while the browser reconnects, and why nothing more can be
  sent once the session is over.
- **A turn's heading**: each turn begins under a small grey heading with its number, `Turn 1`,
  `Turn 2` and so on; everything the turn adds to the log comes under it. (A session's opening and
  closing turns are headed `Turn <n>: the session opens` and `Turn <n>: the session closes`, but
  the example has no opening or closing turn; steps 14 to 18 show both.)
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
- **A correction** (steps 9 to 12): a box in italics with a bar down its left side, in the turn it
  corrects, such as `Corrected by wren: …`. When a turn is played again, its narration is struck
  through and kept, and below it come `Played again, corrected by wren: …` and the turn as it was
  played again.
- **A turn that was put back** (steps 14 to 18), because the Storyteller could not be reached: its
  heading gains ` (not played)`; its line, rolls and whispers stay, dimmed; the notice says why, not
  dimmed; and a button, **Play it again**, stands at its end on every page. The button is greyed on the
  page that pressed it until the relay's answer, and goes from every page once any turn begins. The
  turn that is played again comes below, under a heading of its own with the same number.
- **The status box**, above the line box: the player's own status lines, `<label>: <text>` each,
  replaced at each turn's end. The example lists no status lines, so its pages show no status box;
  step 13 shows one with a fixture that lists some.
- **The line box** at the bottom, labelled `Your line, as wren`. Enter or **Send** sends the line;
  a line that was accepted is cleared from the box. Beside **Send**, **Correct a turn** is greyed
  until a turn has been played; it opens a box below the line box, `Correct a turn: the turn's
  number, and what was wrong with it`, holding `Turn`, filled with the latest turn's number, a box
  for the note, **Send** and **Cancel**. A correction that was accepted closes the box.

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

Each turn adds these to the log, under its heading (`Turn 1` for the first turn, and so on), in this
order:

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

### Corrections and closing (`corrections.toml`, steps 9 to 12)

Written from what `mythosline serve --scripted` sends each player for `scenes/tests/corrections.toml`. The pages start as "At the start" says above,
with the same sheets, no status box, and **Correct a turn** greyed.

**Turn 1**, typed on Wren's page:
`I show Marcus the Prince's seal on my letter and ask to be let in.`

- Both pages: `Turn 1`; `wren: I show Marcus the Prince's seal on my letter and ask to be let in.`;
  `[action.check: normal 5 7 6; hunger 10 7]`; the narration
  `Marcus studies the seal under the lamp and nods Wren towards the door, but his eyes stay on the alley.`
- **Correct a turn** is no longer greyed. Neither sheet changes.

**Turn 2**, typed on Ash's page: `I wait in the shadows by the bins and watch the street.`

- Both pages: `Turn 2`; `ash: I wait in the shadows by the bins and watch the street.`; the
  narration `Ash waits in the shadows by the bins. The street is empty but for the rain.`

**Turn 3**, typed on Wren's page: `I ask Marcus, quietly, who he is really waiting for tonight.`

- Both pages: `Turn 3`; `wren: I ask Marcus, quietly, who he is really waiting for tonight.`;
  `[action.check: normal 8 8 10; hunger 9 3]`.
- Wren's page only: in her sheet, `knows` becomes `fact.prince, fact.marcus_debt` and flashes.
- Both pages: the narration
  `Marcus hesitates. "For a man of Lucien Grey's," he says at last. "I owe him blood."`
- The narration names Marcus's secret, so the engine flags it for the host: the relay's terminal
  prints `flag: turn 3: possible_leak: Lucien, Grey`. Neither page shows anything of the flag.

**Wren corrects turn 2**, with the note `Ash was under the lamp across the street, not by the bins.`

- Both pages, at the end of turn 2, below its narration:
  `Corrected by wren: Ash was under the lamp across the street, not by the bins.` Turn 2 is not
  played again: it is Ash's turn, not Wren's, and it is no longer the latest. Nothing else changes.

**Wren corrects turn 3**, with the note
`Marcus would never give up his secret to a stranger: that should have been exceptional, difficulty 5, and he names no one.`

- Both pages, in turn 3: the narration `Marcus hesitates. "For a man of Lucien Grey's," …` is struck
  through and stays; below it
  `Played again, corrected by wren: Marcus would never give up his secret to a stranger: that should have been exceptional, difficulty 5, and he names no one.`;
  then `[action.check: normal 8 8 10; hunger 9 3]`, the same dice, which against 5 now fail; and
  the narration `Marcus says nothing, but his eyes go to the door behind him.`
- Wren's page only: the turn played again taught her nothing, so in her sheet `knows` is
  `fact.prince` again and flashes. Ash's sheet does not change.

**The host types `/close`** at the relay's terminal.

- Both pages: `[The session is closed.]` (the example has no closing turn), then
  `[The session is over.]`; the status line under the header says `The session is over.`, and the
  line box, **Send** and **Correct a turn** are greyed out.

### Turns put back (`night_ferry`, steps 14 to 18)

Written from what `mythosline serve --scripted` sends each player for
`relay/tests/experiences/night_ferry/scenes/tests/put_back.toml`. The players are Ada and Finn. "Ada's
page" is the page opened from the link printed for `character.ada`, and "Finn's page" the one for
`character.finn`.

**At the start**, before anything is typed, both pages show:

- `Playing The Night Ferry (scene.crossing).`
- `Turn 1: the session opens (not played)`; dimmed, `[action.cast_off: nerve 1; nerve 6]`;
  `[The Storyteller could not be reached: timed out]`; and the button **Play it again**.
- The line box, **Send** and **Correct a turn** are greyed, and the line box's label says
  `The session has not opened yet.`
- Ada's sheet holds `name` Ada Quill, `nerve` 4 and `secret` The parcel under your coat is not yours.
  Her status box holds `Nerve: 4` and `Crossings: 0`. (The die of 1 cost her a point of nerve, and
  putting the turn back gave it back.) Finn's sheet holds `name` Finn Marsh, `nerve` 3 and `secret` You
  cannot swim.; his status box, `Nerve: 3` and `Crossings: 0`.

**The opening, played again:**

- Both pages: the button goes. Below comes `Turn 1: the session opens`, with
  `[action.cast_off: nerve 1; nerve 6]`, the same dice, and the narration
  `The rope goes taut, and the bank slides away behind you into the dark.`
- The line box works, and its label is `Your line, as ada` or `Your line, as finn`. In Ada's sheet
  `nerve` becomes 3 and flashes, and her status box holds `Nerve: 3`.

**Finn's line, put back**, typed on Finn's page:
`I lean out over the rail to see what is following us.`

- Both pages: `Turn 2 (not played)`; dimmed,
  `finn: I lean out over the rail to see what is following us.` and `[action.dare: nerve 5 6 1]`; then
  `[The Storyteller could not be reached: the connection was lost]` and **Play it again**.
- Finn's page only, dimmed, after the action: the whisper `Whisper for finn (only you see this)` /
  `Something pale turns over, just under the water, and it is keeping pace with you.`
- The line box still works on both pages. Finn's `nerve` is still 3.

**Finn's line, played again:**

- Both pages: the button goes. Below comes `Turn 2`, with Finn's line, `[action.dare: nerve 5 6 1]`,
  the same dice, on Finn's page the same whisper, and the narration
  `Finn leans out over the rail, looks down for a long moment, and steps back without a word.`
- In Finn's sheet `nerve` becomes 2 and flashes, and his status box holds `Nerve: 2`.

**The closing, put back:**

- Both pages: `Turn 3: the session closes (not played)`; dimmed, `[action.land]`;
  `[The Storyteller could not be reached: timed out]`; and **Play it again**. The line box and
  **Correct a turn** still work, and both status boxes still hold `Crossings: 0`.

**The closing, played again:**

- Both pages: the button goes. Below comes `Turn 3: the session closes`, with `[action.land]` and the
  narration `The ferry grounds on the far bank as the sky begins to pale.`; both status boxes hold
  `Crossings: 1`. Then `[The session is over.]`; the status line under the header says
  `The session is over.`, and the line box, **Send** and **Correct a turn** are greyed.

## Steps

1. **Start the relay and join both seats.** In the first terminal:

   ```
   rm -f "$WORK/relay_check.log"
   "$BIN/mythosline-relay" --port 0 --log "$WORK/relay_check.log" "$BIN/mythosline" "$EXAMPLES/v5_coterie" --scripted "$EXAMPLES/v5_coterie/scenes/tests/coterie.toml"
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
     head -c 4001 /dev/zero | tr '\0' x > "$WORK/long_line.txt"
     ```

     Open it in Ash's browser (its address is `file:///C:/Temp/long_line.txt` on Windows, and
     `file:///tmp/long_line.txt` on Linux), select all of it, copy it, paste it into Ash's box and
     press Enter. Ash's page shows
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
   grep -c '^> ' "$WORK/relay_check.log"
   grep -c '^< {"type":"turn_end"' "$WORK/relay_check.log"
   grep -c '"kind":"bad_message"' "$WORK/relay_check.log"
   grep -o '"digest":"[0-9a-f]*"' "$WORK/relay_check.log" | tail -1
   ```

   They print `5` (the four turns and the line of spaces; the lines the relay refused itself never
   reached the engine), `8` (each turn's end, once for each player), `1`, and
   `"digest":"b9a48922b76b1a43"`, the state digest that
   `"$BIN/mythosline" test "$EXAMPLES/v5_coterie"` prints for `scenes/tests/coterie.toml`.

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
   rm -f "$WORK/relay_check_2.log"
   "$BIN/mythosline-relay" --port 0 --log "$WORK/relay_check_2.log" "$BIN/mythosline" "$EXAMPLES/v5_coterie" --scripted "$EXAMPLES/v5_coterie/scenes/tests/coterie.toml"
   ```

   Play turns 1 and 2 as in step 2, then press **Ctrl+C** in the first terminal. The same as in
   step 6: both pages show that the session is over and do not reconnect, and `echo $?` prints `0`.
   Then

   ```
   grep -c '^> ' "$WORK/relay_check_2.log"
   grep -c '^< {"type":"turn_end"' "$WORK/relay_check_2.log"
   ```

   print `2` and `4`: the engine played every line already sent, each to its end.

### Windows only: a real Windows console

The UCRT64 shell's own window may not be a Windows console, and Ctrl+C reaches a program
differently in one, so on Windows also end a session from `cmd.exe` (or a Command Prompt tab in
Windows Terminal).

8. In `cmd.exe`, with the version you unpacked:

   ```
   set ARCHIVE=%USERPROFILE%\Mythosline\mythosline-0.7.0-rc1-windows-x86_64
   set BIN=%ARCHIVE%\bin
   set EXAMPLES=%ARCHIVE%\share\mythosline\examples
   "%BIN%\mythosline-relay.exe" --port 0 --log C:\Temp\relay_check_3.log "%BIN%\mythosline.exe" "%EXAMPLES%\v5_coterie" --scripted "%EXAMPLES%\v5_coterie\scenes\tests\coterie.toml"
   ```

   Open the two links, play turns 1 and 2, and press **Ctrl+C**. The same as in step 7: both pages show
   that the session is over, and `echo %ERRORLEVEL%` prints `0`. Then, in the UCRT64 shell,

   ```
   grep -c '^> ' "$WORK/relay_check_3.log"
   grep -c '^< {"type":"turn_end"' "$WORK/relay_check_3.log"
   ```

   print `2` and `4`.

   Then run it once more, play turn 1, and press **Ctrl+Break** instead. The design expects the
   same ending as Ctrl+C. When the relay was built it was noted, but not tried on a console, that
   Ctrl+Break, unlike Ctrl+C, also reaches the engine itself and ends it at once: if so, the pages
   still show that the session is over, but `echo %ERRORLEVEL%` prints a large negative number,
   such as `-1073741510`, in place of `0`. Report which you see.

### Corrections and closing

9. **Start the relay on the test case of corrections.** In the first terminal:

   ```
   rm -f "$WORK/relay_check_4.log"
   "$BIN/mythosline-relay" --port 0 --log "$WORK/relay_check_4.log" "$BIN/mythosline" "$EXAMPLES/v5_coterie" --scripted "$EXAMPLES/v5_coterie/scenes/tests/corrections.toml"
   ```

   Open the two new links, Wren's in one browser and Ash's in the other. Each page shows what "At
   the start" says, and no status box: the example lists no status lines. **Correct a turn** is
   greyed on both.

10. **Play the three turns.** Type turn 1's line, from the list for `corrections.toml`, into Wren's
    box, turn 2's into Ash's and turn 3's into Wren's, each once the turn before it has ended, and
    compare both pages with the list after each. After turn 3 the relay's terminal prints
    `flag: turn 3: possible_leak: Lucien, Grey`, and neither page shows anything new for it.

11. **Correct two turns.**

    - First a correction the relay refuses itself, from the second terminal, with Wren's link in a
      variable as in step 3:

      ```
      WREN=http://127.0.0.1:<port>/play/<key>
      curl -s -o /dev/null -w '%{http_code}\n' -H 'Content-Type: application/json' --data-binary '{"turn":0,"note":"Wrong."}' "$WREN/correct"
      ```

      It prints `400`, and Wren's page shows
      `[The relay refused your line: The correction could not be read: give a turn number and a note.]`;
      Ash's page shows nothing new.
    - On Wren's page, click **Correct a turn**. A box opens below the line box, with `3` in `Turn`.
      Change it to `2`, type turn 2's note from the list into the note box and press Enter. The box
      closes, and both pages show the correction at the end of turn 2, as the list says. Click
      **Correct a turn** again, and **Cancel**: the box closes and nothing is sent.
    - On Wren's page, click **Correct a turn** again (`Turn` holds `3`), type turn 3's note from the
      list and click **Send**. Both pages show turn 3 played again, as the list says: the first
      narration struck through, and the second below it. Wren's `knows` flashes back to
      `fact.prince`.
    - Reload Ash's page: it shows the whole session again, the correction in turn 2 and the
      struck-through narration in turn 3 included, and the same sheet.

12. **Close the session with `/close`.** In the first terminal, type `/close` and press Enter. Both
    pages show what the list says for the close, and do not reconnect. The relay prints nothing
    more and ends by itself, without `/quit`; `echo $?` prints `0`. Then

    ```
    grep -c '^> ' "$WORK/relay_check_4.log"
    grep -c '^> {"type":"correct"' "$WORK/relay_check_4.log"
    grep -c '^< {"type":"flag"' "$WORK/relay_check_4.log"
    grep -o '"digest":"[0-9a-f]*"' "$WORK/relay_check_4.log" | tail -1
    ```

    print `6` (the three turns, the two corrections and the close; the correction the relay refused
    never reached the engine), `2`, `1`, and `"digest":"c00a476466d1cbfc"`, the state digest
    `"$BIN/mythosline" test "$EXAMPLES/v5_coterie"` prints for `scenes/tests/corrections.toml`.

13. **The status box.** The example lists no status lines, so this step uses a small fixture of the
    automated tests that does, `tests/cli/fixtures/status`, with no log. From here on, run the relay's
    commands from the top directory of the repository, at the candidate's tag:

    ```
    "$BIN/mythosline-relay" --port 0 "$BIN/mythosline" tests/cli/fixtures/status --scripted tests/cli/fixtures/status/scenes/tests/flagged.toml
    ```

    Open the two links. Above the line box, Wren's page shows a box holding `Hunger: 1`,
    `Clan: Toreador` and `Scene: The Alley`, one a line, each label in bold; Ash's holds `Hunger: 2`,
    `Clan: Nosferatu` and `Scene: The Alley`. Neither shows a line for Marcus, whom no player sees.
    Type `I knock at the stage door.` into Wren's box and press Enter: on Wren's page, `Hunger: 1`
    becomes `Hunger: 2` once the turn ends, and `hunger` in her sheet flashes; Ash's box does not
    change. The relay's terminal prints `flag: turn 1: unrecorded: Lisbon`. Type `/quit` in the
    first terminal to end it.

### Turns put back

Compare each step with the list for `night_ferry` above.

14. **Start the relay on a session whose opening is put back.** In the first terminal:

    ```
    rm -f "$WORK/relay_check_5.log"
    "$BIN/mythosline-relay" --port 0 --log "$WORK/relay_check_5.log" "$BIN/mythosline" relay/tests/experiences/night_ferry --scripted relay/tests/experiences/night_ferry/scenes/tests/put_back.toml
    ```

    Open the two links, Ada's in the browser Wren had and Finn's in the other. Each page shows what "At
    the start" says: the opening was not played, and nothing can be typed. On Finn's page, press **Play
    it again**: both pages show the opening played again.

15. **A turn put back, and asked for on the other player's page.** Type Finn's line into Finn's box and
    press Enter. Both pages show it put back, each with the button. Reload Ada's page: it shows the
    whole session again, the button included, exactly as it did. On Ada's page, press **Play it again**:
    both pages show Finn's turn played again, and the button has gone from both.

16. **A retry with nothing to play again.** In the first terminal, type `/retry` and press Enter. The
    relay prints one line and neither page shows anything new:

    ```
    mythosline-relay: the engine refused the host's retry: {"type":"error","kind":"bad_message","text":"no turn is waiting to be played again"}
    ```

17. **A closing put back, which ends nothing.** In the first terminal, type `/close` and press Enter.
    Both pages show the closing put back, and the relay goes on running. On Ada's page, click **Correct a
    turn** (`Turn` holds `2`), type `Finn was at the stern, not the rail.` into the note box and press
    Enter: both pages show `Corrected by ada: Finn was at the stern, not the rail.` at the end of turn 2
    as it was played, not of `Turn 2 (not played)`, and the button stays under the closing. Then, in the
    first terminal, type `/retry` and press Enter. Both pages show the closing played again and that the
    session is over, and do not reconnect. The relay prints nothing more and ends by itself; `echo $?`
    prints `0`.

18. **The log.**

    ```
    grep '^> ' "$WORK/relay_check_5.log"
    grep -c '^< {"type":"turn_end".*"put_back":true' "$WORK/relay_check_5.log"
    grep -c '^< {"type":"turn_end".*"put_back":false' "$WORK/relay_check_5.log"
    grep -o '"digest":"[0-9a-f]*"' "$WORK/relay_check_5.log" | tail -1
    ```

    The first prints the seven lines the relay sent the engine, in order:

    ```
    > {"type":"retry"}
    > {"type":"turn","player":"character.finn","text":"I lean out over the rail to see what is following us."}
    > {"type":"retry"}
    > {"type":"retry"}
    > {"type":"close"}
    > {"type":"correct","player":"character.ada","turn":2,"note":"Finn was at the stern, not the rail."}
    > {"type":"retry"}
    ```

    The next two print `6` and `6`: three turns put back and three played, each once for each player. The
    last prints `"digest":"74332ae65fa30270"`, the state digest
    `"$BIN/mythosline" test relay/tests/experiences/night_ferry` prints for
    `scenes/tests/put_back.toml`.

Afterwards stop any relay still running, and delete the logs and the long line:
`rm -f "$WORK"/relay_check*.log "$WORK"/long_line.txt`. No key was used, so there is none to take out.

## What to report

- the version, the system, and the browser used for each page, with its version;
- each step's result, and any difference from the list in "What each page shows": a line, action,
  whisper, notice or sheet value missing from a page, shown on the wrong page, or in a different
  order;
- step 4's four lines, step 7's two, step 12's four and step 18's ten;
- the exit codes of steps 6, 7, 12 and 17, and on Windows step 8's, for Ctrl+C and for Ctrl+Break;
- the lines the relay printed on its terminal in steps 10 and 13 (one flag each) and in step 16;
- anything the page showed that the list does not mention, such as a message in the status line.
