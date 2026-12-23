# App check (by hand)

The app's automated tests run on a display that nobody sees. This check covers what only a person at a real
screen can judge: that the app starts and plays there, how it looks, whether it can be used without a mouse, and
what a screen reader says. It belongs to the app's first stage. That stage is done when this check has been made
and what it found has been dealt with.

| Part | What it covers | Cost | Time |
|---|---|---|---|
| 1 | Before you begin: installing and building | none | 20 min, most of it waiting |
| 2 | It starts | none | 10 min |
| 3 | A scripted scene | none | 15 min |
| 4 | How it looks | none | 20 min |
| 5 | Without a mouse, and by ear | none | 30 min |
| 6 | A real session, **which costs money** | about 60 US cents | 30 min |

**Parts 1 to 5 use no API key, call no model and cost nothing.** They play scenes whose dice and replies were
written in advance. Part 6 plays with a real model, on your own key. It is for the project's owner alone, and it
says so again before it starts.

Make the check on Windows 10 or 11. Step 21 needs Ubuntu 24.04 as well, and the rest works there too.

## Writing down what you saw

This repository is public, so **fill in a copy that is outside it**: step 3 makes one. Under each step, write
`as described` or what you saw instead, after **Seen:**. Leave out your key, your name and your own directories.

| | |
|---|---|
| Date | |
| Commit (step 1) | |
| Version of Qt (step 2) | |
| System, such as Windows 11 24H2 | |
| Screen: its size, and its scale in the system's settings | |

If a step does not go as described, go on with the next one unless it says otherwise, and report it at the end.

## Part 1: before you begin

**On Windows, choose a shell first.** Either will do, for the whole check:

- **PowerShell.** It does not find MSYS2's programs by itself, so in every window you open, start with this line
  (written for MSYS2 in its usual place, `C:\msys64`):

  ```
  $env:Path = "C:\msys64\ucrt64\bin;C:\msys64\usr\bin;" + $env:Path
  ```

- **The "MSYS2 UCRT64" shell**, from the Start menu. It needs no such line.

Every command works in both, but for those of steps 3, 27 and 34, which are given for each.

**1. The source.** This check is of the latest `main`, and not of a release: no release's archive holds the app. In a
new directory of your choice:

```
git clone https://github.com/Locksudo/Mythosline-AI.git app-check
cd app-check
git rev-parse --short HEAD
```

The last line prints the commit, for the table above. Run every later command from this directory.

**Seen:**

**2. What to install, and the build.** Install what the build needs. (These two lines are for Windows. Ubuntu's are
in step 21.)

```
pacman -S --needed mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-ninja mingw-w64-ucrt-x86_64-curl-winssl mingw-w64-ucrt-x86_64-qt6-base
pacman -Q mingw-w64-ucrt-x86_64-qt6-base
```

`curl-winssl` takes the place of MSYS2's `curl` package: say yes if `pacman` asks whether to remove `curl` or
`libssh2`. The second line prints Qt's version, for the table. Then build the app, and run its tests:

```
cmake -S . -B build-app -G Ninja -DCMAKE_BUILD_TYPE=Release -DENGINE_APP=ON
cmake --build build-app
ctest --test-dir build-app --output-on-failure -L app
```

The build takes about ten minutes, by itself. You should see no warning from the compiler, and at the end a line that
starts `100% tests passed`. No window opens while the tests run.

**Seen:**

**3. No key, a place for your notes, and a shorter name.** In the same window. In PowerShell:

```
Remove-Item Env:ANTHROPIC_API_KEY -ErrorAction SilentlyContinue
$WORK = "C:\Temp"
New-Item -ItemType Directory -Force $WORK | Out-Null
Copy-Item app\APP_CHECK.md $WORK
$LAMP = "app\tests\data\lamplighter"
```

In the UCRT64 shell:

```
unset ANTHROPIC_API_KEY
WORK=C:/Temp
mkdir -p "$WORK"
cp app/APP_CHECK.md "$WORK/"
LAMP=app/tests/data/lamplighter
```

