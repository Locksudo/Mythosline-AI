// The Anthropic stream reader, with no network. Every stream here is written from the provider's
// event format as BRIEF-S3-03 quotes it (message_start; for each block content_block_start, its
// content_block_delta events and content_block_stop; message_delta; message_stop; ping anywhere),
// beside the whole reply it stands for, and the reader's Response is compared with what
// anthropic_parse_response returns for that whole reply.
#include <cstddef>
#include <cstdint>
#include <exception>
#include <iostream>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include <json.hpp>

#include "check.hpp"
#include "engine/anthropic_backend.hpp"

using namespace engine;
using Json = nlohmann::ordered_json;

namespace {

// ---- Writing streams and replies ----

const std::string e_acute = "\xC3\xA9";        // U+00E9 in UTF-8
const std::string bat = "\xF0\x9F\xA6\x87";    // U+1F987 in UTF-8

std::string message_start(const std::string& usage) {
    return R"({"type":"message_start","message":{"id":"msg_01","type":"message","role":"assistant",)"
           R"("model":"claude-opus-5-5","content":[],"stop_reason":null,"stop_sequence":null,"usage":)" +
           usage + "}}";
}

std::string block_start(int index, const std::string& block) {
    return R"({"type":"content_block_start","index":)" + std::to_string(index) + R"(,"content_block":)" +
           block + "}";
}

std::string block_delta(int index, const std::string& delta) {
    return R"({"type":"content_block_delta","index":)" + std::to_string(index) + R"(,"delta":)" + delta + "}";
}

// `text` and `json` are the insides of a JSON string, escapes and all.
std::string text_delta(int index, const std::string& text) {
    return block_delta(index, R"({"type":"text_delta","text":")" + text + R"("})");
}

std::string json_delta(int index, const std::string& json) {
    return block_delta(index, R"({"type":"input_json_delta","partial_json":")" + json + R"("})");
}

std::string block_stop(int index) {
    return R"({"type":"content_block_stop","index":)" + std::to_string(index) + "}";
}

std::string message_delta(const std::string& stop, const std::string& usage) {
    return R"({"type":"message_delta","delta":{"stop_reason":")" + stop + R"(","stop_sequence":null},"usage":)" +
           usage + "}";
}

const std::string message_stop = R"({"type":"message_stop"})";

// A whole reply: `content` is the inside of its content array.
std::string whole_reply(const std::string& content, const std::string& stop, const std::string& usage) {
    return R"({"id":"msg_01","type":"message","role":"assistant","model":"claude-opus-5-5","content":[)" + content +
           R"(],"stop_reason":")" + stop + R"(","stop_sequence":null,"usage":)" + usage + "}";
}

// One server-sent event, as Anthropic writes it.
std::string sse(const std::string& name, const std::string& data) {
    return "event: " + name + "\ndata: " + data + "\n\n";
}

// The body of a stream of events, each JSON text on one line: "event: <type>\ndata: <json>\n\n".
std::string body_of(const std::vector<std::string>& events) {
    std::string body;
    for (const std::string& e : events) {
        const Json j = Json::parse(e, nullptr, false);
        const auto type = j.is_object() ? j.find("type") : j.end();
        if (!j.is_object() || type == j.end() || !type->is_string() || e.find('\n') != std::string::npos) {
            engine_test::fail("a test event is JSON on one line, with a type", __FILE__, __LINE__);
            std::cerr << "    event: " << e << '\n';
            continue;
        }
        body += sse(type->get<std::string>(), e);
    }
    return body;
}

// ---- Running the reader ----

struct Run {
    Response response;
    std::vector<std::string> pieces;  // what the text function was passed, in order
    std::string error;                // the ModelError's message, or "" when nothing was thrown
    std::string where;                // "feed" or "finish" when something was thrown
};

// Feeds `body` to a fresh reader in parts cut at `cuts` (ascending offsets), then finishes it.
Run run_parts(const std::string& body, const std::vector<std::size_t>& cuts, AnthropicUsage* usage = nullptr,
              bool with_text = true) {
    Run r;
    TextFunction on_text;
    if (with_text) on_text = [&r](std::string_view piece) { r.pieces.emplace_back(piece); };
    AnthropicStreamReader reader(on_text, usage);
    const std::string_view all(body);
    std::size_t at = 0;
    try {
        r.where = "feed";
        for (std::size_t cut : cuts) {
            reader.feed(all.substr(at, cut - at));
            at = cut;
        }
        reader.feed(all.substr(at));
        r.where = "finish";
        r.response = reader.finish();
        r.where.clear();
    } catch (const ModelError& e) {
        r.error = e.what();
    }
    return r;
}

Run run_whole(const std::string& body, AnthropicUsage* usage = nullptr, bool with_text = true) {
    return run_parts(body, {}, usage, with_text);
}

std::vector<std::size_t> every_byte(const std::string& body) {
    std::vector<std::size_t> cuts;
    for (std::size_t i = 1; i < body.size(); ++i) cuts.push_back(i);
    return cuts;
}

Response parsed(const std::string& whole, AnthropicUsage* usage = nullptr) {
    try {
        return anthropic_parse_response(whole, usage);
    } catch (const std::exception& e) {
        engine_test::fail("the whole reply parses", __FILE__, __LINE__);
        std::cerr << "    error: " << e.what() << '\n';
        return Response{};
    }
}

// ---- Comparing ----

std::string describe(const Block& b) {
    if (const auto* t = std::get_if<TextBlock>(&b)) return "TextBlock{" + t->text + "}";
    if (const auto* c = std::get_if<ToolCall>(&b)) return "ToolCall{" + c->id + ", " + c->name + ", " + c->args_json + "}";
    if (const auto* r = std::get_if<ToolResult>(&b))
        return "ToolResult{" + r->call_id + ", " + r->content + (r->is_error ? ", error}" : "}");
    const auto& o = std::get<OpaqueBlock>(b);
    return "OpaqueBlock{" + o.provider + ", " + o.data + "}";
}

bool same_block(const Block& a, const Block& b) {
    if (a.index() != b.index()) return false;
    if (const auto* t = std::get_if<TextBlock>(&a)) return t->text == std::get<TextBlock>(b).text;
    if (const auto* c = std::get_if<ToolCall>(&a)) {
        const auto& d = std::get<ToolCall>(b);
        return c->id == d.id && c->name == d.name && c->args_json == d.args_json;
    }
    if (const auto* r = std::get_if<ToolResult>(&a)) {
        const auto& s = std::get<ToolResult>(b);
        return r->call_id == s.call_id && r->content == s.content && r->is_error == s.is_error;
    }
    const auto& o = std::get<OpaqueBlock>(a);
    const auto& p = std::get<OpaqueBlock>(b);
    return o.provider == p.provider && o.data == p.data;
}

// Response has no ==: compares field by field, and reports each difference under `label`.
bool same_response(const Response& a, const Response& b, const std::string& label) {
    std::vector<std::string> differences;
    if (a.content.size() != b.content.size())
        differences.push_back("blocks: " + std::to_string(a.content.size()) + " and " + std::to_string(b.content.size()));
    for (std::size_t i = 0; i < a.content.size() && i < b.content.size(); ++i) {
        if (!same_block(a.content[i], b.content[i]))
            differences.push_back("block " + std::to_string(i) + ": " + describe(a.content[i]) + " and " +
                                  describe(b.content[i]));
    }
    if (a.stop != b.stop)
        differences.push_back("stop: " + std::to_string(static_cast<int>(a.stop)) + " and " +
                              std::to_string(static_cast<int>(b.stop)));
    if (a.input_tokens != b.input_tokens)
        differences.push_back("input_tokens: " + std::to_string(a.input_tokens) + " and " + std::to_string(b.input_tokens));
    if (a.output_tokens != b.output_tokens)
        differences.push_back("output_tokens: " + std::to_string(a.output_tokens) + " and " +
                              std::to_string(b.output_tokens));
    if (differences.empty()) return true;
    std::cerr << "    " << label << ":\n";
    for (const std::string& d : differences) std::cerr << "      " << d << '\n';
    return false;
}

bool same_usage(const AnthropicUsage& a, const AnthropicUsage& b) {
    return a.calls == b.calls && a.input_tokens == b.input_tokens && a.cache_write_tokens == b.cache_write_tokens &&
           a.cache_read_tokens == b.cache_read_tokens && a.output_tokens == b.output_tokens;
}

void check_no_usage(const AnthropicUsage& u) {
    CHECK_EQ(u.calls, 0);
    CHECK_EQ(u.input_tokens, std::int64_t{0});
    CHECK_EQ(u.cache_write_tokens, std::int64_t{0});
    CHECK_EQ(u.cache_read_tokens, std::int64_t{0});
    CHECK_EQ(u.output_tokens, std::int64_t{0});
}

std::string joined(const std::vector<std::string>& pieces) {
    std::string out;
    for (const std::string& p : pieces) out += p;
    return out;
}

// The reply's text blocks joined with nothing between them.
std::string text_of(const Response& r) {
    std::string out;
    for (const Block& b : r.content)
        if (const auto* t = std::get_if<TextBlock>(&b)) out += t->text;
    return out;
}

// ---- The replies of item 1 ----

struct Case {
    std::string name;
    std::vector<std::string> events;  // the stream
    std::string whole;                // the same reply sent whole
};

const char* const thinking_whole =
    R"({"type":"thinking","thinking":"","signature":"EqQBCkYIBRgCKkB0aGlzIGlzIGEgc2lnbmF0dXJl"})";
const char* const redacted_whole =
    R"({"type":"redacted_thinking","data":"EmwKAhgBEgy3va3pzix/LafPsn4aDFIT2Xlxh0L5L8rLVyIwxtE3rAFBa8cr3qpP"})";

Case text_case() {
    const std::string start_usage =
        R"({"input_tokens":25,"cache_creation_input_tokens":0,"cache_read_input_tokens":0,"output_tokens":1})";
    const std::string usage =
        R"({"input_tokens":25,"cache_creation_input_tokens":0,"cache_read_input_tokens":0,"output_tokens":21})";
    return {"text in pieces",
            {message_start(start_usage), block_start(0, R"({"type":"text","text":""})"),
             text_delta(0, "The caf" + e_acute + " is shut " + bat + R"(.\n)"),
             text_delta(0, R"(\"Not tonight,\" says the café's owner.)"),
             text_delta(0, R"( 🦇)"),
             text_delta(0, R"( Caf\u00e9 \ud83e\udd87.)"),  // the same two characters as \u escapes
             block_stop(0), message_delta("end_turn", R"({"output_tokens":21})"), message_stop},
            whole_reply(R"({"type":"text","text":"The caf)" + e_acute + " is shut " + bat +
                            R"(.\n\"Not tonight,\" says the café's owner. 🦇 Café 🦇."})",
                        "end_turn", usage)};
}

