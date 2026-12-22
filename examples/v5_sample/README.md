# V5 sample: the Elysium Gate

World of Darkness material, used under the Dark Pack agreement: see [../NOTICE.md](../NOTICE.md).

A tiny Vampire: The Masquerade 5th Edition (V5) experience that uses every part of stage one,
proves stage two (the hard V5 cases, and the context and cost of a long session) and keeps stage
four's secrets in its data. The player's character, Wren Castell, arrives at the stage door of the
opera house the Prince has made Elysium, and Marcus, who keeps the door, decides whether she gets
in. It stays a solo experience, with one player character, so `mythosline play` runs it; the
two-player experience built on the same rules is `examples/v5_coterie`. It has:

- six traits, three attributes and three skills, which every character rates (`rules/attributes/`,
  `rules/skills/`, `rules/schema/character.toml`);
- Hunger, from 0 to 5, on every character, which rousing the blood may raise and feeding lowers;
- two trackers on every character, Health and Willpower, whose boxes take superficial and
  aggravated damage;
- eight actions in `rules/actions/`: a check, `action.check`; damage to a tracker,
  `action.damage`; a rouse of the blood, `action.rouse`; feeding, `action.feed`; social conflict
  between two characters, `action.contest`; and three for secrets: Auspex's Heightened Senses,
  `action.sense`, and a check rolled in secret, `action.spot`, which both run `check.lua`, and
  learning a fact, `action.learn`. Each has a `.toml` file, and all but `sense` and `spot` a
  `.lua` file of their own;
- one scene, `scene.elysium_gate`, and one non-player character, `character.marcus`;
- two facts, each stated once and cited by its ID: `fact.prince`, who rules the city, which both
  characters know, and `fact.marcus_debt`, Marcus's secret, which only he knows at the start;
- an attitude, from -3 to 3, that the Storyteller sets with `engine.set_value`;
- the secrets of stage four, below: a clan on every character, seen by its own player only, and
  Marcus's attitude and allegiance, and every fact's text, seen by the Storyteller only;
- a budget for its model calls, in `experience.toml`'s `[budget]` table;
- an owner for every entry at its top level, and a house style of its own in `lint.toml`, below;
- nine test cases, run with fixed dice and canned model replies.

The engine knows nothing about V5: all of the above is data and six Lua scripts.

## The check

`action.check` takes a character, a pool (a list of trait IDs) and a difficulty from 1 to 10. The
pool is the sum of the character's ratings in those traits, in ten-sided dice. As many of the dice
as the character's Hunger, and never more than the pool, are Hunger dice; the rest are normal
dice. Each die showing 6 or more is a success, and each pair of tens, on dice of either kind,
counts as four successes instead of two: three tens are five successes, four tens eight. The check
passes when the successes reach the difficulty. It returns `successes`, `difficulty`, `passed`, the
faces of the `normal` and `hunger` dice, and four flags that say what kind of result it was:

- `critical`: it passed, with at least one pair of tens;
- `messy`: a critical with a ten on a Hunger die, so the Beast shapes how the character succeeds;
- `bestial`: it failed, with a 1 on a Hunger die, so the Beast makes the failure worse;
- `total_failure`: not one success.

A trait the character has no rating for (an ID that exists but names no trait on the character's
sheet, such as `fact.prince`) stops the script with the engine's message, before any die is
rolled. The check changes no state.

## Damage, Hunger and social conflict

A tracker is three values on a character: `health_max` boxes, of which `health_superficial` hold
superficial damage and `health_aggravated` aggravated damage, and the same for `willpower_`.
`action.damage` takes a character, a tracker (`"health"` or `"willpower"`), a kind
(`"superficial"` or `"aggravated"`) and an amount from 1 to 10, and marks the damage one point at
a time: a point fills an empty box with its own kind; with no box empty, it turns a superficial
box aggravated; with every box aggravated, it does nothing. It returns the boxes after the damage,
`impaired` (no box is empty) and `overwhelmed` (every box is aggravated). V5's halving of
superficial damage for vampires is left out.

`action.rouse` rolls one die, tagged `rouse`: on 5 or less the character's Hunger rises by 1, to
no more than 5. `action.feed` lowers Hunger by an amount from 1 to 5, but never below 1, since
only a kill brings it to 0 and the sample does not model killing.

`action.contest` takes an actor and a target, each with a pool, rolls both pools as the check
does (tags `actor_normal`, `actor_hunger`, `target_normal`, `target_hunger`) and counts their
successes the same way. The loser takes the margin as superficial Willpower damage, marked as
`action.damage` marks it, and no one does on a tie. One script cannot call another, so
`contest.lua` repeats the lines of `check.lua` and `damage.lua` that it needs.

## The budget, and a long session

