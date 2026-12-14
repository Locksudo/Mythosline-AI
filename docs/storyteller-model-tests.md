Revision: 1

Status: Input for planning, beside `docs/storyteller-lessons.md`. Nothing here is decided, and Kale has chosen no model or setting from it. The samples are small, and the costs are estimates.

# A thinker and a narrator: model tests from the chronicle

## Why this document exists

`docs/storyteller-lessons.md` sorts what the *Limestone and Ash* chronicle taught into engine core, V5 pack and table. On the same day, 14 December 2026, Kale asked which Anthropic model narrates best, and then which decides best, for a Storyteller split into a model that thinks and a model that narrates. Two rounds of tests followed. This document gives their results and the leads they suggest for stage six, and says plainly what they cannot show.

Kale's long-term aim, in his words: "So my aim long term is to have a powerful thinking model just issue out the grunt work to weaker local agents; likely nit [not] even LLMs as they only need to communicate with the machine and then the thinking model communicates to the narration model the rulings, Vault, etc". The Vault is the chronicle's file of secrets that only the Storyteller sees.

In this engine the machine is the engine itself: it rolls the dice, runs the rules and checks every change, with no model (section 10). One model does the rest. In one conversation per turn it reads the situation, calls actions and writes the narration, and it also writes the summary when the window is folded (`summarise` in `src/session/session.cpp`). It is the same model for every call: `AnthropicConfig::model`, `claude-opus-5-5` by default (`include/engine/anthropic_backend.hpp`), or `--model` on `play` and `serve` (`src/cli/main.cpp`). No effort level is set.

The split the tests tried, after the one Kale describes, has three parts:

- **Machinery**, with no model: the store, the dice, the rules, look-ups. In the tests its part was done beforehand, by hand: the situations and the facts in each brief were prepared for the models.
- **A thinker**, which reads the situation, decides what happens and writes it as a brief in notes, followed by a list of what it made up (New facts) and its reasons (Why), which are kept for the game and never shown to the narrator.
- **A narrator**, which sees only the brief and a style guide, never the record or the secrets, and writes what the player reads.

The questions were:

1. Which model, at which effort, narrates best from a brief alone?
2. Can a change to the brief and the narrator's guide stop spoken lines being told as description?
3. Which decides better as the thinker: Claude Opus 5.5 or Claude Fable 5.2?

## How the tests ran

- **Material.** Beats from Session 21 of the chronicle, the only session whose narration was kept word for word. Round 1 used ten beats; round 2 used the five of them with real exchanges (part 1), and three moments for the thinkers (part 2).
- **Briefs.** In round 1 and in round 2's part 1, each brief was written from the beat as played, so the decisions in it were the ones made in play, and only narration was tested. In round 2, part 2, each thinker got only the situation before the moment (who was there, what each knew, what the player character had just said or rolled), never the outcome as played, and decided for itself.
- **What each saw.** Narrators saw the brief (about 3 KB) and a style guide (about 3 KB), nothing more. Each thinker run got one file of about 15 KB, holding a thinker's guide, the narrator's style guide and the three situations (about 2.5 KB each, with the facts that mattered already picked out), and decided all three in turn. Only player-facing facts were used: nothing secret was read, written or narrated.
- **Models and effort.** Narrators: Claude Haiku 5.5, Sonnet 5.5 and Opus 5.5 at low effort, and Haiku and Sonnet also at high. Thinkers: Claude Opus 5.5 and Claude Fable 5.2, with effort not set. Five runs of each beat per narrator; three runs of each moment per thinker.
- **Checks.** Blind checkers (Claude Opus 5.5) read every output under random codes: one per beat in round 1, two per beat in round 2's part 1, and for the thinkers an Opus checker with a Claude Sonnet 5.5 checker as a second opinion. In the narrator tests every flag's quotation was confirmed in the text, and serious flags were reviewed blind before the codes were opened. Kale read a blind page of his own and made his picks.
- **How they ran.** As Claude Code agents, not through the engine. Each agent read its files with tools and wrote its answer to a file. Costs are the agents' token counts at list prices; times are whole agent runs, reading included.

### What this cannot show