Case tool_case() {
    const std::string usage =
        R"({"input_tokens":95,"cache_creation_input_tokens":0,"cache_read_input_tokens":2000,"output_tokens":87})";
    return {"text, then a tool call in four pieces",
            {message_start(R"({"input_tokens":95,"cache_creation_input_tokens":0,"cache_read_input_tokens":2000,)"
                           R"("output_tokens":2})"),
             block_start(0, R"({"type":"text","text":""})"), text_delta(0, "The guard "),
             text_delta(0, "squints at you."), block_stop(0),
             block_start(1, R"({"type":"tool_use","id":"toolu_01A09q90qw90lq917835lq9","name":"action-check",)"
                            R"("input":{}})"),
             // The keys out of byte order, as the provider may send them: they stay in that order.
             json_delta(1, R"({\"diffic)"),                  // split inside a key
             json_delta(1, R"(ulty\":1)"),                   // and inside a number
             json_delta(1, R"(2,\"character\":\"charac)"),  // and inside a string
             json_delta(1, R"(ter.marcus\"})"), block_stop(1), message_delta("tool_use", R"({"output_tokens":87})"),
             message_stop},
            whole_reply(R"({"type":"text","text":"The guard squints at you."},)"
                        R"({"type":"tool_use","id":"toolu_01A09q90qw90lq917835lq9","name":"action-check",)"
                        R"("input":{"difficulty":12,"character":"character.marcus"}})",
                        "tool_use", usage)};
}

