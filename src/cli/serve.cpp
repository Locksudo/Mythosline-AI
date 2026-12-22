// `mythosline serve` (BRIEF-S3-05): one session for a front-end, through the API of the design's
// section 15. The front-end sends one JSON message per line on standard input; the engine answers
// with one per line on standard output, each written and flushed as it happens, and standard
// output carries nothing else. A live session runs against the Anthropic backend with play's
// options; with --scripted it runs on a test case's dice and canned replies, with no network and
// no key (D-042). serve turns the session's listener into messages and changes nothing in the
// session. From stage four it speaks protocol 2: every message but an error is addressed to one
// player, its viewer, and a message several players may see is sent once to each, in the order of
// the experience's players; serve filters what the session reports by audience (design section
// 17), so each player is sent exactly what they may see. From stage six it speaks protocol 3
// (BRIEF-S6-05): ready, turn_start and turn_end carry turn numbers, an entity made in play reaches
// each player as one change for each of its values that player may see, and a value seen through a
// list (seen_through, D-080) reaches a player when their character's list gains its entity. From
// BRIEF-S6-12, ready and turn_end carry each player's own status lines, and each narration flag is
// sent once, naming no viewer, after the turn's turn_end copies. From BRIEF-S6-13, a session's
// opening turn is played after ready and state, before any line is read, and begins with opening;
// a close is answered with closing and the closing turn, and ends the session. From BRIEF-S6-14, a
// correct is answered with correction when it is recorded only, or with turn_replaced, the replayed
// turn and a fresh state for each player when it rewrites the latest turn. From BRIEF-S7-09, a turn whose
// call failed is put back: its notice and turn_end are followed by a fresh state for each player. From
// BRIEF-S7-10, a retry plays the turn that waits again, until which nothing can be played before an
// opening; ready says whether an opening follows and which turn waits, turn_end what the turn used and
// how many flags follow, and a session that cannot start gives a fixed word for why. It starts no
// thread: it handles one message at a time, so a line sent while a turn is played waits in the pipe
// until the turn ends, and nothing cancels a turn.
#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <variant>
#include <vector>

#include <json.hpp>

#include "cli.hpp"
#include "engine/anthropic_backend.hpp"
#include "engine/dice.hpp"
#include "engine/game.hpp"
#include "engine/save.hpp"
#include "engine/schema.hpp"
#include "engine/scripted_backend.hpp"
#include "engine/session.hpp"
#include "engine/store.hpp"
#include "test_case.hpp"

