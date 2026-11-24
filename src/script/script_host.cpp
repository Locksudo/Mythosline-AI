// The script host (BRIEF-S1-06): one Lua 5.5 state with a 16 MB allocator, an instruction limit,
// and a sandbox in which each script has its own environment over a shared base table.
#include "engine/script_host.hpp"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <map>
#include <memory>
#include <new>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "host_state.hpp"
#include "lua_values.hpp"

namespace engine {

using script::HostState;

namespace {

// Registry key, by its address, of the metatable every script environment shares. Not const,
// so no other object can share that address.
char environment_meta_key = 0;

// Key, by its address, that marks a metatable sealed by sandbox_setmetatable. A light userdata
// key: no script can make one, and none can reach a sealed metatable to look for it.
char seal_key = 0;

// The base library names a script may use as Lua has them. `setmetatable` is replaced by
// sandbox_setmetatable, and everything else in the base library is withheld.
const char* const kBaseNames[] = {
    "assert",   "error", "ipairs",   "next",   "pairs",  "select", "tonumber",
    "tostring", "type",  "rawequal", "rawget", "rawlen", "rawset", "getmetatable",
};

// Lua's allocator contract (lua_Alloc), refusing to hold more than kMemoryLimit in total.
void* allocate(void* ud, void* block, std::size_t old_size, std::size_t new_size) {
    auto* h = static_cast<HostState*>(ud);
    const std::size_t held = block != nullptr ? old_size : 0;  // without a block, old_size is a type tag
    if (new_size == 0) {
        std::free(block);
        h->allocated -= held;
        return nullptr;
    }
    if (new_size > held && new_size - held > script::kMemoryLimit - h->allocated) return nullptr;
    void* moved = std::realloc(block, new_size);
    if (moved == nullptr) return nullptr;
    h->allocated = h->allocated - held + new_size;
    return moved;
}

// Raises the instruction-limit error at the line the script is running.
void count_hook(lua_State* L, lua_Debug*) {
    HostState& h = script::host_state(L);
    h.instructions += script::kHookInterval;
    if (h.instructions <= script::kInstructionLimit) return;
    luaL_where(L, 0);  // inside a hook, level 0 is the interrupted Lua function
    lua_pushliteral(L, "script exceeded the instruction limit");
    lua_concat(L, 2);
    lua_error(L);
}

// Starts counting a new load or run from zero.
void reset_limits(lua_State* L) {
    HostState& h = script::host_state(L);
    h.instructions = 0;
    h.in_engine_call = false;
    lua_sethook(L, &count_hook, LUA_MASKCOUNT, script::kHookInterval);  // also restarts the count
}

// The message handler for every lua_pcall: it adds nothing, as Lua's own "path:line: " is enough.
int message_handler(lua_State*) {
    return 1;
}

template <typename Body>
int trampoline(lua_State* L) {
    auto* body = static_cast<Body*>(lua_touserdata(L, 1));
    lua_settop(L, 0);
    return (*body)(L);
}

// Runs body(L) under lua_pcall, leaving its `results` results (or the error object) on the stack.
// `body` makes Lua calls that can raise, so it must hold no C++ object with a destructor.
template <typename Body>
int protect(lua_State* L, Body& body, int results) {
    lua_pushcfunction(L, &message_handler);
    const int handler = lua_gettop(L);
    lua_pushcfunction(L, &trampoline<Body>);
    lua_pushlightuserdata(L, &body);
    const int status = lua_pcall(L, 1, results, handler);
    lua_remove(L, handler);
    return status;
}

// A full collection, at the start of every load and run. The auxiliary library's string buffers
// (string.rep, table.concat and others) take memory straight from the allocator, without the
// emergency collection Lua's own allocations get, so without it a script near the memory limit
// would pass or fail depending on the garbage earlier calls left, and a session resumed in a new
// host would not replay it the same way. It runs no script code, as scripts have no finalizers.
void collect_garbage(lua_State* L) {
    auto body = [](lua_State* L) -> int {
        lua_gc(L, LUA_GCCOLLECT);
        return 0;
    };
    if (protect(L, body, 0) != LUA_OK) lua_pop(L, 1);
}

// Whether the metatable of the table at index 1 may not be replaced. A sealed copy says in its
// marker whether the script's metatable had a __metatable field; any other metatable (the
// environments', which the host set) is protected by its own raw __metatable field, as in Lua.
bool is_protected(lua_State* L) {
    if (!lua_getmetatable(L, 1)) return false;
    const int mt = lua_gettop(L);
    bool locked = false;
    if (lua_rawgetp(L, mt, &seal_key) != LUA_TNIL) {
        locked = lua_toboolean(L, -1) != 0;
    } else {
        lua_pushliteral(L, "__metatable");
        locked = lua_rawget(L, mt) != LUA_TNIL;
    }
    lua_settop(L, mt - 1);
    return locked;
}

// Every name Lua 5.5 and its libraries read from a metatable, each by a raw look-up: the 25 events
// of luaT_eventname (ltm.c), __name and __tostring (lauxlib.c), __pairs and __metatable
// (lbaselib.c). setmetatable refuses __gc and __mode before a copy is made.
const char* const kMetatableNames[] = {
    "__index", "__newindex", "__gc", "__mode", "__len", "__eq", "__add", "__sub", "__mul", "__mod",
    "__pow", "__div", "__idiv", "__band", "__bor", "__bxor", "__shl", "__shr", "__unm", "__bnot",
    "__lt", "__le", "__concat", "__call", "__close",  // luaT_eventname's 25, in its order
    "__name", "__tostring", "__pairs", "__metatable",
};

// Pushes the sealed copy of the script's metatable at `mt`: mt's field for each name in
// kMetatableNames that it has (a shallow copy, so an __index table is shared, not copied), then
// __metatable = mt unless mt has a __metatable of its own, so getmetatable still returns what Lua
// would, then the seal marker, whose value is whether mt was protected. Nothing gives a script
// this copy, so nothing can change it. Lua reads it only by those names, so mt's other fields are
// left out: the copy has at most 28 fields (the 27 names setmetatable allows, and the marker), and
// costs the same to build however many fields mt has.
void push_sealed_copy(lua_State* L, int mt) {
    int fields = 0;
    for (const char* name : kMetatableNames) {
        lua_pushstring(L, name);
        if (lua_rawget(L, mt) != LUA_TNIL) ++fields;
        lua_pop(L, 1);
    }
    lua_createtable(L, 0, fields + 2);
    const int copy = lua_gettop(L);
    for (const char* name : kMetatableNames) {
        lua_pushstring(L, name);
        lua_pushvalue(L, -1);  // name, name
        if (lua_rawget(L, mt) == LUA_TNIL) {
            lua_pop(L, 2);
            continue;
        }
        lua_rawset(L, copy);  // name, value
    }
    lua_pushliteral(L, "__metatable");
    const bool locked = lua_rawget(L, mt) != LUA_TNIL;
    lua_pop(L, 1);
    if (!locked) {
        lua_pushliteral(L, "__metatable");
        lua_pushvalue(L, mt);
        lua_rawset(L, copy);
    }
    lua_pushboolean(L, locked);
    lua_rawsetp(L, copy, &seal_key);
}

// Lua's setmetatable, except that it refuses a metatable with a __gc or a __mode field, and seals
// the metatable it installs.
//
// No finalizers: Lua runs them with hooks switched off, so the instruction limit could not stop
// one, and the collector would decide when it ran. Lua marks an object for finalization only
// here, by a raw look-up of __gc, so a __gc added to the metatable afterwards is never called.
//
// No weak tables: what a weak table keeps depends on when the collector runs, which a replay
// does not repeat. The collector reads __mode from a table's current metatable at every
// traversal, so a __mode added to the metatable afterwards would count; hence the seal. The
// table gets a private copy of the metatable (push_sealed_copy), so a field added to, removed
// from or changed in the script's metatable later, a metamethod or __metatable included, does not
// reach the table. Each call makes one copy of at most 28 fields, which counts against the memory
// limit; copying is C work of a fixed size, which the instruction limit does not count.
//
// As in Lua, a protected metatable is refused before the new one is looked at; a sealed copy
// counts as protected only when the script's metatable was (is_protected).
int sandbox_setmetatable(lua_State* L) {
    const int t = lua_type(L, 2);
    luaL_checktype(L, 1, LUA_TTABLE);
    luaL_argexpected(L, t == LUA_TNIL || t == LUA_TTABLE, 2, "nil or table");
    if (is_protected(L)) return luaL_error(L, "cannot change a protected metatable");
    lua_settop(L, 2);
    if (t == LUA_TTABLE) {
        lua_pushliteral(L, "__gc");
        if (lua_rawget(L, 2) != LUA_TNIL) return luaL_argerror(L, 2, "a metatable with __gc is not allowed");
        lua_pushliteral(L, "__mode");
        if (lua_rawget(L, 2) != LUA_TNIL) return luaL_argerror(L, 2, "a metatable with __mode is not allowed");
        lua_settop(L, 2);
        push_sealed_copy(L, 2);
    }
    lua_setmetatable(L, 1);  // the copy, or nil
    lua_settop(L, 1);
    return 1;
}

// What may come between a '%' and its conversion in Lua's string.format (getformat in
// lstrlib.c spans L_FMTFLAGSF "123456789."): flags, width and precision.
bool is_format_modifier(char c) {
    switch (c) {
        case '-': case '+': case '#': case ' ': case '.':
        case '0': case '1': case '2': case '3': case '4':
        case '5': case '6': case '7': case '8': case '9':
            return true;
        default:
            return false;
    }
}

// Whether the modifiers [from, to) of an 'o' conversion hold the '#' flag and a precision that
// is empty or zero ("%#.o", "%#5.0o"). mingw-w64's sprintf, which Lua uses on Windows, then prints
// 0 as nothing, where glibc prints "0" as C99 says (third_party/VERSIONS.md). '#' can only be a
// flag, and the precision is the digits after the '.'.
bool is_hash_zero_precision(const char* from, const char* to) {
    bool hash = false;
    const char* dot = nullptr;
    for (const char* c = from; c < to; ++c) {
        if (*c == '#') hash = true;
        if (*c == '.') dot = c;
    }
    if (!hash || dot == nullptr) return false;
    for (const char* c = dot + 1; c < to; ++c) {
        if (*c != '0') return false;
    }
    return true;
}

// Lua's string.format (upvalue 1), except that it refuses every '%p', '%a' and '%A' conversion,
// with or without flags, width or precision, and an 'o' conversion with the '#' flag and an empty
// or zero precision, as a replay would not be exact: '%p' prints an address, which changes from
// run to run; '%a'/'%A' a hexadecimal float, which Lua writes with its own code on Windows and with
// the C library's snprintf on Linux; and '%#.0o' prints 0 differently on the two
// (third_party/VERSIONS.md). Each is decided from the format alone, whatever the value.
// "%%" is a literal percent. A '%' at the end or a malformed conversion is left for Lua's format
// to report, unless a refused conversion comes first in the format, or is itself one Lua would
// call malformed ("%+#.0o"); then the refusal is what the script sees. Lua's format is called as a C function in this same frame, so it sees the same
// arguments, and its errors name the same function and line as before.
int sandbox_format(lua_State* L) {
    if (lua_type(L, 1) == LUA_TSTRING) {  // a number format holds no '%', and is not converted here
        std::size_t len = 0;
        const char* s = lua_tolstring(L, 1, &len);
        const char* const end = s + len;
        while (s < end) {
            if (*s++ != '%') continue;
            if (s < end && *s == '%') {
                ++s;
                continue;
            }
            const char* const modifiers = s;
            while (s < end && is_format_modifier(*s)) ++s;
            if (s == end) break;
            if (*s == 'p') {
                return luaL_error(L, "'%%p' is not allowed in string.format: an address changes from run to run");
            }
            if (*s == 'a' || *s == 'A') {
                return luaL_error(L,
                                  "'%%%c' is not allowed in string.format: hexadecimal floats print differently "
                                  "on Windows and Linux",
                                  *s);
            }
            if (*s == 'o' && is_hash_zero_precision(modifiers, s)) {
                return luaL_error(L,
                                  "'%%#o' with a zero precision is not allowed in string.format: it prints 0 "
                                  "differently on Windows and Linux");
            }
            ++s;  // the conversion
        }
    }
    const lua_CFunction format = lua_tocfunction(L, lua_upvalueindex(1));
    return format(L);
}

// Lua's math.log as lmathlib.c has it without LUA_USE_C89, which luaconf.h turns on for Windows
// and which there skips the base-2 branch, so math.log(x, 2) would be log(x)/log(2) on Windows
// and log2(x) on Linux (third_party/VERSIONS.md). Lua's own argument checks, so its errors read
// as before, with the name Lua finds for the function.
int sandbox_log(lua_State* L) {
    const lua_Number x = luaL_checknumber(L, 1);
    lua_Number result = 0;
    if (lua_isnoneornil(L, 2)) {
        result = std::log(x);
    } else {
        const lua_Number base = luaL_checknumber(L, 2);
        if (base == 2.0) {
            result = std::log2(x);
        } else if (base == 10.0) {
            result = std::log10(x);
        } else {
            result = std::log(x) / std::log(base);
        }
    }
    lua_pushnumber(L, result);
    return 1;
}

// Opens the allowed libraries and builds the base table and the environments' metatable.
int open_sandbox(lua_State* L) {
    luaL_requiref(L, LUA_GNAME, luaopen_base, 0);  // 1: the global table, which no script sees
    luaL_requiref(L, LUA_STRLIBNAME, luaopen_string, 0);  // 2
    luaL_requiref(L, LUA_TABLIBNAME, luaopen_table, 0);   // 3
    luaL_requiref(L, LUA_MATHLIBNAME, luaopen_math, 0);   // 4
    luaL_requiref(L, LUA_UTF8LIBNAME, luaopen_utf8, 0);   // 5

    // Removed or replaced in the library tables themselves: strings' metatable indexes the
    // string table, so ("").dump would otherwise still reach string.dump, and ("%p"):format
    // Lua's own format. Lua names a function in an error by where it finds it in these tables,
    // so the host's math.log is named as Lua's was.
    lua_pushnil(L);
    lua_setfield(L, 2, "dump");
    lua_getfield(L, 2, "format");
    lua_pushcclosure(L, &sandbox_format, 1);
    lua_setfield(L, 2, "format");
    lua_pushnil(L);
    lua_setfield(L, 4, "random");
    lua_pushnil(L);
    lua_setfield(L, 4, "randomseed");
    lua_pushcfunction(L, &sandbox_log);
    lua_setfield(L, 4, "log");

    lua_createtable(L, 0, 24);  // 6: the base table
    for (const char* name : kBaseNames) {
        lua_getfield(L, 1, name);
        lua_setfield(L, 6, name);
    }
    lua_pushcfunction(L, &sandbox_setmetatable);
    lua_setfield(L, 6, "setmetatable");
    lua_pushvalue(L, 2);
    lua_setfield(L, 6, LUA_STRLIBNAME);
    lua_pushvalue(L, 3);
    lua_setfield(L, 6, LUA_TABLIBNAME);
    lua_pushvalue(L, 4);
    lua_setfield(L, 6, LUA_MATHLIBNAME);
    lua_pushvalue(L, 5);
    lua_setfield(L, 6, LUA_UTF8LIBNAME);
    script::push_engine_library(L);
    lua_setfield(L, 6, "engine");

    // Shared by every environment. __metatable hides it, so no script can reach the base table
    // to change it: that is what makes the base read-only.
    lua_createtable(L, 0, 2);
    lua_pushvalue(L, 6);
    lua_setfield(L, -2, "__index");
    lua_pushboolean(L, 0);
    lua_setfield(L, -2, "__metatable");
    lua_rawsetp(L, LUA_REGISTRYINDEX, &environment_meta_key);
    return 0;
}

// The text of the error object at `idx`, without calling any metamethod.
std::string error_text(lua_State* L, int idx) {
    switch (lua_type(L, idx)) {
        case LUA_TSTRING: {
            std::size_t len = 0;
            const char* s = lua_tolstring(L, idx, &len);
            return std::string(s, len);
        }
        case LUA_TNUMBER: {
            char buffer[LUA_N2SBUFFSZ];  // as tostring writes it, without allocating
            return lua_numbertocstring(L, idx, buffer) > 0 ? std::string(buffer) : std::string();
        }
        default:
            return std::string("(error object is a ") + luaL_typename(L, idx) + " value)";
    }
}

// How Lua names chunk "@<path>" in messages (luaO_chunkid): the path, or "..." and its last
// LUA_IDSIZE - 4 bytes when "@" + path does not fit in LUA_IDSIZE.
std::string lua_source_name(const std::string& path) {
    const std::size_t limit = LUA_IDSIZE;
    if (path.size() + 1 <= limit) return path;
    return "..." + path.substr(path.size() - (limit - 4));
}

// Splits a message "<source>:<line>: <text>" that Lua wrote about `path`.
bool split_position(const std::string& message, const std::string& path, int& line, std::string& text) {
    const std::string source = lua_source_name(path);
    if (message.compare(0, source.size(), source) != 0) return false;
    std::size_t i = source.size();
    if (i >= message.size() || message[i] != ':') return false;
    const std::size_t digits = ++i;
    int n = 0;
    while (i < message.size() && message[i] >= '0' && message[i] <= '9' && i - digits < 9) {
        n = n * 10 + (message[i] - '0');
        ++i;
    }
    if (i == digits || message.compare(i, 2, ": ") != 0) return false;
    line = n < 1 ? 1 : n;
    text = message.substr(i + 2);
    return true;
}

// A run error, with the whole path in front where Lua shortened it.
std::string run_error(const std::string& message, const std::string& path) {
    int line = 1;
    std::string text;
    if (!split_position(message, path, line, text)) return message;
    return path + ":" + std::to_string(line) + ": " + text;
}

}  // namespace

struct ScriptHost::Impl {
    HostState state;
    lua_State* L = nullptr;
    std::map<std::string, int, std::less<>> runs;  // path -> registry reference of its `run`