Case thinking_case() {
    const std::string usage =
        R"({"input_tokens":30,"cache_creation_input_tokens":1800,"cache_read_input_tokens":0,"output_tokens":140})";
    return {"thinking, text, then a tool call",
            {message_start(R"({"input_tokens":30,"cache_creation_input_tokens":1800,"cache_read_input_tokens":0,)"
                           R"("output_tokens":3})"),
             block_start(0, R"({"type":"thinking","thinking":"","signature":""})"),
             block_delta(0, R"({"type":"thinking_delta","thinking":""})"),
             block_delta(0, R"({"type":"signature_delta","signature":"EqQBCkYIBRgCKkB0aGlzIGlzIGEgc2lnbmF0dXJl"})"),
             block_stop(0), block_start(1, R"({"type":"text","text":""})"), text_delta(1, "You hear footsteps."),
             block_stop(1),
             block_start(2, R"({"type":"tool_use","id":"toolu_02","name":"engine-set_value","input":{}})"),
             json_delta(2, R"({\"entity\":\"character.guard\",)"), json_delta(2, R"(\"name\":\"alert\",\"value\":\"true\"})"),
             block_stop(2), message_delta("tool_use", R"({"output_tokens":140})"), message_stop},
            whole_reply(std::string(thinking_whole) + R"(,{"type":"text","text":"You hear footsteps."},)"
                                                      R"({"type":"tool_use","id":"toolu_02","name":"engine-set_value",)"
                                                      R"("input":{"entity":"character.guard","name":"alert","value":"true"}})",
                        "tool_use", usage)};
}

// Not in the brief's list: the rules for appending to a member. The thinking start has no
// signature, so it is added at the end; the text start's text is not a string, so it is replaced.
const char* const rebuilt_thinking_whole =
    R"({"type":"thinking","thinking":"The guard is nervous.","signature":"EqQBCkYIBRgCKkB0"})";

Case rebuilt_thinking_case() {
    const std::string usage = R"({"input_tokens":30,"output_tokens":60})";
    return {"reasoning and text rebuilt from pieces",
            {message_start(R"({"input_tokens":30,"output_tokens":1})"),
             block_start(0, R"({"type":"thinking","thinking":""})"),
             block_delta(0, R"({"type":"thinking_delta","thinking":"The guard "})"),
             block_delta(0, R"({"type":"thinking_delta","thinking":"is nervous."})"),
             block_delta(0, R"({"type":"signature_delta","signature":"EqQBCkYI"})"),
             block_delta(0, R"({"type":"signature_delta","signature":"BRgCKkB0"})"), block_stop(0),
             block_start(1, R"({"type":"text","text":null})"), text_delta(1, "He lets "), text_delta(1, "you pass."),
             block_stop(1), message_delta("end_turn", R"({"output_tokens":60})"), message_stop},
            whole_reply(std::string(rebuilt_thinking_whole) + R"(,{"type":"text","text":"He lets you pass."})",
                        "end_turn", usage)};
}

Case redacted_case() {
    const std::string usage = R"({"input_tokens":40,"output_tokens":12})";
    return {"redacted thinking, whole",
            {message_start(R"({"input_tokens":40,"output_tokens":1})"), block_start(0, redacted_whole), block_stop(0),
             block_start(1, R"({"type":"text","text":""})"), text_delta(1, "The door is locked."), block_stop(1),
             message_delta("end_turn", R"({"output_tokens":12})"), message_stop},
            whole_reply(std::string(redacted_whole) + R"(,{"type":"text","text":"The door is locked."})", "end_turn",
                        usage)};
}

Case tool_without_deltas_case() {
    const std::string usage = R"({"input_tokens":50,"output_tokens":20})";
    return {"a tool call with no deltas",
            {message_start(R"({"input_tokens":50,"output_tokens":1})"),
             block_start(0, R"({"type":"tool_use","id":"toolu_03","name":"action-check","input":{"difficulty":2}})"),
             block_stop(0), message_delta("tool_use", R"({"output_tokens":20})"), message_stop},
            whole_reply(R"({"type":"tool_use","id":"toolu_03","name":"action-check","input":{"difficulty":2}})",
                        "tool_use", usage)};
}

// Not in the brief's list: argument pieces that join to nothing leave the start's input, as no pieces do.
Case tool_with_empty_piece_case() {
    const std::string usage = R"({"input_tokens":50,"output_tokens":20})";
    return {"a tool call whose only piece is empty",
            {message_start(R"({"input_tokens":50,"output_tokens":1})"),
             block_start(0, R"({"type":"tool_use","id":"toolu_04","name":"action-rest","input":{}})"),
             json_delta(0, ""), block_stop(0), message_delta("tool_use", R"({"output_tokens":20})"), message_stop},
            whole_reply(R"({"type":"tool_use","id":"toolu_04","name":"action-rest","input":{}})", "tool_use", usage)};
}

Case started_text_case() {
    const std::string usage = R"({"input_tokens":9,"output_tokens":4})";
    return {"text whose start carries text",
            {message_start(R"({"input_tokens":9,"output_tokens":1})"), block_start(0, R"({"type":"text","text":"Night "})"),
             text_delta(0, "falls"), text_delta(0, ""), text_delta(0, "."), block_stop(0),
             message_delta("end_turn", R"({"output_tokens":4})"), message_stop},
            whole_reply(R"({"type":"text","text":"Night falls."})", "end_turn", usage)};
}

// Events are matched to blocks by index, and the blocks come out in order of index, whatever order
// they closed in.
Case interleaved_case() {
    const std::string usage = R"({"input_tokens":9,"output_tokens":30})";
    return {"two blocks interleaved",
            {message_start(R"({"input_tokens":9,"output_tokens":1})"), block_start(0, R"({"type":"text","text":""})"),
             block_start(1, R"({"type":"tool_use","id":"toolu_06","name":"action-check","input":{}})"),
             json_delta(1, R"({\"difficulty\":)"), text_delta(0, "Roll "), json_delta(1, "4}"), text_delta(0, "for it."),
             block_stop(1), block_stop(0), message_delta("tool_use", R"({"output_tokens":30})"), message_stop},
            whole_reply(R"({"type":"text","text":"Roll for it."},)"
                        R"({"type":"tool_use","id":"toolu_06","name":"action-check","input":{"difficulty":4}})",
                        "tool_use", usage)};
}

