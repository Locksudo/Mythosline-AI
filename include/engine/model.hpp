// include/engine/model.hpp
#pragma once
#include <functional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <variant>
#include <vector>
#include "engine/schema.hpp"

namespace engine {

enum class Role { User, Assistant };

struct TextBlock {
    std::string text;
};

// A request from the model to invoke an action.
struct ToolCall {
    std::string id;         // chosen by the backend; echoed in the ToolResult
    std::string name;       // an engine tool name: an action ID such as "action.check", or "engine.set_value"
    std::string args_json;  // the arguments as a JSON object
};

struct ToolResult {
    std::string call_id;
    std::string content;    // JSON text written by the engine
    bool is_error = false;
};

// Provider-specific content (for example the model's reasoning) that must be handed back unchanged
// later in the same turn. The engine never looks inside it and never saves it.
struct OpaqueBlock {
    std::string provider;   // "anthropic"
    std::string data;       // the provider's own encoding
};

using Block = std::variant<TextBlock, ToolCall, ToolResult, OpaqueBlock>;

struct Message {
    Role role = Role::User;
    std::vector<Block> blocks;
};

struct ToolDef {
    std::string name;                 // engine tool name, as in ToolCall::name
    std::string description;
    std::vector<ValueDecl> params;    // every parameter is required
    std::string input_schema{};       // when not empty: the JSON schema of the whole input, a JSON
                                      // object, used in place of `params` (which is then empty).
                                      // From stage six (D-099), for inputs a list of parameters
                                      // cannot describe, such as engine.create's `values`
};

enum class StopReason {
    Finished,   // the model is done for this turn
    ToolUse,    // the model wants its tool calls answered
    MaxTokens,  // the reply hit the length limit
    Paused,     // the provider paused; call again with the reply appended
    Refused     // the model declined to continue
};

struct Request {
    std::string system;              // standing instructions; identical for every call within a turn
    std::vector<Message> messages;
    std::vector<ToolDef> tools;
    int max_tokens = 4096;
};

struct Response {
    std::vector<Block> content;      // TextBlock, ToolCall and OpaqueBlock only, in the order received
    StopReason stop = StopReason::Finished;
    int input_tokens = 0;            // the whole prompt, what a cache held or stored of it included
    int output_tokens = 0;
    // From stage seven (design section 14, D-113). The two counts are parts of input_tokens, and what
    // is left of it was sent fresh; a backend with no cache reports none.
    int cached_tokens = 0;           // the part of input_tokens read from a cache
    int written_tokens = 0;          // the part of input_tokens written to a cache
    std::string model;               // the model that answered, as the provider names it; may be empty
};

struct ModelError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

// Called with each piece of a reply's text as it arrives, before complete() returns (design
// section 11). A backend given a function passes it the text of the reply's text blocks only, never
// reasoning or tool calls; the pieces of one reply, joined in order, are exactly the reply's text
// blocks joined with nothing between them; each piece is whole UTF-8 characters and is never empty;
// and every call is made on the thread that called complete(), before complete() returns.
using TextFunction = std::function<void(std::string_view piece)>;

// The whole model interface (design section 11). Blocking; throws ModelError on failure.
struct ModelBackend {
    virtual ~ModelBackend() = default;
    // `on_text` may be empty, and then nothing is streamed. Either way the whole reply is returned.
    // If complete() throws, some pieces may already have been passed; the caller decides what to do
    // with them. complete() does not catch an exception thrown by `on_text`; it passes to the caller.
    virtual Response complete(const Request& req, const TextFunction& on_text) = 0;
};

}  // namespace engine
