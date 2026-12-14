Revision: 2

Status: Input for planning. Nothing here is decided: anything taken up is settled in `DECISIONS.md` and built through a brief, as usual.

# Lessons for the Storyteller layer, from a 58-session V5 chronicle

## Why this document exists

The engine was designed first. Kale then ran a Vampire: The Masquerade 5th Edition chronicle, *Limestone and Ash*, with an AI Storyteller, to learn how the storytelling side should work before the engine is finished. It ran 58 sessions between early November and mid-December 2026: first in a chat project with Google Docs as its record, then, from Session 23, in Claude Code on local Markdown files with Python tools and hooks. From Session 30 every slip the Storyteller made was logged with its cause, and eight rounds of fixes were built from that log.

Kale's aim for the engine, in his words (14 December 2026): "a factory ready VTM Storyteller that could have the baseline lessons and good protocols in place or swap it out for a different system or style of game."

This document reads the engine at `main` `367a279` (`DESIGN.md` revision 22, `DECISIONS.md` revision 33) against what the chronicle taught. It is written for whoever plans stage five and the briefs after it, and names the files and decisions each point touches. It quotes nothing from the chronicle beyond what illustrates a lesson, and none of its secrets.

Revision 2 (14 December 2026) adds two sections, "Kale's principles for the Storyteller" and "A thinker and a narrator: the model tests", the second summarising `docs/storyteller-model-tests.md`. They read `main` at `03b2ecf` (`DESIGN.md` revision 26, `DECISIONS.md` revision 39). Since revision 1, D-069 has made the Storyteller stage six, after stage five's tooling and relay and before packaging and release, now stage seven. The sections from revision 1 are otherwise unchanged and still read the engine at `367a279`, so where they speak of planning stage five, read stage six.

## The evidence

- **The slips.** 84 were logged from Session 30 to Session 58, about three a session; Session 58 had ten. The 37 since the sixth round of fixes were sorted by cause: 12 a non-player character acting beyond what they could know; 7 a rule taken from memory or left unclear; 6 the player's words read wrongly; 5 a stale line in a standing rulings file; 3 a fact or an offstage move never written down; 3 an empty search taken as proof; 1 a beat split in two. Across all 84, sorted only roughly by keyword, memory was the commonest cause.
- **Structure beat reminders.** Fixes built into the tools held: the save faults they targeted did not come back. A reminder injected before every message did not stop judgement slips, such as a character knowing too much. The engine builds every call itself, so it can supply structure where the chronicle could only remind.
- **The world outgrew any window.** By Session 58 the player-facing record was about 4.7 MB, roughly 1.2 million tokens: 206 character cards (69 at Session 23), 358 promises, 207 rumours and 1.7 MB of session records. That is more than the model's 1M-token window, and twenty times the default budget of 60,000 tokens a call (D-035).

## Where things belong: core, system pack, table

The line that makes "swap the system or style" work:

- **The engine core** holds the mechanisms: how facts, knowledge, promises, clocks, sessions and checks work. It is the same for every system and every table.
- **A system pack** holds a ruleset's rules, and the content those mechanisms carry for it. In this engine that is an experience's `rules/` (section 7), so V5 is one pack among possible others (R-4).
- **The table** holds what one group sets differently from another (who rolls, tone, house rules), and the chronicle itself (its people, places and secrets). In this engine that is the rest of an experience: the Storyteller text in `experience.toml`, its characters, facts and scenes.

Swapping the system swaps the pack; swapping the style changes the table's settings; the core stays. Sorted this way, almost every lesson below is core: what play taught is not tied to V5.

Two of the chronicle's features split across the line, and are worth naming because they look like V5 features:

- **Boons.** The ledger of promises (who owes whom, in what words, by when, and how it stands) is core: any game of intrigue needs one. Boon grades and the etiquette of calling one in are V5.
- **Secret clocks.** Clocks that tick offstage, where players cannot see them, are core: any game with a Storyteller has them. What is on them belongs to the chronicle.