Case stop_case(const std::string& stop) {
    const std::string usage = R"({"input_tokens":12,"output_tokens":3})";
    return {"stop reason " + stop,
            {message_start(R"({"input_tokens":12,"output_tokens":1})"), block_start(0, R"({"type":"text","text":""})"),
             text_delta(0, "Night "), text_delta(0, "falls."), block_stop(0),
             message_delta(stop, R"({"output_tokens":3})"), message_stop},
            whole_reply(R"({"type":"text","text":"Night falls."})", stop, usage)};
}

std::vector<Case> all_cases() {
    std::vector<Case> cases = {text_case(),     tool_case(),
                               thinking_case(), rebuilt_thinking_case(), redacted_case(),
                               tool_without_deltas_case(), tool_with_empty_piece_case(),
                               started_text_case(), interleaved_case()};
    for (const char* stop :
         {"end_turn", "stop_sequence", "tool_use", "max_tokens", "model_context_window_exceeded", "pause_turn", "refusal"})
        cases.push_back(stop_case(stop));
    return cases;
}

bool no_empty_piece(const std::vector<std::string>& pieces) {
    for (const std::string& p : pieces)
        if (p.empty()) return false;
    return true;
}

// 1. Each stream gives what its whole reply gives, tally included; its pieces join to its text.
void test_equivalence() {
    for (const Case& c : all_cases()) {
        AnthropicUsage stream_tally;
        AnthropicUsage whole_tally;
        const Run run = run_whole(body_of(c.events), &stream_tally);
        const Response whole = parsed(c.whole, &whole_tally);
        if (!run.error.empty()) std::cerr << "    " << c.name << ": " << run.error << '\n';
        CHECK_EQ(run.error, std::string());
        CHECK(same_response(run.response, whole, c.name));
        CHECK_EQ(joined(run.pieces), text_of(whole));
        CHECK(no_empty_piece(run.pieces));
        CHECK(same_usage(stream_tally, whole_tally));
        CHECK_EQ(stream_tally.calls, 1);
    }

    // What the whole replies hold, so the comparisons above are not of two empty things.
    const Run text = run_whole(body_of(text_case().events));
    CHECK_EQ(text.pieces.size(), std::size_t{4});
    CHECK_EQ(joined(text.pieces), "The caf" + e_acute + " is shut " + bat + ".\n\"Not tonight,\" says the caf" +
                                      e_acute + "'s owner. " + bat + " Caf" + e_acute + " " + bat + ".");

    const Run tool = run_whole(body_of(tool_case().events));
    CHECK(tool.response.stop == StopReason::ToolUse);
    CHECK_EQ(tool.response.input_tokens, 2095);
    CHECK_EQ(tool.response.output_tokens, 87);
    CHECK_EQ(tool.pieces, (std::vector<std::string>{"The guard ", "squints at you."}));
    CHECK_EQ(tool.response.content.size(), std::size_t{2});
    if (tool.response.content.size() == 2) {
        const auto* call = std::get_if<ToolCall>(&tool.response.content[1]);
        CHECK(call != nullptr);
        if (call) {
            CHECK_EQ(call->id, std::string("toolu_01A09q90qw90lq917835lq9"));
            CHECK_EQ(call->name, std::string("action.check"));
            CHECK_EQ(call->args_json, std::string(R"({"difficulty":12,"character":"character.marcus"})"));
        }
    }

    const Run thinking = run_whole(body_of(thinking_case().events));
    CHECK_EQ(thinking.response.content.size(), std::size_t{3});
    if (!thinking.response.content.empty()) {
        const auto* opaque = std::get_if<OpaqueBlock>(&thinking.response.content[0]);
        CHECK(opaque != nullptr);
        if (opaque) {
            CHECK_EQ(opaque->provider, std::string("anthropic"));
            CHECK_EQ(opaque->data, std::string(thinking_whole));  // byte for byte the whole reply's
        }
    }
    CHECK_EQ(thinking.pieces, std::vector<std::string>{"You hear footsteps."});  // never the reasoning

    const Run rebuilt = run_whole(body_of(rebuilt_thinking_case().events));
    CHECK_EQ(rebuilt.response.content.size(), std::size_t{2});
    if (!rebuilt.response.content.empty()) {
        const auto* opaque = std::get_if<OpaqueBlock>(&rebuilt.response.content[0]);
        CHECK(opaque != nullptr);
        if (opaque) CHECK_EQ(opaque->data, std::string(rebuilt_thinking_whole));
    }
    CHECK_EQ(rebuilt.pieces, (std::vector<std::string>{"He lets ", "you pass."}));

    const Run redacted = run_whole(body_of(redacted_case().events));
    if (!redacted.response.content.empty()) {
        const auto* opaque = std::get_if<OpaqueBlock>(&redacted.response.content[0]);
        CHECK(opaque != nullptr);
        if (opaque) CHECK_EQ(opaque->data, std::string(redacted_whole));
    }

    const Run kept = run_whole(body_of(tool_without_deltas_case().events));
    if (!kept.response.content.empty()) {
        const auto* call = std::get_if<ToolCall>(&kept.response.content[0]);
        CHECK(call != nullptr);
        if (call) CHECK_EQ(call->args_json, std::string(R"({"difficulty":2})"));
    }

    const Run started = run_whole(body_of(started_text_case().events));
    CHECK_EQ(started.pieces, (std::vector<std::string>{"Night ", "falls", "."}));

    // A refused reply's text is passed all the same; the session decides what to do with it.
    const Run refused = run_whole(body_of(stop_case("refusal").events));
    CHECK(refused.response.stop == StopReason::Refused);
    CHECK_EQ(refused.pieces, (std::vector<std::string>{"Night ", "falls."}));
    CHECK(run_whole(body_of(stop_case("pause_turn").events)).response.stop == StopReason::Paused);
    CHECK(run_whole(body_of(stop_case("max_tokens").events)).response.stop == StopReason::MaxTokens);
}

