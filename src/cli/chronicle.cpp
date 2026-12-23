// `mythosline chronicle` (BRIEF-S7-12; design sections 13, 15 and 17, D-113): a saved chronicle, read and
// not played, as one viewer may see it, in messages of the front-end API: one `chronicle`, one `state`,
// and then the story, turn by turn, each turn as it now stands. The viewer is one player, or, asked for by
// name, the Storyteller, from whom nothing is hidden. It makes no model call, takes no lock and writes
// nothing into the save, which another program may be playing meanwhile.
#include <exception>
#include <optional>
#include <string>
#include <utility>

#include "cli.hpp"
#include "engine/save.hpp"
#include "engine/session.hpp"
#include "messages.hpp"

namespace engine::cli {

namespace {

// The viewer of the Storyteller's view. No player has this name, since an entity's ID has a dot in it.
const char* const kStoryteller = "storyteller";

// Who the chronicle is told to: the player of a player character, or the Storyteller.
struct Viewer {
    std::string name;
    bool storyteller = false;
};

// Reads `opts` into `viewer`. Returns "", or why the chronicle cannot be told to them.
std::string read_viewer(const ChronicleOptions& opts, const Game& game, Viewer& viewer) {
    if (opts.storyteller) {
        viewer = Viewer{kStoryteller, true};
        return "";
    }
    if (!opts.as) {
        if (game.players.size() != 1) {
            return "chronicle needs '--as <player>' or '--storyteller' when the experience has more than one player "
                   "character";
        }
        viewer.name = game.players.front();
        return "";
    }
    if (!among(game.players, *opts.as)) return "'" + *opts.as + "' is not a player character of this experience";
    viewer.name = *opts.as;
    return "";
}

// The whole save's calls (choice 3): one object for each role and model, those saved before format 4,
// which names no model and no kinds of token, first, as they were made first.
ojson whole_usage(const Chronicle& c) {
    ojson list = ojson::array();
    for (const RoleUsage& entry : c.older) {
        ojson u = ojson::object();
        u["role"] = entry.role;
        u["model"] = nullptr;
        u["calls"] = entry.calls;
        u["input"] = entry.fresh;
        u["output"] = entry.output;
        list.push_back(std::move(u));
    }
    for (ojson& u : usage_json(c.usage)) list.push_back(std::move(u));
    return list;
}

ojson chronicle_message(const Game& game, const Chronicle& c, const Viewer& viewer) {
    ojson m = addressed("chronicle");
    m["protocol"] = kProtocol;
    m["experience"] = game.name;
    m["players"] = game.players;
    m["scene"] = c.scene;
    m["turn"] = c.latest_turn;
    m["session_open"] = c.session_open;
    m["waiting"] = waiting_json(c.waiting, game.session && !c.session_open);  // as ready has it
    m["record"] = game.session ? ojson(game.session->record) : ojson(nullptr);
    m["budget"] = budget_json(c.tokens_used, game.budget.session_tokens, c.tokens_total);
    m["usage"] = whole_usage(c);
    // Status lines are each player's own, and the Storyteller's state holds everything (choice 8).
    m["status"] = viewer.storyteller ? ojson::array() : status_json(game, c.store, viewer.name, c.scene);
    return m;
}

ojson first_message(const ChronicleTurn& turn) {
    switch (turn.kind) {
        case WaitingTurn::Kind::Opening:
            return opening_message(turn.turn);
        case WaitingTurn::Kind::Closing:
            return closing_message(turn.turn);
        case WaitingTurn::Kind::Player:
            break;
    }
    return turn_start_message(turn.turn, turn.player, turn.line);
}

void tell(const Game& game, const Chronicle& c, const Viewer& viewer, Output& out) {
    const auto tell_viewer = [&](ojson m) {
        m["viewer"] = viewer.name;
        send(out, m);
    };
    tell_viewer(chronicle_message(game, c, viewer));
    send(out, viewer.storyteller ? whole_state_message(c.store, viewer.name)
                                 : state_message(game, c.store, viewer.name));
    for (const ChronicleTurn& turn : c.turns) {
        tell_viewer(first_message(turn));
        for (const ChronicleEvent& event : turn.events) {
            if (event.action) {
                // An action the files no longer declare is the Storyteller's alone (choice 7).
                if (viewer.storyteller || among(viewers_of_action(game, *event.action), viewer.name)) {
                    tell_viewer(action_message(*event.action));
                }
            } else if (event.whisper) {
                const auto& [player, text] = *event.whisper;
                if (viewer.storyteller) {
                    tell_viewer(whisper_message(text, player));
                } else if (player == viewer.name) {
                    tell_viewer(whisper_message(text));
                }
            }
        }
        tell_viewer(turn_end_message(turn.turn, turn.narration));
        if (viewer.storyteller) {
            for (const NarrationFlag& flag : turn.flags) {
                ojson m = addressed("flag");  // serve's has no viewer (choice 4)
                m.update(flag_message(turn.turn, flag));
                tell_viewer(std::move(m));
            }
        }
        for (const ChronicleCorrection& correction : turn.corrections) {
            ojson m = correction_message(correction.turn, correction.by, correction.note);
            m["rewrote"] = correction.rewrote;
            tell_viewer(std::move(m));
        }
    }
}

}  // namespace

int run_chronicle(const ChronicleOptions& opts, Output& out, Output& err) {
    std::optional<CheckedExperience> checked;
    std::optional<Chronicle> chronicle;
    Viewer viewer;
    try {
        checked = runnable_experience(opts.experience, out, err);
        if (!checked) return 1;
        if (const std::string reason = read_viewer(opts, checked->game, viewer); !reason.empty()) {
            return not_started(out, err, StartReason::Other, {}, reason);
        }
        chronicle.emplace(read_chronicle(checked->game, opts.save));
    } catch (const SaveError& e) {
        return not_started(out, err, reason_of(e.why), {}, e.what());
    } catch (const std::exception& e) {
        return not_started(out, err, StartReason::Other, {}, e.what());
    } catch (...) {
        return not_started(out, err, StartReason::Other, {}, kUnexpected);
    }
    try {
        tell(checked->game, *chronicle, viewer, out);
    } catch (const std::exception& e) {  // writing a message failed: out of memory, above all
        quietly([&] { send(out, error_message("failed", e.what())); });
        return 1;
    }
    return 0;
}

}  // namespace engine::cli
