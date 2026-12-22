// The dice play prints (BRIEF-S7-10, test 5; choice 9), on fixtures/rolls, whose one player character is
// Wren: a line for each action she may see, everyone's or her own, in the text client's form; nothing for one
// that is Marcus's to see or nobody's, or that rolled nothing; each printed as the action is applied, before
// the narrator is called. A turn put back and played again shows the same dice twice, and so does a rewrite,
// whether or not it finishes, after the line that says the turn is played again.
#include <cstddef>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

#include "turns.hpp"

using namespace turns_test;
namespace fs = std::filesystem;

namespace {

// A narrator that notes what play had printed when it was called, and that it had been flushed.
class WatchingOutput : public StringOutput {
public:
    std::size_t flushed = 0;  // how much of `text` had been written at the last flush
    void flush() override { flushed = text.size(); }
};

class WatchingNarrator : public ModelBackend {
public:
    WatchingNarrator(ScriptedBackend& scripted, const WatchingOutput& out) : scripted_(scripted), out_(out) {}
    std::vector<std::string> shown;  // at each call
    Response complete(const Request& request, const TextFunction& on_text) override {
        CHECK(!on_text);  // play prints a narration whole, so it asks for no pieces
        shown.push_back(out_.text.substr(0, out_.flushed));
        return scripted_.complete(request, on_text);
    }

private:
    ScriptedBackend& scripted_;
    const WatchingOutput& out_;
};

std::string by(const std::string& character) {
    return "{\"character\":\"" + character + "\"}";
}

void push_check(ScriptedRoles& models) {
    models.thinker.push(call("action.check", by(kWren)));
}

void played() {
    const CheckedExperience c = check_experience("fixtures/rolls");
    CHECK(c.runnable);
    if (!c.runnable) return;
    ScriptedRoles models;
    // Turn 1: every action there is.
    push_check(models);
    models.thinker.push(call("action.rest", "{}"));
    models.thinker.push(call("action.sense", by(kWren)));
    models.thinker.push(call("action.sense", by("character.marcus")));
    models.thinker.push(call("action.spot", by(kWren)));
    models.thinker.push(call("action.lone", "{}"));
    push_told(models, "The gate stands open.");
    // Turn 2: put back after its check, and played again.
    push_check(models);
    models.thinker.push_failure("timed out");
    push_check(models);
    push_told(models, "The gate swings shut.");
    // Turn 2 corrected twice: the first replay finishes, and the narrator refuses the second.
    push_check(models);
    push_told(models, "The gate creaks.");
    push_check(models);
    models.thinker.push(narrate("The gate falls."));
    Response refused = say("");
    refused.stop = StopReason::Refused;
    models.narrator.push(refused);

    PlayOptions opts;
    opts.save = fresh_dir(CLI_TEST_TMP, "play");
    opts.save_text = "the save";
    opts.seed = 1;
    std::istringstream in_stream("I look around.\nI push the gate.\n/retry\n/correct It creaks.\n/correct It falls.\n");
    StreamInput in(in_stream);
    WatchingOutput out;
    WatchingNarrator narrator(models.narrator, out);
    CHECK_EQ(play_session(c.game, ModelRoles{&models.thinker, &narrator, &models.summary}, opts, in, out), 0);
    CHECK_EQ(models.thinker.remaining() + models.narrator.remaining(), std::size_t{0});
    const std::string start =
        "New session saved in the save.\n"
        "scene.gate\n"
        "> [action.check: normal 8 1 10; hunger 5 3]\n"
        "[action.sense: normal 8 7 8; hunger 7 6]\n"
        "[action.lone: 4]\n";
    CHECK_EQ(out.text, start +
                           "The gate stands open.\n"
                           "\n"
                           "> [action.check: normal 6 3 6; hunger 3 5]\n"
                           "[" + kUnreachable + "]\n"
                           "[That turn was put back. Type /retry to play it again, or type another line.]\n"
                           "\n"
                           "> [action.check: normal 6 3 6; hunger 3 5]\n"
                           "The gate swings shut.\n"
                           "\n"
                           "> [Turn 2 is played again.]\n"
                           "[action.check: normal 6 3 6; hunger 3 5]\n"
                           "The gate creaks.\n"
                           "\n"
                           "> [Turn 2 is played again.]\n"
                           "[action.check: normal 6 3 6; hunger 3 5]\n"
                           "[The turn could not be replayed; it stands as it was, and the correction is recorded.]\n"
                           "\n"
                           "> \n");
    CHECK(!narrator.shown.empty() && narrator.shown[0] == start);
}

}  // namespace

int main() {
    played();
    std::error_code ignored;
    fs::remove_all(CLI_TEST_TMP, ignored);
    return test_result();
}
