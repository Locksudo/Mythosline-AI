// Why a session cannot start (BRIEF-S7-10, test 3; choice 8): one error of kind failed, whose last field is
// the reason's fixed word, in place of ready; and no reason on any other error. The experiences are
// fixtures/good, with no [session], and others as each case says. No call can be made to a model: every live
// run here is refused before it could play a turn, is given no line to play, and has a key that is not one.
#include <cstddef>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include "engine/save.hpp"
#include "turns.hpp"

using namespace turns_test;
namespace fs = std::filesystem;

namespace {

const std::string kGood = "fixtures/good";

// Sets ANTHROPIC_API_KEY for this process, or with an empty `key` removes it.
void set_key(const std::string& key) {
#ifdef _WIN32
    _putenv_s("ANTHROPIC_API_KEY", key.c_str());
#else
    if (key.empty()) {
        unsetenv("ANTHROPIC_API_KEY");
    } else {
        setenv("ANTHROPIC_API_KEY", key.c_str(), 1);
    }
#endif
}

// The run could not start for `reason`: exit code 1, and one message, whose fields are these in this
// order. Its text is the last line of standard error too.
void check_refused(const Served& served, const std::string& reason) {
    CHECK_EQ(served.code, 1);
    CHECK_EQ(served.messages.size(), std::size_t{1});
    if (served.messages.size() != 1) return;
    const json& m = served.messages[0];
    CHECK_EQ(m.size(), std::size_t{4});
    CHECK_EQ(m.value("reason", ""), reason);
    const std::string text = m.value("text", "");
    CHECK(!text.empty());
    CHECK_EQ(served.lines[0], "{\"type\":\"error\",\"kind\":\"failed\",\"text\":" + json(text).dump() +
                                  ",\"reason\":\"" + reason + "\"}");
    const std::string last = text + "\n";
    CHECK(served.err.size() >= last.size() &&
          served.err.compare(served.err.size() - last.size(), last.size(), last) == 0);
}

Served run_live(const std::string& experience, const fs::path& save) {
    ServeOptions opts;
    opts.play.experience = experience;
    opts.play.save = save;
    opts.play.save_text = "the save";
    opts.play.seed = 1;
    return run(opts, "");
}

void words() {
    const std::vector<std::pair<StartReason, std::string>> all = {
        {StartReason::Experience, "experience"},       {StartReason::ExperienceChanged, "experience_changed"},
        {StartReason::SaveOlder, "save_older"},        {StartReason::SaveNewer, "save_newer"},
        {StartReason::SaveOpen, "save_open"},          {StartReason::SaveUnreadable, "save_unreadable"},
        {StartReason::NoKey, "no_key"},                {StartReason::TestCase, "test_case"},
        {StartReason::Other, "other"},
    };
    for (const auto& [reason, word] : all) {
        CHECK_EQ(std::string(reason_word(reason)), word);
        Served served;
        StringOutput out;
        StringOutput err;
        served.code = serve_not_started(out, err, reason, "It cannot.");
        served.raw = out.text;
        served.err = err.text;
        read_messages(served);
        check_refused(served, word);
    }
}

void not_the_saves() {
    set_key("");
    check_refused(run_scripted("fixtures/nowhere", "x.toml", ""), "experience");
    check_refused(run_scripted("fixtures/broken_ref", "x.toml", ""), "experience");
    check_refused(run_live("fixtures/nowhere", "never_made"), "experience");
    check_refused(run_scripted(kGood, "fixtures/good/scenes/tests/nowhere.toml", ""), "test_case");
    check_refused(run_scripted(kGood, "fixtures/good/scenes/gate.toml", ""), "test_case");
    check_refused(run_scripted("fixtures/budget", "fixtures/budget/problems/tests/types.toml", ""), "test_case");
    check_refused(run_scripted("fixtures/budget", "fixtures/budget/scenes/tests/resume.toml", ""), "test_case");
    check_refused(run_live(kGood, "never_made"), "no_key");
}

// Refused for its save, or for the place it was to be made in: by the start of a session, whatever model
// plays it, and, in a build with the Anthropic backend, by serve.
void check_save(const fs::path& save, const std::string& reason) {
    const CheckedExperience c = check_experience(kGood);
    ScriptedRoles models;
    PlayOptions opts;
    opts.save = save;
    opts.seed = 1;
    bool continued = false;
    bool refused = false;
    try {
        open_session(c.game, models.roles(), opts, continued);
    } catch (const SaveError& e) {
        refused = true;
        CHECK_EQ(std::string(reason_word(reason_of(e.why))), reason);
    }
    CHECK(refused);

    set_key("not-a-real-key");
    // Without the backend serve refuses for that, before it looks at the save.
    check_refused(run_live(kGood, save), AnthropicBackend::available() ? reason : "other");
    set_key("");
}

// The file `name` of a save made anew at `dir`, with `from` changed to `to`.
void change(const fs::path& dir, const char* name, const std::string& from, const std::string& to) {
    std::string text = file_text((dir / name).string());
    const std::size_t at = text.find(from);
    CHECK(at != std::string::npos);
    if (at == std::string::npos) return;
    text.replace(at, from.size(), to);
    std::ofstream(dir / name, std::ios::binary | std::ios::trunc) << text;
}

fs::path made(const std::string& name) {
    const fs::path dir = fresh_dir(CLI_TEST_TMP, name);
    const CheckedExperience c = check_experience(kGood);
    ScriptedRoles models;
    const Served served = run_saved(c.game, models, dir, "");
    CHECK_EQ(served.code, 0);
    return dir;
}

void the_saves() {
    const std::string hash = "\"content_hash\":\"";
    fs::path dir = made("changed");
    change(dir, "header.json", hash + check_experience(kGood).game.content_hash, hash + "0123456789abcdef");
    check_save(dir, "experience_changed");

    const std::string format = "\"format\":" + std::to_string(kSaveFormat);
    dir = made("older");
    change(dir, "header.json", format, "\"format\":" + std::to_string(kSaveFormat - 1));
    check_save(dir, "save_older");
    dir = made("newer");
    change(dir, "header.json", format, "\"format\":" + std::to_string(kSaveFormat + 1));
    check_save(dir, "save_newer");

    dir = made("damaged");
    change(dir, "snapshot.json", "{", "");
    check_save(dir, "save_unreadable");
    dir = fresh_dir(CLI_TEST_TMP, "not_a_save");
    fs::create_directories(dir);
    std::ofstream(dir / "header.json", std::ios::binary) << "This is not a save.\n";
    check_save(dir, "save_unreadable");

    dir = made("open");
    {
        const SaveLock lock = SaveLock::take(dir);
        check_save(dir, "save_open");
    }

    // A directory that holds something else, where no save can be made: nothing wrong with a save.
    dir = fresh_dir(CLI_TEST_TMP, "taken");
    fs::create_directories(dir);
    std::ofstream(dir / "notes.txt", std::ios::binary) << "mine\n";
    check_save(dir, "other");
}

// Once ready has been sent, no error has a reason: not one line refused, and not the session's failure.
void in_mid_session() {
    const Served served = run_scripted("fixtures/serve", "fixtures/serve/failing/tests/dice_run_out.toml",
                                       "not json\n" + file_text("input/serve_dice_run_out.jsonl"));
    CHECK_EQ(served.code, 1);
    const std::vector<json> all = sent(served, "error", "");
    CHECK_EQ(all.size(), std::size_t{2});
    if (all.size() != 2) return;
    CHECK_EQ(all[0], json({{"type", "error"}, {"kind", "bad_message"}, {"text", "the line is not a JSON object"}}));
    CHECK_EQ(all[1].at("kind"), json("failed"));
    CHECK(!all[1].contains("reason"));
}

}  // namespace

int main() {
    words();
    not_the_saves();
    the_saves();
    in_mid_session();
    CHECK(!fs::exists("never_made"));
    std::error_code ignored;
    fs::remove_all(CLI_TEST_TMP, ignored);
    return test_result();
}
