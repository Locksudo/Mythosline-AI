# V5 starter

World of Darkness material, used under the Dark Pack agreement: see [../NOTICE.md](../NOTICE.md).

A blank chronicle of Vampire: The Masquerade 5th Edition (V5) for one player, ready to play. Nothing
about the world is written in its files: it opens on a **session zero**, in which the Storyteller and
the player build the city, the player's character and the people around them, played in the engine
like any other scene. Play then goes on in the world they made, session after session, on the same
save.

Its rules start as a copy of the sample's (`examples/v5_sample/rules/`): checks with Hunger dice,
Rouse Checks, feeding, damage to Health and Willpower, a power of heightened senses, a check rolled in
secret and learning a fact. To those it adds the full character sheet (nine attributes, twenty-seven
skills, Touchstones and Convictions) and its creation, healing, a chronicle with a count of nights and
a clock, and the kinds of thing a long chronicle needs to keep: the people the story meets, places,
promises in the words spoken, clocks (secret ones too), rumours, rulings and a record of each session.

It is the full sheet, not the full rules. Skill specialities, Disciplines (but for the heightened
senses above), Predator Types, Humanity, Blood Potency, advantages and flaws are left out.

## How to play

```
mythosline play examples/v5_starter --save <dir>
```

`play` talks to the Anthropic API, with the key in `ANTHROPIC_API_KEY`. The save directory holds the
whole chronicle, the world made in play included. Type `/close` to end a session: the night ends at
dawn and the Storyteller writes the session's record. Run the same command with the same `--save`
to play the next session, which opens at dusk with a recap of the last. Ending a run without
`/close` (`/quit`, or closing the input) leaves the session open, and the next run carries on where
it stopped, with no new opening.

Only you end a session. When the clock reaches dawn the Storyteller asks whether you want to stop
there; you can `/close`, or say that you would rather play on, and the next night opens in the same
session.

### After a change to these files: carrying a chronicle over

A chronicle played on the starter is held in its save, not in these files, and the engine refuses a
save once any file of its experience has changed. To go on with the changed files, make a new save
from the old one:

```
mythosline carry examples/v5_starter --from <old save> --to <new save>
mythosline play examples/v5_starter --save <new save>
```

Everything play made or changed is kept, and the rest comes from the files as they now stand. The old
save is only read, so it is still there to go back to.

A character made on the starter's first sheet, which had three attributes and three skills, is not
made again. At the next opening the Storyteller asks for the rest of the ratings, and calls
`action.create_character` once more. The six ratings the character has (Charisma, Wits, Resolve,
Awareness, Intimidation and Persuasion) stay as they are, and the new ones are chosen around them by
the rules below, so that the whole sheet fits one of the spreads. The name, the other texts, Hunger and
any damage stay too. Health and Willpower take the sizes the full sheet gives them, and if a tracker is
now too small for its damage, superficial damage gives way first, then aggravated.

## Session zero

The chronicle starts in `scene.session_zero`. The engine opens the session at dusk; the player's
character is still blank (`created = false`), so the Rouse Check on waking is skipped. The
Storyteller then asks rather than assumes: where and when the chronicle is set, who the character was
in life and what they have become. As each thing is agreed it is made in play, with `engine.create`:

- the character's **sire**, and at least one **ally or rival**, as persons;
- their **haven**, as a scene, naming who is there;
- any **promise** made, in the words spoken, with who made it and to whom;
- the chronicle's **date**, and the character's **want** and **need** (seen by the Storyteller only),
  written with `engine.set_value`;
- the character's **Touchstones** and **Convictions**, written with `action.set_touchstones`.

Once the player has chosen, the Storyteller calls `action.create_character` with the choices, takes
the story to the haven with `action.move`, and play begins. The Storyteller sets the date again at each
later opening, to the night that session begins on.

### Touchstones and Convictions

A **Touchstone** is a living person who keeps the vampire human; a **Conviction** is a principle the
vampire holds to. A character has up to three of each, and the Storyteller asks for one to three before
the ratings. Each Touchstone is made as a person first. Only the character's own player and the
Storyteller see them. The starter tracks no Humanity, so no rule reads either list: they are there for
the Storyteller to put under pressure, and `action.set_touchstones` writes both again when play changes
them.