- **Small samples.** Ten beats of one session, five runs each; then five beats, and nine decisions per thinker. A difference of a few tenths in a score out of five is within what a second checker or a second session could move.
- **One chronicle, one style.** Second person, present tense, British English, a slow political tone. Another table may differ.
- **One family judging itself.** Opus wrote round 1's briefs, narrated, and judged the craft, so craft scores may favour Opus. The Sonnet second opinion was added only for the thinkers. Kale's own blind picks are the check from outside.
- **A small, picked situation.** Each thinker's situation had the facts that mattered already chosen for it. In play a thinker must find them in a far larger context, which is what lesson 1's context built from who is present is for, and that context adds to the thinker's cost.
- **No secrets.** Nothing in the tests was secret, so they say nothing about whether a split leaks less.
- **One beat at a time.** No run carried a voice or a fact across consecutive beats, so drift over a session is untested.
- **No tool calls.** The thinkers decided outcomes in prose. In the engine a thinker would call actions and get their results back first (section 10).
- **Effort and cost.** The thinkers' effort was not set or tuned, so the gap in time and cost between them may be partly a gap in effort. Costs are token counts at list prices, not bills. Times include reading files, so they are not the wait a player would see.

## Round 1: which model narrates from a brief

| Narrator | Real errors in 50 | Slips per narration | Craft, out of 5 | On length | Cost per beat (est.) |
| --- | --- | --- | --- | --- | --- |
| Opus 5.5, low | 0 | 0.58 | 4.36 | 47 of 50 | about 2.0 cents |
| Sonnet 5.5, low | 4 | 0.66 | 3.88 | 46 of 50 | about 1.4 cents |
| Sonnet 5.5, high | 1 | 0.66 | 3.74 | 47 of 50 | about 2.1 cents |
| Haiku 5.5, low | 1 | 1.26 | 3.14 | 35 of 50 | about 0.15 cents |
| Haiku 5.5, high | 1 | 1.26 | 3.10 | 37 of 50 | about 0.24 cents |
| As played | not comparable | | 3.40 | 10 of 10 | roughly 20 to 35 cents |

A real error is a new or wrong fact, a leak, or the player's character made to act. A slip is a note in the brief dropped, a loose rules note, or subtext told outright. "As played" is the chronicle's own text for the same beats, written live by Claude Opus 5.5 at high effort with the whole record in view and no brief, so its errors cannot be counted the same way.

- **Opus at low effort narrated best**, with no real errors in 50 and the highest craft. Sonnet at low effort was the step down, at about two-thirds of the cost. Haiku cost under a tenth as much as Opus, but slipped about twice as often and kept to length less, and 5 of its 10 runs called tools they had been told not to use; no Sonnet or Opus run did.
- **High effort did not clearly help narration**, and took 1.5 to 1.7 times as long.
- **Narration from a brief scored above the narration as played** (4.36 against 3.40, from the same checker). The briefs were written with hindsight, from beats whose decisions were already made, so this is a lead, not proof.
- **The split does not cut cost by itself.** The narration as played cost roughly 20 to 35 cents a beat, from about 350,000 tokens of context on every call. A narrator's call costs a few cents at most, but the thinker still reads the whole context, and a full brief is longer than the narration it stands in for.
- **The brief's shape matters.** In a pilot (one run per model), narrators copied about a third of a prose brief's five-word phrases, against about a fifth of a brief in notes. An interpretive line in one beat's notes was lifted into 20 of its 25 narrations, so interpretation belongs under Subtext. A person the brief gave no pronoun was mostly given one pronoun by guesswork, and once the other.

Kale's verdict after his blind read: "Opus: low effort was most my choice es I believe", and later, "I think opus low is still the better narration one".

## Round 2, part 1: spoken lines told as description

Kale, after the blind read: "My biggest pet peeve from some narration was having the lines that should be dialog be merely description".

Across round 1's 260 narrations (the 250 test runs and the ten beats as played), this was the share of the lines the notes had someone speak that came out as description instead: Haiku 13.6% at low effort and 12.3% at high, Sonnet 3.4% and 1.7%, Opus 1.7%, as played 2.1%.

Two changes were tested together, on the five beats with real exchanges, five runs each, at low effort:

1. **A narrator rule:** spoken words go in double quotes, and summary is only for things said off the page.
2. **"Says" lines in the notes:** each line someone speaks is marked "Name says:", with what they mean and, where it matters, a key phrase of a few words for the narrator to use word for word.