`experience.toml`'s `[budget]` table holds the two numbers that keep a session's model use in
bounds. `context_tokens = 60000` is the context budget per model call: when the engine's estimate
of a turn's context passes it, the oldest turns are folded into a running summary before the turn
is played. `session_tokens = 2000000` is the ceiling on tokens per session: once the session's
calls, summary calls included, have used that many, the engine stops calling the model and tells
the player that the session's model budget is spent. The summary and the running total are kept
in the save, so both carry over when a session is continued. `mythosline play` takes
`--context-tokens <n>` and `--session-tokens <n>` to override either for one run.

Two test cases set much smaller numbers of their own, so that a few turns of talk reach them:

- `scenes/tests/long_session.toml`: eleven turns at the gate under a context budget of 6000
  tokens, with canned replies that report token counts as a provider would, summary calls
  included. Old turns are folded twice, the first fold stopped at three quarters of the budget and
  the second by the two most recent turns, which are never folded, and every turn's estimate stays
  within the budget, with no margin. Hunger raised by a rouse and Health marked by a shove into
  the wall, both before the first fold, and Marcus's attitude, set before it and again after, are
  checked at the end.
- `scenes/tests/session_ceiling.toml`: the same turns under a ceiling of 70000 tokens, which the
  first call of turn 10 reaches, after the first fold. That call is made and its tool call applied;
  the one after it is not, and turn 11 makes no call at all and gives the notice. Turn 12 continues
  the session from its save under a higher ceiling and plays on, with the summary, the total, the
  state and the dice as they were.

Each test case's opening comment works through its arithmetic: the budget, every turn's estimate,
why it folds or not, the ceiling and the dice. The request sizes they give are stage two's: stage
four's requests are larger, which raises turn 1's estimate and a little those of turns 3 and 4,
and changes no fold, count or check.

## Secrets

Every declared value and every action has an audience (design section 17): `everyone`, `owner`
(only the player whose character holds the value, or whom the action names) or `storyteller` (no
player; the Storyteller sees everything). The sample keeps its secrets in data alone:

- A character's values are seen by everyone (`audience = "everyone"` at the top of
  `rules/schema/character.toml`), but for four. `clan` and `knows` are seen by the character's own
  player: the player sees Wren's clan and which facts she knows, and no player sees Marcus's,
  since he is no player's character. `attitude` and `allegiance` (whom the character truly serves,
  if not the Prince: for Marcus, the truth behind his manner tonight) are seen by the Storyteller
  only.
- `rules/schema/fact.toml` sets `audience = "storyteller"`: no player is sent a fact's text, only
  the IDs in their own character's `knows`.
- `action.sense`, Auspex's Heightened Senses, is a check, run by `check.lua` with
  `action.check`'s parameters, that only the player of the character it names sees
  (`audience = "owner"`, `owner = "character"`); with more than one player, the Storyteller
  whispers what the character perceives with `engine.whisper`.
- `action.spot` is a check that no player sees, for something a character might notice without
  knowing they were tested, so a failure gives nothing away.
- `action.learn` adds a fact to a character's `knows`, once, and returns `learned`. No player sees
  the action, but the change to `knows` goes by `knows`'s own audience: the character's player sees
  which fact they learned, never its text.

An action's message is shown or hidden whole, and each change it makes goes by its own value's
audience. Hunger and damage are seen by everyone, so a check's Hunger dice show the roller's Hunger;
a ruleset that wanted Hunger private would make it an owner value and the checks that roll it
actions seen by their owner. The engine filters what each player is sent, but not what the
Storyteller narrates, so `experience.toml`'s instructions tell it which values are secret.

`scenes/tests/secrets.toml` plays them in two turns: the player's character sharpens her senses
while Marcus, in secret, fails to notice; then she asks whose side he is on, and the Storyteller
records that she has learned his secret and sets his attitude to -1. Served through
`mythosline serve --scripted`, the player is sent `action.sense` and the change to her `knows`, and not
`action.spot`, `action.learn` or the change to Marcus's attitude.

## Owners and house style

`experience.toml`'s `[owners]` table names an owner for every entry at the top level (design
section 18): `rules-agent`, `setting-agent`, `scenes-agent` and `characters-agent` each own the
directory of that name, and `lead-agent` owns `experience.toml`, `lint.toml` and this README.
`mythosline owns --as <owner>` reports every changed file outside one owner's part, and
`mythosline validate` warns of any entry at the top level that the table does not name.

`lint.toml` is the sample's house style: checks of its own that `validate` gives as warnings, each
naming the rule's line and saying why, and that `validate --strict` fails on. It asks for:

- a character's `concept` of at most 100 characters, the one line the Storyteller reads as who
  they are;
- `knows` written on every character, even as `knows = []`, rather than left to the schema's
  default, since what a character knows decides what the Storyteller may let them say;
- a fact's `text` of at most 500 characters, short enough to quote whole;
- a scene's file named `<place>_<spot>`, as `elysium_gate` is (the pattern `*_*`).

`validate`'s own warnings hold too: every entity is referred to by another file, every script is
used by an action, every action is called by a test case, and no text value is empty.

## Layout