### The ratings

`action.create_character` takes a name, a concept (who the character is, in a phrase), a clan, a
pronoun (such as she, he or they), a voice (how they speak, in a few words), and the ratings.

| | Physical | Social | Mental |
|---|---|---|---|
| **Attributes** | Strength, Dexterity, Stamina | Charisma, Manipulation, Composure | Intelligence, Wits, Resolve |
| **Skills** | Athletics, Brawl, Craft, Drive, Firearms, Larceny, Melee, Stealth, Survival | Animal Ken, Etiquette, Insight, Intimidation, Leadership, Performance, Persuasion, Streetwise, Subterfuge | Academics, Awareness, Finance, Investigation, Medicine, Occult, Politics, Science, Technology |

One attribute is at 4, three are at 3, one is at 1, and the other four are at 2. The skills follow one
of three spreads, and every skill not chosen is at 0:

| Spread | For a character who is | At 4 | At 3 | At 2 | At 1 |
|---|---|---|---|---|---|
| broad | a little good at nearly everything | none | 1 | 8 | 10 |
| balanced | good at a few things | none | 3 | 5 | 7 |
| specialist | outstanding at one | 1 | 3 | 3 | 3 |

A player who would rather describe the character than choose numbers can: the Storyteller then
proposes ratings to match. From the ratings the action sets:

- **Health** = Stamina + 3;
- **Willpower** = Composure + Resolve;
- **Hunger** = 1, and no damage on either tracker.

It refuses, with the reason and with nothing changed, a character already rated in full; a name,
concept, clan or pronoun left blank; an attribute where a skill belongs, or a skill where an attribute
belongs; a trait named twice; and ratings that do not fit. The spreads' numbers are in `SPREADS` in
`rules/actions/create_character.lua`, which checks them; the same numbers are said in the action's
description, in `create_character.toml`, and in the table above.

## The rules

Everything here is data and Lua scripts; the engine knows nothing of V5.