Hunger, Rouse Checks and the Masquerade are V5 through and through. The full sort follows the lessons.

## The lessons

Each lesson gives what play showed, the fix that held, what it asks of the engine, and where the engine stands today.

### 1. Look before you state

- **Play:** the Storyteller said what it remembered, not what the record said. A minor character named on a place's card was improvised as someone else; a character already at the top of a Background was offered another dot from memory.
- **Fix that held:** short Facts sections on every card, a look-up tool, and a "who" card for each person present that also carried their promises due within the week.
- **For the engine:** the Storyteller should not have to decide to look. Each turn should carry the cards of everyone present, with a look-up action for anyone else.
- **Today:** `system_text` (`src/session/prompt.cpp`) sends the whole world as it stood when the session began, and `opening_block` the values changed since (section 14, D-034). That suits the sample and cannot scale (lesson 10, and gap 3 below).
- **Layer:** core.

### 2. A character knows only what their card gives them

- **Play:** the largest cause after the sixth round, 12 of 37: a non-player character acting on the player character's private plans, on something said out of earshot, or on a detail invented on the spot.
- **Fix that held, in part:** plans kept in their own file, under a rule saying who in the player character's circle may know them; a dated Knows section on every card; a card of its own for every named character, however minor (59 new at once). A reminder before every message did not stop it.
- **For the engine:** what each character knows should be data, written as play reveals it, and put in front of the Storyteller as theirs whenever that character is present.
- **Today:** the sample's character schema has a `knows` list of facts seen only by its owner (`examples/v5_sample/rules/schema/character.toml`), and its `learn` action adds a fact to it in play (`rules/actions/learn.lua`). That is the right mechanism. But the Storyteller sees every character's `knows` among everything else, which is exactly how the chronicle's characters came to know too much; a learned fact can only be one that existed when the session began (lesson 7); and visibility cannot change during play (section 2, "Not in stage four").
- **Layer:** core.

### 3. The player's words mean what their character means by them

- **Play:** 6 of 37. A rule telling the Storyteller to read the player's words in their narrowest plain sense pointed the wrong way: to the player, a phrase like "my daughters" meant four particular characters. The rule was reversed to "as the player character uses them", with a list of their words and whom each means.
- **For the engine:** a glossary per player character, kept as data, owned by that character's player and sent every turn.
- **Today:** nothing; it could be a value in the pack's character schema, with an `owner` audience (section 17), plus a place for it in each turn's context.
- **Layer:** the mechanism is core; the words are the table's.

### 4. Rules come from the page, not from memory

- **Play:** 7 of 37: a power used where the player's rulebook rules it out (one that only charms, used mid-fight), and other traits applied from memory. Most were settled by the player's answers and written into a rulings file.
- **For the engine:** a rule the engine scripts cannot be misremembered (section 10). What is missing is a home for prose rulings, split by where each applies: the system as written (pack), house rules (table), and rulings on this chronicle's own situations (chronicle), each sent or looked up when it is relevant.
- **Today:** rules are scripted actions and schema; prose lives only in the experience's Storyteller text.
- **Layer:** core protocol; the rules are the pack's.

### 5. Say each fact once

- **Play:** 5 of 37 came from a standing rulings file that restated where people stood. It changed only when a round of fixes changed it, so it went stale while the cards moved on.
- **Fix that held:** the rulings were rewritten to point at cards rather than restate them, and a check flags any ruling that disagrees with a card.
- **For the engine:** a fact lives on one entity; instructions and rulings refer to it by id. The store already gives each value one home (D-006); the risk is prose in the Storyteller text, which no check reads.
- **Layer:** core.

### 6. An empty search is not proof

- **Play:** 3 of 37: a search found nothing, so the Storyteller treated the thing as not so, when the record used another word for it.
- **Fix that held:** a synonyms list, and a search that answers "not found under these words" rather than "not found".
- **For the engine:** a look-up action should say what it searched for, each entity should carry its aliases, and an empty result should never reach the model as a fact.
- **Layer:** core; the synonyms are the chronicle's.

