# V5 sample: the Elysium Gate

A tiny Vampire: The Masquerade 5th Edition (V5) experience that uses every part of stage one and
plays the hard V5 cases of stage two. The player's character, Wren Castell, arrives at the stage
door of the opera house the Prince has made Elysium, and Marcus, who keeps the door, decides
whether she gets in. It has:

- six traits, three attributes and three skills, which every character rates (`rules/attributes/`,
  `rules/skills/`, `rules/schema/character.toml`);
- Hunger, from 0 to 5, on every character, which rousing the blood may raise and feeding lowers;
- two trackers on every character, Health and Willpower, whose boxes take superficial and
  aggravated damage;
- five actions, each a `.toml` and a `.lua` file in `rules/actions/`: a check, `action.check`;
  damage to a tracker, `action.damage`; a rouse of the blood, `action.rouse`; feeding,
  `action.feed`; and social conflict between two characters, `action.contest`;
- one scene, `scene.elysium_gate`, and one non-player character, `character.marcus`;
- one shared fact, `fact.prince`, who rules the city, stated once and cited by both characters;
- an attitude, from -3 to 3, that the Storyteller sets with `engine.set_value`;
- six test cases, run with fixed dice and canned model replies.

The engine knows nothing about V5: all of the above is data and five Lua scripts.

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

## Layout

```
experience.toml                   name, start scene, the Storyteller's instructions, owners
rules/schema/                     what each kind of entity holds: attribute, skill, character,
                                  scene, fact
rules/attributes/, rules/skills/  the six traits
rules/actions/check.toml, .lua    the check
rules/actions/damage.toml, .lua   damage to a Health or Willpower tracker
rules/actions/rouse.toml, .lua    a rouse of the blood, which may raise Hunger
rules/actions/feed.toml, .lua     feeding, which lowers Hunger
rules/actions/contest.toml, .lua  social conflict, whose loser takes Willpower damage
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
scenes/elysium_gate.toml          the one scene
scenes/tests/gate_guard.toml      Marcus is talked round: a check, then his attitude set to 1
scenes/tests/bad_arguments.toml   three tool calls with bad arguments, all rejected, state unchanged
scenes/tests/social_conflict.toml three contests with Marcus, a win, a tie and a loss (the last
                                  with a pool smaller than Hunger), and both characters'
                                  Willpower after them
characters/player.toml            the player's character, Hunger 2 and unhurt, who knows
                                  fact.prince
characters/marcus.toml            the gatekeeper, Hunger 1, with 2 superficial Willpower damage,
                                  who knows fact.prince
```

## Running it

From the repository root, after building (see the top-level README):

```
./build/engine validate examples/v5_sample
./build/engine test examples/v5_sample --stats
```

`validate` prints `no problems`. `test` prints a `PASS` line with the final state's digest for each
test case, then `6 tests: 6 passed, 0 failed` and, with `--stats`, the peak memory and the slowest
turn. Neither needs a network or an API key.

To play it against the Anthropic API, with your key in `ANTHROPIC_API_KEY`:

```
./build/engine play examples/v5_sample --save <directory>
```

Each turn is saved as it happens; type `/quit` to stop, and run the same command again to continue.
`tests/acceptance/LIVE_CHECK.md` is the step-by-step check of a live session.

Changing any `.toml` or `.lua` file outside a `tests/` directory changes the experience's content
hash, so a save made before the change will not continue. The test cases and this README are not
part of the hash.