| Narrator, low effort | Told as description | Craft, out of 5 | Narrations with a real error, of 25 | Copied from the notes |
| --- | --- | --- | --- | --- |
| Haiku 5.5 | 22.9% / 0% | 2.65 / 3.50 | 1 / 4 | 25% / 24% |
| Sonnet 5.5 | 5.7% / 0% | 3.60 / 4.07 | 0 / 1 | 28% / 25% |
| Opus 5.5 | 2.9% / 0% | 3.82 / 4.24 | 0 / 2 | 26% / 23% |

Each cell is before / after. "Before" is round 1's narrations of the same five beats, read again by round 2's two checkers alongside the new ones, so it differs from round 1's table. Key phrases were used word for word 96 to 100% of the time.

- **The two changes together ended the problem** on this sample, and craft rose for all three narrators. Which change did the work was not tested apart.
- **Spoken lines became where small facts slip in.** Real errors rose a little. Both of Opus's were a spoken line giving a minor character a home town the notes never gave; one run also left a stray line of the notes in the text. Both Opus narrators noticed their own slips, but had been allowed only one write.
- **The notes themselves can leak.** A note on how a line should be delivered found its way into the spoken words. A house rule the notes named only by its label got five different meanings from five narrators, and a person given no pronoun was guessed at again. Both were counted against the notes, not the narrators.

Kale's blind picks: four of his five were narrations with the fix (Opus twice, Haiku once, Sonnet once), and one was Opus from round 1.

## Round 2, part 2: Opus or Fable as the thinker

Claude Opus 5.5 and Claude Fable 5.2 each decided three moments, three times each: nine decisions per thinker. The thinker's guide gave Kale's test for a good beat in his words (what the player wants, what they need, and the barriers between them: see "Kale's principles for the Storyteller" in `docs/storyteller-lessons.md`), asked for notes in fixed sections, and asked for every invention to be listed under New facts. Claude Opus 5.5 at low effort narrated every set of notes, so only the thinker varied. The checkers were given Kale's test too, and judged each decision by it.

| | Opus 5.5 thinking | Fable 5.2 thinking |
| --- | --- | --- |
| Decision by Kale's test, out of 5 (Opus checker / Sonnet checker) | 4.22 / 3.67 | 4.33 / 4.11 |
| Notes, out of 5 (Opus / Sonnet) | 4.33 / 4.00 | 4.56 / 4.11 |
| Craft of the narration made from the notes, out of 5 | 4.44 | 4.78 |
| Best of the six on a moment (both checkers agreed) | 1 of 3 | 2 of 3 |
| Serious contradictions of the situation | 0 | 0 |
| Minor contradictions (Opus / Sonnet) | 2 / 2 | 4 / 8 |
| Decided something for the player's character (Opus / Sonnet) | 2 / 0 | 0 / 0 |
| Left the player a real choice, of 9 (Opus / Sonnet) | 9 / 8 | 9 / 9 |
| Inventions per decision (Opus checker) | 4.9 | 5.1 |
| Of those: worth keeping, harmless but not needed, harmful | 30, 14, 0 | 30, 15, 1 |
| Inventions left off New facts, per decision (Opus checker) | 0.67 | 0.78 |
| Time per decision | about 4.8 minutes | about 47 seconds |
| Cost per decision (est.) | about 62 cents | about 17 cents |

Costs are the agents' token counts at list prices in December 2026 ($20 per million output tokens for Opus 5.5, $40 for Fable 5.2), less the agent setup both shared. Fable cost less because it used far fewer tokens.

- **Fable 5.2 decided at least as well, in less time, at a lower estimated cost**, on this sample. Both checkers scored its decisions and its notes higher, and the narration made from its notes scored higher too.
- **Both were sound.** Neither seriously contradicted the situation, and every decision left the player a real choice, but for one of Opus's by one checker.
- **Where each slipped.** Both sometimes had a character hint at what the thinker's own Never line forbade (twice each, by the Sonnet checker). Fable also misstated a roll's result in one line of its notes (its rules line had it right), and gave the player's character a standing the situation never gave, as something another character knew; that was the invention judged harmful. Opus had a character act against their nature as given, and twice recorded as agreed a meeting that the beat ended still waiting on the player's yes (by one checker).
- **What each made up.** About two-thirds of each thinker's inventions were judged worth keeping and about a third harmless but not needed, which is Kale's question, "will this simply bloat the experience by existing", in numbers. Roughly one in seven of the things each made up was left off its New facts list.
- **Not tested:** Opus 5.5 at a lower effort as the thinker; Sonnet 5.5 as the thinker; any set effort; why Opus took longer (the times are whole agent runs, and some of the gap may be overhead, such as rereading files).

