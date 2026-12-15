// The command-line program (BRIEF-S1-09): the program's own name dropped, its arguments and its two
// streams handed to run_command_line (command_line.cpp), which tests call with strings.
#include <string>
#include <vector>

#include "cli.hpp"

int main(int argc, char** argv) {
    engine::cli::StdOutput out(1);
    engine::cli::StdOutput err(2);
    const std::vector<std::string> args(argv + (argc > 0 ? 1 : 0), argv + (argc > 0 ? argc : 0));
    return engine::cli::run_command_line(args, out, err);
}