- **Kinds** (`rules/schema/`): `attribute`, `skill`, `character` (the player's, with `pronoun`,
  `voice`, `want`, `need`, `touchstones`, `convictions`, `created`, and `full_sheet`, which says
  whether the whole sheet is rated), `chronicle` (`scene`, `night`, `date`, `time`, `dusk`, `dawn`),
  `scene` (who is present in `characters`, what it cites in `cites`, and its `chronicle`), `person`
  (everyone the story meets), `promise` (marked `kept` or `broken` when that happens), `clock`,
  `secret_clock` (the Storyteller's alone), `rumour`, `fact`, `ruling`, `house_rule` and
  `session_record`. Every kind but `attribute`, `skill`, `character`, `chronicle` and `house_rule` can
  be made in play.
- **Actions** (`rules/actions/`): from the sample, `action.check`, `action.sense`, `action.spot`,
  `action.damage`, `action.rouse`, `action.feed` and `action.learn`; new, `action.create_character` and
  `action.set_touchstones`; `action.heal`, which heals what `action.damage` marks (see Healing, below);
  `action.wake` and `action.dawn`, which the engine runs as each session opens and closes, and the
  Storyteller calls when the player plays on past dawn; `action.pass_time`, which moves the clock on and
  stops it at dawn; `action.move`, which changes the scene; and `action.compulsion`, the die of the
  table's house rule.
- **Not copied:** the sample's `action.contest`. Social conflict needs a second character with
  ratings, and the starter's only character is the player's: the people the story meets are persons,
  who rate no traits, so a check against one is the player's check against a difficulty the
  Storyteller sets from how hard they resist. A pack that adds rated characters can copy it back.
- **Sessions** (`experience.toml`'s `[session]`): each opens with `action.wake` (the time is set to
  dusk, and the player's character, once made, makes a Rouse Check: on a 5 or less Hunger rises by
  1; their superficial Willpower damage also comes back) and closes with `action.dawn` (the count of
  nights moves on by 1, and the time is set to dawn).
  The Storyteller makes each session's record as a `session_record`.
- **Status lines**: Hunger, the nights played, the time and the place, sent to the player with every
  turn. The nights played are a count, not a date: the date in the story is the chronicle's `date`.

### Healing

Damage stays on Health and Willpower, from night to night and from session to session, until it is
healed:

| Tracker | Superficial damage | Aggravated damage |
|---|---|---|
| **Health** | one box for each Rouse Check, as often as the player likes | one box for three Rouse Checks, once a night |
| **Willpower** | on waking, as many boxes as the higher of Composure and Resolve | one box when what the character does truly serves what they want, once a night |

`action.heal` heals one box to a call, and `action.wake` gives back the superficial Willpower. The dead
do not mend with rest, so Health is always paid for in blood: `action.heal` makes the Rouse Checks
itself, each a ten-sided die that raises Hunger by 1 on a 5 or less, and the box heals whatever they
show. At Hunger 5 Health does not heal until the character has fed. Whether a deed served what the
character wants is the Storyteller's to judge, since only they see the character's `want`. "Once a
night" goes by the chronicle's count of nights, and each tracker has its own.

The numbers are at the top of `rules/actions/heal.lua`. Blood Potency, which the starter leaves out,
would let an older vampire's blood mend more at once. What becomes of a character with every box of
Health aggravated is the Storyteller's to narrate: no action marks torpor.

### Rulings and house rules

Rulings are prose rules, stated once so that they bind, each naming the actions and entities it rules
on, by reference, in `applies_to`. Three ship with the starter, and the session-zero scene cites them
all:

- `rules/rulings/messy_critical.toml`, kind `ruling`: what a messy critical means, as written;
- `rules/rulings/masquerade_breach.toml`, kind `ruling`: what showing mortals that vampires exist brings
  about: who now knows, a clock for how far it spreads, the work of covering it up, and a city that
  holds whoever caused it to account;
- `table/house_rules/compulsion_die.toml`, kind `house_rule`: this table's house rule, a six-sided
  die after a messy critical, on which a low face means the clan's Compulsion takes hold until the scene
  ends. `takes_hold_at` in that file is the highest such face, and the one place to change it;
  `action.compulsion` reads it and rolls the die.

House rules are a kind of their own, in the table's own directory, because the engine keeps each
kind of entity in one directory. A ruling made in play, such as a Prince's edict, is made as a
`ruling` with its `level` (`system`, `table` or `chronicle`) and lives in the save.

## Test cases

`mythosline test examples/v5_starter` runs them, with fixed dice and canned model replies:

- `rules/tests/check_rolls.toml`, `damage.toml` and `hunger.toml`: the sample's test cases of the
  same names, played on a character made in their second turn;
- `rules/tests/creation.toml`: `action.create_character`'s refusals, then the character made on the
  broad spread, made again on the balanced one at the player's correction, and refused a second making;
- `rules/tests/healing.toml`: `action.heal` on each tracker and each kind of damage, its refusals, and
  the Willpower that `action.wake` gives back, over three nights;
- `rules/tests/healing_next_session.toml`: what a new session gives back of the damage the last one left;
- `rules/tests/touchstones.toml`: `action.set_touchstones`, its refusals, and both lists written again;
- `rules/tests/night.toml`: `action.pass_time` to dawn, `action.dawn` and `action.wake` for a player who
  plays on, and `action.move`;
- `rules/tests/secrets.toml`: a fact made and learned, `action.sense`, `action.spot` and the house
  rule's die;
- `scenes/tests/session_zero.toml`: session zero (a sire, an ally, a promise, a Touchstone, the
  character on the specialist spread, the haven and an hour passing), its closing, a resume, the next
  session's opening and three turns on the world it made: a look-up of a person marked to fade, a
  promise broken and a check;
- `scenes/tests/served.toml`: the same session zero up to its closing, which `mythosline serve
  --scripted` can play (it cannot continue a save part way through a test case);
- `scenes/tests/correction.toml`: a check against the wrong difficulty, corrected by the player and
  played again with the same dice.

## Owners

`experience.toml`'s `[owners]` table names an owner for every entry at the top level: the lead agent
for `experience.toml`, `lint.toml` and this file, and one agent each for `rules`, `setting`,
`scenes`, `characters` and `table`. `lint.toml` holds the starter's house style.