On Linux the same as in the UCRT64 shell, with `WORK=/tmp/app-check-notes`. This takes the key out of this one window,
and out of nothing else. Open the copy in `$WORK` and fill that one in. If you open another window later, do this step
again there, without the line that copies `APP_CHECK.md`, which would write over your notes.

`$LAMP` is the Lamplighter, a tiny game that the app's own tests play.

**Seen:**

## Part 2: it starts

**4. The first start.** Count the seconds from Enter until the window can be used:

```
./build-app/mythosline-app
```

You should see one window, named *Mythosline*, with *Play* and *Settings* at its left and "Start or continue a game"
beside them, and both boxes empty. On Windows, no other window opens beside it, and no black console window flashes
up. PowerShell takes the next command at once; the other shells wait until the window is closed.

**Seen:** &nbsp;&nbsp;&nbsp; **Seconds:**

**5. The second start.** Close the window, run the same command again, and count again. The first start of all can
take several seconds longer on Windows.

**Seen:** &nbsp;&nbsp;&nbsp; **Seconds:**

**6. The folder picker.** Press *Choose…* beside *Game folder*. The system's own picker should open: on Windows, the
same as in any other program. Press *Cancel*: the box is still empty. Press *Choose…* again, go to this directory,
then `examples`, and choose `v5_coterie`. Its path should now be in the box.

**Seen:**

**7. A start that is refused.** (If you left step 6 out, type `examples/v5_coterie` in *Game folder* first.) In *Save
folder*, in place of what the app suggests, type a folder that does not exist yet, such as `C:\Temp\no-such-game` (on
Linux, `/tmp/no-such-game`). The app should say "A new game will start in this folder." Press *Start*. It should say
"This game is for 2 players. This version of the app can only play games for one.", and stay where it is. No console
window opens for the moment in which the app asks the engine about the game, and the folder has not been made. Close the
window.

**Seen:**

## Part 3: a scripted scene

A scripted scene plays its own dice and replies, one turn for each line you send, **whatever you type**. It is over
when its replies are used up, and is never saved.

**8. A scene with dice.**

```
./build-app/mythosline-app --experience examples/v5_sample --scripted examples/v5_sample/scenes/tests/gate_guard.toml
```