    Impl() = default;
    Impl(const Impl&) = delete;
    Impl& operator=(const Impl&) = delete;
    ~Impl() {
        if (L != nullptr) lua_close(L);
    }

    // Unloads `path`, if it is loaded.
    void forget(const std::string& path) {
        const auto found = runs.find(path);
        if (found == runs.end()) return;
        const int ref = found->second;
        runs.erase(found);
        auto body = [ref](lua_State* L) -> int {
            luaL_unref(L, LUA_REGISTRYINDEX, ref);
            return 0;
        };
        if (protect(L, body, 0) != LUA_OK) lua_pop(L, 1);
    }
};

ScriptHost::ScriptHost() : impl_(std::make_unique<Impl>()) {
    Impl& im = *impl_;
    // Seed 0: the fixed string-hash seed third_party/VERSIONS.md describes, so `pairs` visits
    // string keys in the same order on every run and platform.
    im.L = lua_newstate(&allocate, &im.state, 0);
    if (im.L == nullptr) throw std::bad_alloc();
    *static_cast<HostState**>(lua_getextraspace(im.L)) = &im.state;
    auto setup = [](lua_State* L) -> int { return open_sandbox(L); };
    if (protect(im.L, setup, 0) != LUA_OK) {
        throw std::runtime_error("ScriptHost: could not open the Lua libraries: " + error_text(im.L, -1));
    }
    lua_settop(im.L, 0);
}

ScriptHost::~ScriptHost() = default;
ScriptHost::ScriptHost(ScriptHost&&) noexcept = default;
ScriptHost& ScriptHost::operator=(ScriptHost&&) noexcept = default;

std::vector<Problem> ScriptHost::load(const std::string& path, const std::string& source) {
    if (!impl_) throw std::logic_error("ScriptHost::load: the host was moved from");
    Impl& im = *impl_;
    lua_State* L = im.L;
    im.forget(path);  // a load that fails leaves the path unloaded
    const std::string chunk = "@" + path;
    int ref = LUA_NOREF;
    bool has_run = false;

    auto body = [&](lua_State* L) -> int {
        if (luaL_loadbufferx(L, source.data(), source.size(), chunk.c_str(), "t") != LUA_OK) {
            return lua_error(L);
        }
        lua_newtable(L);  // the script's own environment
        lua_rawgetp(L, LUA_REGISTRYINDEX, &environment_meta_key);
        lua_setmetatable(L, -2);
        lua_pushvalue(L, -1);
        lua_setupvalue(L, -3, 1);  // the chunk's _ENV
        lua_insert(L, -2);         // environment, chunk
        lua_call(L, 0, 0);         // the top level
        lua_pushliteral(L, "run");
        if (lua_rawget(L, -2) != LUA_TFUNCTION) return 0;
        ref = luaL_ref(L, LUA_REGISTRYINDEX);
        has_run = true;
        return 0;
    };

    std::vector<Problem> problems;
    const int top = lua_gettop(L);
    collect_garbage(L);
    reset_limits(L);
    const int status = protect(L, body, 0);
    if (status != LUA_OK) {
        const std::string message = error_text(L, -1);
        lua_settop(L, top);
        Problem p{SourcePos{path, 1, 1}, message};
        split_position(message, path, p.pos.line, p.message);
        problems.push_back(std::move(p));
        return problems;
    }
    lua_settop(L, top);
    if (!has_run) {
        problems.push_back(Problem{SourcePos{path, 1, 1}, "script defines no function 'run'"});
        return problems;
    }
    try {
        im.runs[path] = ref;
    } catch (...) {
        auto unref = [ref](lua_State* L) -> int {
            luaL_unref(L, LUA_REGISTRYINDEX, ref);
            return 0;
        };
        if (protect(L, unref, 0) != LUA_OK) lua_pop(L, 1);
        throw;
    }
    return problems;
}

std::vector<std::string> ScriptHost::run_params(const std::string& path) const {
    std::vector<std::string> names;
    if (!impl_) return names;
    const auto found = impl_->runs.find(path);
    if (found == impl_->runs.end()) return names;
    lua_State* L = impl_->L;
    const int top = lua_gettop(L);
    // Raw reads and debug queries only: nothing here allocates in Lua or raises.
    lua_rawgeti(L, LUA_REGISTRYINDEX, found->second);
    lua_Debug ar;
    lua_pushvalue(L, -1);
    lua_getinfo(L, ">u", &ar);  // nparams excludes a vararg parameter, named or not
    try {
        for (int i = 1; i <= ar.nparams; ++i) {
            const char* name = lua_getlocal(L, nullptr, i);  // `run` is on top of the stack
            if (name == nullptr) break;
            names.emplace_back(name);
        }
    } catch (...) {
        lua_settop(L, top);
        throw;
    }
    lua_settop(L, top);
    return names;
}

ActionOutcome ScriptHost::run(const std::string& path, const std::map<std::string, Value>& args,
                              Store& store, Dice& dice) {
    if (!impl_) throw std::logic_error("ScriptHost::run: the host was moved from");
    Impl& im = *impl_;
    ActionOutcome out;
    const auto found = im.runs.find(path);
    if (found == im.runs.end()) {
        out.error = "script '" + path + "' is not loaded";
        return out;
    }
    const int ref = found->second;

    // The arguments in parameter order; a parameter with no argument gets nil.
    std::vector<const Value*> values;
    for (const std::string& name : run_params(path)) {
        const auto arg = args.find(name);
        values.push_back(arg == args.end() ? nullptr : &arg->second);
    }

    auto body = [&](lua_State* L) -> int {
        luaL_checkstack(L, static_cast<int>(values.size()) + 4, "too many parameters");
        lua_rawgeti(L, LUA_REGISTRYINDEX, ref);
        for (const Value* v : values) {
            if (v != nullptr) {
                script::push_value(L, *v);
            } else {
                lua_pushnil(L);
            }
        }
        lua_call(L, static_cast<int>(values.size()), 1);
        return 1;
    };

    lua_State* L = im.L;
    HostState& h = im.state;
    // Clears the run's context and restores the stack however run leaves, and rolls back a
    // transaction that is still open (only when a C++ exception escapes).
    struct Cleanup {
        HostState& h;
        lua_State* L;
        Store& store;
        int top;
        ~Cleanup() {
            h.store = nullptr;
            h.dice = nullptr;
            h.rolls = nullptr;
            h.roll_calls = 0;
            h.in_engine_call = false;
            h.dice_error.reset();
            lua_settop(L, top);
            if (store.in_transaction()) store.rollback();
        }
    };

    collect_garbage(L);
    store.begin();
    Cleanup cleanup{h, L, store, lua_gettop(L)};
    h.store = &store;
    h.dice = &dice;
    h.rolls = &out.rolls;
    h.roll_calls = 0;
    h.dice_error.reset();
    reset_limits(L);

    const int status = protect(L, body, 1);
    h.store = nullptr;
    h.dice = nullptr;
    h.rolls = nullptr;

    if (status != LUA_OK || h.dice_error) {
        if (status != LUA_OK) out.error = run_error(error_text(L, -1), path);
        lua_settop(L, cleanup.top);
        store.rollback();
        if (h.dice_error) {
            const DiceError error = *h.dice_error;
            throw error;
        }
        return out;
    }
    std::string json;
    if (!script::to_json(L, -1, json)) {
        out.error = "the script returned a value that cannot be sent to the model";
        store.rollback();
        return out;
    }
    out.ops = store.commit();
    out.result_json = std::move(json);
    out.ok = true;
    return out;
}

}  // namespace engine
