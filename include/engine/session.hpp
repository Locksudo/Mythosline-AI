// include/engine/session.hpp
#pragma once
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include "engine/dice.hpp"
#include "engine/game.hpp"
#include "engine/model.hpp"
#include "engine/save.hpp"
#include "engine/script_host.hpp"
#include "engine/store.hpp"

namespace engine {

struct SessionOptions {
    std::string start_scene;    // empty: the game's start scene
    int max_tokens = 16000;     // the limit on each of the thinker's replies (stage six: 16000, was 4096)
    int retry_limit = 3;        // rejected or failed tool calls allowed in one turn
    int max_model_calls = 8;    // model calls allowed in one turn, not counting a summary call
    std::optional<std::int64_t> context_tokens;  // overrides Game::budget; at least 1000
    std::optional<std::int64_t> session_tokens;  // overrides Game::budget; at least 1
    int summary_max_tokens = 1024;               // the limit on a summary call's reply
    int narrator_max_tokens = 16000;             // the limit on the narrator's reply (stage six, D-081)
};

// The backend each role uses (design section 11, D-081). None may be null; two or all three may
// be the same backend, which then answers their calls in the order the session makes them.
struct ModelRoles {
    ModelBackend* thinker = nullptr;   // plays the turn: reads the context, calls tools, hands over the brief
    ModelBackend* narrator = nullptr;  // writes the narration from the brief alone
    ModelBackend* summary = nullptr;   // folds old turns into the summary
};

// What a notice is about (design section 15). A front-end decides what to do by the kind; the
// text is for showing and may be reworded.
enum class NoticeKind {
    Refused,           // the model refused; its reply is dropped
    CutShort,          // a reply hit the length limit; its text is kept
    ModelUnreachable,  // a model call failed, and the turn was put back (BRIEF-S7-09)
    TooManyRejected,   // more of the model's calls were rejected than the retry limit allows
    TooManyCalls,      // the turn reached its limit of model calls
    SummaryFailed,     // the summary call failed, was refused or gave no text
    BudgetSpent,       // the session's ceiling stopped a call
    NoBrief,           // the thinker handed over no brief, even when asked again; no narration (stage six)
    RewriteFailed,     // a rewrite of the latest turn could not finish; the turn stands as it was (BRIEF-S6-14)
};

struct Notice {
    NoticeKind kind = NoticeKind::Refused;
    std::string text;  // for the player
    friend bool operator==(const Notice&, const Notice&) = default;
};

// An applied call to an action, as a listener is told of it.
struct AppliedAction {
    std::string name;               // the action's ID, such as "action.check"
    std::string args_json;          // the arguments exactly as the model gave them: a JSON object
    std::string result_json;        // exactly what the script returned, as JSON; "null" if nothing
    std::vector<RollRecord> rolls;  // every roll the call made, in the order rolled
    std::string owner;  // an action seen by its owner (Audience::Owner): the entity its owner
                        // parameter named; empty for any other action
};

// Told of a turn as it is played (design section 15). Any member may be left empty, and an empty
// one is never called. The session calls them on the thread that called play_turn, in the order
// things happen, before play_turn returns. None may throw: an exception from one passes out of
// play_turn and leaves the session unfit to play on.
struct TurnListener {
    // A summary call is about to be made, folding `turns` earlier turns into the summary.
    std::function<void(int turns)> on_summarising;
    // A piece of the text of reply number `reply` (the model calls that play the turn, from 1).
    // Never empty and always valid UTF-8; a reply's pieces, joined in order, are its text. From
    // stage six only the narrator's reply is streamed, numbered one past the thinker's calls.
    std::function<void(int reply, std::string_view piece)> on_text;
    // Reply number `reply`, some of whose text was passed to on_text, has been dropped. When the turn
    // is put back (BRIEF-S7-09) the notice ModelUnreachable follows, and nothing tells of the values
    // that went back: whoever runs the session reads them from its store, which holds them by then.
    std::function<void(int reply)> on_discard;
    // A call to an action was applied; each operation it applied follows, in the order the script
    // made them: through on_create for an entity it made, and through on_operation for the rest.
    std::function<void(const AppliedAction& action)> on_action;
    // An operation was applied to the store, and `now` is the value's contents after it. Feeds the
    // state feed (design section 15), which `mythosline serve` filters by audience (design section 17).
    // Never called for a create, which goes to on_create.
    std::function<void(const Op& op, const Value& now)> on_operation;
    // A notice, at the moment it is added to TurnResult::notices.
    std::function<void(const Notice& notice)> on_notice;
    // The Storyteller whispered `text` to the player of `player`, one of Game::players: called
    // once for each whisper accepted, when its call is handled and after it is saved.
    std::function<void(const std::string& player, const std::string& text)> on_whisper;
    // An entity was made, by engine.create or by an action's script: `op` is the create operation,
    // every value filled in. Called after it is logged; on_operation is never called for a create.
    std::function<void(const Op& op)> on_create;
    // The narration check found words of `kind` ("possible_leak" or "unrecorded") in the narration
    // of turn `turn`, in the order found; called once for each kind found, after the narration is saved.
    std::function<void(int turn, const std::string& kind, const std::vector<std::string>& words)> on_flag;
    // A session's opening turn, number `turn`, has begun (design section 16, D-083): called first in
    // the turn, before anything else is told, once its opening line is saved.
    std::function<void(int turn)> on_opening;
    // A close has begun: the closing turn, number `turn`, once its closing line is saved; or, for an
    // experience with no [session], an empty `turn`, and nothing more. Called first, before anything
    // else is told.
    std::function<void(std::optional<int> turn)> on_closing;
    // A correction of turn `turn` by the player of `by`, with `note`, was recorded without a rewrite
    // (design section 16; BRIEF-S6-14): called once it is saved, and nothing more is told of it.
    std::function<void(int turn, const std::string& by, const std::string& note)> on_correction;
    // A rewrite of turn `turn`, at the correction of the player of `by` with `note`, has begun: called
    // first in the rewrite, before anything of the replay is told. `player` is whose line the turn
    // played, empty for an opening turn, and `line` the line, or the opening's instruction line.
    std::function<void(int turn, const std::string& by, const std::string& note, const std::string& player,
                       const std::string& line)>
        on_turn_replaced;
};

// What the calls of one role, answered by one model, used in a turn (design section 14, D-113): the
// four kinds of token the provider charges differently for, which add up to all the calls used.
struct RoleUsage {
    std::string role;            // "thinker", "narrator" or "summary"
    std::string model;           // as the provider names it; may be empty
    int calls = 0;               // the calls that were answered
    std::int64_t fresh = 0;      // sent, and not read from a cache or written to one
    std::int64_t cached = 0;     // sent, and read from a cache
    std::int64_t written = 0;    // sent, and stored in a cache for next time
    std::int64_t output = 0;     // the replies, their reasoning included
    friend bool operator==(const RoleUsage&, const RoleUsage&) = default;
};

// What the narration check flagged in a turn's narration (design section 17, D-082).
struct NarrationFlag {
    std::string kind;                 // "possible_leak" or "unrecorded"
    std::vector<std::string> words;   // in the order found
    friend bool operator==(const NarrationFlag&, const NarrationFlag&) = default;
};

struct TurnResult {
    std::string narration;                  // for the player: the narrator's reply (stage six)
    std::vector<Notice> notices;            // engine messages for the player, in the order given
    std::vector<std::string> call_results;  // the content of every ToolResult this turn, in order
    int applied_calls = 0;
    int rejected_calls = 0;
    int model_calls = 0;                    // the thinker's calls, not counting the narrator's or a summary call
    bool summary_call = false;              // a summary call was made at the start of this turn, whatever came of it
    int folded_turns = 0;                   // turns folded into the summary at the start of this turn
    std::int64_t context_estimate = 0;      // the estimate for this turn's context, after any folding
    std::int64_t tokens_used = 0;           // input plus output of every call this turn, the narrator's and a summary call included
    bool budget_spent = false;              // the session's ceiling stopped a call this turn
    int turn = 0;                           // this turn's number, from 1 across the save
    std::string brief{};                    // the brief the engine wrote for the narrator; empty if none was handed over
    std::string thinker_text{};             // the thinker's own text: its replies' texts, those not empty, joined by a blank line
    std::vector<NarrationFlag> flags{};     // what the narration check flagged, possible_leak first (stage six)
    // What the turn's calls used, one entry for each role and model that answered, in the order of
    // their first calls (stage seven, D-113): it adds up to `tokens_used`. A rewrite's are the replay's.
    std::vector<RoleUsage> usage{};
    // A call failed, and the turn was undone (stage seven, D-110): `narration`, `brief`, `thinker_text`
    // and `flags` are then empty, and `turn` is the number it had, which is free again.
    bool put_back = false;
};

// A turn that was put back and waits to be played again (design section 16, D-110).
struct WaitingTurn {
    enum class Kind { Player, Opening, Closing };
    Kind kind = Kind::Player;
    std::string player;   // whose line it was; empty for an opening or a closing
    std::string line;     // the line; empty for an opening or a closing
    std::string reason;   // why the call failed, as the save has it
    friend bool operator==(const WaitingTurn&, const WaitingTurn&) = default;
};

// What came of a correction (design section 16; BRIEF-S6-14).
struct CorrectionResult {
    bool rewrite = false;   // the correction rewrote the latest turn, or began to
    bool finished = false;  // the rewrite finished; false when it failed and the original turn stands
    TurnResult turn;        // when rewrite: the replay, numbered as the turn; on failure its narration is the original's
};

// The status lines `player` may see (design sections 15 and 17): status_lines (BRIEF-S6-08) for
// `player` in `scene`, keeping each line whose value viewers_of_value says `player` may see.
std::vector<StatusLine> visible_status(const Game& game, const Store& store, std::string_view player,
                                       std::string_view scene);

// Loads every action's script into `host` and checks that each `run` function's parameter names
// are exactly the action's declared parameter names. Returns problems.
//
// `with_problems` names the files that have problems (design section 18, D-026). Every script an
// action names is loaded and checked whatever is in it. The comparison of parameters needs the
// action's file, so when that file is in `with_problems` the comparison is not made: instead one
// note goes to `notes`, when it is not null, at the script's 1:1, naming the action's file, once
// for each pair of script and action file. With the defaults it behaves as it always has.
std::vector<Problem> load_scripts(const Game& game, ScriptHost& host,
                                  const std::set<std::string>& with_problems = {},
                                  std::vector<Note>* notes = nullptr);

// One turn as the session keeps it, for the window, the summary and a resume (design sections 14
// and 16).
struct PlayedTurn {
    std::string player;     // the player character whose line it was; empty for an opening or closing turn
    std::string line;       // the line, as played; for an opening or closing turn, its instruction line
    std::string narration;  // the turn's narration; empty if the Storyteller said nothing
    std::vector<std::pair<std::string, std::string>> whispers;  // (player, text), in the order made
    friend bool operator==(const PlayedTurn&, const PlayedTurn&) = default;
};

class Session {
public:
    // A new session. If `save_dir` is not empty, a save is created there (seeded dice only).
    // Throws std::runtime_error if the game's scripts do not load. `model` plays all three roles.
    Session(const Game& game, ModelBackend& model, Dice dice, SessionOptions opts = {},
            const std::filesystem::path& save_dir = {});