### 7. Write it down in the scene

- **Play:** 3 of 37 were facts never saved: a trade agreed in play never reached the character's card. Every new name the story produced needed somewhere to live.
- **Fix that held:** trades and similar arrangements go into the card's Facts at the scene's save, and every newly named person gets a card in that same save.
- **For the engine:** this is the biggest gap. `Store::insert` (`include/engine/store.hpp`) adds an entity only when a session starts or a snapshot loads, and D-006 closed off free-form state invented at run time. So a new character, promise or rumour has nowhere to live but the running summary. Entities made in play, through the same checked operations, are what most of the other lessons lean on.
- **Layer:** core.

### 8. Secrets leak through side channels

- **Play:** twice, secret material surfaced in an italic aside or a rules bracket rather than in the narration itself.
- **For the engine:** audiences already keep Storyteller-only values off players' screens (section 17), but narration is the model's own text, and the model sees everything. Section 2 says as much: stage four gives no guarantee that narration never reveals a secret. Keep Storyteller-only material in a marked part of each call, and check narration, asides and any status lines against it before they are sent.
- **Layer:** core.

### 9. Guard every save

- **Play:** before the sixth round, saves lost lines, doubled headings and edited files through the shell; later, garbled characters crept into the records once.
- **Fix that held:** one save tool for every change, with checks, and a check for garbled text.
- **Today:** the engine already does better. Every change is one of four checked operations against a schema, applied in a transaction and logged (section 8, D-006, D-008), and a save is refused if the experience's files have changed since it was made (section 9). Nothing to add.
- **Layer:** core, done.

### 10. The record grows, so build in housekeeping

- **Play:** see the sizes above. One character's knowledge section reached 7,300 characters.
- **Fix that held:** knowledge sections capped at 1,500 characters, with older parts kept under dated headings, and a housekeeping sweep every ten sessions, or sooner by size.
- **For the engine:** size limits on text values, a housekeeping step at session end, and above all a context that carries only what a turn needs (lesson 1).
- **Layer:** core.

### 11. Every correction is data

- **Play:** every slip was logged with its cause, and each round of fixes was built from that log.
- **For the engine:** record a correction against the turn it corrects, so slips are counted rather than remembered. Keep slips as test cases: scripted tests (section 12) cannot judge narration, but a slip replayed against the live model can, so the slips log is the start of the Storyteller's evals.
- **Layer:** core.

### Settled practice that also belongs in the core

- Open each scene with one line naming who is present and the one or two facts that matter between them and the player character.
- After each beat, a short status block: the place and time, who is present, the pack's lines (for V5: Hunger, the powers in effect and the Masquerade risk) and notes. Build it from the state rather than have the model write it from memory.
- Record an oath or promise in the words spoken, and pause to ask before a beat breaks one.
- Keep an in-game clock whose minutes add up; for V5, with dusk and dawn worked out for the setting's place and date.
- Open each session with the date and time and what is due; close it with a session record, awards, offstage moves, checks and housekeeping. For V5, a waking Rouse Check opens it and XP closes it.

### The full sort

- **Core:** lessons 1 to 11 and the settled practice above; entities made in play; a promises ledger; clocks and deadlines, secret ones included; an in-game clock; Storyteller-only material, and a way for a secret to become known in play; the session's opening and ending; a status block built from the state. Already there: dice, checked and logged changes, audiences, whispers, the hand-off (next section) and group play.
- **V5 pack:** pools of d10 with Hunger dice, messy criticals and bestial failures; Rouse Checks, Willpower re-rolls and Blood Surge; Hunger, feeding, Resonance and Blood Potency; Disciplines as actions, with their limits (some cannot be used in a fight) and which ones stay on; Convictions, Touchstones, Stains and Humanity; boon grades on top of the core ledger; the Masquerade line of the status block; XP costs and awards; dusk and dawn; rulings that are V5 as written.
- **Table settings, with Kale's as the example:** the player rolls their own character's dice and pastes the result line, and the Storyteller rolls the rest; house rules, such as a d6 for the clan Compulsion on a messy critical; the tone ("cold-war chess"), second person, present tense, British English, each beat ending "What does York do?"; rules talk in italic brackets and out-of-character talk in parentheses.
- **The chronicle:** its people, places, promises, factions, maps and secrets, and its words and synonyms lists.

