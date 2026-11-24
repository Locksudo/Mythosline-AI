# V5 sample: the Elysium Gate

A tiny Vampire: The Masquerade 5th Edition (V5) experience that uses every part of stage one. The
player's character, Wren Castell, arrives at the stage door of the opera house the Prince has made
Elysium, and Marcus, who keeps the door, decides whether she gets in. It has:

- six traits, three attributes and three skills, which every character rates (`rules/attributes/`,
  `rules/skills/`, `rules/schema/character.toml`);
- Hunger, from 0 to 5, on every character;
- one check action, `action.check` (`rules/actions/check.toml` and `check.lua`);
- one scene, `scene.elysium_gate`, and one non-player character, `character.marcus`;
- one shared fact, `fact.prince`, who rules the city, stated once and cited by both characters;
- an attitude, from -3 to 3, that the Storyteller sets with `engine.set_value`;
- three test cases, run with fixed dice and canned model replies.

The engine knows nothing about V5: all of the above is data and one Lua script.

## The check

`action.check` takes a character, a pool (a list of trait IDs) and a difficulty from 1 to 10. The
pool is the sum of the character's ratings in those traits, in ten-sided dice. As many of the dice
as the character's Hunger, and never more than the pool, are Hunger dice; the rest are normal
dice. Each die showing 6 or more is a success, and the check passes when the successes reach the
difficulty. It returns `successes`, `difficulty`, `passed`, and the faces of the `normal` and
`hunger` dice.

Stage one rolls the Hunger dice apart from the others and reports them, but gives them no meaning
of their own yet; what they and a pair of tens do to a result is stage two. A trait the character
has no rating for (an ID that exists but names no trait on the character's sheet, such as
`fact.prince`) stops the script with the engine's message, before any die is rolled. The check
changes no state.

## Layout

```
experience.toml                   name, start scene, the Storyteller's instructions, owners
rules/schema/                     what each kind of entity holds: attribute, skill, character,
                                  scene, fact
rules/attributes/, rules/skills/  the six traits
rules/actions/check.toml, .lua    the check
rules/tests/check_rolls.toml      the check on its own: a pass, failures, a Hunger die showing 1,
                                  a pool smaller than Hunger, and a trait with no rating
setting/facts/prince.toml         who rules the city
scenes/elysium_gate.toml          the one scene
scenes/tests/gate_guard.toml      Marcus is talked round: a check, then his attitude set to 1
scenes/tests/bad_arguments.toml   three tool calls with bad arguments, all rejected, state unchanged
characters/player.toml            the player's character, Hunger 2, who knows fact.prince
characters/marcus.toml            the gatekeeper, Hunger 1, who knows fact.prince
```

## Running it

From the repository root, after building (see the top-level README):

```
./build/engine validate examples/v5_sample
./build/engine test examples/v5_sample --stats
```

`validate` prints `no problems`. `test` prints a `PASS` line with the final state's digest for each
test case, then `3 tests: 3 passed, 0 failed` and, with `--stats`, the peak memory and the slowest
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
