# V5 coterie: two at the gate

The sample's scene played by two: a **coterie** (a small group of vampires who act together) of
two player characters arrives at the stage door of Elysium, where Marcus keeps the gate. Wren
Castell is the sample's courier; Ash Mercer is an informant who knows the city's back ways. Both are
listed in `experience.toml`'s `players`, in that order, so every session seats both, and each
player is named by their character's ID. It is stage four's example of group play (design sections
16 and 17): turns by either player, values and actions seen by everyone, by their owner or by the
Storyteller only, and whispers from the Storyteller to one player.

## The rules are the sample's

`rules/` is an exact copy, byte for byte, of every file under `examples/v5_sample/rules/` outside
`rules/tests/`, at the same path, and nothing else: the sample's rules test cases name its one
player character, `character.player`, which the coterie does not have. To change the rules, change
the sample's and copy the file over, so the two stay identical. The check, damage, Hunger, social
conflict and the secrets are described in `examples/v5_sample/README.md`. The two facts in
`setting/facts/` are copies of the sample's too.

So, as in the sample, each player sees their own character's clan and which facts their character
knows, and not the other's; no player sees Marcus's clan, attitude or allegiance, or any fact's
text; `action.sense` is seen only by the player of the character it names, `action.spot` and
`action.learn` by no player; and damage is seen by both. The Storyteller tells one player what only
their character perceives with `engine.whisper`. The engine filters what each player is sent, but
not what the Storyteller narrates, which both players hear.

## The test cases

- `scenes/tests/coterie.toml`: four turns, two by each player, each naming its player with `by`.
  Wren shows Marcus the Prince's seal (a check both players see) and the Storyteller sets his
  attitude to 1, which neither sees. Ash opens his senses (`action.sense`, which only Ash sees); a
  whisper to Marcus, who is no player character, is rejected, and one to Ash reaches him alone.
  Wren asks Marcus who he is waiting for: a spot and her learning Marcus's secret are seen by no
  player, though the change to her `knows` reaches her; a whisper tells her of a watcher; and the
  reply is cut short, which gives both players the notice. Ash presses Wren to leave
  (`action.contest`, seen by both), and she takes Willpower damage, which both see. Its opening
  comment works through its dice and what each player is sent; played through
  `engine serve --scripted`, it ends on the digest `engine test` prints for it.
- `scenes/tests/coterie_resume.toml`: three turns with no die rolled. The Storyteller whispers to
  Ash in the second, and the third continues the session from its save (`resume`) and sets
  Marcus's attitude to -1, so turns that name their player and a whisper made before the stop
  survive a save and a resume. `engine test` plays it; `engine serve` refuses it, as it does every
  test case that continues from its save part way through.

## Layout

```
experience.toml                  name, players (character.wren, character.ash), start scene, the
                                 Storyteller's instructions for two players, the budget, owners
rules/                           a copy of examples/v5_sample/rules/, but for rules/tests/
setting/facts/prince.toml        who rules the city, a copy of the sample's
setting/facts/marcus_debt.toml   Marcus's secret, a copy of the sample's
scenes/elysium_gate.toml         the one scene, the two of them arriving together
scenes/tests/coterie.toml        the group test case: four turns, with whispers, secrets and a
                                 contest between the two
scenes/tests/coterie_resume.toml a whisper, then a resume from the save
characters/wren.toml             Wren Castell, the first player character: Hunger 2, unhurt, who
                                 knows fact.prince
characters/ash.toml              Ash Mercer, the second: Hunger 1, unhurt, Health 7 and
                                 Willpower 4, who knows fact.prince
characters/marcus.toml           the gatekeeper, as in the sample: his clan, his allegiance, and
                                 fact.prince and fact.marcus_debt among what he knows
```

## Running it

From the repository root, after building (see the top-level README):

```
./build/engine validate examples/v5_coterie
./build/engine test examples/v5_coterie
```

`validate` prints `no problems`. `test` prints a `PASS` line with the final state's digest for each
test case, then `2 tests: 2 passed, 0 failed`. Neither needs a network or an API key.

`engine play` is for an experience with one player character, so it refuses this one. To play it
against the Anthropic API, with your key in `ANTHROPIC_API_KEY`, use the client, which plays both
players at one terminal:

```
./build/engine-client ./build/engine examples/v5_coterie --save <directory>
```

Begin each line with the name of the character who speaks it, `wren:` or `ash:`, as in
`ash: I stay in the shadows and watch Marcus.` The client shows each message once, and marks one
that was sent to only one player, such as a whisper. Each turn is saved as it happens; type `/quit`
to stop, and run the same command again to continue.