Kale's blind picks: Fable's thinking on all three moments (the checkers chose Opus's on one of them). His read, in his words: "I think the Fable and Opus thinkers were close but Fable had better decision making on what to save after and what was the subtext for the room".

**Not decided.** Kale's words afterwards: "As it stands right now I think I have enough data to make a surface level choice." He has not said what that choice is, and nothing here records one for him.

## Leads for stage six

These are leads from small samples, for whoever plans stage six. None is a decision.

1. **A role for each call, each with its own model and effort.** The tests point to different models for different jobs: Opus 5.5 at low effort narrated best, and Fable 5.2 may decide better. Today one model plays every call, the summary included, and no effort is set, so Opus 5.5 runs at its API default, medium. A model and an effort for each role (thinker, narrator, summary), set in the experience or on the command line, would let each table choose; every request should set `output_config.effort` (as "Smaller things" in `docs/storyteller-lessons.md` also says). Defaults belong to a measured test, not to this one.
2. **The narrator as its own call, which sees only the brief.** On this sample a narrator working from a brief alone made few real errors. Give it the brief and the table's style, and no tools at all, rather than tools it is told not to use: 5 of 10 Haiku runs used them anyway. This is also a structural answer to lesson 8: a narrator cannot reveal what it never sees, though the tests did not try it. Three things to weigh: the player waits through the thinker's whole call, tool calls included, before any narration can stream (section 11 streams the model's text today); whispers (section 17) would be the thinker's, as tool calls, with the narrator writing only what everyone sees; and the brief becomes the one channel through which anything secret could reach the narration.
3. **The machinery writes much of the brief.** Much of each brief in the tests was facts the engine holds already, or could: the scene, who is present, each person's pronoun, voice and what they know, the player's words, and the result of any roll. Filled in from the store and the turn, they would leave the thinker to write only the decisions: what happens, who says what, the subtext, what to avoid, and New facts. It would also stop facts being restated wrongly: one thinker misstated a roll's result in its notes while its rules line had it right. Cost comes from two places, the context each call reads and the thinking each call does, and the split changes neither by itself. The narration as played read about 350,000 tokens a call, where this engine's budget is 60,000 (D-035); the context built from who is present (lesson 1, gap 3) and a cached window ("Smaller things") bring that down. The thinkers in part 2 read about 15 KB for their three decisions, yet cost an estimated 17 to 62 cents a decision, which with so little to read was mostly their own output; effort, never set in the tests, is the lever there.
4. **A brief in notes, in fixed sections.** An illustration from the engine's own sample, not from the chronicle (the gate scene of `examples/v5_sample`, as scripted in `scenes/tests/gate_guard.toml`):

   ```
   Scene: the gate of Elysium. Present: Marcus (he), keeping the gate; the player's character (she).
   Player: shows Marcus the Prince's seal on her letter and asks him, politely, to let her through.
   Rules: her check passed, three successes against a difficulty of 2.
   Beat: Marcus reads the seal and stands aside.
   Marcus says: she may go in, with a word of warning. Key phrase: "Mind the stairs."
   Subtext: he has warmed to her.
   Never: words or actions for the player's character.
   New facts: none.
   ```

   The sample's scripted reply narrates it as: Marcus turns the letter over, studies the seal, and steps aside. "Go on in. Mind the stairs."

   The first three lines are the machinery's; the rest are the thinker's. From the tests: notes, not prose; interpretation under Subtext only; a pronoun for every person, which the store can carry; a rule given by what it means, not only by its name; and notes on delivery kept apart from the words spoken.

   The sample's Marcus has two values seen by the Storyteller only (`characters/marcus.toml`): his attitude to the player's character, and his allegiance. The brief passes on the first as Subtext, something to show rather than state, which is what Subtext is for; section 17's audiences do not tell these two kinds of secret apart. It leaves the second out, so the narrator cannot reveal it. But nothing in the brief stops the narrator from inventing a loyalty for him, which would then bind like any fact made up in play (the first of Kale's principles in `docs/storyteller-lessons.md`). A Never line that named the secret would hand it over, and even "Never: give Marcus a master" points at it. A standing rule for every narration (add no loyalty, debt, past, knowledge or want that the notes do not give) guards without pointing, and the engine, which knows every Storyteller-only value, could check the narration for their words before sending it. Neither was tested.
5. **Keep the dialogue fixes, and check what is spoken.** Both fixes ended spoken lines told as description, and craft rose. Spoken lines then became where small facts slipped in, so add the standing rule above, and a deterministic check of each narration against its brief: any name, place, number or date found in neither the brief nor what the players may see. Both Opus narrators noticed their own slips but could not rewrite, so one rewrite of a flagged phrase would be cheap. A check before the players see the text means holding the narration back until the check is done, which is a trade against streaming (section 11).
6. **The thinker: Fable 5.2 looks the better default on this sample, but test more first.** Before choosing a default: Opus 5.5 at low and medium effort as the thinker; Sonnet 5.5 as the thinker; set efforts; the wait a player would actually see, through the engine's own loop with tool calls; and longer runs. Claude Fable 5.2 also differs from Opus 5.5 at the API, as documented in late 2026: its check on reasoning blocks handed back to it is enforced on every account, where Opus 5.5 may or may not enforce it (the engine hands reasoning back only within a turn, through `OpaqueBlock` in `include/engine/model.hpp`, which should fit); it needs 30-day data retention, so it is not available under zero data retention unless Anthropic allows it; its default effort is high, not medium; its list price per token is twice Opus 5.5's, though in the tests it used far fewer tokens; and prompts written for earlier models can be too prescriptive for it. Check these against the documentation, and in a live check, before offering it.
7. **New facts and Subtext show a thinker's quality, and New facts feed entities made in play.** Kale's read of the thinkers rests on exactly these two: "what to save after and what was the subtext for the room". A New facts list is the natural input to entities made in play (lesson 7, gap 1), each made through the same checked operations as any other change. But roughly one in seven of what the thinkers made up was left off their lists, so the list alone is not enough: the check in lead 5, run over the notes too, would catch most of the rest. And about a third of what they made up was judged harmless but not needed, so whether to keep a new fact deserves a step of its own (Kale's third principle).
8. **One beat per call.** Two narrators given three beats in one run filed beats under the wrong labels (the thinkers, too, had three moments to a run). The engine's turn loop already gives one call per beat; a thinker's or a narrator's call should keep that.

## Open questions worth a test

- **Opus 5.5 at lower effort, and Sonnet 5.5, as the thinker**, against Fable 5.2, each at a set effort.
- **The wait.** Time to the first narrated word through the engine, with a thinker's call and its tool calls before the narrator's.
- **Secrets.** Does a narrator working from a brief leak less than one Storyteller that sees everything? The sample's Storyteller-only values would do for a first test.
- **How much of a secret the narrator needs.** Kale's aim has the thinker pass the narrator "the rulings, Vault, etc"; these tests gave the narrator nothing secret at all. Where between the two is right?
- **Drift.** A session of consecutive beats from briefs alone: do voices and small facts hold?
- **Checks.** How many of the tests' flagged errors would the check in lead 5 catch? The flagged narrations are ready-made cases for lesson 11's slips kept as tests.
- **Barriers.** Can a thinker be asked to find the barrier between what the player wants and what they need (Kale's second principle), and does it do better when everyone else's wants are kept as data?

## What this rests on

- **Read directly.** The two rounds' write-ups and tallies, the narrators' style guides, the thinker's guide, the checkers' instructions, and decision files from both thinkers; the figures here are copied from the tallies, not recomputed. Kale's words in the project chat on 14 December 2026, quoted as he typed them, with square brackets for a word put right. In this repository, at `main` `03b2ecf`: `DESIGN.md` revision 26 (sections 2, 10, 11, 14 and 17), `DECISIONS.md` revision 39 (D-069), `include/engine/anthropic_backend.hpp`, `include/engine/model.hpp`, `src/cli/main.cpp`, `src/session/session.cpp`, `src/model/anthropic_json.cpp`, and the sample's gate scene.
- **From Anthropic's documentation, as of late 2026.** Model names, list prices, effort levels and their defaults, and Fable 5.2's differences from Opus 5.5. Check them before building on them.
- **Kept outside this repository.** The test files (briefs, narrations, checks and scripts) are kept with the chronicle, since they hold its text. Nothing in this document comes from the chronicle's secrets, and no chronicle text is quoted.