## Kale's principles for the Storyteller

Kale has been a game master for a decade. On 14 December 2026, in the project chat, he set out how he makes things up at a table and what he values in a Storyteller. His words are quoted as he typed them: square brackets mark a word put right or added for sense, "[...]" marks a cut, and a few run-together words are spaced. The principles are his. The readings after them, of what they may ask of the engine, are not his words.

1. **Once it exists, it is it.** "Storytelling is such an interesting balance, making things up to keep things feeling fresh and involved is extremely important but maintaining world consistency alongside requires a very fine balance". And: "Structure to what can be made up and the proper sorting of those facts for recall later is the ultimate challenge. I have been DMing for a decade and I know that there are so many things I came up with on sky [on the fly] to be posed as always there but once it exists thats it. It is it."
2. **Want, need, and the barriers between them.** "My first mentality is always how can I tell a better story for the player, what do they want, and what do they need. Crafting the scene put barriers between those three things is where most of it emerges." His example, from early in the chronicle: a messy critical while the player character was trying to win another character's vote let his Beast show, and that character was afraid of him afterwards. "[T]hat was a perfect time to make things up. It fit, it became a barrier to the player but a barrier that opened a door but temporarily closed others."
3. **Ask whether it should be carried forward.** "Another important feature of making something up is; do i want to carry this forward. [...] The hardest question to answer is will this simply bloat the experience by existing."
4. **Simulate what a person cannot.** "Now for you, you could always craft a script simply total how much business [the player character's bar] got each day, how much money was made, any complications; for a human that is alot of mental overhead. Another part of this is playing to the strengths of what AI can do that humans can't on the fly or easily". And: "That is your strength over mine, i will just make up the stranger and if they arent engaged with i will just determine it as unimportant but you have the ability to just simulate it then give it importance for having been done so."
5. **Bend but do not break.** Of the chronicle's AI Storyteller: "Another thing that I was surprised by but I am rather impressed by your peers ability to do was roll with exceptions; make a ruling and maintain it. Bend but not break is always a good rule to have and once it exists, it does to record keeping is really good."

Readings, not Kale's words:

