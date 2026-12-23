// Reading a save (BRIEF-S7-12, choice 1): everything the log and the snapshots say of a session is worked
// out here, once, for Session::resume, which plays on from it, and for read_chronicle, which only tells
// it, so that the two never tell a different story. The parts of it are the briefs' that session.cpp
// names; this file opens nothing for writing and takes no lock.
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <limits>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "session_detail.hpp"

namespace engine::session_detail {

namespace {

const char* const kSceneKind = "scene";

std::string in_quotes(std::string_view s) {
    return "'" + std::string(s) + "'";
}

// The entity the game's scene value names in `store`, when experience.toml names one (D-076) and it
// is a reference to a scene; else null.
const std::string* named_scene(const Game& game, const Store& store) {
    if (!game.scene) return nullptr;
    const Value* v = store.get(game.scene->of, game.scene->value);
    const auto* ref = v != nullptr ? std::get_if<Ref>(&v->data) : nullptr;
    if (ref == nullptr || !is_scene(store, ref->id)) return nullptr;
    return &ref->id;
}

// Whether `r` is the first line of a turn: a player's line, or an opening or closing line.
bool starts_turn(const LogRecord& r) {
    return r.type == RecordType::Player || r.type == RecordType::Opening || r.type == RecordType::Closing;
}

// What the turn that starts with the line `first` plays.
WaitingTurn::Kind kind_of(const LogRecord& first) {
    switch (first.type) {
        case RecordType::Opening:
            return WaitingTurn::Kind::Opening;
        case RecordType::Closing:
            return WaitingTurn::Kind::Closing;
        default:
            return WaitingTurn::Kind::Player;
    }
}

std::string dice_text(const std::vector<int>& dice) {
    std::string out = "[";
    for (std::size_t i = 0; i < dice.size(); ++i) {
        if (i > 0) out += ", ";
        out += std::to_string(dice[i]);
    }
    return out + "]";
}

[[noreturn]] void does_not_replay(std::size_t line, const std::string& reason) {
    throw SaveError("the save does not replay: log line " + std::to_string(line) + ": " + reason,
                    SaveProblem::Unreadable);
}

[[noreturn]] void snapshot_unusable(const std::string& reason) {
    throw SaveError("the save's snapshot cannot be used: " + reason, SaveProblem::Unreadable);
}

// The turn that waits to be played again in the save whose log is `records` (BRIEF-S7-09, choice 5): the
// last one put back, with no first line of a turn after it, whether or not a rewrite has replaced its
// lines since. Throws SaveError when a put_back line does not name the latest turn and that turn's first
// line, since only the turn just played is ever put back.
std::optional<WaitingTurn> waiting_in(const std::vector<LogRecord>& records) {
    std::optional<std::size_t> latest;  // the latest turn's first line; none before one, or once it is put back
    std::optional<WaitingTurn> waiting;
    for (std::size_t i = 0; i < records.size(); ++i) {
        const LogRecord& r = records[i];
        if (starts_turn(r)) {
            latest = i;
            waiting.reset();
        } else if (r.type == RecordType::PutBack) {
            if (!latest || r.from != *latest || r.turn != records[*latest].turn) {
                does_not_replay(i + 1, "turn " + std::to_string(r.turn) +
                                           " is put back, but it is not the latest turn from its first line");
            }
            const LogRecord& first = records[*latest];
            waiting = WaitingTurn{kind_of(first), first.player, first.text, r.reason};
            latest.reset();
        }
    }
    return waiting;
}

// The store and the dice at log position `at`, from `before` and the lines after it that are not undone;
// nothing if any of it cannot be used.
std::optional<SavedPoint> rebuilt_point(const Game& game, const Snapshot& before, const std::vector<LogRecord>& lines,
                                        const std::vector<bool>& undone, std::size_t at) {
    Store then(game.schema);
    for (const auto& [id, entity] : before.entities) {
        if (!then.insert(entity).empty()) return std::nullopt;
    }
    std::optional<Dice> drawn;
    try {
        drawn.emplace(Dice::from_state(before.rng));
        for (std::size_t i = before.log_position; i < at; ++i) {
            const LogRecord& r = lines[i];
            if (undone[i]) continue;
            if (r.type == RecordType::Op && !then.apply(r.op).empty()) return std::nullopt;
            if (r.type == RecordType::Roll && drawn->roll(r.count, r.sides) != r.dice) return std::nullopt;
        }
    } catch (const DiceError&) {
        return std::nullopt;
    }
    return SavedPoint{.position = at, .store = std::move(then), .dice = std::move(*drawn)};
}

// Which role's call a usage line is for.
const char* role_of(const LogRecord& usage) {
    if (usage.summary_call) return "summary";
    return usage.narrator_call ? "narrator" : "thinker";
}

// The turns as a session keeps them: an opening or a closing with its instruction line, and of what
// happened in a turn only its whispers.
std::vector<PlayedTurn> transcript_of(const Game& game, const std::vector<ChronicleTurn>& turns) {
    std::vector<PlayedTurn> transcript;
    transcript.reserve(turns.size());
    for (const ChronicleTurn& turn : turns) {
        PlayedTurn played{turn.player, turn.line, turn.narration, {}};
        if (turn.kind == WaitingTurn::Kind::Opening) played.line = std::string(kOpeningLine);
        if (turn.kind == WaitingTurn::Kind::Closing) played.line = closing_line(game);
        for (const ChronicleEvent& event : turn.events) {
            if (event.whisper) played.whispers.push_back(*event.whisper);
        }
        transcript.push_back(std::move(played));
    }
    return transcript;
}

}  // namespace

bool is_scene(const Store& store, const std::string& id) {
    const Entity* e = store.find(id);
    return e != nullptr && e->kind == kSceneKind;
}

std::string scene_after(const Game& game, const Store& store, const std::string& before) {
    const std::string* named = named_scene(game, store);
    return named != nullptr ? *named : before;
}

Store initial_store(const Game& game) {
    Store store(game.schema);
    for (const Entity& e : game.entities) {
        const std::string reason = store.insert(e);
        if (!reason.empty()) {
            throw std::logic_error("the game's entity " + in_quotes(e.id) + " was refused: " + reason);
        }
    }
    return store;
}

std::int64_t plus(std::int64_t a, std::int64_t b) {
    constexpr std::int64_t kMost = std::numeric_limits<std::int64_t>::max();
    if (b > 0 && a > kMost - b) return kMost;
    return a + b;
}

std::int64_t tokens_of(const LogRecord& usage) {
    return plus(usage.input_tokens, usage.output_tokens);
}

void add_usage(std::vector<RoleUsage>& entries, const LogRecord& usage) {
    const std::string role = role_of(usage);
    auto entry = std::find_if(entries.begin(), entries.end(), [&](const RoleUsage& e) {
        return e.role == role && e.model == usage.model;
    });
    if (entry == entries.end()) entry = entries.insert(entries.end(), RoleUsage{role, usage.model});
    ++entry->calls;
    entry->fresh = plus(entry->fresh, usage.input_tokens - usage.cached_tokens - usage.written_tokens);
    entry->cached = plus(entry->cached, usage.cached_tokens);
    entry->written = plus(entry->written, usage.written_tokens);
    entry->output = plus(entry->output, usage.output_tokens);
}

SavedSession read_saved(const Game& game, const LoadedSave& saved) {
    if (saved.header.content_hash != game.content_hash) {
        throw SaveError("the experience has changed since this save was made (save " + saved.header.content_hash +
                            ", experience " + game.content_hash +
                            "); 'mythosline carry' makes a new save from it",
                        SaveProblem::Changed);
    }

    const std::vector<LogRecord>& records = saved.records;

    // The lines a rewrite replaced (BRIEF-S6-14, choice 6) and those of a turn that was put back
    // (BRIEF-S7-09) are skipped for everything but usage lines, which count wherever they stand, and the
    // turn that waits.
    std::optional<WaitingTurn> waiting = waiting_in(records);
    const std::vector<bool> undone = undone_lines(records);
    const Snapshot* base = standing_snapshot(saved, undone);
    if (base == nullptr) {
        snapshot_unusable("it holds what lines undone since did, and there is no snapshot before it to read");
    }

    Store store(game.schema);
    for (const auto& [id, entity] : base->entities) {
        const std::string reason = store.insert(entity);
        if (!reason.empty()) snapshot_unusable("entity " + in_quotes(id) + ": " + reason);
    }
    // Store::insert does not check references, as entities arrive one at a time.
    const std::function<bool(std::string_view)> exists = [&store](std::string_view id) {
        return store.may_refer_to(id);
    };
    for (const std::string& id : store.ids()) {
        const Entity& e = *store.find(id);
        for (const auto& [name, value] : e.values) {
            const ValueDecl* decl = store.schema().find(e.kind, name);
            const std::string reason = decl != nullptr ? check_value(*decl, value, exists) : std::string();
            if (!reason.empty()) snapshot_unusable("entity " + in_quotes(id) + ": " + name + ": " + reason);
        }
    }

    std::optional<Dice> rebuilt;
    try {
        rebuilt.emplace(Dice::from_state(base->rng));
    } catch (const DiceError& e) {
        throw SaveError(std::string("the save's dice state cannot be used: ") + e.what(), SaveProblem::Unreadable);
    }
    Dice& dice = *rebuilt;

    for (std::size_t i = base->log_position; i < records.size(); ++i) {
        const LogRecord& r = records[i];
        if (undone[i]) continue;
        if (r.type == RecordType::Op) {
            const std::string reason = store.apply(r.op);
            if (!reason.empty()) does_not_replay(i + 1, reason);
        } else if (r.type == RecordType::Roll) {
            std::vector<int> drawn;
            try {
                drawn = dice.roll(r.count, r.sides);
            } catch (const DiceError& e) {
                does_not_replay(i + 1, e.what());
            }
            if (drawn != r.dice) {
                does_not_replay(i + 1, "re-rolling " + std::to_string(r.count) + "d" + std::to_string(r.sides) +
                                           " gives " + dice_text(drawn) + ", but the log has " + dice_text(r.dice));
            }
        }
    }

    // Each Player, Opening or Closing record starts a turn and the next Narration completes it; the
    // Whisper and Action records between them are what happened in it. A turn cut off by a crash has no
    // Narration and keeps an empty one, and keeps what happened. The turns are numbered 1, 2, 3 and so
    // on, in order (format 3). An opening or closing turn is kept with no player (BRIEF-S6-13, choice 5).
    // The last Summary record is the story so far, and the Usage records add up to what the save has
    // used, and to what the ceiling counts, so no call is made again; the last reported figure is the
    // thinker's last call's, not a summary call's or the narrator's. Brief lines change nothing here
    // (BRIEF-S6-10, choice 11). Undone lines are skipped, but for their usage lines; for the first line of
    // a turn that was put back, the checks every first line has; and for a correction, which stays part of
    // the story since a player made it, whatever a later rewrite replaced. A standing correction line is
    // told to the Storyteller as a flag line is (BRIEF-S6-14, choices 6 and 7). A turn put back leaves the
    // last reported figure as it was before the turn.
    const auto not_a_player = [](const std::string& id) { return in_quotes(id) + " is not a player character"; };
    std::vector<ChronicleTurn> turns;
    std::vector<RoleUsage> usage;  // the whole save's calls, and those saved before format 4 (BRIEF-S7-12)
    std::vector<RoleUsage> older;
    // The rolls of the applied action whose line, or whose last roll's, is the line before; else null. A
    // roll with no action line before it, saved before format 4, is no one's (BRIEF-S7-12, choice 5).
    std::vector<RollRecord>* rolls = nullptr;
    int latest_turn = 0;
    bool open_turn = false;
    std::size_t last_start = records.size();  // the last record that starts a turn, if any
    // Sessions (BRIEF-S6-13, choice 1): open from an Opening record until a Closing record; the last
    // entity made of the record kind; and whether the latest closing turn made one, which holds while
    // no turn has begun since it.
    const std::string* record_kind = game.session ? &game.session->record : nullptr;
    bool session_open = false;
    bool in_closing = false;
    bool closing_made = false;
    std::string last_record;
    std::string summary;
    std::size_t folded = 0;
    std::int64_t total = 0;
    // What the ceiling counts (BRIEF-S7-08, choice 4): the usage lines since the open session's first
    // opening line, whether or not that line still stands.
    std::int64_t in_session = 0;
    bool counting = false;  // a session has had its first opening line, and no closing line that stands
    std::optional<std::int64_t> last_reported;
    std::optional<std::int64_t> reported_before;  // the same, just before the latest first line of a turn
    // The flag and correction lines written since the latest narration line (BRIEF-S6-12, choice 6;
    // BRIEF-S6-14, choice 7): what the next turn tells the Storyteller, and, as they stood when the
    // last turn began, what it told.
    std::vector<std::string> told;
    std::vector<std::string> told_last;
    for (std::size_t i = 0; i < records.size(); ++i) {
        const LogRecord& r = records[i];
        if (r.type != RecordType::Roll) rolls = nullptr;
        if (r.type == RecordType::Usage) {
            const std::int64_t used = tokens_of(r);
            add_usage(r.by_kind ? usage : older, r);
            total = plus(total, used);
            in_session = plus(in_session, used);
            if (!r.summary_call && !r.narrator_call) last_reported = used;
            continue;
        }
        if (r.type == RecordType::Opening && !counting) {
            in_session = 0;
            counting = true;
        }
        const bool by_player = r.type == RecordType::Player;
        if (starts_turn(r)) {
            reported_before = last_reported;
            if (by_player && !is_player(game, r.player)) does_not_replay(i + 1, not_a_player(r.player));
            if (!by_player && !game.session) {
                does_not_replay(i + 1, std::string(r.type == RecordType::Opening ? "an opening" : "a closing") +
                                           " line, but the experience has no [session]");
            }
            if (r.turn != latest_turn + 1) {
                does_not_replay(i + 1, "turn " + std::to_string(r.turn) +
                                           (latest_turn == 0 ? std::string(" comes first")
                                                             : " follows turn " + std::to_string(latest_turn)));
            }
        } else if (r.type == RecordType::PutBack) {
            last_reported = reported_before;
        } else if (r.type == RecordType::Correction && !turns.empty()) {
            turns.back().corrections.push_back(ChronicleCorrection{r.turn, r.by, r.note, r.rewrite});
        }
        if (undone[i]) continue;
        if (r.type == RecordType::Flag) {
            told.push_back(told_line(r.turn, r.flag_kind, r.words));
            // Of the latest turn, in any log the engine wrote; the reader refuses a number below 1.
            if (r.turn <= latest_turn) {
                turns[static_cast<std::size_t>(r.turn - 1)].flags.push_back(NarrationFlag{r.flag_kind, r.words});
            }
        } else if (r.type == RecordType::Correction) {
            if (!is_player(game, r.by)) does_not_replay(i + 1, not_a_player(r.by));
            if (r.turn > latest_turn) {
                does_not_replay(i + 1, "a correction of turn " + std::to_string(r.turn) + ", but the latest is turn " +
                                           std::to_string(latest_turn));
            }
            told.push_back(correction_told_line(r.turn, r.by, r.note, r.rewrite));
        } else if (r.type == RecordType::Replaced) {
            // Only the latest turn is replaced, from after its first line.
            if (r.turn != latest_turn || last_start >= records.size() || r.from <= last_start) {
                does_not_replay(i + 1, "turn " + std::to_string(r.turn) + " is replaced, but it is not the latest " +
                                           "turn from after its first line");
            }
        } else if (starts_turn(r)) {
            told_last = told;
            latest_turn = r.turn;
            turns.push_back(ChronicleTurn{.kind = kind_of(r), .turn = r.turn, .player = r.player, .line = r.text});
            if (!by_player) session_open = r.type == RecordType::Opening;
            open_turn = true;
            last_start = i;
            in_closing = r.type == RecordType::Closing;
            if (in_closing) counting = false;
            closing_made = false;
        } else if (r.type == RecordType::Op) {
            if (record_kind != nullptr && r.op.type == OpType::Create && r.op.kind == *record_kind) {
                last_record = r.op.entity;
                closing_made = closing_made || in_closing;
            }
        } else if (r.type == RecordType::Whisper) {
            if (!open_turn) does_not_replay(i + 1, "a whisper with no player input before it");
            if (!is_player(game, r.player)) does_not_replay(i + 1, not_a_player(r.player));
            turns.back().events.push_back(ChronicleEvent{std::nullopt, std::pair(r.player, r.text)});
        } else if (r.type == RecordType::Action) {
            // One whose script failed did nothing, and no player was told of it.
            if (!open_turn || !r.error.empty()) continue;
            const auto decl = game.actions.find(r.name);
            std::string owner = decl != game.actions.end() ? owner_in(decl->second, r.args_json) : std::string();
            turns.back().events.push_back(
                ChronicleEvent{AppliedAction{r.name, r.args_json, r.result_json, {}, std::move(owner)}, std::nullopt});
            rolls = &turns.back().events.back().action->rolls;
        } else if (r.type == RecordType::Roll) {
            if (rolls != nullptr) rolls->push_back(RollRecord{r.count, r.sides, r.tag, r.dice});
        } else if (r.type == RecordType::Narration) {
            if (!open_turn) does_not_replay(i + 1, "a narration with no player input before it");
            turns.back().narration = r.text;
            open_turn = false;
            told.clear();
        } else if (r.type == RecordType::Summary) {
            // The reader refuses a count below 1, so the cast keeps the count.
            if (static_cast<std::size_t>(r.folded) > turns.size()) {
                does_not_replay(i + 1, "the summary covers " + std::to_string(r.folded) + " turns, but only " +
                                           std::to_string(turns.size()) + " came before it");
            }
            summary = r.text;
            folded = static_cast<std::size_t>(r.folded);
        }
    }
    std::vector<PlayedTurn> transcript = transcript_of(game, turns);

    if (!is_scene(store, saved.header.start_scene)) {
        throw SaveError("the save's start scene " + in_quotes(saved.header.start_scene) +
                            " is not a scene in this experience",
                        SaveProblem::Unreadable);
    }

    // The size of the last turn's fresh part, which the next turn's estimate grows from, as that turn
    // built it (BRIEF-S6-06, choice 11): the scene and the state as they were when it started (the game's start with
    // every operation logged before its first record applied), the summary it was played with, and
    // the whispers of the turns in its window (from the summary's last fold up to that turn), so
    // that the estimate is the same as if the session had never stopped. An operation that does not
    // apply was refused above if it comes after the snapshot; one before it changes only this size.
    // Where the store keeps the current scene, each turn was played in the scene its value named
    // when the turn started, or the scene before when it named none (BRIEF-S6-04, choice 7), so the
    // scene is followed from the start scene through every turn up to the last.
    //
    // The same pass finds what the latest session began with (BRIEF-S6-13, choice 6): the store just
    // before the latest Opening record, from which the system text's index is built again and whose
    // entities are not "made since the session began"; with no Opening record, the save's start. An
    // opening turn's fresh part also carried the card of the last record made before it (choice 3).
    std::size_t last_fresh_bytes = 0;
    std::string last_scene = saved.header.start_scene;  // the scene the last turn was played in
    std::set<std::string> began = initial_ids(game);
    std::optional<std::string> system;  // the system text the latest opening built, if any
    std::string record_then;            // the last entity of the record kind made before the last turn
    if (last_start < records.size()) {
        Store then = initial_store(game);
        for (std::size_t i = 0; i <= last_start; ++i) {
            const LogRecord& r = records[i];
            if (undone[i]) continue;
            if (r.type == RecordType::Op) {
                then.apply(r.op);
                if (record_kind != nullptr && r.op.type == OpType::Create && r.op.kind == *record_kind) {
                    record_then = r.op.entity;
                }
            } else if (starts_turn(r)) {
                last_scene = scene_after(game, then, last_scene);
                if (r.type == RecordType::Opening) {
                    const std::vector<std::string> ids = then.ids();
                    began = std::set<std::string>(ids.begin(), ids.end());
                    system = system_text(game, &then);
                }
            }
        }
        const Whispers window = whispers_of(transcript, folded, transcript.size() - 1);
        const std::string record = records[last_start].type == RecordType::Opening ? record_then : std::string();
        last_fresh_bytes = fresh_part(game, then, last_scene, began, summary, window, told_last, record).size();
    }

    // The latest turn's replay point (BRIEF-S6-14, choice 4): just after its first line, and the usage
    // line of a summary call and the summary line that directly follow it. The store and the dice
    // there are rebuilt from the snapshot before the latest and the lines after it; without one, or
    // when it comes after the replay point or cannot be used, a correction of the turn is recorded only.
    std::optional<SavedPoint> point;
    if (last_start < records.size() && saved.before && !taken_among(*saved.before, undone)) {
        std::size_t at = last_start + 1;
        if (at < records.size() && records[at].type == RecordType::Usage && records[at].summary_call) ++at;
        if (at < records.size() && records[at].type == RecordType::Summary) ++at;
        if (saved.before->log_position <= at) point = rebuilt_point(game, *saved.before, records, undone, at);
    }
    if (point) {
        point->kind = kind_of(records[last_start]);
        point->scene = last_scene;
        point->told = std::move(told_last);
        point->last_record = std::move(record_then);
    }

    std::string scene = scene_after(game, store, last_scene);
    return SavedSession{.store = std::move(store),
                        .dice = std::move(dice),
                        .scene = std::move(scene),
                        .transcript = std::move(transcript),
                        .summary = std::move(summary),
                        .folded = folded,
                        .latest_turn = latest_turn,
                        .waiting = std::move(waiting),
                        .session_open = session_open,
                        .closing_made_record = in_closing && closing_made,
                        .last_record = std::move(last_record),
                        .began_with = std::move(began),
                        .system = std::move(system),
                        .told = std::move(told),
                        .last_reported = last_reported,
                        .last_fresh_bytes = last_fresh_bytes,
                        .tokens_total = total,
                        .tokens_used = !game.session ? total : counting ? in_session : 0,
                        .point = std::move(point),
                        .turns = std::move(turns),
                        .usage = std::move(usage),
                        .older = std::move(older)};
}

}  // namespace engine::session_detail

namespace engine {

Chronicle read_chronicle(const Game& game, const std::filesystem::path& save_dir) {
    session_detail::SavedSession saved = session_detail::read_saved(game, load_save(save_dir));
    return Chronicle{.store = std::move(saved.store),
                     .scene = std::move(saved.scene),
                     .latest_turn = saved.latest_turn,
                     .session_open = saved.session_open,
                     .waiting = std::move(saved.waiting),
                     .tokens_used = saved.tokens_used,
                     .tokens_total = saved.tokens_total,
                     .usage = std::move(saved.usage),
                     .older = std::move(saved.older),
                     .turns = std::move(saved.turns)};
}

}  // namespace engine