    // As above, with a backend for each role (D-081). Throws std::invalid_argument ("the <role>'s
    // backend is missing") if any of them is null.
    Session(const Game& game, ModelRoles roles, Dice dice, SessionOptions opts = {},
            const std::filesystem::path& save_dir = {});

    // Continues the session saved in `save_dir`, whose lock it holds while it lives (design section
    // 9, D-123). Throws SaveError, whose `why` says what kind of reason it is, if the save is open
    // already, cannot be read, was made from different experience files (SaveProblem::Changed), or
    // does not replay exactly. A directory it refuses is left with no new file in it. `model` plays
    // all three roles.
    static Session resume(const Game& game, ModelBackend& model,
                          const std::filesystem::path& save_dir, SessionOptions opts = {});

    // As above, with a backend for each role (D-081). Throws std::invalid_argument ("the <role>'s
    // backend is missing") if any of them is null, before the save is read.
    static Session resume(const Game& game, ModelRoles roles,
                          const std::filesystem::path& save_dir, SessionOptions opts = {});

    // Plays one turn: `player_input`, the line of `player`, one of Game::players. The turn is
    // numbered one more than the latest turn of the save (design section 15), and the number is saved
    // on its player line and given in TurnResult::turn. Throws std::invalid_argument, before anything
    // is logged or sent, if `player` is not one of them or the line is not valid UTF-8, and
    // std::logic_error once closed() or while an opening waits to be played again. `listener` is told
    // of the turn as it is played; the session streams the narrator's text only when
    // `listener.on_text` is not empty, and never the thinker's.
    TurnResult play_turn(const std::string& player, const std::string& player_input,
                         const TurnListener& listener = {});