```
experience.toml                   name, players (the one player character, character.player),
                                  start scene, the Storyteller's instructions, the budget, owners
lint.toml                         the house style: rules validate warns by
rules/schema/                     what each kind of entity holds, and who sees it: attribute,
                                  skill, character, scene, fact
rules/attributes/, rules/skills/  the six traits
rules/actions/check.toml, .lua    the check
rules/actions/damage.toml, .lua   damage to a Health or Willpower tracker
rules/actions/rouse.toml, .lua    a rouse of the blood, which may raise Hunger
rules/actions/feed.toml, .lua     feeding, which lowers Hunger
rules/actions/contest.toml, .lua  social conflict, whose loser takes Willpower damage
rules/actions/sense.toml          Auspex's Heightened Senses: check.lua, seen by its character's
                                  player only
rules/actions/spot.toml           a check rolled in secret: check.lua, seen by no player
rules/actions/learn.toml, .lua    learning a fact, which adds it to the character's knows
rules/tests/check_rolls.toml      the check on its own: a pass, failures, a Hunger die showing 1,
                                  a pool smaller than Hunger, a trait with no rating, a critical,
                                  a messy critical, a bestial and a total failure, three tens,
                                  a pair of tens that falls short, a pass that a lone Hunger ten
                                  and a Hunger die's 1 leave plain, and four tens
rules/tests/damage.toml           a Health tracker filled, then overwhelmed, an unknown tracker
                                  and kind refused, and a Willpower tracker filled
rules/tests/hunger.toml           rouses that pass, raise Hunger and meet Hunger 5, then two
                                  feeds, the second stopping at 1
setting/facts/prince.toml         who rules the city
setting/facts/marcus_debt.toml    Marcus's secret, which only he knows at the start
scenes/elysium_gate.toml          the one scene
scenes/tests/gate_guard.toml      Marcus is talked round: a check, then his attitude set to 1
scenes/tests/bad_arguments.toml   three tool calls with bad arguments, all rejected, state unchanged
scenes/tests/long_session.toml    eleven turns of talk folded twice into the summary, each turn's
                                  estimated context within a budget of 6000 tokens
scenes/tests/secrets.toml         the secrets: a sense and a spot, then a fact learned and
                                  Marcus's attitude set to -1, none of it in the narration
scenes/tests/session_ceiling.toml the same session stopped by a ceiling on tokens, then continued
                                  from its save under a higher one
scenes/tests/social_conflict.toml three contests with Marcus, a win, a tie and a loss (the last
                                  with a pool smaller than Hunger), and both characters'
                                  Willpower after them
characters/player.toml            the player's character, Hunger 2 and unhurt, with her clan, who
                                  knows fact.prince
characters/marcus.toml            the gatekeeper, Hunger 1, with 2 superficial Willpower damage,
                                  his clan and his allegiance, who knows fact.prince and
                                  fact.marcus_debt
```

## Running it

From the repository root, after building (see the top-level README):

```
./build/mythosline validate examples/v5_sample --strict
./build/mythosline test examples/v5_sample --stats
```

`validate --strict` prints `no problems`: no problem and no warning. `test` prints a `PASS` line with the final state's digest for each
test case, then `9 tests: 9 passed, 0 failed` and, with `--stats`, the peak memory and the slowest
turn. Neither needs a network or an API key.

To play it against the Anthropic API, with your key in `ANTHROPIC_API_KEY`:

```
./build/mythosline play examples/v5_sample --save <directory>
```

Each turn is saved as it happens; type `/quit` to stop, and run the same command again to continue.
`tests/acceptance/LIVE_CHECK.md` is the step-by-step check of a live session.

Changing any `.toml` or `.lua` file outside a `tests/` directory changes the experience's content
hash, so a save made before the change will not continue. The test cases, `lint.toml` and this
README are not part of the hash.

`examples/v5_coterie` plays the same gate with two player characters, on an exact copy of this
sample's `rules/` (outside `rules/tests/`): a change to a file here is copied there too.

## What proves stage two

Stage two is done when four conditions hold (DESIGN.md section 2). What shows each:

1. **A test case for each hard V5 case, passing with fixed dice and the scripted backend on both
   platforms:** `rules/tests/check_rolls.toml` for Hunger dice in full, `rules/tests/damage.toml`
   for trackers that take two kinds of damage, `rules/tests/hunger.toml` for Hunger rising and
   falling, and `scenes/tests/social_conflict.toml` for social conflict. The continuous-integration
   workflow runs them on Linux and on Windows, and both must print exactly
   `tests/acceptance/expected_test_output.txt`, state digests included.
2. **A scripted long session that folds old turns into the summary and keeps each turn's estimate
   within its budget, with no margin (D-036):** `scenes/tests/long_session.toml`.
3. **The same session stopped by a ceiling on tokens, telling the player, and resumed from its save
   with the summary intact:** `scenes/tests/session_ceiling.toml`.
4. **Cached tokens in a live session's reported usage from the second call onwards:** the stage-two
   part of `tests/acceptance/LIVE_CHECK.md`, done by hand with an Anthropic API key. It also
   shows what a scripted session cannot: the real token counts, and a live fold.
