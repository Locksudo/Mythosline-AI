# Two saves in save format 3

The engine of stage six (commit 5dabb7d, `ac73aec` in the repository the project moved from) made these
two saves, by playing scripted chronicles through `Session`. They show that a save from before format 4 is
still read and carried over, so they are never made again and never edited. BRIEF-S7-11 has the background.

## `road_stage_six`: The Salt Road, for two players

Of [`road_then`](../experiences/road_then/), with dice seed 41. [`road.hpp`](../road.hpp) has the story,
turn by turn, and says which rule of the carry-over each change in it is for.

| Turn | What happens |
|---|---|
| 1 | The first session opens; a die for the weather |
| 2 | Mira loses hit points, gains money, two things, a scar, some luck and a knack, and changes her oath, tale and destination |
| 3 | Tam's luck, might, mood, pack, destination and knacks change; a rumour is heard; `pledge.salt`, `ruling.tolls` and `scene.mill` are made, the story moves to the mill, and Tam is whispered to |
| 4 | The first session closes; `camp_log.first` is made |
| 5 | The second session opens |
| 6 | Mira rolls and grows stronger; then the turn is played again at her correction, with a harder target, and she does not |
| 7 | Tam rolls; Mira is whispered to; Tam's correction of turn 5 is recorded. The session is left open |

## `starter_stage_six`: a chronicle of the V5 starter, for one player

Of `examples/v5_starter` as it was at that commit, with dice seed 1312. The people and places in it were
made up for the test.

| Turn | What happens |
|---|---|
| 1 | Session zero opens, in `scene.session_zero` |
| 2 | The date is set; the player character's sire and a friend are made (`person.corwin_thale`, `person.dilys_okoro`) |
| 3 | The character, Edda Marsh, is made with `action.create_character` (attributes 3, 2 and 1; skills 2, 1 and 0), and her want and need are set |
| 4 | Her haven (`scene.sail_loft`) and a promise (`promise.thale_errand`) are made; the story moves to the haven, and 90 minutes pass |
| 5 | A fact (`fact.ledger_page`) and a ruling (`ruling.quay_truce`, whose `applies_to` holds two texts) are made; she passes a check with Hunger dice, and learns the fact |
| 6 | The first session closes; its record is made (`session_record.session_one`), and the night moves on to 2 |
| 7 | The second session opens, with a rouse die |
| 8 | A check fails and `person.note_bearer` is made; then the turn is played again at a correction, the check is easier and passes, and that person is not made |
| 9 | She takes two superficial damage to Health, and her sire's notes are written; the narration is flagged for the name Marlowe |
| | A correction of turn 5 is recorded. The session is left open |