    // A turn put back (design section 16, D-110; BRIEF-S7-09). When a call to the thinker's or the
    // narrator's model fails in a player's turn, an opening or a closing, everything the turn did is
    // undone, and the session is as if it had never been played, but for its lines in the save, its
    // tokens, which count, and the turn itself, which waits to be played again.

    // The turn that waits: the last one put back, until any turn begins, itself again or another. A
    // correction leaves it waiting. A continued save has it as the run that stopped had.
    const std::optional<WaitingTurn>& waiting() const;
    // Plays the waiting turn again, from its first line, with the same dice: an opening as open()
    // does, a closing as close() does. Throws std::logic_error when none waits, or once closed().
    TurnResult retry(const TurnListener& listener = {});

    // Sessions (design section 16, D-083; BRIEF-S6-13). For an experience with [session], a save's
    // session is open from an opening line until a closing line. A new session starts with none
    // open; a continued save is open or not as its log says. play_turn does not need one open: a turn
    // played with none open plays as before stage six's sessions, and opens none.

    // True when the experience has [session] and no session is open: the caller plays open() before
    // any line (design section 16). Still true once an opening was put back.
    bool needs_opening() const;
    // Plays the opening turn. Throws std::logic_error unless needs_opening(), or once closed().
    TurnResult open(const TurnListener& listener = {});
    // Plays the closing turn and ends the session, unless the turn is put back, which leaves it open;
    // with no [session] it plays nothing, writes nothing and returns a TurnResult whose turn is 0.
    // Throws std::logic_error if already closed, or, for an experience with [session], when no session
    // is open.
    TurnResult close(const TurnListener& listener = {});
    // True once close() has ended the session in this run; play_turn, open, close, retry and correct
    // then throw std::logic_error.
    bool closed() const;