- **What may be made up in the moment.** Texture freely: a look, a sound, a passer-by. Anything given a name or a place is caught and kept, as an entity made in play (lesson 7, gap 1). A character's knowledge and wants are not made up in the moment, since those are what lesson 2's slips were made of. A roll's result is a licence to invent, as in Kale's example.
- **When a made-up fact binds.** Once the players have seen it, as D-029 settled for dice: a roll the players have seen stands. Until then it is a candidate the Storyteller may drop.
- **What to carry forward.** Principles 3 and 4 together suggest cheap background systems with no model (a day's takings, the comings and goings of minor characters), scripted in the pack or the experience, whose results reach a scene only when they give someone a want, a need or a barrier, with the Storyteller choosing which. The chronicle's offstage turn and its list of who had gone quiet were small versions of this, run by scripts at each session's end. In the model tests, about a third of what the thinkers made up was judged harmless but not needed: principle 3's question, in numbers.
- **Rulings.** A ruling made in play binds like a made-up fact, so it is recorded like one: in the home for prose rulings that lesson 4 asks for, at the level it applies to (the system, the table or the chronicle).
- **Want and need.** Principle 2 sets what the player wants and needs, read from play, against what everyone else wants. Kept as data on each character (lesson 2), the second would be in front of the Storyteller every turn. The model tests gave the thinker Kale's test in his words, and the checkers judged each decision by it.

## A thinker and a narrator: the model tests

On the same day Kale asked which Anthropic models suit a Storyteller split in two: a thinker, which decides what happens and writes it as a brief in notes, and a narrator, which sees only that brief. Two rounds of tests on beats from one session are written up in `docs/storyteller-model-tests.md`, with their limits: the samples are small, the costs are estimates, nothing secret was used, and Kale has chosen nothing from them. In short:

- **Narrator.** Claude Opus 5.5 at low effort narrated best from a brief alone, with no real errors in 50 narrations, and Kale's blind picks agreed. Higher effort did not help Haiku or Sonnet.
- **Dialogue.** Spoken lines told as description, Kale's "biggest pet peeve", stopped on that sample with two changes together: spoken words in double quotes, and notes that mark each line "Name says:" with its meaning and a key phrase. Small made-up facts then slipped into the spoken lines instead.
- **Thinker.** Claude Fable 5.2 decided at least as well as Claude Opus 5.5, in about a sixth of the run time and at about a quarter of the estimated cost, and Kale picked its thinking blind on all three moments. Efforts were not set, and nine decisions each is a small sample.
- **Cost.** The split does not cut cost by itself: the thinker still reads the context, and its own thinking costs too. What it may buy is a narrator that cannot reveal what it never sees (lesson 8), which the tests did not try.
- **Made in play.** The thinker's list of New facts is the natural input to entities made in play (gap 1, below), but roughly one in seven of the things the thinkers made up was left off it.

## Hand-off, pick-up and context

**The engine already hands off and picks up with no step from the player.** In Claude Code the chat was the memory: when it grew too long it had to be cleared and the record read back in, and clearing the chat was the one step the Storyteller could not take for itself. The engine has no chat to clear. It builds every call from the save (section 14): the system text (`system_text`), then an opening block (`opening_block`) with the scene, the story so far, the values changed since the session began and any whispers, then a window of recent turns (`turn_messages` in `src/session/session.cpp`). When the estimate passes the budget, `summarise` folds the older turns into the story so far, the front-end is sent `summarising`, and play carries on. `engine serve --save` resumes from the save.

**What it keeps is thinner than the chronicle's hand-off.** The chronicle's hand-off note sat on top of a record the next chat read back: cards, Facts and the session written so far. The engine keeps exact values in the store and everything else in one running summary of at most `summary_max_tokens` (1,024), rewritten at each fold, so detail that never became a value is summarised again and again, and fades. The fold should also do what the chronicle's hand-off did: write what changed onto cards and into a session record.

**API compaction does not fit this design.** Nothing compacts unless the engine asks. The API's server-side compaction (a beta in December 2026) summarises one conversation that grows by appending each reply, and context editing (also a beta) clears old tool results in agent loops. The engine sends no growing conversation: it rebuilds each call from the save, so either would duplicate the fold and take the choice of what to keep out of the save. Recommended instead: keep the engine's fold, and layer the memory.

1. Store values: exact and current. There today.
2. Cards as entities, made and updated in play: the cards of everyone present in each turn, and a look-up for the rest (lessons 1, 2 and 7).
3. A session record, written at each fold and at session end from what was saved.
4. The running summary, only for the thread of the current session.

**Budget and ceiling.** The budget per call is `context_tokens`, 60,000 by default (D-035, `kDefaultContextTokens` in `include/engine/game.hpp`). The model's window is 1M tokens, but raising the budget raises what every call sends, and only the system text is cached today (D-032), so the rest is billed at the full input price. At Claude Opus 5.5's list price in December 2026, $4 per million input tokens, that is up to about $0.24 a call at 60,000 tokens and about $4 a call near 1M. Both examples also set `session_tokens = 2000000`, and the session's total counts every token sent, cached or not (`count_tokens` in `src/session/session.cpp`, from the usage figures read in `src/model/anthropic_json.cpp`), so at a 1M budget a session would stop after about two full calls. Raise the two together, and cache the window first (see "Smaller things").

## Player-facing ideas, against the engine

Five quality-of-life ideas for the player came out of a brainstorm on the chronicle. Kale held his answer on them until the engine had been read, since it already covers some.

| Idea | The engine today | What is missing |
| --- | --- | --- |
| Built-in dice | Covered. The engine rolls every die (`src/dice/`), seeded and saved for exact replay (section 12), and each roll reaches the front-end in an `action` message. | A roll the player asks for outside an action; a Willpower re-roll chosen after seeing the dice; and a table setting in which the player rolls their own dice and the engine asks for the result. |
| Quick commands (who is here, what is owed, what is due tonight, a recap, the sheet) | Partly. `state` and `change` give the front-end the state, so a sheet needs no model call. | The rest need people, promises and deadlines as entities, and a recap. The only message a front-end sends is `turn` (`src/cli/serve.cpp`), and the text client knows only `/quit`, so commands belong in the front-end, reading the state it already has. |
| A "previously on" recap | No. `ready` carries no recap, and the running summary is never sent to players, since it can hold secrets. | A recap safe for each player, written at session start from what that player may see and the last session record, and sent with or after `ready`. |
| Undo the last beat | No, by design. D-029 settled that a roll the players have seen stands, and rejected rolling a turn back, partly because a retry could fish for a better roll. | If wanted, a correction rather than an undo: the player flags the beat, the Storyteller rewrites it with the same dice and puts right any change it made, and the correction is recorded (lesson 11). Rolling the state back while keeping the dice is the option D-029 called the most machinery. |
| Scene art | No, and it belongs outside the core: in a front-end, or the relay (D-049). | A player-visible "looks" value on characters and places, and a signal when someone new appears or the scene changes. |

## Baseline ideas, against the engine

Kale approved five baseline ideas from the same brainstorm on 14 December 2026. Each has a home in the engine.

| Idea | In the engine |
| --- | --- |
| A blank starter game with a session zero | The heart of "factory-ready": a blank V5 experience, and a session zero that writes the player's character, the setting and the first non-player characters into the experience's files, checked by `engine validate` before the first save. A save is refused once the files change (section 9), so session zero finishes before play, or the world grows through entities made in play. |
| One installer | Stage five's packaging, which also replaces the chronicle's chain of hand-applied updates with whole releases and save migration. |
| A smaller start-up | The most important of the five: the cards of who is present, an index and look-ups, in place of the whole world in the system text (D-034). |
| Rules as a module | Already the design: each experience has its own `rules/` (section 7). Missing: a home for prose rulings (lesson 4), and a way for experiences to share one ruleset; `examples/v5_coterie` carries an exact copy of the sample's. |
| Self-fixing checks after every save | Mostly there by construction: a bad change is refused before it lands (D-008). Narrative checks are not covered: a ruling that disagrees with a card, a promise past due, a knowledge section over its size. They belong in a session-end step and in stage five's linting (D-019). |

## Gaps, and a suggested Storyteller stage

Stage five, as section 2 has it, is authoring at scale and packaging: ownership checks and linting (D-019), D-026 to D-028, the relay (D-049), and packaging. Packaging fixes the formats of experiences and saves, so whatever changes those formats is cheaper before it than after. In build order:

1. **Entities made in play**, through checked operations: a new character, place, promise or rumour as the story makes it. This revisits D-006, which "closes off free-form state invented by scripts at run time", for the Storyteller rather than for scripts. `Store::insert` runs today only at session start and snapshot load.
2. **Per-character knowledge** as data, written as play reveals it, and **visibility that can change during play**, so a secret can become known (section 2's "Not in stage four"; section 17).
3. **Each turn carries the cards of who is present**, an index and a look-up action, in place of the whole world in `system_text` (D-034). D-012 closed off retrieval "unless a later stage shows a need"; this chronicle is that need.
4. **Scene changes and an in-game clock** within a session. Today the scene is fixed when the session starts or resumes (`scene_` in `src/session/session.cpp`).
5. **The session's opening and ending** (see "Settled practice"), with the pack adding its own steps.
6. **Corrections and slips**: a correction recorded against its turn, and slips kept as test cases and live evals.
7. **Recap and correction in the protocol**, so a front-end can offer them (section 15).
8. **Save migration**, guarded as the chronicle's updates were: a dry run, checks, and a way back.
9. **Then stage five as written**, with the narrative checks in linting, and room in the relay for an existing front-end such as Kale's Nightledger.

Items 1 to 4 change formats, 5 to 7 build on them, and 8 must exist before packaging. That is more than one stage's paragraph holds. The suggestion is to make items 1 to 7 a Storyteller stage of their own, ahead of stage five, so that packaging fixes formats that already hold what play needs. That is Kale's call, recorded in `DECISIONS.md` like any other.

Since revision 1: D-069 (14 December 2026) took this suggestion in another order. Stage five keeps its tooling and relay, the Storyteller is stage six, and packaging and release move to stage seven, so the formats are still fixed only after the Storyteller stage. The model tests add leads for stage six: a model and an effort for each role, a narrator call that sees only a brief, and a brief filled in largely by the engine (`docs/storyteller-model-tests.md`, "Leads for stage six").

## Smaller things

- **Cache the window too.** Only the system text is marked for caching (`mark_cacheable` in `src/model/anthropic_json.cpp`); D-032 closed off caching the scene and summary layer "until a second user justifies a hint". `turn_messages` puts the opening block, which changes every turn, at the front of the first message, so nothing after it is read from cache, across turns or between the calls of one turn. Moving the opening block after the window, with a cache mark just before it, would let the window be read at a twentieth of the input price. A chronicle of this size is the justification.
- **A longer cache life.** The cache lasts five minutes by default, and a player can think for longer; each miss writes the cached part again at 1.25 times the input price. The one-hour cache (`"ttl": "1h"`) costs twice the input price to write and outlasts the pause. Worth measuring on a real session.
- **Thinking and reply length.** `max_tokens` is 4,096 (`SessionOptions` in `include/engine/session.hpp`). Claude Opus 5.5 always thinks, its thinking counts against that limit, and the request sets no effort level, so the model runs at its default, medium. A long beat can stop at the limit; the session keeps the text and posts a "cut short" notice. Set `output_config.effort` explicitly, and watch how often the notice appears before raising the limit.
- **Refusals.** A refused reply is dropped with a notice (`src/session/session.cpp`), which is sound. The API can also retry a refused request on another model by itself (server-side fallbacks, a beta in December 2026), which would save the beat instead of losing it.

The API details here and in "Hand-off, pick-up and context" were current in December 2026; check them against the API documentation before building on them.

## What this rests on

- **Read directly.** In this repository: `README.md`; `DESIGN.md` revision 22 in full; the decisions named above; `include/engine/store.hpp` and `include/engine/session.hpp`; how `src/session/session.cpp` and `src/session/prompt.cpp` build and fold each turn's request; the Anthropic backend's requests and its handling of cut-short and refused replies; both examples; `client/protocol.cpp`; the build workflow. From the chronicle: its Storyteller instructions, the notes for its eight rounds of fixes and its hand-off changes, all 84 entries of its slips log, the review that sorted the 37, and the size of each part of its record.
- **Inferred or estimated.** How the engine would behave at the chronicle's size: it was not built or run for this. The costs, worked from list prices rather than measured. The causes of the 47 slips before the sixth round, sorted roughly by keyword.
- **Revision 2.** Kale's words in the project chat on 14 December 2026, read in full and quoted as typed. The model tests, summarised from `docs/storyteller-model-tests.md`, which lists its own sources and limits. `DESIGN.md` revision 26 (sections 2 and 10) and `DECISIONS.md` revision 39 (D-029, D-069), at `main` `03b2ecf`.
