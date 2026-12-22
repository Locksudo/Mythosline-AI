// The layout (BRIEF-S6-06, test 5; design section 14, D-079): the first call of a turn sends the
// system text, built from the game alone and ending with the index; the window's messages, word for
// word and unchanged from the previous turn's call; and then the newest player message, with the
// part sent fresh each turn as its first block and the player's line as its second. Every later
// call in the turn sends that request with only the turn's replies and results added after it.
#include <cstddef>
#include <string>
#include <vector>

#include "look.hpp"

using namespace made_test;

namespace {

const std::string kHowToAct =
    "You run the game, and a narrator writes what the players read. Anything the rules decide, ask the engine for "
    "with a tool call; never invent dice or results. If a tool call is rejected, read the reason and try again or "
    "work around it. No player reads your own text. When the turn's other calls are done, call engine.narrate once, "
    "with the brief: the narrator sees the brief and nothing else, so give it everything the narration needs and "
    "nothing a player must not learn. The engine adds to the brief the result of each action that every player may "
    "see, and of no other: for a hidden one, write only what the players' characters would notice. Never write into "
    "the brief words, choices or feelings for a player's character beyond what their own player's line gives, nor a "
    "secret that the players' characters do not know. Write no rules brackets, asides or status block. Each turn begins with the cards of the current scene, of everyone and everything it names, and of "
    "every player character, written by the engine from the game's state, so they are exact: where the story so far "
    "disagrees with a card, the card is right. Everything else is one line of the index, or of the entities made "
    "since the session began: call engine.look with an entity's ID, or with words, to read its card. A look-up that "
    "finds nothing means only that nothing was found under those words, not that the thing does not exist. When a "
    "player corrects a turn, the engine tells you at the start of the next turn: put it right in the story and with "
    "ordinary calls; the dice already rolled stand.\n";

// The system text of BRIEF-S6-06's choice 4 for the fixture: the experience's storyteller text; how
// to act; the players, with the secrets line and the whisper line; the index of Game::entities.
std::string system_of(const Game& game) {
    return game.storyteller +
           "\n\n"
           "## How to act\n" +
           kHowToAct +
           "\n"
           "## The players\n"
           "2 players play, one character each: character.wren and character.ash. Each player's line begins with "
           "the ID of the character who speaks it, such as \"character.wren: I wait.\" Everything you narrate is "
           "heard by every player.\n"
           "A value marked \"(seen by ...)\" is a secret from every player the mark does not name: never reveal it "
           "in narration to a player who may not see it.\n"
           "To tell one player something privately, call engine.whisper: only that player hears it.\n"
           "\n"
           "## The index\n"
           "- attribute.charisma\n"
           "- attribute.resolve\n"
           "- attribute.wits\n"
           "- character.ash\n"
           "- character.marcus\n"
           "- character.wren\n"
           "- chronicle.main\n"
           "- fact.marcus_debt\n"
           "- fact.prince\n"
           "- scene.court\n"
           "- scene.elysium_gate\n"
           "- skill.awareness\n"
           "- skill.intimidation\n"
           "- skill.persuasion\n";
}

std::string text_of(const Message& m, std::size_t block) {
    if (block >= m.blocks.size()) return "";
    const auto* t = std::get_if<TextBlock>(&m.blocks[block]);
    return t != nullptr ? t->text : "";
}

// The request's messages, from `from` up to, not including, `to`, as render() writes them.
std::string rendered(const Request& r, std::size_t from, std::size_t to) {
    std::string out;
    for (std::size_t i = from; i < to && i < r.messages.size(); ++i) out += "--\n" + render(r.messages[i]);
    return out;
}

void the_layout() {
    const Game game = made_game();
    ScriptedBackend model;
    ScriptedBackend narrator;
    Session session(game, roles(model, narrator), Dice::seeded(kSeed));

    // Turn 1: a call and its answer; turn 2: a look-up and a whisper, then a second reply; turn 3: no
    // call; turn 4: a call to an action that moves the scene.
    model.push(ask({call("c1", "engine.set_value", set_args("character.marcus", "attitude", "1"))}, "Marcus nods."));
    model.push(narrate("He steps aside a little."));
    narrator.push(say("Marcus nods.\n\nHe steps aside a little."));  // the turn's narration as it was
    model.push(ask({call("c2", "engine.look", look_id("fact.prince")),
                    call("c3", "engine.whisper", R"({"player":"character.ash","text":"He is lying."})")}));
    push_narration(model, narrator, "Ash sees through him.");
    push_narration(model, narrator, "The door opens.");
    model.push(ask({call("c4", "action.move", R"({"to":"scene.court"})")}));
    push_narration(model, narrator, "You are inside.");
    const std::vector<std::pair<std::string, std::string>> lines = {
        {kWren, "I show him the seal."}, {kAsh, "I watch his hands."}, {kWren, "We wait."}, {kAsh, "We go in."}};
    std::vector<std::size_t> first;  // the index of each turn's first call
    std::vector<std::size_t> end;    // one past each turn's last call
    for (const auto& [player, line] : lines) {
        first.push_back(model.requests().size());
        session.play_turn(player, line);
        end.push_back(model.requests().size());
    }
    const std::vector<Request>& sent = model.requests();
    CHECK_EQ(sent.size(), std::size_t{7});
    if (sent.size() != 7) return;

    const std::string system = system_of(game);
    for (std::size_t t = 0; t < lines.size(); ++t) {
        const Request& r = sent[first[t]];
        // The system text, the same bytes every call.
        CHECK_TEXT(r.system, system);
        // The window: each earlier turn's line, with its player's ID, and its narration, word for word.
        CHECK_EQ(r.messages.size(), 2 * t + 1);
        if (r.messages.size() != 2 * t + 1) continue;
        for (std::size_t i = 0; i < t; ++i) {
            CHECK(r.messages[2 * i].role == Role::User);
            CHECK_EQ(r.messages[2 * i].blocks.size(), std::size_t{1});
            CHECK_EQ(text_of(r.messages[2 * i], 0), lines[i].first + ": " + lines[i].second);
            CHECK(r.messages[2 * i + 1].role == Role::Assistant);
            CHECK_EQ(r.messages[2 * i + 1].blocks.size(), std::size_t{1});
        }
        // Unchanged from the previous turn's first call: that call's window is the start of this one's.
        if (t > 0) {
            CHECK_EQ(rendered(r, 0, 2 * (t - 1)), rendered(sent[first[t - 1]], 0, 2 * (t - 1)));
        }
        // The newest player message: the fresh part, then the line.
        const Message& newest = r.messages.back();
        CHECK(newest.role == Role::User);
        CHECK_EQ(newest.blocks.size(), std::size_t{2});
        CHECK_STARTS(text_of(newest, 0), "## Current scene: ");
        CHECK_EQ(text_of(newest, 0), fresh_of(r));
        CHECK_EQ(text_of(newest, 1), lines[t].first + ": " + lines[t].second);
        CHECK_EQ(fresh_at(r), 2 * t);

        // Every later call of the turn: that request, with only the turn's replies and results after it.
        for (std::size_t c = first[t] + 1; c < end[t]; ++c) {
            const Request& later = sent[c];
            CHECK_EQ(later.system, r.system);
            CHECK_EQ(later.tools.size(), r.tools.size());
            CHECK_EQ(later.max_tokens, r.max_tokens);
            CHECK(later.messages.size() > r.messages.size());
            CHECK_EQ(rendered(later, 0, r.messages.size()), rendered(r, 0, r.messages.size()));
            for (std::size_t i = r.messages.size(); i < later.messages.size(); ++i) {
                const bool reply = (i - r.messages.size()) % 2 == 0;
                CHECK(later.messages[i].role == (reply ? Role::Assistant : Role::User));
                if (!reply) CHECK_EQ(results_in(later.messages[i]).size(), later.messages[i].blocks.size());
            }
        }
    }

    // The narrations kept in the window, the whisper listed in the fresh part after it, and the scene
    // the move took the next turn to.
    CHECK_EQ(text_of(sent[first[3]].messages[1], 0), std::string("Marcus nods.\n\nHe steps aside a little."));
    CHECK_EQ(text_of(sent[first[3]].messages[3], 0), std::string("Ash sees through him."));
    CHECK(ends_with(fresh_of(sent[first[3]]), "\n## Whispers in the turns below\nTo character.ash: He is lying.\n"));
    CHECK_STARTS(fresh_of(sent[first[3]]), "## Current scene: scene.elysium_gate\n");
    push_narration(model, narrator, "The Prince is not here.");
    session.play_turn(kWren, "I look for him.");
    CHECK_STARTS(fresh_of(model.requests().back()), "## Current scene: scene.court\n");
    CHECK_EQ(fresh_at(model.requests().back()), std::size_t{8});
}

}  // namespace

int main() {
    run("the_layout", the_layout);
    return test_result();
}