    // Corrections (design section 16, D-084, D-090; BRIEF-S6-14). Records `player`'s correction of
    // turn `turn` with `note`, and rewrites that turn when it is the latest, it is `player`'s own turn
    // or an opening turn, and the session can restore the turn's start: the store and the dice are set
    // back to the turn's replay point and the turn is played again with the note given to the thinker,
    // finishing in its place or, if it cannot, leaving the original turn as it was. Throws
    // std::invalid_argument, before anything is saved or told, if `player` is not one of
    // Game::players, `turn` is not from 1 to latest_turn(), or `note` is empty once spaces are trimmed
    // or not valid UTF-8; std::logic_error once closed(), or while an opening waits to be played again.
    CorrectionResult correct(const std::string& player, int turn, const std::string& note,
                             const TurnListener& listener = {});

    // The ceiling on tokens per session in force: the option, else the experience's, else none. Once
    // tokens_used() reaches it the model is not called again, except in a closing turn, which is
    // always played in full, so that a session's record is made (design section 14, D-112).
    std::optional<std::int64_t> ceiling() const;

    const Store& store() const;
    // The scene being played. Where experience.toml names a scene value (Game::scene, D-076), the
    // scene that value names, read again when the session is made or continued and at the end of
    // every turn; if it names no entity of kind scene, the scene before. Otherwise the scene the
    // session started on.
    const std::string& scene() const;
    // The latest turn's number, from 1 across the save; 0 before the first. A turn that was put back
    // gives its number up, so this is then what it was before that turn.
    int latest_turn() const;
    const std::string& summary() const;    // the running summary; empty until the first fold
    // What the ceiling counts: one session's tokens, input plus output of every call from its opening
    // turn to the end of its closing turn, across resumes, the calls of a turn that was put back
    // included; 0 before the opening is first played, and for a save continued with no session open
    // and no opening waiting. For an experience with no [session], the whole save's.
    std::int64_t tokens_used() const;
    std::int64_t tokens_total() const;     // the whole save's tokens, across every session