namespace engine::cli {

namespace {

using ojson = nlohmann::ordered_json;  // fields in the order they are set
using Clock = std::chrono::steady_clock;

// The version of the message set: it goes up when a change could break a front-end. It was 1 in
// stage three, 2 from stage four, which addresses every message, names the player of every turn and
// filters the state feed, and is 3 from stage six, which numbers turns, sends entities made in play
// and widens the state feed through a list (design section 15).
constexpr int kProtocol = 3;

const char* const kUnexpected = "the session stopped on an unexpected error";

// ---- Messages ----

// One message on one line: compact, with non-ASCII text written as UTF-8 and any ill-formed UTF-8
// replaced, so that nothing can stop a message; then a line feed, all in one write, flushed at
// once. A JSON string escapes a line feed, so a message never spans two lines.
void send(Output& out, const ojson& message) {
    out.write(message.dump(-1, ' ', false, ojson::error_handler_t::replace) + "\n");
    out.flush();
}

ojson message(const char* type) {
    ojson m = ojson::object();
    m["type"] = type;
    return m;
}

// A message for players: its type, then its viewer, which send_to sets for each copy.
ojson addressed(const char* type) {
    ojson m = message(type);
    m["viewer"] = nullptr;
    return m;
}

// One copy of the addressed message `m` to each of `viewers`, one straight after another in their
// order, identical but for "viewer". A message for no player is not sent.
void send_to(Output& out, ojson& m, const std::vector<std::string>& viewers) {
    for (const std::string& viewer : viewers) {
        m["viewer"] = viewer;
        send(out, m);
    }
}

// Who may see a value (design section 17) is decided everywhere by viewers_of_value: the players
// its audience gives, widened from stage six through its kind's seen_through list as the store
// holds it (D-080), in the order of game.players.

bool among(const std::vector<std::string>& viewers, const std::string& viewer) {
    return std::find(viewers.begin(), viewers.end(), viewer) != viewers.end();
}

// kind is "bad_message" (one line refused; the session carries on) or "failed" (the session ends).
ojson error_message(const char* kind, const std::string& text) {
    ojson m = message("error");
    m["kind"] = kind;
    m["text"] = text;
    return m;
}

// Calls `f`, and swallows anything it throws: for what is written once writing has already failed.
template <typename F>
void quietly(F f) noexcept {
    try {
        f();
    } catch (...) {  // nothing more can be said
    }
}

// The notice kinds as the API names them (design section 15).
const char* notice_kind(NoticeKind kind) {
    switch (kind) {
        case NoticeKind::Refused:
            return "refused";
        case NoticeKind::CutShort:
            return "cut_short";
        case NoticeKind::ModelUnreachable:
            return "model_unreachable";
        case NoticeKind::TooManyRejected:
            return "too_many_rejected";
        case NoticeKind::TooManyCalls:
            return "too_many_calls";
        case NoticeKind::SummaryFailed:
            return "summary_failed";
        case NoticeKind::BudgetSpent:
            return "budget_spent";
        case NoticeKind::NoBrief:
            return "no_brief";
        case NoticeKind::RewriteFailed:
            return "rewrite_failed";
    }
    return "unknown";  // not reached: every kind is named above, and -Wswitch reports one that is not
}

// A value as plain JSON: an integer as a number, a boolean as true or false, text as a string, a
// reference as a string holding its ID, and a list as an array of its elements written the same way.
ojson value_json(const Value& v) {
    if (const auto* i = std::get_if<std::int64_t>(&v.data)) return *i;
    if (const auto* b = std::get_if<bool>(&v.data)) return *b;
    if (const auto* s = std::get_if<std::string>(&v.data)) return *s;
    if (const auto* r = std::get_if<Ref>(&v.data)) return r->id;
    ojson list = ojson::array();
    if (const auto* elements = std::get_if<List>(&v.data)) {
        for (const Value& element : *elements) list.push_back(value_json(element));
    }
    return list;
}

// JSON text the session holds (a call's arguments as the model gave them, a script's result as
// the engine wrote it), sent as JSON with its keys in the order written. Text that is not JSON,
// which the session never holds, is sent as a string.
ojson parsed(const std::string& text) {
    ojson j = ojson::parse(text, nullptr, false);
    if (j.is_discarded()) return text;
    return j;
}

// {"used":…,"ceiling":…,"spent":…,"total":…}: what the ceiling counts (Session::tokens_used), one
// session's tokens, every call counted and across resumes, or the whole save's in an experience with no
// [session]; the ceiling in force, or null; whether the ceiling is reached; and the whole save's tokens.
ojson budget_json(const Session& session) {
    const std::int64_t used = session.tokens_used();
    const std::optional<std::int64_t> ceiling = session.ceiling();
    ojson b = ojson::object();
    b["used"] = used;
    b["ceiling"] = ceiling ? ojson(*ceiling) : ojson(nullptr);
    b["spent"] = ceiling.has_value() && used >= *ceiling;
    b["total"] = session.tokens_total();
    return b;
}

// What a turn's calls used (design section 15, D-113), as TurnResult::usage lists it: one object for each
// role and model that answered, and an empty list for a turn that called none.
ojson usage_json(const std::vector<RoleUsage>& usage) {
    ojson list = ojson::array();
    for (const RoleUsage& entry : usage) {
        ojson u = ojson::object();
        u["role"] = entry.role;
        u["model"] = entry.model;
        u["calls"] = entry.calls;
        u["fresh"] = entry.fresh;
        u["cached"] = entry.cached;
        u["written"] = entry.written;
        u["output"] = entry.output;
        list.push_back(std::move(u));
    }
    return list;
}

// The turn that was put back and waits for a retry (BRIEF-S7-10, choice 3), or null. While an opening is
// due nothing waits here: the engine plays it by itself, whether or not it was put back before, and
// ready's "opening" says so.
ojson waiting_json(const Session& session) {
    const std::optional<WaitingTurn>& waiting = session.waiting();
    if (!waiting || session.needs_opening()) return nullptr;
    ojson w = ojson::object();
    if (waiting->kind == WaitingTurn::Kind::Closing) {
        w["kind"] = "closing";
    } else {
        w["kind"] = "turn";
        w["player"] = waiting->player;
        w["text"] = waiting->line;
    }
    return w;
}

// `viewer`'s own status lines (design section 15, D-085): [{"label":…,"text":…}, …] from
// visible_status, in experience.toml's order; an empty list when there are none.
ojson status_json(const Game& game, const Session& session, const std::string& viewer) {
    ojson lines = ojson::array();
    for (const StatusLine& line : visible_status(game, session.store(), viewer, session.scene())) {
        ojson l = ojson::object();
        l["label"] = line.label;
        l["text"] = line.text;
        lines.push_back(std::move(l));
    }
    return lines;
}

// One copy of `m` to each player, in the order of game.players, each holding that player's own
// status lines as its last field (BRIEF-S6-12, choice 8): as send_to, but for "viewer" and "status".
void send_with_status(Output& out, ojson& m, const Game& game, const Session& session) {
    for (const std::string& viewer : game.players) {
        m["viewer"] = viewer;
        m["status"] = status_json(game, session, viewer);
        send(out, m);
    }
}

// A narration flag (design section 15, D-082): for whoever runs the session, so like an error it
// names no viewer and is sent once.
ojson flag_message(int turn, const NarrationFlag& flag) {
    ojson m = message("flag");
    m["turn"] = turn;
    m["kind"] = flag.kind;
    m["words"] = flag.words;
    return m;
}

ojson ready_message(const Game& game, const Session& session, bool continued) {
    ojson m = addressed("ready");
    m["protocol"] = kProtocol;
    m["experience"] = game.name;
    m["scene"] = session.scene();
    m["continued"] = continued;
    m["players"] = game.players;
    m["budget"] = budget_json(session);
    m["digest"] = session.store().digest();
    m["turn"] = session.latest_turn();  // from protocol 3: the latest turn's number, 0 if none
    m["opening"] = session.needs_opening();  // whether the opening turn follows, before any line is read
    m["waiting"] = waiting_json(session);
    return m;
}

// The state feed for `viewer`, filtered by audience and widened through a list (design section
// 17): every value that player may see, by entity ID in the store's order and by value name in the
// entity's order, leaving out any entity with none.
ojson state_message(const Game& game, const Store& store, const std::string& viewer) {
    ojson entities = ojson::object();
    for (const std::string& id : store.ids()) {
        const Entity* entity = store.find(id);
        if (entity == nullptr) continue;
        ojson values = ojson::object();
        for (const auto& [name, value] : entity->values) {
            if (among(viewers_of_value(game, store, *entity, name), viewer)) values[name] = value_json(value);
        }
        if (!values.empty()) entities[id] = std::move(values);
    }
    ojson m = message("state");
    m["viewer"] = viewer;
    m["entities"] = std::move(entities);
    return m;
}

// From protocol 3 turn_start and turn_end carry the turn's number, straight after the viewer.
ojson turn_start_message(int turn, const std::string& player, const std::string& text) {
    ojson m = addressed("turn_start");
    m["turn"] = turn;
    m["player"] = player;
    m["text"] = text;
    return m;
}

// `turn` as it ended: played, stopped, played again in a rewrite or put back.
ojson turn_end_message(const TurnResult& turn, const Session& session) {
    ojson m = addressed("turn_end");
    m["turn"] = turn.turn;
    m["narration"] = turn.narration;
    m["budget"] = budget_json(session);
    m["digest"] = session.store().digest();
    m["put_back"] = turn.put_back;
    m["usage"] = usage_json(turn.usage);
    m["flags"] = turn.flags.size();  // how many flag messages follow
    return m;
}

// A change of the value `value` of `entity` to `to`, as the state feed sends it.
ojson change_message(const std::string& entity, const std::string& value, const Value& to) {
    ojson m = addressed("change");
    m["entity"] = entity;
    m["value"] = value;
    m["to"] = value_json(to);
    return m;
}

// How many times the list `list` holds a reference to `id`.
std::size_t references_to(const Value& list, const std::string& id) {
    const auto* items = std::get_if<List>(&list.data);
    if (items == nullptr) return 0;
    std::size_t n = 0;
    for (const Value& item : *items) {
        const auto* ref = std::get_if<Ref>(&item.data);
        if (ref != nullptr && ref->id == id) ++n;
    }
    return n;
}

// Widening through a list (design section 17, D-080; BRIEF-S6-05, choice 4). `op` has applied and
// `now` is its value after it. When it is an add that put an entity E into the list of a player
// character P that E's kind names as its seen_through, and E is in that list once only (so it was
// not there before), P is sent a change for each value of E that P may now see and that E's
// audience alone does not show P, in E's schema order, as `store` holds them. Anything else sends
// nothing.
void widen(Output& out, const Game& game, const Store& store, const Op& op, const Value& now) {
    if (op.type != OpType::Add || !among(game.players, op.entity)) return;
    const auto* ref = std::get_if<Ref>(&op.arg.data);
    if (ref == nullptr) return;
    const Entity* seen = store.find(ref->id);
    if (seen == nullptr) return;  // a reference to an action (D-105), which is no entity and holds no values
    const auto kind = game.schema.kinds.find(seen->kind);
    if (kind == game.schema.kinds.end() || kind->second.seen_through != op.value) return;
    if (references_to(now, seen->id) != 1) return;
    const std::string& player = op.entity;
    for (const std::string& name : kind->second.order) {
        const auto decl = kind->second.values.find(name);
        const auto value = seen->values.find(name);
        if (decl == kind->second.values.end() || value == seen->values.end()) continue;
        if (among(viewers_of(game, decl->second.audience, seen->id), player)) continue;  // seen already
        if (!among(viewers_of_value(game, store, *seen, name), player)) continue;
        ojson m = change_message(seen->id, name, value->second);
        send_to(out, m, {player});
    }
}

// A listener whose members each write their message at once, one copy to each player who may see
// it, so the front-end sees the turn as it is played. Narration, notices and the budget are every
// player's; an action goes to its audience, a change to its value's, a whisper to its one player
// (design section 17). Who may see a value is decided against the store as the session holds it
// when the message is sent. None throws but what writing throws.
TurnListener message_listener(const Game& game, const Session& session, Output& out) {
    TurnListener listener;
    listener.on_summarising = [&game, &out](int turns) {
        ojson m = addressed("summarising");
        m["turns"] = turns;
        send_to(out, m, game.players);
    };
    listener.on_text = [&game, &out](int reply, std::string_view piece) {
        ojson m = addressed("text");
        m["reply"] = reply;
        m["text"] = std::string(piece);
        send_to(out, m, game.players);
    };
    listener.on_discard = [&game, &out](int reply) {
        ojson m = addressed("discard");
        m["reply"] = reply;
        send_to(out, m, game.players);
    };
    listener.on_action = [&game, &out](const AppliedAction& action) {
        // The action's own audience, whatever the changes it caused, which go by their values'.
        // An action seen by its owner whose owner parameter names no player character goes to no
        // one. Every applied action is declared; one that were not would go to no one.
        const auto decl = game.actions.find(action.name);
        if (decl == game.actions.end()) return;
        const std::vector<std::string> viewers = viewers_of(game, decl->second.audience, action.owner);
        if (viewers.empty()) return;
        ojson rolls = ojson::array();
        for (const RollRecord& roll : action.rolls) {
            ojson r = ojson::object();
            r["sides"] = roll.sides;
            r["tag"] = roll.tag;
            r["dice"] = roll.dice;
            rolls.push_back(std::move(r));
        }
        ojson m = addressed("action");
        m["name"] = action.name;
        m["args"] = parsed(action.args_json);
        m["result"] = parsed(action.result_json);  // "null" is null
        m["rolls"] = std::move(rolls);
        send_to(out, m, viewers);
    };
    listener.on_operation = [&game, &session, &out](const Op& op, const Value& now) {
        // The state feed, filtered by audience and widened through a list (design section 17): to
        // the players who may see the value, as state_message holds it; then, for an add to a
        // seen_through list, what that list's player now sees of the entity added.
        const Store& store = session.store();
        const Entity* entity = store.find(op.entity);
        if (entity == nullptr) return;  // not reached: an operation applies only to an entity there
        const std::vector<std::string> viewers = viewers_of_value(game, store, *entity, op.value);
        if (!viewers.empty()) {
            ojson m = change_message(op.entity, op.value, now);
            send_to(out, m, viewers);
        }
        widen(out, game, store, op, now);
    };
    listener.on_create = [&game, &session, &out](const Op& op) {
        // An entity made in play (design section 15; BRIEF-S6-05, choice 3): one change for each of
        // its values, in the order its schema declares them, to the players who may see that
        // value; a value no player may see is not sent. A front-end learns of the entity from a
        // change naming an ID it has not seen.
        const auto kind = game.schema.kinds.find(op.kind);
        if (kind == game.schema.kinds.end()) return;  // not reached: the store makes only declared kinds
        const Store& store = session.store();
        const Entity* made = store.find(op.entity);
        if (made == nullptr) return;  // not reached: on_create is called once the create has applied
        for (const std::string& name : kind->second.order) {
            const auto value = op.values.find(name);
            if (value == op.values.end()) continue;  // not reached: a create holds every declared value
            const std::vector<std::string> viewers = viewers_of_value(game, store, *made, name);
            if (viewers.empty()) continue;
            ojson m = change_message(op.entity, name, value->second);
            send_to(out, m, viewers);
        }
    };
    listener.on_notice = [&game, &out](const Notice& notice) {
        ojson m = addressed("notice");
        m["kind"] = notice_kind(notice.kind);
        m["text"] = notice.text;
        send_to(out, m, game.players);
    };
    listener.on_whisper = [&out](const std::string& player, const std::string& text) {
        ojson m = addressed("whisper");
        m["text"] = text;
        send_to(out, m, {player});
    };
    // A session's opening and closing (BRIEF-S6-13, choice 8): every player's, each before anything
    // else of its turn. A close with no [session] has no turn, and its closing says so with null.
    listener.on_opening = [&game, &out](int turn) {
        ojson m = addressed("opening");
        m["turn"] = turn;
        send_to(out, m, game.players);
    };
    listener.on_closing = [&game, &out](std::optional<int> turn) {
        ojson m = addressed("closing");
        m["turn"] = turn ? ojson(*turn) : ojson(nullptr);
        send_to(out, m, game.players);
    };
    // Corrections (BRIEF-S6-14, choice 8): every player's, one recorded only, or a rewrite beginning.
    listener.on_correction = [&game, &out](int turn, const std::string& by, const std::string& note) {
        ojson m = addressed("correction");
        m["turn"] = turn;
        m["by"] = by;
        m["note"] = note;
        send_to(out, m, game.players);
    };
    listener.on_turn_replaced = [&game, &out](int turn, const std::string& by, const std::string& note,
                                              const std::string& player, const std::string& line) {
        ojson m = addressed("turn_replaced");
        m["turn"] = turn;
        m["by"] = by;
        m["note"] = note;
        m["player"] = player;
        m["text"] = line;
        send_to(out, m, game.players);
    };
    return listener;
}

// ---- Reading the front-end's lines ----

bool is_blank(char c) {
    return c == ' ' || c == '\t';
}

bool is_empty_text(const std::string& text) {
    for (char c : text) {
        if (!is_blank(c)) return false;
    }
    return true;
}

// What a front-end's line asks for: a turn, a close (BRIEF-S6-13), a correction (BRIEF-S6-14) or a retry
// (BRIEF-S7-10).
struct Asked {
    enum class Kind { Turn, Close, Correct, Retry };
    Kind kind = Kind::Turn;
    std::string player;  // whose turn or correction
    std::string text;    // a turn's line, exactly as sent; a correction's note
    int turn = 0;        // the turn a correction names
};

// The player a turn or a correction names in `j`, who may be left out only when the experience has
// one player character. Returns "" with `player` set, or the reason the line is refused; a correction
// is refused in a turn's words (BRIEF-S6-14, choice 8).
std::string read_player(const ojson& j, const std::vector<std::string>& players, std::string& player) {
    const auto named = j.find("player");
    if (named == j.end()) {
        if (players.size() != 1) {
            return "a turn needs 'player', a string, when the experience has more than one player character";
        }
        player = players.front();
        return "";
    }
    if (!named->is_string()) return "a turn's 'player' must be a string";
    const std::string& id = named->get_ref<const std::string&>();
    if (!among(players, id)) return "'" + id + "' is not a player character of this experience";
    player = id;
    return "";
}

// The number of a turn already played (from 1 to `latest`) that `j` names as its `turn`, or 0.
int played_turn(const ojson& j, int latest) {
    const auto turn = j.find("turn");
    if (turn == j.end()) return 0;
    if (turn->is_number_unsigned()) {
        const auto n = turn->get<std::uint64_t>();
        return n >= 1 && n <= static_cast<std::uint64_t>(latest) ? static_cast<int>(n) : 0;
    }
    if (turn->is_number_integer()) {
        const auto n = turn->get<std::int64_t>();
        return n >= 1 && n <= latest ? static_cast<int>(n) : 0;
    }
    return 0;
}

// Reads `line` as a message from the front-end, `session` being as it stands: a turn from one of
// `players`; from BRIEF-S6-13 a close (`{"type":"close"}`, any other field ignored); from BRIEF-S6-14 a
// correction of a turn already played; or from BRIEF-S7-10 a retry (`{"type":"retry"}`, the same) of the
// turn that waits. Returns "" with `out` filled in, or the reason the line is refused with a
// bad_message. While an opening waits, every message but a retry is refused for that, whatever is in
// it. A turn's text is checked first, then its player, who may be left out only when the experience has
// one player character; a correction's player, then its turn, then its note. Fields the engine does not
// know are ignored.
std::string read_message(const std::string& line, const std::vector<std::string>& players, const Session& session,
                         Asked& out) {
    const ojson j = ojson::parse(line, nullptr, false);  // an empty line and ill-formed UTF-8 are not JSON
    if (j.is_discarded() || !j.is_object()) return "the line is not a JSON object";
    const auto type = j.find("type");
    if (type == j.end() || !type->is_string()) return "the message has no type";
    const std::string& name = type->get_ref<const std::string&>();
    const std::optional<WaitingTurn>& waiting = session.waiting();
    if (name == "retry") {
        out.kind = Asked::Kind::Retry;
        return waiting ? "" : "no turn is waiting to be played again";
    }
    if (waiting && waiting->kind == WaitingTurn::Kind::Opening) {
        return "the session's opening has not been played yet; send retry";
    }
    if (name == "close") {
        out.kind = Asked::Kind::Close;
        return "";
    }
    if (name == "correct") {
        out.kind = Asked::Kind::Correct;
        if (std::string refused = read_player(j, players, out.player); !refused.empty()) return refused;
        out.turn = played_turn(j, session.latest_turn());
        if (out.turn == 0) return "'turn' must be the number of a turn already played";
        const auto note = j.find("note");
        if (note == j.end() || !note->is_string() || is_empty_text(note->get_ref<const std::string&>())) {
            return "'note' must be a string that is not empty";
        }
        out.text = note->get<std::string>();
        return "";
    }
    if (name != "turn") return "unknown message type '" + name + "'";
    out.kind = Asked::Kind::Turn;
    const auto given = j.find("text");
    if (given == j.end() || !given->is_string()) return "a turn needs 'text', a string";
    if (is_empty_text(given->get_ref<const std::string&>())) return "a turn's text is empty";
    if (std::string refused = read_player(j, players, out.player); !refused.empty()) return refused;
    out.text = given->get<std::string>();
    return "";
}

// ---- Starting ----

// A session that cannot start: the problems, if any, each as format_problem prints it, then `text`, on
// `err`; one failed error holding `text`, and `reason`'s word, on `out`; and no ready. Returns 1.
int not_started(Output& out, Output& err, StartReason reason, const std::vector<Problem>& problems,
                const std::string& text) noexcept {
    quietly([&] {
        for (const Problem& p : problems) err.line(format_problem(p));
        err.line(text);
        err.flush();
    });
    quietly([&] {
        ojson m = error_message("failed", text);
        m["reason"] = reason_word(reason);
        send(out, m);
    });
    return 1;
}

// The test case `path` names: one of the experience's documents whose role is TestCase, at `path`
// made relative to the experience's directory and written with '/'. Null if there is none.
const Document* find_test_case(const CheckedExperience& checked, const std::filesystem::path& experience,
                               const std::filesystem::path& path) {
    std::error_code ec;
    const std::filesystem::path relative = std::filesystem::relative(path, experience, ec);
    if (ec) return nullptr;
    const std::string wanted = relative.generic_string();
    for (const Document& doc : checked.exp.documents) {
        if (doc.role == FileRole::TestCase && doc.path == wanted) return &doc;
    }
    return nullptr;
}

}  // namespace

const char* reason_word(StartReason reason) {
    switch (reason) {
        case StartReason::Experience:
            return "experience";
        case StartReason::ExperienceChanged:
            return "experience_changed";
        case StartReason::SaveOlder:
            return "save_older";
        case StartReason::SaveNewer:
            return "save_newer";
        case StartReason::SaveOpen:
            return "save_open";
        case StartReason::SaveUnreadable:
            return "save_unreadable";
        case StartReason::NoKey:
            return "no_key";
        case StartReason::TestCase:
            return "test_case";
        case StartReason::Other:
            return "other";
    }
    return "other";  // not reached: every reason is named above, and -Wswitch reports one that is not
}

StartReason reason_of(SaveProblem problem) {
    switch (problem) {
        case SaveProblem::Older:
            return StartReason::SaveOlder;
        case SaveProblem::Newer:
            return StartReason::SaveNewer;
        case SaveProblem::Open:
            return StartReason::SaveOpen;
        case SaveProblem::Unreadable:
            return StartReason::SaveUnreadable;
        case SaveProblem::Changed:
            return StartReason::ExperienceChanged;
        case SaveProblem::Other:
            break;
    }
    return StartReason::Other;
}

int serve_session(const Game& game, Session& session, bool continued, Input& in, Output& out,
                  Clock::duration* slowest) {
    ojson ready = ready_message(game, session, continued);
    send_with_status(out, ready, game, session);
    // Each player's own state feed, filtered by audience (design section 17), as the store stands: after
    // every ready, and after a turn some of whose changes, already sent, no longer hold.
    const auto send_states = [&] {
        for (const std::string& viewer : game.players) send(out, state_message(game, session.store(), viewer));
    };
    send_states();

    const TurnListener listener = message_listener(game, session, out);
    // A turn's end, once it has been played: every player's turn_end, each with that player's status
    // lines, then any narration flag; and after a turn that was put back (BRIEF-S7-09), a fresh state.
    const auto end_turn = [&](const TurnResult& turn) {
        ojson turn_end = turn_end_message(turn, session);
        send_with_status(out, turn_end, game, session);
        for (const NarrationFlag& flag : turn.flags) send(out, flag_message(turn.turn, flag));
        if (turn.put_back) send_states();
    };
    // Plays a session's opening or closing turn with `play`, timing it. Anything it throws ends the
    // session with a failed error, as a turn's failure does.
    enum class Came { Played, PutBack, Failed };
    const auto session_turn = [&](auto play) {
        const Clock::time_point start = Clock::now();
        Came came = Came::Failed;
        try {
            const TurnResult turn = play();
            if (turn.turn > 0) end_turn(turn);  // a close with no [session] plays no turn
            came = turn.put_back ? Came::PutBack : Came::Played;
        } catch (const std::exception& e) {
            send(out, error_message("failed", e.what()));
        } catch (...) {
            send(out, error_message("failed", kUnexpected));
        }
        if (slowest != nullptr) {
            const Clock::duration took = Clock::now() - start;
            if (took > *slowest) *slowest = took;
        }
        return came;
    };

    // A new session's opening (BRIEF-S6-13, choice 8): after ready and state, before any line is
    // read, and answering none. Its on_opening sends opening to every player first. One that is put back
    // waits for a retry, and read_message refuses every other line until it is played.
    if (session.needs_opening() && session_turn([&] { return session.open(listener); }) == Came::Failed) return 1;

    std::string line;
    while (in.read_line(line)) {  // the end of input ends the session, with nothing more written
        const Clock::time_point start = Clock::now();
        Asked request;
        const std::string refused = read_message(line, game.players, session, request);
        if (!refused.empty()) {
            send(out, error_message("bad_message", refused));
            continue;
        }
        // The turn a retry plays again (BRIEF-S7-10, choice 5), answered by the message that begins it. A
        // copy: the turn lets the waiting one go.
        std::optional<WaitingTurn> again;
        if (request.kind == Asked::Kind::Retry) again = session.waiting();
        // A close (choice 8): closing to every player, through on_closing, then the closing turn, if
        // the experience has one. Then the session ends as when the input closes: no line still
        // waiting is read or answered. A closing turn that is put back ends nothing (BRIEF-S7-09). An
        // opening or a closing played again is sent as it was the first time.
        const bool closing = request.kind == Asked::Kind::Close || (again && again->kind == WaitingTurn::Kind::Closing);
        if (closing || (again && again->kind == WaitingTurn::Kind::Opening)) {
            const Came came =
                session_turn([&] { return again ? session.retry(listener) : session.close(listener); });
            if (came == Came::Failed) return 1;
            if (closing && came == Came::Played) return 0;
            continue;
        }
        if (again) {
            request.player = again->player;
            request.text = again->line;
        }

        bool failed = false;
        try {
            if (request.kind == Asked::Kind::Correct) {
                // A correction (BRIEF-S6-14, choice 8): answered with correction, through on_correction,
                // when it is recorded only; or with turn_replaced, through on_turn_replaced, then the
                // replay's messages and its turn_end, which holds the original narration when the
                // rewrite cannot finish, and then a fresh state for each player, from the store as it
                // then stands (D-090).
                const CorrectionResult corrected =
                    session.correct(request.player, request.turn, request.text, listener);
                if (corrected.rewrite) {
                    end_turn(corrected.turn);
                    send_states();
                }
            } else {
                // Every player hears the line, before anything the turn does, a summary call included.
                // The turn will be numbered one more than the latest (Session::play_turn).
                ojson turn_start = turn_start_message(session.latest_turn() + 1, request.player, request.text);
                send_to(out, turn_start, game.players);
                end_turn(again ? session.retry(listener)
                               : session.play_turn(request.player, request.text, listener));
            }
        } catch (const std::invalid_argument& e) {
            // A guard: play_turn refuses, before it logs or sends anything, a player who is not a
            // player character and text that is not valid UTF-8, but read_message has checked the
            // player and the JSON reader refuses such text, so neither reaches it. If one did, this
            // bad_message would follow the turn's turn_start with no turn_end. So with correct, which
            // read_message has checked as the session would.
            send(out, error_message("bad_message", e.what()));
        } catch (const std::exception& e) {
            // A DiceError when the test case's dice list runs out, a SaveError when the save
            // cannot be written: the session cannot go on.
            send(out, error_message("failed", e.what()));
            failed = true;
        } catch (...) {
            send(out, error_message("failed", kUnexpected));
            failed = true;
        }
        if (slowest != nullptr) {
            const Clock::duration took = Clock::now() - start;
            if (took > *slowest) *slowest = took;
        }
        if (failed) return 1;
    }
    return 0;
}

int run_serve(const ServeOptions& opts, Input& in, Output& out, Output& err) {
    // Declared before the session, so that the game and the backend outlive it (D-013).
    std::optional<CheckedExperience> checked;
    std::optional<ScriptedRoles> scripted;
    std::optional<RoleBackends> live;
    std::optional<Session> session;
    bool continued = false;
    try {
        try {
            checked.emplace(check_experience(opts.play.experience));
        } catch (const std::runtime_error& e) {  // it is not a readable directory
            return not_started(out, err, StartReason::Experience, {}, e.what());
        }
        if (!checked->runnable) {
            return not_started(out, err, StartReason::Experience, checked->problems, "the experience has problems");
        }
        const Game& game = checked->game;

        if (!opts.scripted.empty()) {
            const Document* doc = find_test_case(*checked, opts.play.experience, opts.scripted);
            if (doc == nullptr) {
                return not_started(out, err, StartReason::TestCase, {},
                                   "'" + opts.scripted_text + "' is not a test case of the experience");
            }
            std::vector<Problem> problems;
            const TestCase test = read_test_case(*doc, *checked, problems);
            if (!problems.empty()) {
                sort_problems(problems);  // as mythosline test prints them
                return not_started(out, err, StartReason::TestCase, problems, "the test case has problems");
            }
            for (const TestTurn& turn : test.turns) {
                if (turn.resume) {
                    return not_started(out, err, StartReason::TestCase, {},
                                       "serve cannot play a test case that continues from its save part way through");
                }
            }

            // As run_test_case makes a session for a test case with no resume: its start scene, its
            // dice, its two budget numbers, and no save.
            SessionOptions session_opts;
            session_opts.start_scene = test.start;
            session_opts.context_tokens = test.budget.context_tokens;
            session_opts.session_tokens = test.budget.session_tokens;
            ScriptedRoles& backends = scripted.emplace();
            backends.keep_no_requests();
            session.emplace(game, backends.roles(),
                            test.seed ? Dice::seeded(*test.seed) : Dice::from_list(test.dice), session_opts);
            // Every canned reply is queued before the first turn and handed to the model calls as
            // the session makes them, whatever the player types: each role's replies in its own
            // queue (BRIEF-S6-10, choice 13), turn by turn in file order, as mythosline test hands them
            // over, the opening's first, and openings' and closings' with the rest (BRIEF-S6-13).
            if (test.opening) queue_replies(*test.opening, backends);
            for (const TestTurn& turn : test.turns) queue_replies(turn, backends);
        } else {
            // As run_play: the one environment variable serve reads.
            const char* key = std::getenv("ANTHROPIC_API_KEY");
            if (key == nullptr || *key == '\0') {
                return not_started(out, err, StartReason::NoKey, {}, "ANTHROPIC_API_KEY is not set");
            }
            if (!AnthropicBackend::available()) {
                return not_started(out, err, StartReason::Other, {},
                                   "this build has no Anthropic backend (it was built with ENGINE_ANTHROPIC=OFF)");
            }
            // One backend for each role, each with its role's model and effort (BRIEF-S6-11, choice 4).
            RoleBackends& backends = live.emplace(key, opts.play.roles);
            session.emplace(open_session(game, backends.roles(), opts.play, continued));
        }
    } catch (const SaveError& e) {  // a save that cannot be read, played on or created
        return not_started(out, err, reason_of(e.why), {}, e.what());
    } catch (const std::exception& e) {
        return not_started(out, err, StartReason::Other, {}, e.what());
    } catch (...) {
        return not_started(out, err, StartReason::Other, {}, kUnexpected);
    }

    Clock::duration slowest = Clock::duration::zero();
    int code = 1;
    try {
        code = serve_session(checked->game, *session, continued, in, out, &slowest);
    } catch (const std::exception& e) {  // writing a message failed: out of memory, above all
        quietly([&] { send(out, error_message("failed", e.what())); });
    } catch (...) {
        quietly([&] { send(out, error_message("failed", kUnexpected)); });
    }
    // A live session that made a call: its model use, the line play prints, whatever the exit code, so
    // the live check can compare a streamed session's figures with its save. The three role backends'
    // tallies are added up. --scripted has no tally.
    if (live && live->usage().calls > 0) {
        quietly([&] {
            err.line(usage_line(live->usage()));
            err.flush();
        });
    }
    // Once ready has been sent, the last thing written to standard error, whatever the exit code.
    if (opts.stats) {
        quietly([&] {
            print_stats(slowest, err);
            err.flush();
        });
    }
    return code;
}

int serve_not_started(Output& out, Output& err, StartReason reason, const std::string& text) noexcept {
    return not_started(out, err, reason, {}, text);
}

}  // namespace engine::cli
