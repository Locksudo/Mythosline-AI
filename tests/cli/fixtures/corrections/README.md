# Corrections: two at the gate, corrected

A fixture for corrections and the rewrite of the latest turn (BRIEF-S6-14). Everything outside
`scenes/tests/`, `failures/`, `served/` and `problems/` is a copy of `tests/game/fixtures/made`, byte
for byte except `experience.toml`'s first comment and its owner for `problems/`, and this README: the
coterie of two, Wren and Ash, at the gate of Elysium, with Marcus's secret, `fact.marcus_debt`, whose
text a player sees once their character's `knows` holds it.

## The test cases

- `scenes/tests/served.toml`, which `mythosline serve --scripted` plays: Wren talks to Marcus (a check
  against 2) and learns his secret; she corrects her turn, and the replay checks against 4 with the
  same dice and teaches her nothing. Ash waits by the door; Ash corrects turn 1 and Wren corrects
  Ash's turn 2, each recorded only; then Ash corrects his own turn 2, whose replay the narrator
  refuses, so the turn stands as it was with the notice `rewrite_failed`. Seeded, so that a save can
  be made of it.
- `scenes/tests/corrected.toml`, which `mythosline test` plays: a correction recorded only, a rewrite,
  the session continued from its save, and a second rewrite of the same turn, with the state it
  expects.
- `failures/tests/listed_dice.toml`, which `mythosline test` plays (BRIEF-S7-09): a turn that rolled, put
  back twice when a call failed and played again, with a list of dice that goes back with it.
- `served/tests/put_back.toml`, which both commands play (BRIEF-S7-10): a turn whose narrator's call
  fails, played again with the same dice, and a turn that waits while the one before it is corrected.
- `problems/tests/correct_keys.toml`: each problem a correction's keys can have in a test case, at
  its key. `mythosline test --only problems` fails it.
