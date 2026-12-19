// The front-end side of the engine's JSON-lines API (BRIEF-S3-02): what the client reads, shows
// and sends in a session. Plain code over the few things a Channel does; nothing here depends on
// the platform.
#pragma once
#include <cstdint>
#include <string>
#include <string_view>

namespace client {

// What a session needs from the world. Lines are without their line ends.
class Channel {
public:
    virtual ~Channel() = default;

    // The next line of the engine's standard output; false at its end.
    virtual bool read_line(std::string& line) = 0;
    // Whether read_line would give a line, or find the output's end, without waiting more than
    // `milliseconds` for the engine to write it (BRIEF-S6-15). From protocol 3 the client asks this
    // before each prompt, as lines can follow a turn's end, and an opening the session's ready,
    // with no line sent.
    virtual bool line_waiting(int milliseconds) = 0;
    // Sends one line, and a '\n', to the engine's standard input; false if it cannot be written.
    virtual bool send_line(const std::string& line) = 0;
    // Closes the engine's standard input.
    virtual void close_input() = 0;
    // Waits for the engine to exit and returns its exit code.
    virtual std::int64_t wait() = 0;

    // The next line the player typed, as UTF-8; false at the end of input. `echoed_end` is set
    // true when the player's Enter, echoed at the terminal the client writes to, has already ended
    // the screen's line (platform::read_input_line), at the end of input too.
    virtual bool read_player_line(std::string& line, bool& echoed_end) = 0;
    // Writes UTF-8 text to the client's standard output, flushed.
    virtual void write(std::string_view text) = 0;
};

// Plays one session over `channel` with an engine already started, from its first message to its
// exit ("How a session runs" in the brief), and returns the client's exit code: 0 if `ready` was
// received and the engine exited with 0, else 1.
int run_session(Channel& channel);

// How long, from protocol 3, the client waits before a prompt for another line from the engine
// that answers no line sent (BRIEF-S6-15): before the first prompt, for an opening, which the
// engine begins once it has built the Storyteller's system text and written the opening's first
// line to the save; before every other, for a narration flag, which the engine writes straight
// after the turn_end it follows. Each is a margin for a slow machine, not a time the engine takes.
// Should a line come later than this, the client shows it where it then comes.
constexpr int kOpeningMilliseconds = 200;
constexpr int kQuietMilliseconds = 100;

}  // namespace client
