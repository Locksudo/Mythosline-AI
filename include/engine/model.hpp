// include/engine/model.hpp
#pragma once
#include <stdexcept>
#include <string>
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
    int input_tokens = 0;
    int output_tokens = 0;
};

struct ModelError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

// The whole model interface (design section 11). Blocking; throws ModelError on failure.
struct ModelBackend {
    virtual ~ModelBackend() = default;
    virtual Response complete(const Request&) = 0;
};

}  // namespace engine
