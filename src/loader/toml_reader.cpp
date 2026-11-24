// parse_toml: the only engine file that sees toml++. It turns toml++'s tree into the engine's own
// position-carrying Node tree, so no other part depends on the library.

// Parse errors come back as a value instead of an exception. This must be set before the include,
// and this file is the only engine file that includes toml.hpp.
#define TOML_EXCEPTIONS 0
#include <toml.hpp>

#include <algorithm>
#include <climits>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "engine/loader.hpp"

namespace engine {
namespace {

struct Reader {
    std::string_view file;
    std::vector<Problem>& problems;

    SourcePos at(const toml::source_position& p) const {
        auto clamp = [](toml::source_index v) {
            if (v == 0) return 1;  // toml++ uses 0 for "unknown"
            return v > static_cast<toml::source_index>(INT_MAX) ? INT_MAX : static_cast<int>(v);
        };
        SourcePos pos;
        pos.file = std::string(file);
        pos.line = clamp(p.line);
        pos.column = clamp(p.column);
        return pos;
    }

    // Fills `out` from `n`. Returns false if the value is left out (dates and times).
    bool convert(const toml::node& n, Node& out) {
        out.pos = at(n.source().begin);
        out.key_pos = out.pos;
        switch (n.type()) {
            case toml::node_type::table:
                out.data = convert_table(*n.as_table());
                return true;
            case toml::node_type::array: {
                NodeArray arr;
                for (const toml::node& item : *n.as_array()) {
                    Node element;
                    if (convert(item, element)) arr.items.push_back(std::move(element));
                }
                out.data = std::move(arr);
                return true;
            }
            case toml::node_type::string:
                out.data = std::string(n.as_string()->get());
                return true;
            case toml::node_type::integer:
                out.data = static_cast<std::int64_t>(n.as_integer()->get());
                return true;
            case toml::node_type::floating_point:
                out.data = static_cast<double>(n.as_floating_point()->get());
                return true;
            case toml::node_type::boolean:
                out.data = static_cast<bool>(n.as_boolean()->get());
                return true;
            case toml::node_type::date:
            case toml::node_type::time:
            case toml::node_type::date_time:
                problems.push_back(Problem{out.pos, "dates and times are not supported"});
                return false;
            case toml::node_type::none:
                break;
        }
        return false;
    }

    // Keys come out of toml++ sorted by name; put them back in file order before converting, so
    // problems are also appended in file order.
    NodeTable convert_table(const toml::table& table) {
        struct Entry {
            const toml::key* key;
            const toml::node* value;
            toml::source_position order;
        };
        std::vector<Entry> entries;
        for (auto&& [key, value] : table) {
            const toml::source_position key_begin = key.source().begin;
            entries.push_back(Entry{&key, &value, key_begin ? key_begin : value.source().begin});
        }
        std::stable_sort(entries.begin(), entries.end(),
                         [](const Entry& a, const Entry& b) { return a.order < b.order; });

        NodeTable out;
        for (const Entry& e : entries) {
            Node node;
            if (!convert(*e.value, node)) continue;
            if (e.key->source().begin) node.key_pos = at(e.key->source().begin);
            out.keys.emplace_back(e.key->str());
            out.values.push_back(std::move(node));
        }
        return out;
    }
};

std::string lower_first(std::string_view text) {
    std::string out(text);
    if (!out.empty() && out[0] >= 'A' && out[0] <= 'Z') out[0] = static_cast<char>(out[0] - 'A' + 'a');
    return out;
}

}  // namespace

NodeTable parse_toml(std::string_view text, std::string_view file, std::vector<Problem>& problems) {
    Reader reader{file, problems};
    toml::parse_result result = toml::parse(text, file);
    if (!result) {
        const toml::parse_error& error = result.error();
        problems.push_back(Problem{reader.at(error.source().begin), lower_first(error.description())});
        return NodeTable{};
    }
    return reader.convert_table(result.table());
}

}  // namespace engine