// Whether `run` is `reference` again: no error, the same Response and the same pieces.
bool same_run(const Run& run, const Run& reference, const std::string& label) {
    bool same = same_response(run.response, reference.response, label);
    if (run.error != reference.error || run.pieces != reference.pieces) {
        std::cerr << "    " << label << ": error '" << run.error << "', " << run.pieces.size() << " pieces\n";
        same = false;
    }
    return same;
}

// 2. Fed whole, a byte at a time, and in two parts split at every byte: the same each time.
void test_splitting() {
    for (const Case& c : all_cases()) {
        const std::string body = body_of(c.events);
        const Run reference = run_whole(body);
        CHECK_EQ(reference.error, std::string());
        CHECK(same_run(run_parts(body, every_byte(body)), reference, c.name + ", a byte at a time"));
        int differing = 0;
        for (std::size_t split = 1; split < body.size(); ++split) {
            if (!same_run(run_parts(body, {split}), reference, c.name + ", split at " + std::to_string(split)))
                ++differing;
        }
        CHECK_EQ(differing, 0);
    }
}

// 3. The figures: input and cache from message_start, replaced by any later figure, never added up.
void test_figures() {
    const auto text_reply = [](const std::string& start_usage, const std::vector<std::string>& deltas) {
        std::vector<std::string> events = {message_start(start_usage), block_start(0, R"({"type":"text","text":""})"),
                                           text_delta(0, "Night falls."), block_stop(0)};
        events.insert(events.end(), deltas.begin(), deltas.end());
        events.push_back(message_stop);
        return body_of(events);
    };

    const std::string first = text_reply(
        R"({"input_tokens":12,"cache_creation_input_tokens":3400,"cache_read_input_tokens":null,"output_tokens":1})",
        {message_delta("end_turn", R"({"output_tokens":57})")});
    AnthropicUsage tally;
    const Run one = run_whole(first, &tally);
    CHECK_EQ(one.error, std::string());
    CHECK_EQ(one.response.input_tokens, 3412);
    CHECK_EQ(one.response.output_tokens, 57);
    CHECK_EQ(tally.calls, 1);
    CHECK_EQ(tally.input_tokens, std::int64_t{12});
    CHECK_EQ(tally.cache_write_tokens, std::int64_t{3400});
    CHECK_EQ(tally.cache_read_tokens, std::int64_t{0});
    CHECK_EQ(tally.output_tokens, std::int64_t{57});

    // Two message_delta events: the second's figure is the reply's whole output, not an addition.
    const Run twice = run_whole(text_reply(R"({"input_tokens":12,"output_tokens":1})",
                                           {R"({"type":"message_delta","delta":{"stop_reason":null},"usage":{"output_tokens":30}})",
                                            message_delta("end_turn", R"({"output_tokens":57})")}));
    CHECK_EQ(twice.error, std::string());
    CHECK_EQ(twice.response.output_tokens, 57);
    CHECK_EQ(twice.response.input_tokens, 12);

    // A message_delta carrying input figures: a figure present replaces the one held; null leaves it.
    const std::string replaced = text_reply(
        R"({"input_tokens":12,"cache_creation_input_tokens":3400,"cache_read_input_tokens":100,"output_tokens":1})",
        {message_delta("end_turn",
                       R"({"input_tokens":20,"cache_read_input_tokens":null,"cache_creation_input_tokens":"9",)"
                       R"("output_tokens":57})")});
    AnthropicUsage replaced_tally;
    const Run three = run_whole(replaced, &replaced_tally);
    CHECK_EQ(three.error, std::string());
    CHECK_EQ(three.response.input_tokens, 3520);  // 20 + 3400 + 100
    CHECK_EQ(replaced_tally.input_tokens, std::int64_t{20});
    CHECK_EQ(replaced_tally.cache_write_tokens, std::int64_t{3400});  // not an integer: left as it was
    CHECK_EQ(replaced_tally.cache_read_tokens, std::int64_t{100});
    CHECK_EQ(replaced_tally.output_tokens, std::int64_t{57});

    // Cache figures a message_delta carries replace message_start's, each in its own place.
    const std::string recached = text_reply(
        R"({"input_tokens":12,"cache_creation_input_tokens":3400,"cache_read_input_tokens":100,"output_tokens":1})",
        {message_delta("end_turn",
                       R"({"cache_creation_input_tokens":7,"cache_read_input_tokens":2500,"output_tokens":57})")});
    AnthropicUsage recached_tally;
    const Run four = run_whole(recached, &recached_tally);
    CHECK_EQ(four.error, std::string());
    CHECK_EQ(four.response.input_tokens, 2519);  // 12 + 7 + 2500
    CHECK_EQ(recached_tally.input_tokens, std::int64_t{12});
    CHECK_EQ(recached_tally.cache_write_tokens, std::int64_t{7});
    CHECK_EQ(recached_tally.cache_read_tokens, std::int64_t{2500});
    CHECK_EQ(recached_tally.output_tokens, std::int64_t{57});

    // message_delta's stop reason: a later null leaves the one held; a later string replaces it.
    const Run kept_stop = run_whole(text_reply(
        R"({"input_tokens":12,"output_tokens":1})",
        {message_delta("end_turn", R"({"output_tokens":5})"),
         R"({"type":"message_delta","delta":{"stop_reason":null},"usage":{"output_tokens":6}})"}));
    CHECK_EQ(kept_stop.error, std::string());
    CHECK(kept_stop.response.stop == StopReason::Finished);
    CHECK_EQ(kept_stop.response.output_tokens, 6);
    const Run later_stop =
        run_whole(text_reply(R"({"input_tokens":12,"output_tokens":1})",
                             {message_delta("max_tokens", R"({"output_tokens":5})"),
                              message_delta("end_turn", R"({"output_tokens":6})")}));
    CHECK_EQ(later_stop.error, std::string());
    CHECK(later_stop.response.stop == StopReason::Finished);

    // With a tally: nothing is added until finish() returns, then one call and its four figures once.
    AnthropicUsage shared;
    {
        AnthropicStreamReader reader({}, &shared);
        reader.feed(first);
        check_no_usage(shared);
        reader.finish();
    }
    CHECK_EQ(shared.calls, 1);
    CHECK_EQ(shared.input_tokens, std::int64_t{12});
    CHECK_EQ(shared.cache_write_tokens, std::int64_t{3400});
    CHECK_EQ(shared.output_tokens, std::int64_t{57});
    // A second reader adds to the same tally again.
    const Run second = run_whole(replaced, &shared);
    CHECK_EQ(second.error, std::string());
    CHECK_EQ(shared.calls, 2);
    CHECK_EQ(shared.input_tokens, std::int64_t{32});
    CHECK_EQ(shared.cache_write_tokens, std::int64_t{6800});
    CHECK_EQ(shared.cache_read_tokens, std::int64_t{100});
    CHECK_EQ(shared.output_tokens, std::int64_t{114});

    // The figures are read as a whole reply's are: past INT_MAX the counts are held there.
    const Run big = run_whole(text_reply(R"({"input_tokens":3000000000,"output_tokens":1})",
                                         {message_delta("end_turn", R"({"output_tokens":-5})")}));
    CHECK_EQ(big.response.input_tokens, 2147483647);
    CHECK_EQ(big.response.output_tokens, 0);  // negative counts as 0
}