    Session(Session&&) noexcept;
    Session& operator=(Session&&) noexcept;

private:
    // Used by from_save(): a session over an already rebuilt store and dice, with no save opened yet.
    Session(const Game& game, ModelRoles roles, SessionOptions opts, Store store, Dice dice);

    // Used by resume(): the session `saved` holds, as it stood when its last line was written, with no
    // save opened for writing yet. Throws SaveError as resume() does.
    static Session from_save(const Game& game, ModelRoles roles, const LoadedSave& saved, SessionOptions opts);

    // Whether an opening was put back and waits: nothing else can be played before it (BRIEF-S7-09).
    bool opening_waits() const;

    // What a turn plays (BRIEF-S6-13): a player's line, or a session's opening or closing.
    using TurnKind = WaitingTurn::Kind;

    // A turn played again (BRIEF-S6-14, choice 5): what its thinker is told, and what came of it.
    struct Replay {
        std::vector<std::string> told;      // the "Told since the last turn" lines, this correction last
        std::string again;                  // the section "## This turn is being played again", '\n' first
        bool kept = false;                  // out: the narrator's reply was kept, so the replay finished
        std::vector<LogRecord> usage{};     // out: a usage line for each call the replay made, in order
    };

    // Plays one turn of `kind`: for a player's turn, `player`'s line `input`; for an opening or a
    // closing, `input` is its instruction line and `player` is empty. With `replay`, the latest turn is
    // played again from its replay point, which the caller has restored (BRIEF-S6-14): no first line is
    // written and nothing is folded; the notice that ends a replay that cannot finish is not added or
    // told; and no snapshot is written. A turn that is not a replay is put back when a call to the
    // thinker or the narrator fails (BRIEF-S7-09): its line in the save says so, and no snapshot is
    // written.
    // `player` and `input` are copies, since a caller may pass those of the turn that waits, which the
    // turn's first line lets go.
    TurnResult play(TurnKind kind, std::string player, std::string input, const TurnListener& listener,
                    Replay* replay = nullptr);

    // What the latest turn needs to be played again (BRIEF-S6-14, choice 4): the turn, and the session
    // as it stood at the turn's replay point, just after its first line and its fold.
    struct ReplayPoint {
        int turn = 0;
        TurnKind kind = TurnKind::Player;
        std::string player{};          // whose line it was; empty for an opening or a closing turn
        std::string line{};            // the line, or the turn's instruction line
        std::size_t position = 0;      // the log position of the replay point; 0 when not saving
        Store store;
        Dice dice{};
        std::string scene{};
        std::size_t turns_before = 0;  // the turns played before it: transcript_'s size
        std::string summary{};
        std::size_t folded = 0;
        std::vector<std::string> told{};  // what the turn's thinker was told under "Told since the last turn"
        std::string last_record{};
    };

