// The kinds of tokens and the model that answered (BRIEF-S7-05, choices 1 and 2; design sections 11 and
// 14, D-113): the same reply read whole and streamed gives the same figures and the same name. No
// network.
#include <climits>
#include <string>

#include "check.hpp"
#include "engine/anthropic_backend.hpp"

using namespace engine;

namespace {

// The figures and the name a reply gave, by either reader.
struct Read {
    int input = 0;
    int cached = 0;
    int written = 0;
    int output = 0;
    std::string model;
};

Read read(const Response& r) {
    return Read{r.input_tokens, r.cached_tokens, r.written_tokens, r.output_tokens, r.model};
}

void check_read(const Read& got, const Read& expected) {
    CHECK_EQ(got.input, expected.input);
    CHECK_EQ(got.cached, expected.cached);
    CHECK_EQ(got.written, expected.written);
    CHECK_EQ(got.output, expected.output);
    CHECK_EQ(got.model, expected.model);
}

// `model` is a member of the message object with its comma, such as "\"model\":\"x\",", or nothing.
Response whole(const std::string& model, const std::string& usage) {
    return anthropic_parse_response(R"({"id":"msg_01","type":"message","role":"assistant",)" + model +
                                    R"("content":[{"type":"text","text":"Night falls."}],)"
                                    R"("stop_reason":"end_turn","stop_sequence":null)" +
                                    usage + "}");
}

// The same reply as a stream. `start` is the usage of its message_start, `last` that of its
// message_delta, each a member with its comma, or nothing.
Response streamed(const std::string& model, const std::string& start, const std::string& last) {
    AnthropicStreamReader reader;
    reader.feed(R"(data: {"type":"message_start","message":{"id":"msg_01","type":"message","role":"assistant",)" +
                model + R"("content":[],"stop_reason":null,"stop_sequence":null)" + start + "}}\n\n");
    reader.feed("data: {\"type\":\"content_block_start\",\"index\":0,"
                "\"content_block\":{\"type\":\"text\",\"text\":\"\"}}\n\n");
    reader.feed("data: {\"type\":\"content_block_delta\",\"index\":0,"
                "\"delta\":{\"type\":\"text_delta\",\"text\":\"Night falls.\"}}\n\n");
    reader.feed("data: {\"type\":\"content_block_stop\",\"index\":0}\n\n");
    reader.feed(R"(data: {"type":"message_delta","delta":{"stop_reason":"end_turn","stop_sequence":null})" + last +
                "}\n\n");
    reader.feed("data: {\"type\":\"message_stop\"}\n\n");
    return reader.finish();
}

const std::string kModel = R"("model":"claude-opus-5-6",)";

void all_kinds() {
    const std::string usage = R"(,"usage":{"input_tokens":25,"cache_creation_input_tokens":300,)"
                              R"("cache_read_input_tokens":4000,"output_tokens":60})";
    const Read expected{4325, 4000, 300, 60, "claude-opus-5-6"};  // the three input figures added up, as before
    check_read(read(whole(kModel, usage)), expected);
    // The stream gives its input figures at the start and its output figure at the end.
    check_read(read(streamed(kModel,
                             R"(,"usage":{"input_tokens":25,"cache_creation_input_tokens":300,)"
                             R"("cache_read_input_tokens":4000,"output_tokens":1})",
                             R"(,"usage":{"output_tokens":60})")),
               expected);
    // Or repeats them at the end, where they are the reply's so far: they replace, and are not added.
    check_read(read(streamed(kModel, usage, usage)), expected);
}

// The name is the provider's own, which may be longer than the one asked for.
void longer_name() {
    const std::string model = R"("model":"claude-haiku-4-5-20251001",)";
    CHECK_EQ(whole(model, "").model, std::string("claude-haiku-4-5-20251001"));
    CHECK_EQ(streamed(model, "", "").model, std::string("claude-haiku-4-5-20251001"));
}

void missing_figures() {
    // No cache figures.
    const std::string plain = R"(,"usage":{"input_tokens":25,"output_tokens":60})";
    const Read no_cache{25, 0, 0, 60, "claude-opus-5-6"};
    check_read(read(whole(kModel, plain)), no_cache);
    check_read(read(streamed(kModel, plain, "")), no_cache);
    // One of them, and the other null.
    const std::string one = R"(,"usage":{"input_tokens":25,"cache_creation_input_tokens":null,)"
                            R"("cache_read_input_tokens":4000,"output_tokens":60})";
    const Read cached_only{4025, 4000, 0, 60, "claude-opus-5-6"};
    check_read(read(whole(kModel, one)), cached_only);
    check_read(read(streamed(kModel, one, "")), cached_only);
    // No usage at all.
    const Read nothing{0, 0, 0, 0, "claude-opus-5-6"};
    check_read(read(whole(kModel, "")), nothing);
    check_read(read(streamed(kModel, "", "")), nothing);
}

void no_model() {
    for (const std::string model : {"", R"("model":null,)", R"("model":7,)"}) {
        CHECK_EQ(whole(model, "").model, std::string());
        CHECK_EQ(streamed(model, "", "").model, std::string());
    }
}

// Figures too large for an int are held at the largest one, as input_tokens always was.
void held_figures() {
    const std::string usage = R"(,"usage":{"input_tokens":1,"cache_creation_input_tokens":3000000000,)"
                              R"("cache_read_input_tokens":4000000000,"output_tokens":2})";
    const Read expected{INT_MAX, INT_MAX, INT_MAX, 2, "claude-opus-5-6"};
    check_read(read(whole(kModel, usage)), expected);
    check_read(read(streamed(kModel, usage, "")), expected);
}

// A backend with no cache, and no name for its model, reports none.
void default_response() {
    check_read(read(Response{}), Read{});
}

}  // namespace

int main() {
    all_kinds();
    longer_name();
    missing_figures();
    no_model();
    held_figures();
    default_response();
    return test_result();
}