// 4. What the reader ignores: the result is as without it.
void test_ignored() {
    const Case base = tool_case();
    const Run reference = run_whole(body_of(base.events));
    CHECK_EQ(reference.error, std::string());

    const std::string ping = sse("ping", R"({"type": "ping"})");
    std::string body = ping;
    for (std::size_t i = 0; i < base.events.size(); ++i) {
        const std::string& e = base.events[i];
        const Json j = Json::parse(e);
        const std::string type = j.at("type").get<std::string>();
        if (i == 1) {
            body += ": a comment between events\n";
            body += "id: 7\nretry: 3000\n";  // an id line and a retry line inside an event
            body += "event: " + type + "\n: a comment inside an event\ndata: " + e + "\n\n";
        } else if (i == 2) {
            body += sse("message_delta", e);  // an event line naming a different type from the data's
        } else {
            body += sse(type, e);
        }
        body += ping;
        if (i == 3) {
            body += sse("message_annotation", R"({"type":"message_annotation","index":0,"note":"x"})");  // unknown
            body += sse("content_block_delta",  // a delta of a type the reader does not know
                        block_delta(0, R"({"type":"citations_delta","citation":{"type":"char_location","cited_text":"x"}})"));
            body += sse("untyped", R"({"index":0,"delta":{"type":"text_delta","text":"x"}})");  // no type
        }
        if (i == 4) {
            // Empty lines that end no data: a keep-alive comment, an id alone, an event line alone.
            body += ": keep-alive\n\n";
            body += "id: 7\n\n";
            body += "event: ping\n\n";
            body += "\n";
        }
        if (i == 6) body += sse("content_block_delta", text_delta(1, "not tool arguments"));  // to a tool_use block
    }
    // After message_stop, nothing more is read.
    body += sse("content_block_delta", text_delta(0, " Too late."));
    body += sse("error", R"({"type":"error","error":{"type":"overloaded_error","message":"Overloaded"}})");
    body += "data: not JSON\n\n";

    const Run run = run_whole(body);
    CHECK(same_run(run, reference, "with ignored events"));
    CHECK(same_run(run_parts(body, every_byte(body)), reference, "with ignored events, a byte at a time"));
}

// 5. Line endings and data lines.
void test_lines() {
    const Case base = tool_case();
    const std::string body = body_of(base.events);
    const Run reference = run_whole(body);

    std::string crlf;
    for (char ch : body) {
        if (ch == '\n') crlf += '\r';
        crlf += ch;
    }
    CHECK(same_run(run_whole(crlf), reference, "\\r\\n line endings"));
    CHECK(same_run(run_parts(crlf, every_byte(crlf)), reference, "\\r\\n line endings, a byte at a time"));
    int differing = 0;
    for (std::size_t split = 1; split < crlf.size(); ++split)
        if (!same_run(run_parts(crlf, {split}), reference, "\\r\\n, split at " + std::to_string(split))) ++differing;
    CHECK_EQ(differing, 0);

    // Each event's JSON split across two data lines, after its first comma: joined by a line feed.
    std::string two_lines;
    for (const std::string& e : base.events) {
        const std::size_t comma = e.find(',');
        const std::string type = Json::parse(e).at("type").get<std::string>();
        if (comma == std::string::npos) {
            two_lines += sse(type, e);
        } else {
            two_lines += "event: " + type + "\ndata: " + e.substr(0, comma + 1) + "\ndata:" + e.substr(comma + 1) + "\n\n";
        }
    }
    CHECK(same_run(run_whole(two_lines), reference, "JSON on two data lines"));

    // A carriage return on its own does not end a line: here one sits between two JSON tokens of the
    // message_delta's data line, where JSON allows it as white space.
    std::string lone_cr;
    for (const std::string& e : base.events) {
        const std::string type = Json::parse(e).at("type").get<std::string>();
        if (type == "message_delta") {
            const std::size_t comma = e.find(',');
            lone_cr += "event: " + type + "\ndata: " + e.substr(0, comma + 1) + "\r" + e.substr(comma + 1) + "\n\n";
        } else {
            lone_cr += sse(type, e);
        }
    }
    CHECK(lone_cr.find(",\r\"delta\"") != std::string::npos);
    CHECK(same_run(run_whole(lone_cr), reference, "a lone carriage return"));
    CHECK(same_run(run_parts(lone_cr, every_byte(lone_cr)), reference, "a lone carriage return, a byte at a time"));
    differing = 0;
    for (std::size_t split = 1; split < lone_cr.size(); ++split)
        if (!same_run(run_parts(lone_cr, {split}), reference, "a lone \\r, split at " + std::to_string(split))) ++differing;
    CHECK_EQ(differing, 0);

    // The line feed between two data lines is part of the data: a JSON string split across them
    // holds a raw line feed, so the event is not JSON.
    const Run split_string = run_whole(body_of({message_start("{}")}) + "data: {\"type\":\"ping\",\"note\":\"a\ndata: b\"}\n\n");
    CHECK_EQ(split_string.error, std::string("the Anthropic stream has an event that is not JSON"));

    // A data line with no space after its colon reads the same.
    std::string no_space = body;
    for (std::size_t at = no_space.find("data: "); at != std::string::npos; at = no_space.find("data: ", at))
        no_space.erase(at + 5, 1);
    CHECK(no_space != body);
    CHECK(same_run(run_whole(no_space), reference, "data lines with no space"));
}