    // The session as it stands between two turns: everything of it that playing a turn changes, but
    // for what stands when the turn is put back, which is kept beside it below. play() copies it whole
    // before a turn and puts it back whole (BRIEF-S7-09, choice 2), so a member that a turn changes
    // belongs here, and is then put back with the rest.
    struct State {
        Store store;
        Dice dice{};
        std::string scene{};
        std::vector<PlayedTurn> transcript{};
        std::string system{};                 // the unchanging system text, built once per session
        std::string summary{};
        std::size_t folded = 0;               // turns of `transcript` the summary covers, from the first
        std::optional<std::int64_t> last_reported{};  // input + output of the thinker's last call
        std::size_t last_fresh_bytes = 0;     // size of the last turn's fresh part (BRIEF-S6-06)
        int latest_turn = 0;                  // the latest turn's number; 0 before the first
        // What the next turn's fresh part tells the Storyteller under "Told since the last turn": the
        // flag lines written since the latest narration line (BRIEF-S6-12, choice 6), one line each.
        std::vector<std::string> told{};
        // Sessions (BRIEF-S6-13).
        bool session_open = false;         // [session]: an opening line has been saved, and no closing line since
        bool closing_made_record = false;  // the latest closing turn made an entity of the record kind
        std::string last_record{};         // the last entity made of the record kind; empty if none
        // The IDs of the entities the store held when the current session began (choice 6): just before
        // its opening line, for an experience with [session] that has one; else Game::entities.
        std::set<std::string> began_with{};
        // Corrections (BRIEF-S6-14): the latest turn's replay point, when the session can restore it.
        std::optional<ReplayPoint> replay_point{};
    };

    const Game* game_;
    ModelRoles roles_;                      // none null
    SessionOptions opts_;
    ScriptHost scripts_;
    std::optional<SaveWriter> save_;
    State state_;
    // What stands when a turn is put back: the tokens counted, and the turn that waits.
    std::int64_t tokens_total_ = 0;         // the whole save's
    std::int64_t tokens_counted_ = 0;       // what the ceiling counts (BRIEF-S7-08, choice 4)
    std::optional<WaitingTurn> waiting_;
    bool closed_ = false;                   // close() has ended the session in this run
};

// One thing that happened in a turn: an applied action, or a whisper.
struct ChronicleEvent {
    std::optional<AppliedAction> action;                          // one of the two
    std::optional<std::pair<std::string, std::string>> whisper;   // (player, text)
};

// A correction a player made (design section 16).
struct ChronicleCorrection {
    int turn = 0;          // the turn corrected
    std::string by;        // the player character who made it
    std::string note;
    bool rewrote = false;  // it rewrote the turn
};

// One turn of a saved chronicle, as it now stands.
struct ChronicleTurn {
    WaitingTurn::Kind kind = WaitingTurn::Kind::Player;
    int turn = 0;
    std::string player{};      // empty for an opening or a closing
    std::string line{};        // the line, as played; empty for an opening or a closing
    std::string narration{};   // empty when it was cut off or the Storyteller said nothing
    std::vector<ChronicleEvent> events{};             // in the order they happened
    std::vector<NarrationFlag> flags{};
    std::vector<ChronicleCorrection> corrections{};   // made while it was the latest turn, of any turn
};

// A saved chronicle, read and not played (design section 15, D-113). A turn that was put back is not in
// it, and neither is what a rewrite replaced.
struct Chronicle {
    Store store;                      // and the rest, as they stood when the save's last line was written
    std::string scene{};
    int latest_turn = 0;
    bool session_open = false;
    std::optional<WaitingTurn> waiting{};
    std::int64_t tokens_used = 0;     // as Session's
    std::int64_t tokens_total = 0;
    // The whole save's calls, those of a turn that was put back or replaced included, one entry for each
    // role and model in the order of their first calls. Calls whose kinds are not known, saved before
    // format 4, are not in it but in `older`, by role: `fresh` holds their whole input.
    std::vector<RoleUsage> usage{};
    std::vector<RoleUsage> older{};
    std::vector<ChronicleTurn> turns{};
};

// Reads the save in `save_dir` for whoever only shows it, from the code Session::resume continues it
// with. Throws SaveError for the reasons, and with the words, that Session::resume does, but for a save
// that is open: it takes no lock and writes nothing, so a save can be read while it is played.
Chronicle read_chronicle(const Game& game, const std::filesystem::path& save_dir);

}  // namespace engine
