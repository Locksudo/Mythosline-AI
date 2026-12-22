# V5 starter

World of Darkness material, used under the Dark Pack agreement: see [../NOTICE.md](../NOTICE.md).

A blank chronicle of Vampire: The Masquerade 5th Edition (V5) for one player, ready to play. Nothing
about the world is written in its files: it opens on a **session zero**, in which the Storyteller and
the player build the city, the player's character and the people around them, played in the engine
like any other scene. Play then goes on in the world they made, session after session, on the same
save.

Its rules start as a copy of the sample's (`examples/v5_sample/rules/`): three attributes, three
skills, checks with Hunger dice, Rouse Checks, feeding, damage to Health and Willpower, a power of
heightened senses, a check rolled in secret and learning a fact. To those it adds character creation,
a chronicle with a night and a clock, and the kinds of thing a long chronicle needs to keep: the
people the story meets, places, promises in the words spoken, clocks (secret ones too), rumours,
rulings and a record of each session.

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

A chronicle played on the starter is held in its save, not in these files, and the engine refuses a
save once any file of its experience changes. So a chronicle stops at the first change to the
starter's files, a fix included, until stage 7 builds a way to carry it past one (design section 9).

## Session zero

The chronicle starts in `scene.session_zero`. The engine opens the session at dusk; the player's
character is still blank (`created = false`), so the Rouse Check on waking is skipped. The
Storyteller then asks rather than assumes: where and when the chronicle is set, who the character was
in life and what they have become. As each thing is agreed it is made in play, with `engine.create`:

- the character's **sire**, and at least one **ally or rival**, as persons;
- their **haven**, as a scene, naming who is there;
- any **promise** made, in the words spoken, with who made it and to whom;
- the chronicle's **date**, and the character's **want** and **need** (seen by the Storyteller only),
  written with `engine.set_value`.

Once the player has chosen, the Storyteller calls `action.create_character` with the choices, takes
the story to the haven with `action.move`, and play begins.

### The ratings

`action.create_character` takes a name, a concept (who the character is, in a phrase), a clan, a
pronoun (such as she, he or they), a voice (how they speak, in a few words), and a rating for each
attribute and skill:

| Ratings | Spread |
|---|---|
| Attributes: `charisma`, `wits`, `resolve` | one at 3, one at 2, one at 1 |
| Skills: `awareness`, `intimidation`, `persuasion` | one at 2, one at 1, one at 0 |

From them it sets:

- **Health** = 3 + Wits;
- **Willpower** = Charisma + Resolve;
- **Hunger** = 1, and no damage on either tracker.

V5 builds Health on Stamina and Willpower on Composure and Resolve. The starter keeps the sample's
three attributes, so Wits stands in for Stamina and Charisma for Composure. It refuses, with the
reason and with nothing changed, a character already made, a name, concept, clan or pronoun left
blank, and ratings that do not fit the spread.

## The rules

Everything here is data and Lua scripts; the engine knows nothing of V5.

- **Kinds** (`rules/schema/`): `attribute`, `skill`, `character` (the player's, with `pronoun`,
  `voice`, `want`, `need` and `created`), `chronicle` (`scene`, `night`, `date`, `time`, `dusk`,
  `dawn`), `scene` (who is present in `characters`, what it cites in `cites`, and its `chronicle`),
  `person` (everyone the story meets), `promise`, `clock`, `secret_clock` (the Storyteller's alone),
  `rumour`, `fact`, `ruling`, `house_rule` and `session_record`. Every kind but `attribute`, `skill`,
  `character`, `chronicle` and `house_rule` can be made in play.
- **Actions** (`rules/actions/`): from the sample, `action.check`, `action.sense`, `action.spot`,
  `action.damage`, `action.rouse`, `action.feed` and `action.learn`; new, `action.create_character`;
  `action.wake` and `action.dawn`, which the engine runs as each session opens and closes;
  `action.pass_time`, which moves the clock on and stops it at dawn; `action.move`, which changes the
  scene; and `action.compulsion`, the die of the table's house rule.
- **Not copied:** the sample's `action.contest`. Social conflict needs a second character with
  ratings, and the starter's only character is the player's: the people the story meets are persons,
  who rate no traits, so a check against one is the player's check against a difficulty the
  Storyteller sets from how hard they resist. A pack that adds rated characters can copy it back.
- **Sessions** (`experience.toml`'s `[session]`): each opens with `action.wake` (the time is set to
  dusk, and the player's character, once made, makes a Rouse Check: on a 5 or less Hunger rises by
  1) and closes with `action.dawn` (the night moves on by 1, and the time is set to dawn). The
  Storyteller makes each session's record as a `session_record`.
- **Status lines**: Hunger, the night, the time and the place, sent to the player with every turn.

### Rulings and house rules

Rulings are prose rules, stated once so that they bind, each naming the actions it rules on in
`applies_to`. Two ship with the starter, and the session-zero scene cites both:

- `rules/rulings/messy_critical.toml`, kind `ruling`: what a messy critical means, as written;
- `table/house_rules/compulsion_die.toml`, kind `house_rule`: this table's house rule, a six-sided
  die after a messy critical, on 1 to 3 the clan's Compulsion takes hold until the scene ends.
  `action.compulsion` rolls it.

House rules are a kind of their own, in the table's own directory, because the engine keeps each
kind of entity in one directory. A ruling made in play, such as a Prince's edict, is made as a
`ruling` with its `level` (`system`, `table` or `chronicle`) and lives in the save. `applies_to`
holds the actions' IDs as texts, not references: a save holds no actions, so a reference to one
would stop the save from loading.

## Test cases

`mythosline test examples/v5_starter` runs them, with fixed dice and canned model replies:

- `rules/tests/check_rolls.toml`, `damage.toml` and `hunger.toml`: the sample's test cases of the
  same names, played on a character made in their second turn;
- `rules/tests/creation.toml`: `action.create_character`'s refusals, then the character made once;
- `rules/tests/night.toml`: `action.pass_time`, `action.dawn`, `action.wake` and `action.move`;
- `rules/tests/secrets.toml`: a fact made and learned, `action.sense`, `action.spot` and the house
  rule's die;
- `scenes/tests/session_zero.toml`: session zero (a sire, an ally, a promise, the character, the
  haven and an hour passing), its closing, a resume, the next session's opening and two turns on the
  world it made, one a look-up of a person marked to fade;
- `scenes/tests/served.toml`: the same session zero up to its closing, which `mythosline serve
  --scripted` can play (it cannot continue a save part way through a test case);
- `scenes/tests/correction.toml`: a check against the wrong difficulty, corrected by the player and
  played again with the same dice.

## Owners

`experience.toml`'s `[owners]` table names an owner for every entry at the top level: the lead agent
for `experience.toml`, `lint.toml` and this file, and one agent each for `rules`, `setting`,
`scenes`, `characters` and `table`. `lint.toml` holds the starter's house style.