// ---- 6. Failures ----

// Feeds `body` whole and a byte at a time: each must throw `message` from `where`, leave the tally
// as it was, and pass the same pieces. Returns the pieces passed.
std::vector<std::string> check_failure(const std::string& label, const std::string& body, const std::string& where,
                                       const std::string& message) {
    AnthropicUsage tally;
    const Run whole = run_whole(body, &tally);
    const Run bytes = run_parts(body, every_byte(body), &tally);
    for (const Run* run : {&whole, &bytes}) {
        if (run->error != message || run->where != where)
            std::cerr << "    " << label << ": " << (run == &whole ? "whole" : "a byte at a time") << '\n';
        CHECK_EQ(run->error, message);
        CHECK_EQ(run->where, where);
    }
    CHECK(whole.pieces == bytes.pieces);
    check_no_usage(tally);
    return whole.pieces;
}

const std::string some_start = message_start(R"({"input_tokens":12,"output_tokens":1})");
const std::string text_start = block_start(0, R"({"type":"text","text":""})");
const std::string end_turn = message_delta("end_turn", R"({"output_tokens":3})");

void test_failures() {
    // An error event part-way, after two pieces were passed.
    const std::vector<std::string> passed = check_failure(
        "error event",
        body_of({some_start, text_start, text_delta(0, "The guard "), text_delta(0, "turns."),
                 R"({"type":"error","error":{"type":"overloaded_error","message":"Overloaded"}})"}),
        "feed", "Anthropic API error: Overloaded");
    CHECK_EQ(passed, (std::vector<std::string>{"The guard ", "turns."}));
    check_failure("error event with no message",
                  body_of({some_start, R"({"type":"error","error":{"type":"api_error"}})"}), "feed",
                  "Anthropic API error");

    // The body ends before message_stop, or before the empty line that ends it.
    const std::string unfinished =
        body_of({some_start, text_start, text_delta(0, "Night falls."), block_stop(0), end_turn});
    const std::string incomplete = "the Anthropic stream ended before the reply was complete";
    check_failure("no message_stop", unfinished, "finish", incomplete);
    check_failure("message_stop without its empty line",
                  unfinished + "event: message_stop\ndata: " + message_stop + "\n", "finish", incomplete);
    check_failure("message_stop without its line feed", unfinished + "event: message_stop\ndata: " + message_stop,
                  "finish", incomplete);
    check_failure("an empty body", "", "finish", incomplete);

    // Data that is not a JSON object.
    const std::string not_json = "the Anthropic stream has an event that is not JSON";
    check_failure("data that is not JSON", body_of({some_start}) + "event: message_delta\ndata: {\"type\":\"message_\n\n",
                  "feed", not_json);
    check_failure("data that is a JSON array", body_of({some_start}) + "event: ping\ndata: [1, 2]\n\n", "feed", not_json);
    check_failure("an empty data line", body_of({some_start}) + "data:\n\n", "feed", not_json);
    check_failure("ill-formed UTF-8 in the data",
                  body_of({some_start, text_start}) + "event: content_block_delta\ndata: " +
                      text_delta(0, "caf\xE9") + "\n\n",
                  "feed", not_json);

    // content_block_start.
    const std::string bad_start = "the Anthropic stream has a malformed 'content_block_start' event";
    check_failure("a start with no index",
                  body_of({some_start, R"({"type":"content_block_start","content_block":{"type":"text","text":""}})"}),
                  "feed", bad_start);
    check_failure("a start with a negative index", body_of({some_start, block_start(-1, R"({"type":"text","text":""})")}),
                  "feed", bad_start);
    check_failure(
        "a start whose index is not a whole number",
        body_of({some_start, R"({"type":"content_block_start","index":"0","content_block":{"type":"text","text":""}})"}),
        "feed", bad_start);
    check_failure("a start whose block is not an object", body_of({some_start, block_start(0, R"("text")")}), "feed",
                  bad_start);
    check_failure("a start with no block", body_of({some_start, R"({"type":"content_block_start","index":0})"}), "feed",
                  bad_start);
    check_failure("a start for an index still open", body_of({some_start, text_start, text_start}), "feed",
                  "the Anthropic stream opened block 0 twice");
    check_failure("a start for an index already closed", body_of({some_start, text_start, block_stop(0), text_start}),
                  "feed", "the Anthropic stream opened block 0 twice");

    // Deltas and stops for blocks that are not open.
    const std::string three_not_open = "the Anthropic stream has an event for block 3, which is not open";
    const std::string zero_not_open = "the Anthropic stream has an event for block 0, which is not open";
    check_failure("a delta for a block never opened", body_of({some_start, text_start, text_delta(3, "x")}), "feed",
                  three_not_open);
    check_failure("a stop for a block never opened", body_of({some_start, text_start, block_stop(3)}), "feed",
                  three_not_open);
    check_failure("a delta for a block already closed",
                  body_of({some_start, text_start, block_stop(0), text_delta(0, "x")}), "feed", zero_not_open);
    check_failure("a stop for a block already closed", body_of({some_start, text_start, block_stop(0), block_stop(0)}),
                  "feed", zero_not_open);

    // Deltas and stops that lack what the reader relies on.
    const std::string bad_delta = "the Anthropic stream has a malformed 'content_block_delta' event";
    check_failure("a delta with no index",
                  body_of({some_start, text_start, R"({"type":"content_block_delta","delta":{"type":"text_delta","text":"x"}})"}),
                  "feed", bad_delta);
    check_failure("a delta that is not an object", body_of({some_start, text_start, block_delta(0, R"("x")")}), "feed",
                  bad_delta);
    check_failure("a text delta whose text is not a string",
                  body_of({some_start, text_start, block_delta(0, R"({"type":"text_delta","text":7})")}), "feed",
                  bad_delta);
    check_failure("an argument piece that is missing",
                  body_of({some_start, block_start(0, R"({"type":"tool_use","id":"toolu_05","name":"action-rest","input":{}})"),
                           block_delta(0, R"({"type":"input_json_delta"})")}),
                  "feed", bad_delta);
    check_failure("a stop with no index", body_of({some_start, text_start, R"({"type":"content_block_stop"})"}), "feed",
                  "the Anthropic stream has a malformed 'content_block_stop' event");

    // message_stop with blocks open: the lowest is named.
    check_failure("message_stop with blocks open",
                  body_of({some_start, text_start, block_stop(0), block_start(2, R"({"type":"text","text":""})"),
                           block_start(1, R"({"type":"text","text":""})"), end_turn, message_stop}),
                  "feed", "the Anthropic stream stopped with block 1 still open");

    // A tool call's joined pieces that are not a JSON object.
    const std::string tool_start =
        block_start(0, R"({"type":"tool_use","id":"toolu_05","name":"action-check","input":{}})");
    const std::string bad_arguments =
        "the arguments of tool call 'toolu_05' in the Anthropic stream are not a JSON object";
    check_failure("arguments that are not JSON",
                  body_of({some_start, tool_start, json_delta(0, R"({\"difficulty\":)"), json_delta(0, "3"), block_stop(0)}),
                  "feed", bad_arguments);
    check_failure("arguments that are a JSON array",
                  body_of({some_start, tool_start, json_delta(0, "[1, "), json_delta(0, "2]"), block_stop(0)}), "feed",
                  bad_arguments);

    // The stop reason.
    check_failure("no stop reason",
                  body_of({some_start, text_start, text_delta(0, "Night falls."), block_stop(0),
                           R"({"type":"message_delta","delta":{"stop_reason":null},"usage":{"output_tokens":3}})",
                           message_stop}),
                  "finish", "the Anthropic reply has no stop reason");
    check_failure("no message_delta", body_of({some_start, text_start, block_stop(0), message_stop}), "finish",
                  "the Anthropic reply has no stop reason");
    check_failure("an unknown stop reason",
                  body_of({some_start, text_start, block_stop(0), message_delta("something_new", R"({"output_tokens":3})"),
                           message_stop}),
                  "finish", "unknown stop reason 'something_new'");

    // Blocks the whole reply's reader rejects too, rejected when finish() converts them, after it has
    // seen message_stop.
    const std::vector<std::string> no_id = {
        some_start, block_start(0, R"({"type":"tool_use","name":"action-check","input":{}})"),
        json_delta(0, R"({\"difficulty\":3})"), block_stop(0), message_delta("tool_use", "{}")};
    std::vector<std::string> no_id_stopped = no_id;
    no_id_stopped.push_back(message_stop);
    check_failure("a tool call with no id", body_of(no_id_stopped), "finish",
                  "the Anthropic reply has a tool call with no id or name");
    check_failure("a block with no type",
                  body_of({some_start, block_start(0, R"({"text":"x"})"), block_stop(0), end_turn, message_stop}),
                  "finish", "the Anthropic reply has a content block with no type");
    // So a later error event, or a body that ends too soon, is what is reported.
    std::vector<std::string> no_id_error = no_id;
    no_id_error.push_back(R"({"type":"error","error":{"type":"overloaded_error","message":"Overloaded"}})");
    check_failure("a tool call with no id, then an error event", body_of(no_id_error), "feed",
                  "Anthropic API error: Overloaded");
    check_failure("a tool call with no id, then the body ends", body_of(no_id), "finish", incomplete);
}

