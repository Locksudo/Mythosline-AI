// relay_installed_page (BRIEF-S7-16): where the relay looks for its own page when --page is not given. A copy
// of mythosline-relay in <scratch directory>/there/bin, as an install and a release's archive lay it out, is
// started from <scratch directory>/elsewhere, on the client's stand-in engine.
//
//   relay_installed_page <mythosline-relay> <stand-in engine> <scripts directory> <scratch directory>
//
// 1. With a page in there/share/mythosline/ alone, a player's link gives that page.
// 2. With another page beside the relay too, the link gives the one beside it.
// 3. With neither, the relay exits with 1, starts no engine, and names the two places on one line.
#include <filesystem>
#include <string>
#include <vector>

#include "support.hpp"

using namespace relay_test;
namespace fs = std::filesystem;

namespace {

std::string relay_program;  // the copy
std::string fake;
std::string script;

// Requires that a player's link to a relay started now gives `page`.
void require_page(const std::string& page, const std::string& what) {
    Child relay(relay_program, {"--port", "0", fake, script});
    require(relay.wait_lines(1, 30s), what + ": the relay printed no link within 30 s");
    const Link link = parse_link(relay.lines().front(), what);
    const auto result = request_client(link.port)->Get("/play/" + link.key);
    require(result && result->status == 200, what + ": the page was answered " + status_of(result));
    require(result->body == page, what + ": the page served is \"" + result->body + "\", not \"" + page + "\"");
    relay.close_input();
    require(relay.finish(30s, what) == 0, what + ": the relay did not exit with 0");
    note(what + ": passed");
}

}  // namespace

int main(int argc, char** argv) {
    start_test("relay_installed_page");
    require(argc == 5, "usage: relay_installed_page <mythosline-relay> <stand-in engine> <scripts directory> <scratch directory>");
    forget_api_key();
    fake = argv[2];
    script = std::string(argv[3]) + "/one_seat.txt";
    const fs::path work = argv[4];
    const fs::path bin = work / "there" / "bin";
    const fs::path share = work / "there" / "share" / "mythosline";
    fresh_directory(work.string());
    fs::create_directories(bin);
    fs::create_directories(share);
    fs::create_directories(work / "elsewhere");
    const fs::path program = bin / fs::path(argv[1]).filename();
    fs::copy_file(argv[1], program);
    relay_program = program.string();
    fs::current_path(work / "elsewhere");

    write_file((share / "page.html").string(), "installed");
    require_page("installed", "check 1 (the page in share/mythosline/)");

    write_file((bin / "page.html").string(), "beside");
    require_page("beside", "check 2 (one beside the relay too)");

    fs::remove(share / "page.html");
    fs::remove(bin / "page.html");
    const std::string what = "check 3 (no page)";
    const std::string error_file = (work / "no_page.err").string();
    Child relay(relay_program, {"--port", "0", "no-such-dir/no-such-engine", "x"}, error_file);
    const std::int64_t code = relay.finish(30s, what);
    require(code == 1, what + ": the relay exited with " + std::to_string(code) + ", expected 1");
    require(relay.lines().empty(), what + ": the relay printed on standard output");
    const std::string error = read_file(error_file);
    const std::string beside = (bin / "page.html").make_preferred().string();
    const std::string installed = (share / "page.html").make_preferred().string();
    require(error.rfind("mythosline-relay: cannot read the relay's page: neither '" + beside + "' (", 0) == 0 &&
                error.find(") nor '" + installed + "' (") != std::string::npos && error.find('\n') == error.size() - 1,
            what + ": standard error is not one line naming both places:\n" + error);
    note(what + ": passed");

    fs::current_path(work.parent_path());  // Windows removes no directory a program is in
    fs::remove_all(work);
    note("relay_installed_page: all checks passed");
    return 0;
}
