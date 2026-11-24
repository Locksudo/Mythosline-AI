// The session's UTF-8 checks on their own (src/session/session_detail.hpp): what counts as valid,
// and how ill-formed bytes are replaced in what the session keeps from the model and from scripts.
#include <string>
#include <string_view>

#include "check.hpp"
#include "engine/value.hpp"
#include "session_detail.hpp"

using engine::session_detail::invalid_utf8_at;
using engine::session_detail::is_valid_utf8;
using engine::session_detail::to_valid_utf8;

namespace {

const std::string kFffd = "\xEF\xBF\xBD";  // U+FFFD
constexpr std::size_t npos = std::string_view::npos;

void valid_text() {
    CHECK_EQ(invalid_utf8_at(""), npos);
    CHECK_EQ(invalid_utf8_at("plain ASCII"), npos);
    CHECK_EQ(invalid_utf8_at("caf\xC3\xA9"), npos);               // é
    CHECK_EQ(invalid_utf8_at("\xE2\x82\xAC"), npos);              // €
    CHECK_EQ(invalid_utf8_at("\xF0\x9F\x98\x80"), npos);          // U+1F600
    CHECK_EQ(invalid_utf8_at("\xEF\xBF\xBF\xF4\x8F\xBF\xBF"), npos);  // U+FFFF and U+10FFFF
    CHECK_EQ(invalid_utf8_at(std::string("a\0b", 3)), npos);      // NUL is valid UTF-8
    CHECK_EQ(to_valid_utf8("caf\xC3\xA9"), std::string("caf\xC3\xA9"));
}

void invalid_text() {
    CHECK_EQ(invalid_utf8_at("caf\xE9"), std::size_t{3});      // Latin-1
    CHECK_EQ(invalid_utf8_at("\x80"), std::size_t{0});         // a lone continuation byte
    CHECK_EQ(invalid_utf8_at("\xC0\xAF"), std::size_t{0});     // overlong '/'
    CHECK_EQ(invalid_utf8_at("\xE0\x80\xAF"), std::size_t{0});  // overlong
    CHECK_EQ(invalid_utf8_at("ok\xED\xA0\x80"), std::size_t{2});  // a surrogate, U+D800
    CHECK_EQ(invalid_utf8_at("\xF4\x90\x80\x80"), std::size_t{0});  // above U+10FFFF
    CHECK_EQ(invalid_utf8_at("\xF5\x80\x80\x80"), std::size_t{0});
    CHECK_EQ(invalid_utf8_at("ab\xE2\x82"), std::size_t{2});   // cut short at the end
    CHECK_EQ(invalid_utf8_at("\xFF"), std::size_t{0});
}

// Each maximal ill-formed subsequence becomes one U+FFFD (Unicode's recommended practice).
void replacement() {
    CHECK_EQ(to_valid_utf8("caf\xE9 au lait"), "caf" + kFffd + " au lait");
    CHECK_EQ(to_valid_utf8("\xE2\x82" "A"), kFffd + "A");          // the start of € is one subsequence
    CHECK_EQ(to_valid_utf8("\xF0\x9F\x98"), kFffd);                // so is the start of U+1F600
    CHECK_EQ(to_valid_utf8("\xC0\xAF"), kFffd + kFffd);            // C0 starts nothing
    CHECK_EQ(to_valid_utf8("\xED\xA0\x80"), kFffd + kFffd + kFffd);  // ED A0 is not a start
    CHECK_EQ(to_valid_utf8("\xF4\x90\x80\x80"), kFffd + kFffd + kFffd + kFffd);
    CHECK_EQ(to_valid_utf8("\xC3"), kFffd);
    const std::string once = to_valid_utf8("x\xFFy\xE2\x82");
    CHECK_EQ(once, "x" + kFffd + "y" + kFffd);
    CHECK_EQ(to_valid_utf8(once), once);
}

void values() {
    using engine::List;
    using engine::Ref;
    using engine::Value;
    CHECK(is_valid_utf8(Value{std::int64_t{3}}));
    CHECK(is_valid_utf8(Value{std::string("caf\xC3\xA9")}));
    CHECK(!is_valid_utf8(Value{std::string("caf\xE9")}));
    CHECK(!is_valid_utf8(Value{Ref{"character.\xFF"}}));
    CHECK(is_valid_utf8(Value{List{Value{std::string("a")}, Value{true}}}));
    CHECK(!is_valid_utf8(Value{List{Value{std::string("a")}, Value{std::string("\xC3")}}}));
}

}  // namespace

int main() {
    valid_text();
    invalid_text();
    replacement();
    values();
    return test_result();
}