// 7. The text function.
struct Refused {
    int piece;
};

void test_text_function() {
    // An exception from the function passes out of feed unchanged.
    const std::string body = body_of(tool_case().events);
    AnthropicUsage tally;
    int calls = 0;
    AnthropicStreamReader reader(
        [&calls](std::string_view) {
            if (++calls == 2) throw Refused{calls};
        },
        &tally);
    bool caught = false;
    try {
        reader.feed(body);
    } catch (const Refused& r) {
        caught = true;
        CHECK_EQ(r.piece, 2);
    } catch (...) {
        engine_test::fail("the text function's exception passes out unchanged", __FILE__, __LINE__);
    }
    CHECK(caught);
    CHECK_EQ(calls, 2);
    check_no_usage(tally);

    // With no function, the same streams give the same Response.
    for (const Case& c : all_cases()) {
        const std::string b = body_of(c.events);
        const Run with = run_whole(b);
        const Run without = run_whole(b, nullptr, false);
        CHECK_EQ(without.error, std::string());
        CHECK(without.pieces.empty());
        CHECK(same_response(without.response, with.response, c.name + ", with no text function"));
    }
}

// 8. The request.
void test_request() {
    Request req;
    req.system = "You are the Storyteller.";
    req.max_tokens = 2048;
    req.messages.push_back(Message{Role::User, {TextBlock{"I walk up to the gate."}}});
    req.messages.push_back(Message{Role::Assistant, {TextBlock{"The guard looks up."}}});
    req.tools.push_back(ToolDef{"action.rest", "Rest until the next night.", {}});
    const AnthropicConfig cfg;

    const std::string plain = anthropic_request_json(req, cfg);
    const std::string streamed = anthropic_request_json(req, cfg, true);
    CHECK_EQ(anthropic_request_json(req, cfg, false), plain);
    CHECK(!plain.empty() && plain.back() == '}');
    CHECK(plain.find("stream") == std::string::npos);
    if (!plain.empty()) CHECK_EQ(streamed, plain.substr(0, plain.size() - 1) + R"(,"stream":true})");
}

}  // namespace

int main() {
    test_equivalence();
    test_splitting();
    test_figures();
    test_ignored();
    test_lines();
    test_failures();
    test_text_function();
    test_request();
    return test_result();
}