The window should open with the story empty and the cursor in the line box at the bottom, which says "What do you
do?" while it is empty. Again no console window opens on Windows, though the engine is running now. Type `I show
him the seal.` and press Enter. The story should show:

```
You: I show him the seal.
[action.check: normal 7 2 9; hunger 6 4]
Marcus turns the letter over, studies the seal, and steps aside. "Go on in. Mind the stairs."
```

**Seen:**

**9. The dice line.** It is underlined. Click it: lines open below it that start "Asked with:" and "Result:", with
`Result: passed yes` and `Result: successes 3` among them. Click it again: they are gone.

**Seen:**

**10. The memory it uses.** With that window still open, on Windows in PowerShell:

```
(Get-Process mythosline-app).PeakWorkingSet64 / 1MB
```

On Linux, in a second terminal:

```
grep VmHWM /proc/$(pgrep -x mythosline-app)/status
```

This is the most memory that the app has held so far, in MB on Windows and in kB on Linux. Write the figure down. No
limit is set yet, and yours will help to choose one: the tests' own figures come from a display that draws nothing.

**Seen:**

**11. Leaving.** Press *Leave*, at the right. The app should say "You have left. The session is still open, and
carries on when you next start this save.", and offer *Back to the start*. (This scene has no save. The sentence is
written for a game that has one.) Press the button: you are at the start panel again, with the sample's folder in
its first box, and a suggested place for a save in the second. Do not press *Start* there. Close the window.

**Seen:**

**12. A turn that is put back.** When the model cannot be reached, the engine takes the whole turn back. This scene
does it on purpose, twice:

```
./build-app/mythosline-app --experience $LAMP --scripted $LAMP/scenes/tests/put_back_turn.toml
```

The story should open with `[action.dusk: oil 4]` and "Dusk comes in grey. You carry the oil up the stair.", and
*Status*, at the right, should say `Oil: 4` and `Lamp lit: no`. Send `I climb to the lamp in the dark.` The turn
should end with:

```
[action.climb: climb 17]
[The Storyteller could not be reached: timed out]
[Not played: nothing in this turn counts.]
```

Above the line box the app should say the same, and that the turn can be tried again with the same dice, or dropped
by a new line. Press *Try again*. The turn should be replaced by one with **the same 17**, which ends "You find
each step by hand, and the light goes out over the water." *Status* now says `Lamp lit: yes`.

**Seen:**

**13. A new line while a turn waits.** In the same window send `I go down again.`: this turn is put back too, after a
climb of 3. Now type `I hold on to the rail.` and look at the button beside it: it should say *Send, and drop the
waiting turn*. Press Enter **once**. Nothing should be sent yet: the keyboard has only moved to that button. Press
Enter again. The turn that was put back should stay in the story, still marked `[Not played: nothing in this turn
counts.]`, and the new one below it should end "Your foot misses the last step." Close the window.

**Seen:**

**14. An opening that is put back.**

```
./build-app/mythosline-app --experience $LAMP --scripted $LAMP/scenes/tests/put_back_opening.toml
```

The story should show `[action.dusk: oil 4]` and that it was not played, and the app should say that nothing else can
be played before the opening. The line box cannot be typed in, and *Status* says `Oil: 3`. Press *Try again*. The
opening should now be played, with the same 4; *Status* says `Oil: 4`, and the cursor is in the line box. Close the
window.

**Seen:**

## Part 4: how it looks

**The look is plain on purpose.** It is Qt's own, in the system's colours, and a proper visual design is a decision
for a later stage. So the question in each step is: *can everything be read, and can everything be reached?*
Step 20 leaves room for what you think of the look itself.

For steps 15 to 20 start the scene of step 12 again, send its first line, and leave the turn waiting: that puts
almost everything the app can show on the screen at once.

**15. Light and dark, while it runs.** Note which of the two your system is set to. Then change it, with the app's
window in sight. On Windows: *Settings*, *Personalisation*, *Colours*, *Choose your mode*. (For Ubuntu, step 21.)

The app should follow at once, without a restart. In each of the two, read everything: the story, your own line,
which is in a quieter colour, the underlined dice line, the message, the buttons, those that are off among them, and
the status. Then press *Settings* in the app, and read that too. Put your system back as it was.

**Seen, light:**

**Seen, dark:**

**16. The size of text.** In the app, press *Settings*. Click in *Text size*, select what is there with Ctrl+A, type
`8` and press Enter. Press *Play*: all text should be small, and still there. Do the same with `16`, then `24`. At
24, if the window is too small for two columns, everything should stand in one, which scrolls, and no button or word
should be cut off. Press *Try again* at 24, and then send a line.

**Seen, 8:**

**Seen, 16:**

**Seen, 24:**

**17. It is remembered.** Close the window with the text still at 24, and start the scene again: it should open at
24. Then, in *Settings*, set it to `8` again and press the box's arrow down once. It should say "The system's own",
which is how it was.

**Seen:**

**18. A small window.** Pull the window's corner in as far as it goes: it stops at a smallest size. *Send* should have
moved below the line box, and nothing should be cut off or lie on top of anything else. Set the text to 24 in the small
window: everything should stand in one column that scrolls, down to *Leave* at its end. Set the text back to the
system's own, and make the window large again.

**Seen:**

**19. A screen at 150%.** On Windows: *Settings*, *System*, *Display*, *Scale*. Choose 150%, or 100% if that is what
yours has already. Look at the window that is open, then close it, start the scene again, and look once more. Letters
and lines should be sharp, and nothing cut off. Put your scale back as it was. (This step can be left out on Linux.)

**Seen:**

**20. Your remarks on the look.** Anything at all: what is in the wrong place, too small, too grey, or missing. They
are kept for the visual design, and nothing in this stage changes because of them, unless something cannot be read or
reached.

**Seen:**

**21. Ubuntu 24.04's dark setting.** This has to be known before the app's next stage. It needs Ubuntu's own desktop:
a virtual machine will do, or "Try Ubuntu" from its installation medium. (WSL will not do, since it has no desktop
settings.) In a terminal there, do step 1. Then install what the build needs, in place of the two lines of step 2:

```
sudo apt install g++ cmake ninja-build libcurl4-openssl-dev qt6-base-dev
dpkg -s qt6-base-dev | grep Version
dpkg -s qt6-gtk-platformtheme | grep Status
```

The second line prints Qt's version. The third should end `installed`: that package passes the desktop's colours on, and
comes with Qt by default. Build the app and run its tests as step 2 says, and do step 3. Then:

1. In Ubuntu's *Settings*, *Appearance*, choose the style *Default*. Start the scene of step 12: it is light.
2. With the app's window open, choose *Dark*. Does the app turn dark?
3. Close the app, and start it again. Is it dark now?

What is known so far comes from a virtual screen with Qt 6.4.2, not from a real desktop: there the app was dark when
it was started under a dark setting, but did **not** change while it ran. If a real desktop does the same, or if
the app stays light in 3 as well, that goes back to the owner as a decision.

**Seen, 2:**

**Seen, 3:**

## Part 5: without a mouse, and by ear

**22. Every control by Tab.** Put the mouse aside. Start the app with no scene, as in step 4. Whatever has the
keyboard should show it, by a frame, a cursor or a coloured edge. Press Tab again and again. It should go through the
game folder, its *Choose…*, the save folder, its *Choose…*, *Start* (only while it can be pressed), *Play* and
*Settings*, and then begin again. Shift+Tab goes the other way. Press Alt+S for *Settings*, and go through the engine,
its *Choose…* and the text size in the same way. Close the window with Alt+F4.

**Seen:**

**23. A scene by keyboard alone.** Start the scene of step 12 again. The line box has the keyboard already.

1. Type `I climb.` and press Enter. The turn is put back.
2. Press Shift+Tab until the story has the keyboard, then Tab. The story's first dice line gets a frame. Press Enter:
   it opens. Press Enter again: it closes. Another Tab goes to the next dice line, and after the last one to the line
   box.
3. Press Alt+T, for *Try again*. The turn is played, and the keyboard is in the line box again.
4. Type `I go down.` and press Enter. This turn is put back too. Press Tab until *Try again* has the keyboard, and
   press Enter. It is played, and the keyboard is in the line box.
5. Press Shift+Tab until the story has the keyboard, and scroll it with the arrow keys, if it is longer than its box.
6. Press Alt+L, for *Leave*, then Alt+B, for *Back to the start*.

At no point should the keyboard be lost: there is always something that shows that it has it.

**Seen:**

**24. A screen reader: the names.** Turn it on **before** you start the app. On Windows, Narrator: press
Windows+Ctrl+Enter, and the same again to turn it off. On Ubuntu, Orca: Super+Alt+S, on and off. Start the scene of
step 12, and send its first line, so that a turn waits. Then go through the window with Tab, and listen. Each control
should be spoken by its name, and what it is: "Story", "Your line", "Try again", "Status", "Tokens", "Leave",
"Play", "Settings", and with a line typed, "Send, and drop the waiting turn". Write down any that has no name, or a
name that says nothing.

**Seen:**

**25. A screen reader: the story.** With the keyboard in the story, have it read.

- Narrator: Caps Lock+Down arrow reads on from here; Caps Lock+Up arrow reads one line; Caps Lock+Tab reads the
  control again.
- Orca, on a keyboard with a number pad: + reads everything, and 8 one line. On a laptop: Caps Lock+; and
  Caps Lock+I.

Can the whole story be heard, with the dice line and the words that say that the turn was not played? Is it plain
which words are yours and which are the Storyteller's?

**Seen:**

**26. A screen reader: what is said by itself.** Put the keyboard in the line box, type nothing, and be quiet for a
moment. Then press Alt+T, so that the turn is played, and touch nothing. Is anything said when the turn has ended, or
do you have to go and look? Send another line, which is put back: is anything said about that?

Nothing in the app announces either yet, so silence is what to expect, or only the name of what has the keyboard. You
decide later whether something should be said, and what you hear now is what that decision rests on.

**Seen, a turn that ended:**

**Seen, a turn that was put back:**

## Part 6: a real session, which costs money

**Stop here unless you are the owner of the project, and mean to spend money on your own key.** Everything above is
complete without this part.

It plays an opening and five turns. A turn cost about 8 US cents in the live test of December 2026, so the whole part
should come to 50 or 60 cents. The end of [LIVE_CHECK.md](../tests/acceptance/LIVE_CHECK.md), "How the costs were
worked out", works out what a turn should cost on the engine's present default model, and the price of the model in
use is on [Anthropic's page](https://platform.claude.com/docs/en/about-claude/pricing). What the model writes decides
the cost, so this is an estimate and not a promise.

The app keeps no key. It hands on the one in the shell that starts it.

**27. The key.** The first line waits for you to paste the key and press Enter, and keeps it out of the shell's history.
In PowerShell, where the second line then clears it from the window:

```
$env:ANTHROPIC_API_KEY = Read-Host "Your key"
Clear-Host
```

In the UCRT64 shell or on Linux, which show nothing as you paste:

```
read -rs ANTHROPIC_API_KEY && export ANTHROPIC_API_KEY
```

Then ask whether it is accepted, which costs nothing:

```
./build-app/mythosline check-key
```

It must print `accepted`. Go no further until it does.

**Seen:**

**28. A new game.** The save goes into a new folder. **Never use the save of the live test, or of a chronicle that you
care about.**

```
ls "$WORK/app-check-v5"
./build-app/mythosline-app --experience examples/v5_starter --save "$WORK/app-check-v5"
```

The first line must say that there is no such directory. If there is one, use another name here and below. From the
second on, it costs money. The window should open with the story empty and say "The Storyteller is thinking." Then the
story should grow on the screen as it is written: the opening of a session zero, which asks who you want to play.
*Tokens*, at the right, counts up when the turn has ended. Write down the seconds from the start to the first word, and
to the end.

**Seen:** &nbsp;&nbsp;&nbsp; **Seconds, first word and end:**

**29. Two turns.** Answer the Storyteller, twice. Each turn takes up to a minute. While it runs, scroll the story and
press *Settings* and *Play*: the window should never freeze. If a turn ends while *Settings* is open, *Play* gets a
mark, •.

**Seen:**

**30. Leave in the middle of a turn.** Send a line, and press *Leave* while the Storyteller is thinking or writing. The
app should say that it is finishing the turn before leaving, which can take a minute, and offer *Stop at once*. **Do
not press it this time.** The rest of the turn should still appear, and then "You have left." with *Open the save
again* and *Back to the start*.

**Seen:**

**31. The same save, continued.** Press *Open the save again*. The line box should come back, with no new opening. Send
a line that depends on what was said before, and see whether the Storyteller knows it.

**Seen:**

**32. Stop at once.** Send a line, press *Leave* while the Storyteller is thinking, and then *Stop at once*. The app
should say "The engine was stopped." at once, or nearly. Close the window.

**Seen:**

**33. The save still opens.** Start the app with no arguments, `./build-app/mythosline-app`. Both folders should be
filled in, and the app should say "The game in this folder will be continued." Press *Start*. It should open with an
empty story, and say above it "The story so far is in the save. This version of the app shows it from here on." There
is no need to send a line. (The turn that you stopped has no story in the save, but what it had already changed stays
changed.) Press *Leave*, and close the window.

**Seen:**

**34. Clean up.** Take the key out of the window again: `Remove-Item Env:ANTHROPIC_API_KEY` in PowerShell, and
`unset ANTHROPIC_API_KEY` in the other shells.

Look at the usage page of Anthropic's console, and write down what this part cost. Keep `$WORK/app-check-v5` until your
report has been read, then delete it.

**Seen:** &nbsp;&nbsp;&nbsp; **Cost:**

## What to report

- The table at the top, and each step that did not go as described, by its number.
- How long the first and the second start took (steps 4 and 5), and the memory (step 10).
- Whether Ubuntu's dark setting is followed, at the start and while the app runs (step 21).
- What the screen reader said by itself (step 26).
- Your remarks on the look (step 20).
- For part 6, the seconds and the cost. Leave out the story, and anything about the account.
