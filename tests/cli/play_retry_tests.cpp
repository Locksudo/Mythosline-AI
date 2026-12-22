// `/retry` in play, and what play says of a turn that waits (BRIEF-S7-10, test 5): every line of choice 10,
// on fixtures/sessions_solo, one player character whose sessions open and close with a turn. An opening put
// back lets nothing be typed but /retry and /quit; a player's turn waits until it, or another line, is
// played, across a correction and a new run; and a closing put back leaves the session open, until /close or
// /retry closes it. On fixtures/status_solo, which has no sessions, /close leaves a turn waiting.
#include <cstddef>
#include <filesystem>
#include <sstream>
#include <string>
#include <system_error>

#include "turns.hpp"

using namespace turns_test;
namespace fs = std::filesystem;

namespace {

const std::string kStatus = "[Hunger: 2 | Night: 1]\n";
const std::string kNotice = "[" + kUnreachable + "]\n";
const std::string kNotOpen =
    "[The session has not opened yet. Type /retry to play its opening again, or /quit to stop.]\n";
const std::string kPutBack =
    "[That turn was put back. Type /retry to play it again, or type another line.]\n";
const std::string kStillOpen =
    "[The session is still open. Type /retry to close it again, or /quit to stop.]\n";
const std::string kNothingWaits = "[No turn is waiting to be played again.]\n";
const std::string kNew = "New session saved in the save.\nscene.elysium_gate\n";
// What the opening rolls each time it is played, put back or not.
const std::string kOpeningRoll = "[action.wake: rouse 8]\n";
const std::string kContinuing = "Continuing the saved session.\nscene.elysium_gate\n";

std::string unanswered(const std::string& line) {
    return "[Your last line was never answered: \"" + line + "\". Type /retry to play it again, or type another line.]\n";
}

// One run of play on the save `dir`: its exit code, 0 for each run here, and what it printed.
std::string played(const std::string& experience, const fs::path& dir, ScriptedRoles& models,
                   const std::string& input) {
    const CheckedExperience c = check_experience(experience);
    CHECK(c.runnable);
    PlayOptions opts;
    opts.save = dir;
    opts.save_text = "the save";
    opts.seed = 1;
    std::istringstream in_stream(input);
    StreamInput in(in_stream);
    StringOutput out;
    CHECK_EQ(play_session(c.game, models.roles(), opts, in, out), 0);
    CHECK_EQ(models.thinker.remaining() + models.narrator.remaining(), std::size_t{0});
    return out.text;
}

void with_sessions() {
    const std::string solo = "fixtures/sessions_solo";
    const fs::path dir = fresh_dir(CLI_TEST_TMP, "sessions");
    // The opening is put back twice, by the run and by /retry. Until it is played, a line, a correction and
    // a closing are all answered alike, and a blank line as ever.
    {
        ScriptedRoles models;
        models.thinker.push_failure("timed out");
        models.thinker.push_failure("timed out");
        CHECK_EQ(played(solo, dir, models, "I knock.\n/correct 1 No.\n  \n/close\n/retry\n/quit\nNever read.\n"),
                 kNew + kOpeningRoll + kNotice + kNotOpen + kStatus + "\n" +  //
                     "> " + kNotOpen + "> " + kNotOpen + "> > " + kNotOpen +
                     "> " + kOpeningRoll + kNotice + kNotOpen + kStatus + "\n" + "> ");
    }
    // The next run plays it as it starts, and it is put back again; the input ends with it still waiting.
    {
        ScriptedRoles models;
        models.thinker.push_failure("timed out");
        CHECK_EQ(played(solo, dir, models, ""), kContinuing + kOpeningRoll + kNotice + kNotOpen + kStatus + "\n> \n");
    }
    // Played by /retry, after which nothing waits. Wren's line is put back, and still waits after the
    // opening is corrected, so /retry plays it; the next is put back when the run ends.
    {
        ScriptedRoles models;
        models.thinker.push_failure("timed out");
        push_told(models, "Wren wakes.");
        models.thinker.push_failure("timed out");
        push_told(models, "Wren wakes late.");
        push_told(models, "No one answers.");
        models.thinker.push(narrate("Rain falls."));
        models.narrator.push_failure("timed out");
        CHECK_EQ(played(solo, dir, models,
                        "/retry\n/retry\nI knock.\n/correct She woke late.\n/retry\nI wait, \"patiently\".\n"),
                 kContinuing + kOpeningRoll + kNotice + kNotOpen + kStatus + "\n" +  //
                     "> " + kOpeningRoll + "Wren wakes.\n" + kStatus + "\n" +
                     "> " + kNothingWaits +
                     "> " + kNotice + kPutBack + kStatus + "\n" +
                     "> [Turn 1 is played again.]\n" + kOpeningRoll + "Wren wakes late.\n" + kStatus + "\n" +
                     "> No one answers.\n" + kStatus + "\n" +
                     "> " + kNotice + kPutBack + kStatus + "\n> \n");
    }
    // The save says which line was never answered. Another line is played in its place.
    {
        ScriptedRoles models;
        push_told(models, "The door opens.");
        models.thinker.push_failure("timed out");
        CHECK_EQ(played(solo, dir, models, "I knock again.\n/retry\n/close\n"),
                 kContinuing + kStatus + unanswered("I wait, \"patiently\".") +  //
                     "> The door opens.\n" + kStatus + "\n" +
                     "> " + kNothingWaits +
                     "> " + kNotice + kStillOpen + kStatus + "\n> \n");
    }
    // A closing that waits, in the save; put back by /retry, then played by it, which ends play.
    {
        ScriptedRoles models;
        models.thinker.push_failure("timed out");
        push_told(models, "Dawn comes.");
        CHECK_EQ(played(solo, dir, models, "/retry\n/retry\nNever read.\n"),
                 kContinuing + kStatus + kStillOpen +  //
                     "> " + kNotice + kStillOpen + kStatus + "\n" +
                     "> Dawn comes.\n[Hunger: 2 | Night: 2]\n\n");
    }
}

// With no [session], /close plays no turn, so a line that waits is still there for the next run.
void without_sessions() {
    const std::string solo = "fixtures/status_solo";
    const std::string status = "[Hunger: 1 | Clan: Toreador | Scene: The Alley]\n";
    const fs::path dir = fresh_dir(CLI_TEST_TMP, "no_sessions");
    {
        ScriptedRoles models;
        models.thinker.push_failure("timed out");
        CHECK_EQ(played(solo, dir, models, "/retry\nHello?\n/close\n"),
                 "New session saved in the save.\nscene.alley\n" + status + "> " + kNothingWaits +  //
                     "> " + kNotice + kPutBack + status + "\n> [The session is closed.]\n");
    }
    ScriptedRoles models;
    push_told(models, "No one is there.");
    CHECK_EQ(played(solo, dir, models, "/retry\n/quit\n"),
             "Continuing the saved session.\nscene.alley\n" + status + unanswered("Hello?") +  //
                 "> No one is there.\n" + status + "\n> ");
}

// A line saved by another front-end may hold line breaks: it is still shown on one.
void a_line_of_several() {
    const fs::path dir = fresh_dir(CLI_TEST_TMP, "several");
    const CheckedExperience c = check_experience("fixtures/status_solo");
    CHECK(c.runnable);
    {
        ScriptedRoles models;
        models.thinker.push_failure("timed out");
        CHECK_EQ(run_saved(c.game, models, dir, R"({"type":"turn","text":"Hello?\nIs anyone there?"})" "\n").code, 0);
    }
    ScriptedRoles models;
    const std::string out = played("fixtures/status_solo", dir, models, "");
    CHECK(out.find("\n" + unanswered("Hello? Is anyone there?") + "> \n") != std::string::npos);
}

}  // namespace

int main() {
    with_sessions();
    without_sessions();
    a_line_of_several();
    std::error_code ignored;
    fs::remove_all(CLI_TEST_TMP, ignored);
    return test_result();
}
