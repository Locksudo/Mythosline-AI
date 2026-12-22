// Whether the provider accepts the API key (BRIEF-S7-12, test 6; choice 11; design section 13, D-113). A
// stand-in answers in the provider's place, so nothing is sent anywhere and the key is made up. Each result,
// on one line, with the exit code that is 0 only for a key that is accepted; which models are asked about,
// each once; no key set, which asks nothing; and the key in none of what is written.
#include <string>
#include <vector>

#include "command.hpp"
#include "engine/anthropic_backend.hpp"
#include "roles.hpp"

namespace {

using namespace turns_test;

const std::string kKey = "made-up-key-for-this-test";

// What the stand-in was asked, and what it answers.
struct Provider {
    KeyCheck answer{KeyState::Accepted, ""};
    int asked = 0;
    std::string key;
    std::vector<std::string> models;

    AskAboutKey ask() {
        return [this](const AnthropicConfig& config, const std::vector<std::string>& about) {
            ++asked;
            key = config.api_key;
            models = about;
            return answer;
        };
    }
};

struct Checked {
    int code = 0;
    std::string out;
};

// run_check_key for the roles that `models`, each a value of --model, choose.
Checked check(Provider& provider, const std::vector<std::string>& models = {}) {
    RoleOptions given;
    given.model = models;
    ChosenRoles chosen;
    CHECK_EQ(choose_roles(given, chosen), "");
    StringOutput out;
    const int code = run_check_key(chosen, provider.ask(), out);
    CHECK(out.text.find(kKey) == std::string::npos);
    return Checked{code, out.text};
}

void each_result() {
    set_api_key(kKey);
    Provider provider;
    Checked c = check(provider);
    CHECK_EQ(c.code, 0);
    CHECK_EQ(c.out, "accepted\n");
    CHECK_EQ(provider.asked, 1);
    CHECK_EQ(provider.key, kKey);

    provider.answer = {KeyState::Refused, "the provider answered 401: invalid x-api-key"};
    c = check(provider);
    CHECK_EQ(c.code, 1);
    CHECK_EQ(c.out, "refused: the provider answered 401: invalid x-api-key\n");

    provider.answer = {KeyState::Unreachable, "timed out"};
    c = check(provider);
    CHECK_EQ(c.code, 1);
    CHECK_EQ(c.out, "unreachable: timed out\n");

    // One line, whatever the provider's words.
    provider.answer = {KeyState::Refused, "not\r\nallowed"};
    CHECK_EQ(check(provider).out, "refused: not  allowed\n");
}

void the_models_asked_about() {
    set_api_key(kKey);
    Provider provider;
    const std::string usual = default_roles().thinker.model;
    check(provider);
    check_lines(provider.models, {usual});
    check(provider, {"model-one"});
    check_lines(provider.models, {"model-one"});
    // Two roles with two models: each once, in the order of the roles.
    check(provider, {"model-one", "narrator=model-two"});
    check_lines(provider.models, {"model-one", "model-two"});
    check(provider, {"summary=model-three", "narrator=model-two"});
    check_lines(provider.models, {usual, "model-two", "model-three"});
}

// Nothing is asked without a key, and the program itself is run: it has nobody to ask.
void no_key() {
    set_api_key("");
    Provider provider;
    const Checked c = check(provider);
    CHECK_EQ(c.code, 1);
    CHECK_EQ(c.out, "refused: ANTHROPIC_API_KEY is not set\n");
    CHECK_EQ(provider.asked, 0);

    const Ran ran = mythosline({"check-key", "--model", "model-one", "--model", "narrator=model-two"});
    CHECK_EQ(ran.code, 1);
    CHECK_EQ(ran.out, "refused: ANTHROPIC_API_KEY is not set\n");
    CHECK_EQ(ran.err, "");
}

// The program with a key: only in a build that has no way to send it anywhere.
void with_no_backend() {
    if (AnthropicBackend::available()) return;
    set_api_key(kKey);
    const Ran ran = mythosline({"check-key"});
    set_api_key("");
    CHECK_EQ(ran.code, 1);
    CHECK_EQ(ran.out, "unreachable: this build has no Anthropic backend\n");
    CHECK_EQ(ran.err, "");
}

void mistakes_in_the_command_line() {
    set_api_key("");
    const std::string usage = "; usage: mythosline check-key [--model [<role>=]<name>]...\n";
    const auto check_mistake = [&](const std::vector<std::string>& args, const std::string& reason) {
        const Ran ran = mythosline(args);
        CHECK_EQ(ran.code, 2);
        CHECK_EQ(ran.out, "");
        CHECK_EQ(ran.err, "mythosline: " + reason + usage);
    };
    check_mistake({"check-key", "examples/v5_sample"}, "unexpected argument 'examples/v5_sample'");
    check_mistake({"check-key", "--effort", "low"}, "unknown option '--effort'");
    check_mistake({"check-key", "--model"}, "'--model' needs a value");
    // choose_roles' own words, as play gives them.
    CHECK_EQ(mythosline({"check-key", "--model", "a", "--model", "b"}).code, 2);
    CHECK_EQ(mythosline({"check-key", "--model", "host=a"}).code, 2);
}

}  // namespace

int main() {
    each_result();
    the_models_asked_about();
    no_key();
    with_no_backend();
    mistakes_in_the_command_line();
    return test_result();
}
